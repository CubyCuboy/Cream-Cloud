#include "runtime_health.h"
#include "debug_view.h"
#ifdef _WIN32
#include <direct.h>
#endif
#include "video.h"
#include "cream_paths.h"
#include <pthread.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>

enum { LOG_CAP = 128, LOG_LINE = 208, LOG_BYTES = 128*1024 };
static char log_path[512], old_path[512];
static char ring[LOG_CAP][LOG_LINE];
static atomic_uint head, tail;
static atomic_bool stopping, pressure;
static pthread_t worker;
static bool running;
static unsigned frames, render_max, slow_run, slow_frames, previous_status, previous_backend;
static uint64_t sample_since, slow_until;
static bool have_sample, slow_pending;
static CcDiagPerformance diagnostic_perf;
CcDiagPerformance cc_runtime_performance(void){return diagnostic_perf;}
static unsigned dropped;
static unsigned decoded_snapshot,dropped_snapshot,unique_snapshot;
static VideoWork work_snapshot;

#include "runtime_debug.inc"

static void enqueue(const char *line)
{
    if (!running) return;
    const unsigned h = atomic_load_explicit(&head,memory_order_relaxed);
    if (h-atomic_load_explicit(&tail,memory_order_acquire)>=LOG_CAP) { ++dropped; return; }
    snprintf(ring[h%LOG_CAP],LOG_LINE,"time=%lld %s",(long long)time(NULL),line);
    atomic_store_explicit(&head,h+1,memory_order_release);
}
static void *log_worker(void *unused)
{
    (void)unused;
    OSThread *self=OSGetCurrentThread();
    if(self)OSSetThreadPriority(self,28);
    unsigned bytes=0;
    FILE *f=dbg_session_file(&bytes);
    while (1) {
        unsigned t=atomic_load_explicit(&tail,memory_order_relaxed);
        unsigned h=atomic_load_explicit(&head,memory_order_acquire);
        bool wrote=false;
        while(t!=h) {
            const char *line=ring[t%LOG_CAP];
            unsigned size=(unsigned)strlen(line);
            if(f && bytes+size+1>LOG_BYTES)f=dbg_compact(f,&bytes);
            dbg_observe(0,line);
            if(f && fputs(line,f)>=0 && fputc('\n',f)!=EOF){bytes+=size+1;wrote=true;}
            else if(f){fclose(f);f=NULL;}
            atomic_store_explicit(&tail,++t,memory_order_release);
        }
        if(f && wrote && fflush(f)!=0){fclose(f);f=NULL;}
        dbg_jobs();
        if(atomic_load_explicit(&stopping,memory_order_acquire)&&
           atomic_load_explicit(&head,memory_order_acquire)==atomic_load(&tail))break;
        OSSleepTicks(OSMillisecondsToTicks(100));
    }
    if(f && bytes+64>LOG_BYTES)f=dbg_compact(f,&bytes);
    if(f){fprintf(f,"time=%lld session-end\n",(long long)time(NULL));fclose(f);}
    return NULL;
}

static bool stale_scratch(const char *mount,const char *suffix,time_t now)
{
    char full[512]; struct stat st;
    const int n=snprintf(full,sizeof(full),"%s%s",mount,suffix);
    if(n<=0 || n>=(int)sizeof(full) || now<=0)return false;
    /* These literal paths are disposable staging files, never ZIP backups,
       partial resumable transfers, user music or any recovery journal. */
    int result=lstat(full,&st);
    if(result && (errno==ENOSYS || errno==ENOTSUP))result=stat(full,&st); /* native FAT */
    if(result || !S_ISREG(st.st_mode) || st.st_mtime<=0 ||
       st.st_mtime>now || difftime(now,st.st_mtime)<86400)return false;
    return remove(full)==0;
}
void cc_runtime_init(const char *mount)
{
    if(!mount || !*mount || running)return;
    const int n=snprintf(log_path,sizeof(log_path),"%s" CREAM_CONFIG_DIR "/runtime.log",mount);
    const int o=snprintf(old_path,sizeof(old_path),"%s" CREAM_CONFIG_DIR "/runtime-previous.log",mount);
    if(n<=0 || n>=(int)sizeof(log_path) || o<=0 || o>=(int)sizeof(old_path))return;
    /* Before any media/Drive workers start, clean only exact scratch names. */
    const time_t now=time(NULL);
    unsigned cleaned=stale_scratch(mount,CREAM_CONFIG_DIR "/cache/media/pending.tmp",now);
    cleaned+=stale_scratch(mount,CREAM_TEMP_DIR "/drive-system-metadata.part",now);
    cleaned+=stale_scratch(mount,CREAM_TEMP_DIR "/drive-tree.part",now);
    snprintf(dbg_root,sizeof(dbg_root),"%s" CREAM_SD_DIR "/Debug",mount);
    snprintf(dbg_pref,sizeof(dbg_pref),"%s" CREAM_CONFIG_DIR "/debug-verbose.cfg",mount);
    FILE *pref=fopen(dbg_pref,"rb");atomic_store(&dbg_verbose,pref&&fgetc(pref)=='1');if(pref)fclose(pref);
    memset(debug_sessions,0,sizeof(debug_sessions));debug_frozen.total=0;
    atomic_store(&dbg_done,0);atomic_store(&dbg_request,0);
    atomic_store(&head,0);atomic_store(&tail,0);atomic_store(&stopping,false);
    atomic_store(&pressure,false);
    running=pthread_create(&worker,NULL,log_worker,NULL)==0;
    if(running){
        char line[LOG_LINE];snprintf(line,sizeof(line),"session-start epoch=%lld stale-scratch=%u",(long long)now,cleaned);
        enqueue(line);
    }
}
void cc_runtime_present(uint32_t us)
{
    ++frames;
    if(us>render_max)render_max=us;
    if(us>=28000){
        ++slow_frames;
        if(slow_run<8)++slow_run;
        if(slow_run>=3)slow_pending=true;
    } else if(slow_run) --slow_run;
}
/* Count distinct *visible scroll positions*, not main-loop ticks or repeated
 * pointer-only frames. Split streams at section/input changes and on idle. */
static struct {unsigned scope,input,n,moved,partial;int pos;uint64_t first,last,paint,upload,swap;unsigned gap;} sc_stats;
static void sc_publish(void){
    if(sc_stats.n>=2 && sc_stats.last-sc_stats.first>=150000){
        char line[LOG_LINE];snprintf(line,sizeof(line),
            "scroll scope=%u input=%u us=%llu presented=%u moves=%u retained=%u max-gap-us=%u paint-us=%llu upload-us=%llu swap-us=%llu",
            sc_stats.scope,sc_stats.input,(unsigned long long)(sc_stats.last-sc_stats.first),
            sc_stats.n,sc_stats.moved,sc_stats.partial,sc_stats.gap,(unsigned long long)sc_stats.paint,
            (unsigned long long)sc_stats.upload,(unsigned long long)sc_stats.swap);
        enqueue(line);
    }
    memset(&sc_stats,0,sizeof(sc_stats));
}
void cc_runtime_scroll_present(unsigned scope,unsigned input,int px,bool retained,unsigned paint,unsigned upload,unsigned swap,uint64_t now){
    if(!running)return;
    if(sc_stats.n && (!scope || scope!=sc_stats.scope || input!=sc_stats.input || now<sc_stats.last || now-sc_stats.last>300000))sc_publish();
    if(!scope)return;
    if(!sc_stats.n){sc_stats.scope=scope;sc_stats.input=input;sc_stats.first=now;sc_stats.pos=px;}
    else{
        unsigned gap=(unsigned)(now-sc_stats.last);if(gap>sc_stats.gap)sc_stats.gap=gap;
        if(px!=sc_stats.pos)++sc_stats.moved;
    }
    ++sc_stats.n;sc_stats.pos=px;sc_stats.last=now;sc_stats.partial+=(unsigned)retained;
    sc_stats.paint+=paint;sc_stats.upload+=upload;sc_stats.swap+=swap;
    if(now-sc_stats.first>=1000000)sc_publish();
}
void cc_runtime_event(CcRuntimeEvent event,int result)
{
    char line[LOG_LINE];
    if(event<CC_LOG_UPLOAD || event>CC_LOG_DISCOVERY)return;
    snprintf(line,sizeof(line),"event=%u result=%d tick=%llu",(unsigned)event,result,
        (unsigned long long)OSTicksToMilliseconds(OSGetSystemTime()));
    enqueue(line);
}
void cc_runtime_tick(unsigned status,unsigned backend,unsigned fallbacks,bool video_busy,unsigned audio_pending,unsigned jobs,uint64_t now)
{
    if(slow_pending){slow_until=now+2000;slow_pending=false;}
    atomic_store_explicit(&pressure,video_busy || now<slow_until,memory_order_relaxed);
    if(!have_sample || now<sample_since) {
        have_sample=true;sample_since=now;previous_status=status;previous_backend=backend;
        frames=render_max=slow_frames=0;
        decoded_snapshot=video_decoded_frames();dropped_snapshot=video_dropped_frames();
        unique_snapshot=video_unique_presented_frames();work_snapshot=video_work();
        return;
    }
    if(status!=previous_status || backend!=previous_backend){
        char line[LOG_LINE];snprintf(line,sizeof(line),"video-state %u -> %u backend=%u tick=%llu",
            previous_status,status,backend,(unsigned long long)now);
        enqueue(line); previous_status=status;previous_backend=backend;
    }
    if(now-sample_since<5000)return;
    diagnostic_perf=(CcDiagPerformance){(unsigned)(now-sample_since),frames,render_max,slow_frames};
    char line[LOG_LINE];
    snprintf(line,sizeof(line),"tick=%llu interval=%llu present=%u max-render-us=%u slow=%u audio-buffer=%u jobs=%u backend=%u fallbacks=%u dropped-log=%u",
        (unsigned long long)now,(unsigned long long)(now-sample_since),frames,render_max,slow_frames,audio_pending,jobs,backend,fallbacks,dropped);
    if(cc_debug_verbose())enqueue(line);
    /* Presentation count above includes every scan-out, including repeated
     * cached images. These independent counters report actual pictures. */
    const unsigned decoded=video_decoded_frames(),skipped=video_dropped_frames(),unique=video_unique_presented_frames();
    if(video_busy || decoded!=decoded_snapshot || unique!=unique_snapshot) {
        snprintf(line,sizeof(line),"video-metrics target-hz=%u decoded=%u unique-presented=%u skipped=%u interval=%llu",
            video_present_fps(),decoded-decoded_snapshot,unique-unique_snapshot,skipped-dropped_snapshot,
            (unsigned long long)(now-sample_since));
        enqueue(line);
    }
    const VideoWork work=video_work();
    if(cc_debug_verbose() && (video_busy || work.decode!=work_snapshot.decode || work.upload!=work_snapshot.upload ||
       work.scene!=work_snapshot.scene)) {
        snprintf(line,sizeof(line),"video-work decode-us=%u convert-us=%u upload-us=%u scene-redraws=%u",
            work.decode-work_snapshot.decode,work.convert-work_snapshot.convert,
            work.upload-work_snapshot.upload,work.scene-work_snapshot.scene);
        enqueue(line);
    }
    if(video_busy || work.seek_drop!=work_snapshot.seek_drop || work.rate_drop!=work_snapshot.rate_drop ||
       work.late_drop!=work_snapshot.late_drop || work.pts_backwards!=work_snapshot.pts_backwards) {
        snprintf(line,sizeof(line),"video-drops seek=%u rate=%u late=%u pts-backwards=%u",
            work.seek_drop-work_snapshot.seek_drop,work.rate_drop-work_snapshot.rate_drop,work.late_drop-work_snapshot.late_drop,
            work.pts_backwards-work_snapshot.pts_backwards);
        enqueue(line);
    }
    if(video_busy || work.decode_late!=work_snapshot.decode_late || work.queue_late!=work_snapshot.queue_late ||
       work.native_reorder!=work_snapshot.native_reorder) {
        snprintf(line,sizeof(line),"video-timing decoder-late=%u queue-late=%u hw-reordered=%u",
            work.decode_late-work_snapshot.decode_late,work.queue_late-work_snapshot.queue_late,
            work.native_reorder-work_snapshot.native_reorder);
        enqueue(line);
    }
    if(video_busy || work.parallel_pictures!=work_snapshot.parallel_pictures || work.queue_full_ms!=work_snapshot.queue_full_ms){
        snprintf(line,sizeof(line),"video-pipeline dual-core-pictures=%u presenter-queue-full-ms=%u",
            work.parallel_pictures-work_snapshot.parallel_pictures,work.queue_full_ms-work_snapshot.queue_full_ms);
        enqueue(line);
    }
    if(video_busy || work.demux!=work_snapshot.demux || work.audio_decode!=work_snapshot.audio_decode ||
       work.audio_overflow!=work_snapshot.audio_overflow) {
        snprintf(line,sizeof(line),"video-audio demux-us=%u audio-decode-us=%u ring-backpressure-polls=%u overflow-samples=%u trim-samples=%u stage-peak-samples=%u",
            work.demux-work_snapshot.demux,work.audio_decode-work_snapshot.audio_decode,
            work.audio_backpressure-work_snapshot.audio_backpressure,work.audio_overflow-work_snapshot.audio_overflow,
            work.audio_trim-work_snapshot.audio_trim,work.audio_staged_peak);
        enqueue(line);
    }
    if(work.output_count!=work_snapshot.output_count) {
        snprintf(line,sizeof(line),"video-output frames=%u tv-swap-us=%u pad-swap-us=%u composite-us=%u",
            work.output_count-work_snapshot.output_count,work.tv_swap-work_snapshot.tv_swap,
            work.pad_swap-work_snapshot.pad_swap,work.gpu_compose-work_snapshot.gpu_compose);
        enqueue(line);
    }
    work_snapshot=work;
    decoded_snapshot=decoded;dropped_snapshot=skipped;unique_snapshot=unique;
    sample_since=now;frames=render_max=slow_frames=0;dropped=0;
}
bool cc_runtime_pressure(void){return atomic_load_explicit(&pressure,memory_order_relaxed);}
void cc_runtime_pause(void){
    diagnostic_perf=(CcDiagPerformance){0};
    have_sample=false;slow_run=0;slow_pending=false;slow_until=0;
    atomic_store(&pressure,false);
}
void cc_runtime_shutdown(void)
{
    if(!running)return;
    /* The worker always appends the final marker after draining, even if the ring was full. */
    atomic_store_explicit(&stopping,true,memory_order_release);
    pthread_join(worker,NULL);running=false;
}

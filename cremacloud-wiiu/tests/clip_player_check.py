"""Deterministic control geometry, A/V clock, and Galería source coverage."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
ui = (root / "ui.c").read_text(encoding="utf-8")
vid = (root / "video.c").read_text(encoding="utf-8")
media = (root / "media.c").read_text(encoding="utf-8")
media_h = (root / "media.h").read_text(encoding="utf-8")
video_clock = (root / "video_clock.h").read_text(encoding="utf-8")

def extract(source, first, after):
    return source[source.index(first):source.index(after,source.index(first))]

assert "atomic_store(&paused,true);atomic_store(&resume_from,-1)" in vid
assert "target=audio_only?-1:0" in vid
assert "clip_skip_queued(now,ready[head].due" in vid
assert "clip_same_present_slot(t,last_picture_pts,cap)" in vid
assert "AVDISCARD_NONREF:AVDISCARD_DEFAULT" in vid
assert "video_jump(-VIDEO_SEEK_MS)" in (root/"main.c").read_text(encoding="utf-8")
assert tx("-10S") in ui and tx("+10S") in ui
assert "uint32_t *back=displayed;displayed=pic->pixels;pic->pixels=back;" in vid
assert "while(atomic_load(&pending_frame)&&!interrupted())" not in vid
mailbox=extract(vid,"static pthread_mutex_t picture_lock", "static int shown_status")
consume=extract(vid,"bool video_present_picture(void)", "\nbool video_tick(void)")
layout = extract(ui, "typedef struct { Rect picture,bar,back,toggle,forward; } VideoLayout;", "static bool gallery_video(")
source_enum = extract(media_h, "typedef enum { MEDIA_SOURCE_ALL", "void media_list_filtered")
scan_sources = extract(media, "static void scan_sources(", "static void *run(")
code = r"""
#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef struct { int x,y,w,h; } Rect;
""" + video_clock + layout + source_enum + r"""
typedef int pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER 0
#define atomic_store(a,b) (*(a)=(b))
#define atomic_load(a) (*(a))
#define pthread_mutex_lock(x) (++*(x))
#define pthread_mutex_unlock(x) (--*(x))
enum {FRAME_W=16,FRAME_H=16};
static bool running=true,pending_frame,cancel,suspended,paused;
static unsigned present_fps=30,frame_revision,dropped_count;
#define atomic_uint unsigned
#define atomic_fetch_add(a,b) (*(a)+=(b))
static int jump=-1,position;
static uint32_t mock_ticks;
static uint32_t SDL_GetTicks(void){return mock_ticks;}
""" + mailbox + r"""
""" + consume + r"""

static char inbox[]="received",screenshots[]="captures";
static int received_count,capture_count;
static void scan(const char *path,unsigned depth,bool received) {
    if(received){assert(!strcmp(path,"received") && depth==0);++received_count;}
    else {assert(!strcmp(path,"captures") && depth==5);++capture_count;}
}
""" + scan_sources + r"""
static bool contains(Rect bounds,Rect item) {
    return item.x>=bounds.x && item.y>=bounds.y &&
        item.x+item.w<=bounds.x+bounds.w && item.y+item.h<=bounds.y+bounds.h;
}
static bool disjoint(Rect a,Rect b) {
    return a.x+a.w<=b.x || b.x+b.w<=a.x || a.y+a.h<=b.y || b.y+b.h<=a.y;
}
int main(void) {
    for(unsigned full=0;full<2;++full) {
        VideoLayout l=gallery_video_layout(full);
        assert(l.picture.y+l.picture.h<l.bar.y);
        assert(l.bar.y+l.bar.h<=(full?430:369));
        assert(contains(l.bar,l.back) && contains(l.bar,l.toggle) && contains(l.bar,l.forward));
        assert(disjoint(l.back,l.toggle) && disjoint(l.toggle,l.forward) && disjoint(l.back,l.forward));
    }
    uint32_t *front=displayed;
    decoded[0]=0xff0000ffu;publish_picture(1,1,20,20,false);
    decoded[0]=0x00ff00ffu;publish_picture(1,2,53,53,false);
    assert(displayed==front && front[0]==0 && queued==2);
    mock_ticks=0;assert(!video_present_picture());
    mock_ticks=10;assert(video_present_picture());
    assert(position==20 && displayed[0]==0xff0000ffu && queued==1);
    mock_ticks=38;assert(!video_present_picture());
    mock_ticks=40;assert(video_present_picture());
    assert(position==53 && displayed[0]==0x00ff00ffu && displayed_h==2 && !pending_frame);
    decoded[0]=0x0000ffffu;publish_picture(2,1,70,70,false);
    assert(displayed[0]==0x00ff00ffu && decoded!=displayed);
    cancel=true;assert(!video_present_picture());assert(!queued && !pending_frame);
    cancel=false;decoded[0]=0xffffffffu;publish_picture(2,2,80,80,true);
    paused=true;assert(video_present_picture());assert(displayed[0]==0xffffffffu && position==80);
    decoded[0]=0xff0000ffu;publish_picture(1,1,110,110,false);
    mock_ticks=120;assert(!video_present_picture());assert(pending_frame && position==80);
    request_seek(90,false);assert(!pending_frame && jump==90);
    request_seek(1,true);assert(jump==90);
    // Exact 30fps producer/consumer, varying render phase and occasional 48ms
    // stall. One actual draw per event; polling never consumes a picture.
    jump=-1;paused=false;unsigned produced=0,shown=0;int previous=-1;
    unsigned deadline=0;
    for(unsigned tick=0;tick<5000;++tick) {
        while(produced<150 && queued<2 && produced*1000/30+((produced*17u)%29u)<=tick+34) {
            unsigned pts=produced*1000/30;
            decoded[0]=produced+1;publish_picture(1,1,pts,pts,false);++produced;
        }
        if(tick==deadline) {
            mock_ticks=tick;
            if(video_present_picture()){++shown;assert(position>previous);previous=position;}
            deadline+=((shown%19)==0?48:((shown%19)==1?19:33));
        }
    }
    assert(produced>=148 && shown>=140 && shown<=150);
    /* In the hardware logs one scene rebuild can block for 50–65ms. Do
     * not compound the stall by dropping the oldest valid PTS immediately.
     * A long genuine delay still converges one extra picture each present. */
    discard_picture();
    for(unsigned j=0;j<6;++j) {
        decoded[0]=1000+j;publish_picture(1,1,1000+j*33,1000+j*33,false);
    }
    mock_ticks=1060;assert(video_present_picture());
    assert(position==1000 && queued==5);
    mock_ticks=1220;assert(video_present_picture());
    assert(position==1066 && queued==3); /* only one real catch-up skip */
    /* Bounded startup delay + reorder/conversion stalls and ~30Hz
       presentation. The 180ms lead buffers those initial waits, keeping
       real timestamps; no fabricated/interpolated pictures count. */
    discard_picture();unsigned made=0,seen=0;previous=-1;deadline=0;
    for(unsigned tick=0;tick<10000;++tick) {
        while(made<300 && queued<VIDEO_READY_DEPTH &&
              135+made*1000/30+((made*13u)%22u)<=tick) {
            unsigned pts=made*1000/30;
            decoded[0]=made+1;publish_picture(1,1,pts,pts+VIDEO_PREROLL_MS,false);++made;
        }
        if(tick==deadline) {
            mock_ticks=tick;
            if(video_present_picture()){
                ++seen;assert(position>previous);previous=position;
                const int skew=(int)tick-position-VIDEO_PREROLL_MS;
                /* Relative to the real A/V clock and scan-out lead, no
                 * cumulative drift is hidden by good frame counts. */
                assert(skew>=-14 && skew<=120);
            }
            unsigned slot=(deadline/33)%37;
            deadline+=(slot==5?60:slot==7?17:33);
        }
    }
    assert(made>=294 && seen>=285 && seen<=300);
    assert(10000-previous-VIDEO_PREROLL_MS<=120);
    /* Long run with deliberately underperforming ~17Hz renderer for one
       second, followed by restoration of 30Hz. After recovery its PTS must
       return to within two refresh intervals, not simply stay 100ms late. */
    discard_picture();made=seen=0;previous=-1;deadline=0;
    unsigned recovered_max=0;
    for(unsigned tick=0;tick<9000;++tick) {
        while(made<270 && queued<VIDEO_READY_DEPTH &&
              made*1000/30+135<=tick) {
            const unsigned pts=made*1000/30;
            decoded[0]=made+1;publish_picture(1,1,pts,pts+VIDEO_PREROLL_MS,false);++made;
        }
        if(tick==deadline) {
            mock_ticks=tick;
            if(video_present_picture()){
                ++seen;assert(position>previous);previous=position;
                int skew=(int)tick-position-VIDEO_PREROLL_MS;
                if(tick>4500 && skew>0 && (unsigned)skew>recovered_max)
                    recovered_max=(unsigned)skew;
            }
            deadline+=(tick>=1000 && tick<2200)?59:33;
        }
    }
    assert(made>=263 && seen>=240);
    assert(recovered_max<=42 && 9000-previous-VIDEO_PREROLL_MS<=75);
    /* Force every queue slot to cycle with distinct pixels and labels.
     * Keep displayed and worker memory separate even on wrap and discard. */
    discard_picture();unsigned last=0;
    for(unsigned lap=0;lap<8;++lap) {
        for(unsigned j=0;j<VIDEO_READY_DEPTH;++j) {
            unsigned serial=lap*VIDEO_READY_DEPTH+j+1;
            assert(decoded!=displayed);
            for(unsigned k=0;k<VIDEO_READY_DEPTH;++k) {
                assert(ready[k].pixels!=decoded && ready[k].pixels!=displayed);
                for(unsigned m=k+1;m<VIDEO_READY_DEPTH;++m)
                    assert(ready[k].pixels!=ready[m].pixels);
            }
            decoded[0]=serial;
            publish_picture(1,1,serial*33,serial*33,false);
        }
        for(unsigned j=0;j<VIDEO_READY_DEPTH;++j) {
            mock_ticks=(last+1)*33;assert(video_present_picture());
            ++last;assert(displayed[0]==last && position==(int)(last*33));
        }
        assert(!queued && !pending_frame);
    }
    ClipClock c;
    clip_clock_start(&c,100,0,33,true);
    assert(clip_clock_update(&c,133,true)==0);
    assert(clip_clock_update(&c,200,true)==67);
    assert(clip_clock_update(&c,200,false)==67);
    assert(clip_clock_update(&c,900,false)==67);
    assert(clip_clock_update(&c,900,true)==67);
    assert(clip_clock_update(&c,930,true)==97);
    clip_clock_start(&c,UINT32_MAX-7,10000,33,true);
    assert(clip_clock_update(&c,25,true)==10000);
    assert(clip_audio_delta(48000,967,0)==0);
    assert(clip_audio_delta(48000,967,480)==-480);
    assert(clip_audio_delta(49440,967,480)==960);
    assert(!clip_same_present_slot(0,-1,30));
    assert(clip_same_present_slot(16,0,30));
    assert(!clip_same_present_slot(33,0,30));
    assert(!clip_same_present_slot(66,33,30));
    assert(!clip_same_present_slot(41,0,30));
    assert(!clip_same_present_slot(0,300,30));
    assert(!clip_overdue_for_decode(-1,1000,true));
    assert(!clip_overdue_for_decode(100,280,false));
    assert(clip_overdue_for_decode(100,281,false));
    assert(clip_overdue_for_decode(100,216,true));
    assert(!clip_drop_frame(0,133,-1));
    assert(!clip_drop_frame(50,140,60));
    assert(clip_drop_frame(50,141,60));
    assert(!clip_drop_frame(50,240,60)); /* guarantee periodic pictures even if late */
    assert(clip_time_offset(145,100)==45 && clip_time_offset(100,145)==-45);
    assert(clip_time_offset(INT64_MAX,-5)==INT64_MIN);
    assert(clip_time_offset(INT64_MIN+1,7)==INT64_MIN);
    scan_sources(MEDIA_SOURCE_ALL);assert(received_count==1 && capture_count==1);
    scan_sources(MEDIA_SOURCE_RECEIVED);assert(received_count==2 && capture_count==1);
    scan_sources(MEDIA_SOURCE_CAPTURES);assert(received_count==2 && capture_count==2);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    dst = Path(tmp)
    (dst / "check.c").write_text(code,encoding="utf-8")
    exe = "check.exe" if os.name == "nt" else "check"
    args = ["cl","/nologo","/std:c11","/utf-8","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(args,cwd=dst,check=True)
    subprocess.run([str(dst/exe)],cwd=dst,check=True)
print("Player geometry, pause/seek timeline, audio-offset handling, and Galería sources passed.")

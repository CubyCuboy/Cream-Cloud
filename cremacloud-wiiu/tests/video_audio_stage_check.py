"""Actual timed PCM staging under ring backpressure and bursty 30Hz video.
No Wii U timing is inferred from this deterministic host test."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=(root/"video.c").read_text(encoding="utf-8")
assert "static ClipAudioStage timed_audio;" in source
assert "if(!timed_audio.len || interrupted() || !clip_active())return;" in source
assert "audio_clip_reset();\n                clip_stage_reset(&timed_audio);" in source
assert "while((timed_audio.len || audio_clip_pending()) && !interrupted())" in source
assert "SDL_Delay" not in source.split("static void queue_timed_audio(",1)[1].split("static bool audio_send_packet",1)[0]
code=r"""
#include <assert.h>
#include <stdio.h>
#include "video_audio_stage.h"
static ClipAudioStage stage;
typedef struct {unsigned pending,accepted,nonzero; int16_t expected; bool validate;} Sink;
static unsigned pending(void *p){return ((Sink*)p)->pending;}
static size_t write_samples(void *p,const int16_t *pcm,size_t n)
{
    Sink *s=p;unsigned space=VIDEO_AUDIO_BUFFER_MS*VIDEO_PCM_PER_MS-s->pending;
    if(n>space)n=space;
    for(size_t i=0;i<n;++i) {
        assert(pcm[2*i]==pcm[2*i+1]);
        if(pcm[2*i]) {
            if(s->validate){assert(pcm[2*i]==s->expected);if(++s->expected==30000)s->expected=1;}
            ++s->nonzero;
        }
    }
    s->pending+=(unsigned)n;s->accepted+=(unsigned)n;return n;
}
static int16_t pcm[CLIP_STAGE_CHUNK*CLIP_STAGE_SLOTS*2];
static void pattern(size_t n)
{
    for(size_t i=0;i<n;++i)pcm[2*i]=pcm[2*i+1]=(int16_t)(1+i%29999);
}
int main(void)
{
    const unsigned window=VIDEO_AUDIO_BUFFER_MS*VIDEO_PCM_PER_MS;
    pattern(CLIP_STAGE_CHUNK*CLIP_STAGE_SLOTS);
    Sink sink={.pending=window,.expected=1,.validate=true};clip_stage_reset(&stage);
    assert(clip_stage_push(&stage,pcm,1024,(int64_t)(100+VIDEO_OUTPUT_LEAD_MS)*48+window)==1024);
    assert(clip_stage_push(&stage,pcm+2048,1024,(int64_t)(100+VIDEO_OUTPUT_LEAD_MS)*48+window+1024)==1024);
    assert(stage.len==1&&stage.frames==2048); /* contiguous blocks merge */
    ClipStagePump full=clip_stage_pump(&stage,100,pending,write_samples,&sink);
    assert(full.blocked&&!full.written&&!full.trimmed&&stage.frames==2048);
    /* Once device space opens, the retained original PCM is drained in
       order, not replaced by future data or silence. */
    sink.pending-=2048;
    ClipStagePump resumed=clip_stage_pump(&stage,143,pending,write_samples,&sink);
    assert(resumed.written==2048&&!resumed.trimmed&&!stage.len&&sink.nonzero==2048);
    clip_stage_reset(&stage);sink=(Sink){.expected=1,.validate=true};
    assert(clip_stage_push(&stage,pcm,1024,48000)==1024);
    full=clip_stage_pump(&stage,0,pending,write_samples,&sink);
    assert(full.blocked&&!full.written&&stage.frames==1024); /* future >240ms retained */
    resumed=clip_stage_pump(&stage,960,pending,write_samples,&sink);
    assert(resumed.written==1024&&!resumed.trimmed&&!stage.len);
    clip_stage_reset(&stage);
    assert(clip_stage_push(&stage,pcm,CLIP_STAGE_CHUNK*CLIP_STAGE_SLOTS,0)==CLIP_STAGE_CHUNK*CLIP_STAGE_SLOTS);
    assert(stage.len==CLIP_STAGE_SLOTS&&clip_stage_push(&stage,pcm,1,999999)==0);
    clip_stage_reset(&stage);assert(!stage.len&&!stage.frames);
    /* Pause preserves the media-relative timestamp, not wall time. The
       production wrapper doesn't pump while inactive; seek clears any old
       pending stage before a new stream timestamp is inserted. */
    Sink paused_sink={.pending=window,.expected=1,.validate=true};
    ClipClock clock;clip_clock_start(&clock,500,100,0,true);
    int64_t at=(int64_t)(100+VIDEO_OUTPUT_LEAD_MS)*48+window;
    assert(clip_stage_push(&stage,pcm,2048,at)==2048);
    assert(clip_stage_pump(&stage,100,pending,write_samples,&paused_sink).blocked);
    assert(clip_clock_update(&clock,500,false)==100);
    assert(clip_clock_update(&clock,4500,false)==100 && stage.frames==2048);
    assert(clip_clock_update(&clock,4500,true)==100);
    paused_sink.pending-=2048;
    assert(clip_clock_update(&clock,4543,true)==143);
    assert(clip_stage_pump(&stage,143,pending,write_samples,&paused_sink).written==2048);
    assert(!stage.len && paused_sink.nonzero==2048);
    assert(clip_stage_push(&stage,pcm,1024,at+2048)==1024);
    clip_stage_reset(&stage); /* seek: last session's PCM must not leak */
    assert(!stage.len && !stage.frames);
    /* Normal EOF can pump all staged frames before checking the callback
       ring, and then let the device finish its final PCM without stale data. */
    Sink eof_sink={.expected=1,.validate=true};
    assert(clip_stage_push(&stage,pcm,1024,48*VIDEO_OUTPUT_LEAD_MS)==1024);
    assert(clip_stage_pump(&stage,0,pending,write_samples,&eof_sink).written==1024);
    assert(!stage.len&&eof_sink.pending==1024&&eof_sink.nonzero==1024);
    eof_sink.pending=0;assert(!stage.len&&!eof_sink.pending);
    /* Burst valid PCM by 100ms at once against a 240ms callback ring and
       180ms existing preroll. Shared video demux may continue immediately. */
    sink=(Sink){.pending=VIDEO_PREROLL_MS*48};ClipPacer pacer={0};
    unsigned video=0,produced=0,pressure=0,trimmed=0,overflow=0;
    for(unsigned ms=0;ms<10000;++ms) {
        if(ms%100u==0) {
            unsigned n=4800;
            size_t sent=clip_stage_push(&stage,pcm,n,(int64_t)produced*48);
            overflow+=n-(unsigned)sent;produced+=100;
        }
        int clock_ms=(int)ms-VIDEO_PREROLL_MS-VIDEO_OUTPUT_LEAD_MS;
        ClipStagePump result=clip_stage_pump(&stage,clock_ms,pending,write_samples,&sink);
        pressure+=result.blocked;trimmed+=result.trimmed;
        sink.pending=sink.pending>48?sink.pending-48:0;
        uint64_t us=(uint64_t)ms*1000u;
        if(clip_pacer_due(&pacer,us,30)) {
            ++video;clip_pacer_presented(&pacer,us,30);
        }
    }
    assert(video>=299 && video<=301);
    assert(!overflow && !trimmed && pressure>0);
    assert(stage.frames<=4800); /* no growing backlog across 10 seconds */
    printf("30Hz slots=%u, overflow=%u, trim=%u, retained=%u, pressure=%u\n",video,overflow,trimmed,stage.frames,pressure);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    for f in ("video_audio_stage.h","video_clock.h"):
        shutil.copyfile(root/f,p/f)
    (p/"check.c").write_text(code,encoding="ascii")
    exe="check.exe" if os.name=="nt" else "check"
    args=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(args,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True,timeout=15)
print("Timed AAC PCM staging, future/backpressure retention and stable clock slots passed (host).")

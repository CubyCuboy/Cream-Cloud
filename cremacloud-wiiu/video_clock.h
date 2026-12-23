#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The demuxer and both decoders share this absolute, pause-aware media timeline. */
enum { VIDEO_PCM_PER_MS=48, VIDEO_OUTPUT_LEAD_MS=33, VIDEO_AUDIO_BUFFER_MS=240, VIDEO_PREROLL_MS=180, VIDEO_READY_DEPTH=6 };
typedef struct { uint32_t last; int elapsed; bool moving; } ClipClock;

static inline void clip_clock_start(ClipClock *clock,uint32_t ticks,int position,int lead,bool playing)
{
    *clock=(ClipClock){ticks,position-lead,playing};
}

static inline int clip_clock_update(ClipClock *clock,uint32_t ticks,bool playing)
{
    const uint32_t elapsed=ticks-clock->last; /* SDL clock wraps after 49 days. */
    if(clock->moving && playing && elapsed<60000)clock->elapsed+=(int)elapsed;
    clock->last=ticks;
    clock->moving=playing;
    return clock->elapsed;
}

/* The pending ring plus one device buffer are already committed in the timeline. */
static inline int64_t clip_audio_delta(int64_t frame_sample,int clock_ms,unsigned pending)
{
    return frame_sample-((int64_t)(clock_ms+VIDEO_OUTPUT_LEAD_MS)*VIDEO_PCM_PER_MS+pending);
}

/* Pending PCM falls in callback-sized steps while SDL time advances smoothly.
 * Do not splice silence into, or trim samples out of, every intact packet
 * merely to chase that sawtooth. Only correct meaningful discontinuities.
 * Returning the excess leaves the correction inside the tolerance band. */
static inline int64_t clip_audio_correction(int64_t error)
{
    const int64_t tolerance=48LL*VIDEO_PCM_PER_MS;
    return error>tolerance?error-tolerance:error< -tolerance?error+tolerance:0;
}

/* Keep timestamp math defined even for files with malformed stream offsets. */
static inline int64_t clip_time_offset(int64_t stamp,int64_t origin)
{
    if(stamp==INT64_MIN || (origin>0 && stamp<INT64_MIN+origin) ||
       (origin<0 && stamp>INT64_MAX+origin))return INT64_MIN;
    return stamp-origin;
}

/* Only real high-frame-rate sources request a 60Hz video presentation
 * cadence. Ordinary 24/25/30 sources keep 30Hz UI; a duplicated video image
 * may be presented for UI/cadence, but it is not a newly decoded frame. */
static inline unsigned clip_present_rate(int numerator,int denominator)
{
    if(numerator<=0 || denominator<=0)return 30;
    return (int64_t)numerator>=50LL*denominator?60:30;
}
static inline unsigned clip_nominal_step(int numerator,int denominator)
{
    if(numerator<=0 || denominator<=0)return 33;
    const int64_t ms=(1000LL*denominator+numerator/2)/numerator;
    return ms>=1 && ms<=1000?(unsigned)ms:33u;
}

/* A hidden fullscreen player has no static labels to refresh. Timer text in
 * visible controls changes by whole seconds; the moving progress bar,
 * pointer and actual picture are independent GPU layers. */
static inline bool clip_defer_static_scene(bool fullscreen,bool controls,bool transient,unsigned age_ms)
{
    if(transient)return age_ms<250;
    if(fullscreen && !controls)return true;
    return age_ms<800;
}

/* Presentation of a cached scene is separate from media decoding. Gallery
 * and a selected Wii Remote retain 30Hz even with an unchanged picture. */
static inline unsigned clip_ui_target(bool gallery,bool remote,bool ir,bool playing,unsigned source)
{
    if(playing)return source==60?60u:30u;
    return gallery || remote || ir?30u:0u;
}
/* 64 pixels = 256 bytes of RGBA. SDL Wii U linear-aligned texture upload
 * can use its contiguous DMA path instead of one OSBlockMove per row. */
static inline unsigned clip_upload_width(unsigned width)
{
    return (width+63u)&~63u;
}
/* Microsecond deadline paced from the beginning of a completed render cycle.
 * Never add a whole frame interval after SDL's potentially blocking swap.
 * Retain phase while healthy; if late, skip missed deadlines, do not burst. */
typedef struct { uint64_t deadline; unsigned fps; } ClipPacer;
static inline bool clip_pacer_due(const ClipPacer *p,uint64_t now,unsigned fps)
{
    if(!p->deadline || p->fps!=fps)return true;
    return now>=p->deadline || p->deadline-now<=1500u;
}
static inline void clip_pacer_presented(ClipPacer *p,uint64_t start,unsigned fps)
{
    if(fps!=60)fps=30;
    /* At 60 this leaves a ~1ms lead for scan-out submission after polling.
     * Advance from prior phase where possible. */
    const uint64_t period=1000000u/fps;
    if(!p->deadline || p->fps!=fps) p->deadline=start+period;
    else if(clip_pacer_due(p,start,fps)) {
        /* Touch, Wiimote and other UI redraws between video deadlines are
         * extra presents, not extra media slots. A long UI paint must not
         * move a second healthy future slot another whole period away. */
        const uint64_t missed=start>=p->deadline?(start-p->deadline)/period:0;
        p->deadline+=(missed+1)*period;
        /* Don't resubmit in this same polling instant at the edge. */
        if(p->deadline-start<2000u)p->deadline=start+2000u;
    }
    p->fps=fps;
}
static inline bool clip_picture_due(uint32_t now,uint32_t due)
{
    /* SDL's 32-bit millisecond clock wraps, subtract in its unsigned domain. */
    return (int32_t)(now-due)>=-2;
}
/* Only coalesce PTS slots when the nominal source genuinely exceeds target;
 * ordinary 29.97/30 fps jitter must never delete a distinct picture. */
static inline bool clip_rate_limited(int num,int den,unsigned fps)
{
    return num>0 && den>0 && (int64_t)num*100>(int64_t)den*fps*102;
}
/* Select at render start, accounting for the approaching scan-out rather
 * than waiting for PTS at a non-rendering 1ms poll. */
static inline bool clip_render_due(uint32_t now,uint32_t due,unsigned fps)
{
    return (int32_t)(now-due)>=-(fps==60?7:14);
}
static inline bool clip_skip_queued(uint32_t now,uint32_t oldest,uint32_t next,unsigned fps)
{
    /* Real Wii U output occasionally stalls for 50–65ms. A frame just one
       render late must survive instead of causing a chain of needless skips.
       The larger window is bounded; genuinely stale pictures still catch up. */
    return (int32_t)(now-oldest)>(fps==60?65:100) && clip_render_due(now,next,fps);
}
/* Sustained smaller A/V skew needs correction too. Four consecutive late
 * presents distinguish backlog from a single 60ms scene rebuild. A hard
 * threshold lets the renderer recover after a much longer system stall. */
static inline bool clip_catchup_queued(uint32_t now,uint32_t oldest,uint32_t next,
                                      unsigned fps,unsigned *late_run)
{
    if((int32_t)(now-oldest)>(fps==60?24:42)) {
        if(*late_run<4)++*late_run;
    }else *late_run=0;
    return *late_run>=4 && clip_render_due(now,next,fps);
}
static inline bool clip_expired_queued(uint32_t now,uint32_t oldest,uint32_t next,unsigned fps)
{
    return (int32_t)(now-oldest)>(fps==60?120:200) && clip_render_due(now,next,fps);
}
/* Collapse source rates above the display cadence before scaling/upload. Use
 * one millisecond of tolerance for timestamps rounded down at exact cadence. */
static inline bool clip_same_present_slot(int pts,int previous,unsigned fps)
{
    return previous>=0 && pts>=previous &&
        ((int64_t)pts+1)*fps/1000==((int64_t)previous+1)*fps/1000;
}

static inline bool clip_overdue_for_decode(int dts,int clock,bool catching_up)
{
    return dts>=0 && clock-dts>(catching_up?115:180);
}

static inline bool clip_drop_frame(int presentation_ms,int clock_ms,int last_shown_ms)
{
    return last_shown_ms>=0 && clock_ms-presentation_ms>90 && clock_ms-last_shown_ms<180;
}

/* Dynamic work reduction: only an actual late stream moves to a quicker tier.
 * Do not change tiers every frame: require consecutive misses and a longer
 * healthy interval to restore quality. Resolution is output-only; timestamps,
 * reference-picture decoding and the audio clock are never rescaled. */
typedef struct { unsigned tier,bad,good; } ClipQuality;
static inline ClipQuality clip_quality_initial(unsigned w,unsigned h)
{
    return (ClipQuality){(uint64_t)w*h>=640u*480u?1u:0u,0,0};
}
static inline void clip_quality_observe(ClipQuality *q,int pts,int clock,bool playing,bool seeking)
{
    if(!playing || seeking || pts<0) {q->bad=q->good=0;return;}
    int lag=clock-pts;
    if(lag>95) {
        q->good=0;
        if(++q->bad>=(lag>240?3u:6u)) {
            if(q->tier<2)++q->tier;
            q->bad=0;
        }
    } else if(lag<=33) {
        q->bad=0;
        if(++q->good>=45u) {
            if(q->tier)--q->tier;
            q->good=0;
        }
    } else {q->bad=q->good=0;}
}
static inline void clip_output_dimensions(unsigned iw,unsigned ih,unsigned tier,unsigned *ow,unsigned *oh)
{
    const unsigned max_w=tier>=2?288:tier?352:434,max_h=tier>=2?162:tier?198:244;
    const unsigned scale_w=iw<max_w?iw:max_w,scale_h=ih<max_h?ih:max_h;
    unsigned w,h;
    if(!iw || !ih){*ow=*oh=0;return;}
    if((uint64_t)scale_w*ih <= (uint64_t)scale_h*iw) {
        w=scale_w;h=(unsigned)((uint64_t)ih*w/iw);
    } else {
        h=scale_h;w=(unsigned)((uint64_t)iw*h/ih);
    }
    *ow=w?w:1;*oh=h?h:1;
}

/* Hardware decodes at full coded resolution. Spend the freed CPU budget on
 * a larger presentation texture while healthy, then shrink on measured lag. */
static inline void clip_hw_output_dimensions(unsigned iw,unsigned ih,unsigned tier,unsigned *ow,unsigned *oh)
{
    const unsigned maxw=tier>=2?434:tier?512:640,maxh=tier>=2?244:tier?288:360;
    if(!iw || !ih){*ow=*oh=0;return;}
    unsigned w=iw<maxw?iw:maxw,h=ih<maxh?ih:maxh;
    if((uint64_t)w*ih<=(uint64_t)h*iw)h=(unsigned)((uint64_t)ih*w/iw);
    else w=(unsigned)((uint64_t)iw*h/ih);
    *ow=w?w:1;*oh=h?h:1;
}

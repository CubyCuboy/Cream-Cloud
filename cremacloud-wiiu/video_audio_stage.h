#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "video_clock.h"

/* One demux/decode worker owns this fixed PCM queue. It is not the callback
 * ring: audio can wait here while the same demuxer continues feeding H.264.
 * Time stamps remain in absolute 48-kHz stereo sample frames. */
enum { CLIP_STAGE_CHUNK=2048, CLIP_STAGE_SLOTS=24 };
typedef struct {
    int64_t at;
    unsigned count,used;
    int16_t pcm[CLIP_STAGE_CHUNK*2];
} ClipStageChunk;
typedef struct {
    ClipStageChunk chunks[CLIP_STAGE_SLOTS];
    unsigned head,len,frames;
} ClipAudioStage;
typedef struct {
    unsigned written,trimmed,silence;
    bool blocked;
} ClipStagePump;
typedef unsigned (*ClipStagePending)(void *opaque);
typedef size_t (*ClipStageWrite)(void *opaque,const int16_t *samples,size_t frames);

static inline void clip_stage_reset(ClipAudioStage *q)
{
    q->head=q->len=q->frames=0;
}
static size_t clip_stage_push(ClipAudioStage *q,const int16_t *pcm,size_t frames,int64_t at)
{
    size_t copied=0;
    while(copied<frames) {
        ClipStageChunk *chunk=NULL;
        if(q->len) {
            ClipStageChunk *last=&q->chunks[(q->head+q->len-1)%CLIP_STAGE_SLOTS];
            if(last->count<CLIP_STAGE_CHUNK && last->at+last->count==at+(int64_t)copied)
                chunk=last;
        }
        if(!chunk) {
            if(q->len==CLIP_STAGE_SLOTS)break;
            chunk=&q->chunks[(q->head+q->len)%CLIP_STAGE_SLOTS];
            chunk->at=at+(int64_t)copied;chunk->used=chunk->count=0;++q->len;
        }
        size_t count=frames-copied,space=CLIP_STAGE_CHUNK-chunk->count;
        if(count>space)count=space;
        memcpy(chunk->pcm+2*chunk->count,pcm+2*copied,count*2*sizeof(*pcm));
        chunk->count+=(unsigned)count;q->frames+=(unsigned)count;copied+=count;
    }
    return copied;
}
static void clip_stage_consume(ClipAudioStage *q,unsigned frames)
{
    ClipStageChunk *chunk=&q->chunks[q->head];
    chunk->used+=frames;q->frames-=frames;
    if(chunk->used==chunk->count) {
        q->head=(q->head+1)%CLIP_STAGE_SLOTS;--q->len;
    }
}
/* No sleeping or indefinite waits here. A future chunk is retained, not
 * dropped. Large real A/V skew uses the existing correction tolerance.
 * At most 64 bounded writes/trims per pump, even on malformed timestamps. */
static ClipStagePump clip_stage_pump(ClipAudioStage *q,int clock_ms,
                                     ClipStagePending pending_cb,ClipStageWrite write_cb,void *opaque)
{
    static const int16_t silence[256*2]={0};
    const unsigned window=VIDEO_AUDIO_BUFFER_MS*VIDEO_PCM_PER_MS;
    ClipStagePump r={0};
    for(unsigned step=0;q->len && step<64;++step) {
        ClipStageChunk *chunk=&q->chunks[q->head];
        unsigned remain=chunk->count-chunk->used;
        const unsigned pending=pending_cb(opaque);
        const int64_t raw=clip_audio_delta(chunk->at+chunk->used,clock_ms,pending);
        if(raw>(int64_t)window){r.blocked=true;break;}
        const int64_t delta=clip_audio_correction(raw);
        if(delta<0) {
            unsigned trim=-delta>=(int64_t)remain?remain:(unsigned)-delta;
            r.trimmed+=trim;clip_stage_consume(q,trim);continue;
        }
        if(pending>=window){r.blocked=true;break;}
        unsigned space=window-pending;
        if(delta>0) {
            size_t n=delta>256?256u:(size_t)delta;
            if(n>space)n=space;
            size_t written=write_cb(opaque,silence,n);
            if(!written){r.blocked=true;break;}
            r.silence+=(unsigned)written;
        }else {
            size_t n=remain<space?remain:space;
            size_t written=write_cb(opaque,chunk->pcm+chunk->used*2u,n);
            if(!written){r.blocked=true;break;}
            r.written+=(unsigned)written;
            clip_stage_consume(q,(unsigned)written);
        }
    }
    return r;
}

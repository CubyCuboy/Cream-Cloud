#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>

/* One non-blocking reader in the audio callback and one producer. Counters
 * remain monotonic across wrap. Track changes reset only with both stopped. */
/* 10 seconds of stereo PCM (1.92 MB), bounded ring capacity 2 MiB.
 * Start promptly but recover with a full second after an actual starvation. */
enum { MUSIC_PREFETCH_FRAMES=524288, MUSIC_PREFETCH_TARGET=480000, MUSIC_PREFETCH_CHUNK=4096,
       MUSIC_PREFETCH_URGENT=96000, MUSIC_PREFETCH_RESUME=12000, MUSIC_PREFETCH_RECOVER=48000 };
static inline bool music_prefetch_can_resume(unsigned queued,bool starved,bool finished)
{
    return queued >= (starved?MUSIC_PREFETCH_RECOVER:MUSIC_PREFETCH_RESUME) || (queued && finished);
}
static inline bool music_callback_late(uint32_t now,uint32_t previous,unsigned frames)
{
    const unsigned period=(frames*1000u+47999u)/48000u;
    return (uint32_t)(now-previous)>period*3u+12u;
}
/* An SD error is not the end of a song. Retry at a bounded cadence, without
 * busy-looping a damaged or temporarily unavailable file. */
typedef struct {
    uint32_t due;
    unsigned failures;
    bool rewind,seek;
    long offset;
} MusicReadRetry;
static inline bool music_retry_due(const MusicReadRetry *retry,uint32_t now)
{
    return !retry->failures || (int32_t)(now-retry->due)>=0;
}
static inline void music_retry_failure(MusicReadRetry *retry,uint32_t now)
{
    if(retry->failures<7)++retry->failures;
    unsigned delay=50u<<(retry->failures-1);
    if(delay>2000)delay=2000;
    retry->due=now+delay;
}
static inline void music_retry_success(MusicReadRetry *retry)
{
    retry->failures=0;retry->due=0;
}
typedef struct {
    int16_t pcm[MUSIC_PREFETCH_FRAMES*2];
    atomic_uint reader,writer;
} MusicPrefetch;
typedef struct {
    int16_t pcm[MUSIC_PREFETCH_FRAMES*2];
    unsigned reader,writer;
} MusicPrefetchSnapshot;
static inline unsigned music_prefetch_pending(const MusicPrefetch *ring)
{
    unsigned r=atomic_load_explicit(&ring->reader,memory_order_acquire);
    unsigned w=atomic_load_explicit(&ring->writer,memory_order_acquire);
    return w-r;
}
static inline bool music_prefetch_pop(MusicPrefetch *ring,int16_t *left,int16_t *right)
{
    const unsigned r=atomic_load_explicit(&ring->reader,memory_order_relaxed);
    const unsigned w=atomic_load_explicit(&ring->writer,memory_order_acquire);
    if(r==w)return false;
    const unsigned i=(r&(MUSIC_PREFETCH_FRAMES-1))*2;
    *left=ring->pcm[i];*right=ring->pcm[i+1];
    atomic_store_explicit(&ring->reader,r+1,memory_order_release);
    return true;
}
static inline unsigned music_prefetch_push(MusicPrefetch *ring,const int16_t *pcm,unsigned count)
{
    const unsigned w=atomic_load_explicit(&ring->writer,memory_order_relaxed);
    const unsigned r=atomic_load_explicit(&ring->reader,memory_order_acquire);
    const unsigned space=MUSIC_PREFETCH_FRAMES-(w-r);
    if(count>space)count=space;
    for(unsigned i=0;i<count;++i) {
        const unsigned slot=((w+i)&(MUSIC_PREFETCH_FRAMES-1))*2;
        ring->pcm[slot]=pcm[2*i];ring->pcm[slot+1]=pcm[2*i+1];
    }
    atomic_store_explicit(&ring->writer,w+count,memory_order_release);
    return count;
}
static inline void music_prefetch_reset(MusicPrefetch *ring)
{
    atomic_store(&ring->reader,0);atomic_store(&ring->writer,0);
}
static inline void music_prefetch_snapshot(const MusicPrefetch *ring,MusicPrefetchSnapshot *saved)
{
    memcpy(saved->pcm,ring->pcm,sizeof(saved->pcm));
    saved->reader=atomic_load(&ring->reader);saved->writer=atomic_load(&ring->writer);
}
static inline void music_prefetch_restore(MusicPrefetch *ring,const MusicPrefetchSnapshot *saved)
{
    memcpy(ring->pcm,saved->pcm,sizeof(ring->pcm));
    atomic_store(&ring->reader,saved->reader);atomic_store(&ring->writer,saved->writer);
}

#pragma once
#include "audio.h"
/* Main-thread event gate, independent of redraw/hover and the local mixer.
 * An urgent error/request can preempt a softer notice; simultaneous rows of
 * the same importance sound once. Unsigned differences survive the SDL wrap. */
typedef struct {uint32_t since; unsigned priority; bool used;} RemoteNoticeGate;
static inline SoundCue remote_notice_cue(AudioNotice n){
    switch(n){case AUDIO_NOTICE_INCOMING:return SOUND_OPEN;case AUDIO_NOTICE_ERROR:return SOUND_ERROR;
        case AUDIO_NOTICE_RESOLVED:return SOUND_SUCCESS;case AUDIO_NOTICE_DISCONNECTED:return SOUND_DISCONNECT;default:return SOUND_PROFILE;}
}
static inline bool remote_notice_accept(RemoteNoticeGate *g,AudioNotice n,uint32_t now){
    if((unsigned)n>=AUDIO_NOTICE_COUNT)return false;
    const unsigned p=n==AUDIO_NOTICE_ERROR?3:n==AUDIO_NOTICE_INCOMING?2:1;
    if(g->used && now-g->since<450u && p<=g->priority)return false;
    g->since=now;g->priority=p;g->used=true;return true;
}
static inline bool remote_notice_live(uint32_t now,uint32_t born,int to,int current,bool enabled){
    return enabled && current>=0 && current<4 && to==current && now-born<=950u;
}
/* Volume previews use their own cadence; they never consume the real
 * notification priority/coalescing gate. */
typedef struct {uint32_t since;int channel;bool used;} RemotePreviewGate;
static inline bool remote_preview_accept(RemotePreviewGate *g,int channel,uint32_t now){
    if(channel<0||channel>=4)return false;
    if(g->used&&g->channel==channel&&now-g->since<180u)return false;
    g->since=now;g->channel=channel;g->used=true;return true;
}

/* Only static, verified PCM enters the callback. No allocation or file I/O on playback. */
#include "remote_notice_policy.h"
#include "remote_audio_dsp.h"
static atomic_uint effect_bank, remote_gain, remote_request, remote_born,remote_sample_state;
static atomic_uint effect_override[SOUND_REST_POUR];

static void remote_audio_forget(void){atomic_store(&remote_request,0);}
enum { REMOTE_PREVIEW_FLAG=1u<<9,REMOTE_SERIAL_SHIFT=10 };
static atomic_int effect_remote_chan=-1,remote_preview_chan=-1;
static atomic_bool remote_preview_continuous;
static atomic_uint remote_preview_heartbeat;
static void remote_audio_preview(void);
static const uint8_t bank_role[SOUND_CUE_COUNT]={
 [SOUND_KEY]=0,[SOUND_MOVE]=1,[SOUND_ACCEPT]=2,[SOUND_BACK]=3,[SOUND_START]=4,
 [SOUND_SUCCESS]=5,[SOUND_ERROR]=6,[SOUND_OPEN]=7,[SOUND_TAB]=8,[SOUND_MARK]=9,
 [SOUND_UNMARK]=10,[SOUND_SEARCH]=11,[SOUND_RESULTS]=12,[SOUND_PROFILE]=12,
 [SOUND_DISCONNECT]=10,[SOUND_FAVORITE_ADD]=9,[SOUND_FAVORITE_REMOVE]=10,
 [SOUND_SHIFT_ON]=9,[SOUND_SHIFT_OFF]=10,[SOUND_ERASE]=10,[SOUND_SPACE]=0,[SOUND_NO_RESULTS]=6
};
#ifdef CREAM_EFFECT_BANKS_PCM
extern const unsigned char cream_effects_pcm[],cream_effects_pcm_end[];
__asm__(".pushsection .rodata.ui_banks,\"a\",@progbits\n"
        ".global cream_effects_pcm,cream_effects_pcm_end\n"
        "cream_effects_pcm:\n.incbin \"" CREAM_EFFECT_BANKS_PCM "\"\ncream_effects_pcm_end:\n.popsection\n");
static const struct {uint32_t offset,frames;} sound_bank_index[3][13]={
#include "sound_banks_index.inc"
};
#endif
static bool bank_sample(unsigned bank,SoundCue cue,const Uint8 **data,unsigned *frames){
#ifdef CREAM_EFFECT_BANKS_PCM
 if(bank>=1 && bank<=3 && (unsigned)cue<SOUND_REST_POUR){
  const unsigned role=bank_role[cue],off=sound_bank_index[bank-1][role].offset,n=sound_bank_index[bank-1][role].frames;
  if(n && off+n*2u<=(unsigned)(cream_effects_pcm_end-cream_effects_pcm)){*data=cream_effects_pcm+off;*frames=n;return true;}
 }
#else
 (void)bank;(void)cue;(void)data;(void)frames;
#endif
 return false;
}
static void sound_prefs_load(void){
 if(!mount_path[0])return;
 char path[440],bak[450];audio_path(path,"effect-bank.cfg");FILE *f=fopen(path,"r");
 if(!f){snprintf(bak,sizeof(bak),"%s.bak",path);f=fopen(bak,"r");}
 if(!f)return;
 unsigned b,g,v=0;int n=fscanf(f,"%u %u %u",&b,&g,&v);
 if(n>=2 && b<4){
   atomic_store(&effect_bank,b);atomic_store(&remote_gain,remote_volume_read(g,n==3?v:0));
   unsigned values[SOUND_REST_POUR],it=0;
   if(v==100u){for(;it<SOUND_REST_POUR;++it)if(fscanf(f,"%u",&values[it])!=1||values[it]>AUDIO_EFFECT_OFF)break;}
   if(it==SOUND_REST_POUR)for(unsigned i=0;i<it;++i)atomic_store(&effect_override[i],values[i]);
 }fclose(f);
}
static void sound_prefs_save(void){
 if(!mount_path[0])return;
 char path[440],tmp[450];audio_path(path,"effect-bank.cfg");snprintf(tmp,sizeof(tmp),"%s.tmp",path);
 FILE *f=fopen(tmp,"w");if(!f)return;
 bool ok=fprintf(f,"%u %u 100\n",atomic_load(&effect_bank),atomic_load(&remote_gain))>0;
 for(unsigned i=0;ok&&i<SOUND_REST_POUR;++i)
    ok=fprintf(f,"%u%s",atomic_load(&effect_override[i]),i+1<SOUND_REST_POUR?" ":"\n")>0;
 if(fclose(f)!=0 || !ok)return;
 if(rename(tmp,path)==0)return; /* Atomic replacement on filesystems that support it. */
 /* FAT-style rename cannot always replace an existing entry. The old config is
    recoverable across either rename; a leftover backup is readable on startup. */
 char bak[450];snprintf(bak,sizeof(bak),"%s.bak",path);
 FILE *old=fopen(path,"rb");if(!old)return;fclose(old);
 remove(bak);
 if(rename(path,bak)==0){
    if(rename(tmp,path)==0)remove(bak);
    else (void)rename(bak,path);
 }
}
unsigned audio_effect_bank(void){return atomic_load(&effect_bank);}
unsigned audio_effect_choice(SoundCue cue)
{return (unsigned)cue<SOUND_REST_POUR?atomic_load(&effect_override[cue]):AUDIO_EFFECT_DEFAULT;}
unsigned audio_cue_bank(SoundCue cue)
{
 unsigned choice=audio_effect_choice(cue);
 return choice==AUDIO_EFFECT_OFF?AUDIO_BANK_MUTED:choice?choice-1:audio_effect_bank();
}
bool audio_choose_effect_bank(SoundCue cue,unsigned choice){
 if((unsigned)cue>=SOUND_REST_POUR || choice>=AUDIO_EFFECT_CHOICE_COUNT)return false;
 if(audio_effect_choice(cue)!=choice){atomic_store(&effect_override[cue],choice);sound_prefs_save();}
 return true;
}
bool audio_choose_global_effect_bank(unsigned bank){
 if(bank>=4)return false;
 if(audio_effect_bank()!=bank){atomic_store(&effect_bank,bank);sound_prefs_save();}
 return true;
}
void audio_cycle_effect_choice(SoundCue cue,int direction)
{
 if((unsigned)cue>=SOUND_REST_POUR)return;
 unsigned prior=audio_effect_choice(cue);
 unsigned value=(prior+AUDIO_EFFECT_CHOICE_COUNT+(direction<0?-1:1))%AUDIO_EFFECT_CHOICE_COUNT;
 atomic_store(&effect_override[cue],value);sound_prefs_save();
}
void audio_cycle_effect_bank(int direction)
{
 atomic_store(&effect_bank,(audio_effect_bank()+4+(direction<0?-1:1))%4);
 sound_prefs_save();
}
unsigned audio_remote_speaker_level(void){return atomic_load(&remote_gain);}
RemoteSampleStatus audio_remote_sample_status(void){return (RemoteSampleStatus)atomic_load(&remote_sample_state);}
void audio_next_effect_bank(void){audio_cycle_effect_bank(1);audio_play(SOUND_ACCEPT);}
bool audio_set_remote_speaker_level(unsigned next,bool persist){
 if(next>100u)next=100u;
 const unsigned old=audio_remote_speaker_level();
 if(next==old){if(persist)sound_prefs_save();return false;}
 atomic_store(&remote_gain,next);
 if(next){
   /* Held slider edits change live gain only. The existing sample continues
      with the same encoder state; the worker loops it until release. */
   if(!atomic_load(&remote_preview_continuous)||!(atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG))remote_audio_preview();
 }else {remote_audio_forget();atomic_store(&remote_sample_state,REMOTE_SAMPLE_MUTED);}
 if(persist)sound_prefs_save();return true;
}
bool audio_adjust_remote_speaker(int direction){unsigned old=audio_remote_speaker_level(),next=remote_volume_step(old,direction);return next!=old&&audio_set_remote_speaker_level(next,true);}
void audio_next_remote_speaker(void){(void)audio_adjust_remote_speaker(0);}
void audio_remote_preview_hold(bool held){
 const uint32_t now=SDL_GetTicks();
 const bool before=atomic_exchange(&remote_preview_continuous,held);
 if(held){
    atomic_store(&remote_preview_heartbeat,now);
    /* Resume after a real alert finishes / a mute is lifted. Do not spam
       failing hardware, and never interrupt an in-flight true notice. */
    static uint32_t retry_at;static bool retried;
    if(!before||(!atomic_load(&remote_request)&&atomic_load(&remote_gain)&&(!retried||now-retry_at>=500u))){
        retry_at=now;retried=true;
        if(atomic_load(&remote_gain)&&!atomic_load(&remote_request))remote_audio_preview();
    }
 }else if(before){
    unsigned request=atomic_load(&remote_request);
    if(request&REMOTE_PREVIEW_FLAG){
      if(atomic_compare_exchange_strong(&remote_request,&request,0)&&audio_remote_sample_status()==REMOTE_SAMPLE_PENDING)
         atomic_store(&remote_sample_state,REMOTE_SAMPLE_IDLE);
    }
 }
}
void audio_remote_channel(int channel){int c=channel>=0&&channel<4?channel:-1;
 if(atomic_exchange(&effect_remote_chan,c)!=c&&!(atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG))
    remote_audio_forget();
}
void audio_remote_preview_channel(int channel){int c=channel>=0&&channel<4?channel:-1;
 if(atomic_exchange(&remote_preview_chan,c)!=c&&(atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG)){
    remote_audio_forget();if(atomic_load(&remote_sample_state)==REMOTE_SAMPLE_PENDING)
      atomic_store(&remote_sample_state,REMOTE_SAMPLE_NO_REMOTE);
 }
}
#ifdef __WIIU__
#include <padscore/wpad.h>
static atomic_bool stop_remote;
static pthread_t remote_worker;
static bool remote_running;
/* WPAD speaker commands are asynchronous. A successful call only means
 * queued, NOT that the radio has initialized or unmuted the speaker. Keep
 * callbacks independent of stack/worker lifetime, and wait for acknowledgments. */
static atomic_int speaker_on_ack[4],speaker_unmute_ack[4],speaker_play_ack[4],speaker_off_ack[4];
enum { SPEAKER_WAIT=1,SPEAKER_OK=2,SPEAKER_FAIL=3 };
static void speaker_on_result(WPADChan ch,WPADError status)
{
 if(ch>=0&&ch<4)atomic_store(&speaker_on_ack[ch],status==WPAD_ERROR_NONE?SPEAKER_OK:SPEAKER_FAIL);
}
static void speaker_unmute_result(WPADChan ch,WPADError status)
{
 if(ch>=0&&ch<4)atomic_store(&speaker_unmute_ack[ch],status==WPAD_ERROR_NONE?SPEAKER_OK:SPEAKER_FAIL);
}
static void speaker_play_result(WPADChan ch,WPADError status)
{if(ch>=0&&ch<4)atomic_store(&speaker_play_ack[ch],status==WPAD_ERROR_NONE?SPEAKER_OK:SPEAKER_FAIL);}
static void speaker_off_result(WPADChan ch,WPADError status)
{if(ch>=0&&ch<4)atomic_store(&speaker_off_ack[ch],status==WPAD_ERROR_NONE?SPEAKER_OK:SPEAKER_FAIL);}
static void remote_finish_request(unsigned r,RemoteSampleStatus status)
{
 /* Do not overwrite a more recent slider adjustment or a real alert. */
 unsigned expect=r;
 if(atomic_compare_exchange_strong(&remote_request,&expect,0) && (r&REMOTE_PREVIEW_FLAG))
    atomic_store(&remote_sample_state,status);
}
static void *remote_audio_worker(void *arg){
 (void)arg;
 int owned=-1,off_channel=-1; unsigned seen=0,at=0,frames=0,tail=0,pace_remainder=0;bool ready=false,sent=false;
 unsigned speaker_stage=0;uint32_t command_at=0,off_at=0,warm_at=0;bool warm=false;
 static _Alignas(32) int16_t prepared[REMOTE_PCM_LIMIT];uint64_t due_us=0;uint32_t last_try=0;bool tried=false;
 const uint64_t freq=SDL_GetPerformanceFrequency();
 _Alignas(32) WENCParams enc={0};bool reset=true;
 while(!atomic_load(&stop_remote)){
   const unsigned gain=atomic_load(&remote_gain);
   const uint32_t now=SDL_GetTicks();
   const unsigned r=atomic_load_explicit(&remote_request,memory_order_acquire);
   const int channel=atomic_load((r&REMOTE_PREVIEW_FLAG)?&remote_preview_chan:&effect_remote_chan);
   const bool allowed=gain&&!atomic_load(&os_audio_suspended)&&!atomic_load(&video_focus)&&WPADGetSpeakerVolume()>0;
   const bool held_preview=(r&REMOTE_PREVIEW_FLAG)&&atomic_load(&remote_preview_continuous);
   const bool continuous=held_preview&&
       now-atomic_load(&remote_preview_heartbeat)<=400u;
   /* Heartbeat bounds a lost UI/input context; ordinary alerts retain the
      original age/priority limits. */
   const bool live=r&&(held_preview?continuous&&allowed&&channel>=0&&channel<4&&(int)((r>>7)&3u)==channel:
       remote_notice_live(now,atomic_load(&remote_born),(r>>7)&3u,channel,allowed));
   /* Keep an initialized speaker for short runs of slider edits. No new ON
      while OFF is still pending: WPAD queues control reports asynchronously. */
   const int desired=live?channel:(owned>=0&&warm&&allowed&&(now-warm_at<700u)&&
       atomic_load(&remote_preview_chan)==owned&&WPADIsSpeakerEnabled((WPADChan)owned)?owned:-1);
   if(r&&!live)remote_finish_request(r,(!gain||!WPADGetSpeakerVolume())?REMOTE_SAMPLE_MUTED:
       channel<0?REMOTE_SAMPLE_NO_REMOTE:REMOTE_SAMPLE_UNAVAILABLE);
   if(owned!=desired){
     if(owned>=0){off_channel=owned;off_at=now;atomic_store(&speaker_off_ack[owned],SPEAKER_WAIT);
       WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,speaker_off_result);}
     owned=-1;frames=tail=at=0;ready=false;speaker_stage=0;seen=0;warm=false;
     reset=true;enc=(WENCParams){0};due_us=0;pace_remainder=0;
     if(off_channel>=0&&(atomic_load(&speaker_off_ack[off_channel])!=SPEAKER_WAIT||
                            (now-off_at>=250u&&!WPADIsSpeakerEnabled((WPADChan)off_channel))||now-off_at>=700u))off_channel=-1;
     if(desired>=0 && off_channel<0 && (!tried || now-last_try>=150u)){
       last_try=now;tried=true;
       atomic_store(&speaker_on_ack[desired],SPEAKER_WAIT);
       if(WPADControlSpeaker((WPADChan)desired,WPAD_SPEAKER_CMD_ON,speaker_on_result)==WPAD_ERROR_NONE){
           owned=desired;speaker_stage=1;command_at=now;
       }
     }
   }
   if(owned<0){SDL_Delay(desired<0?32:12);continue;}
   if(speaker_stage==1){
       int ack=atomic_load(&speaker_on_ack[owned]);
       /* Allow a status-based fallback for a controller already initialized
        * by the OS. Never use queue acceptance alone as completion. */
       if((ack==SPEAKER_OK || (ack==SPEAKER_WAIT&&now-command_at>=160u)) &&
           WPADIsSpeakerEnabled((WPADChan)owned)){
           atomic_store(&speaker_unmute_ack[owned],SPEAKER_WAIT);
           if(WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_UNMUTE,speaker_unmute_result)==WPAD_ERROR_NONE){
               speaker_stage=2;command_at=now;
           }
       }
       if(ack==SPEAKER_FAIL || (speaker_stage==1&&now-command_at>700u)){
           off_channel=owned;off_at=now;atomic_store(&speaker_off_ack[owned],SPEAKER_WAIT);WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,speaker_off_result);
           owned=-1;frames=tail=at=0;seen=0;ready=false;warm=false;reset=true;enc=(WENCParams){0};due_us=0;pace_remainder=0;SDL_Delay(24);continue;
       }
   }
   if(speaker_stage==2){
       int ack=atomic_load(&speaker_unmute_ack[owned]);
       if(ack==SPEAKER_OK || (ack==SPEAKER_WAIT&&now-command_at>=160u &&
           WPADIsSpeakerEnabled((WPADChan)owned)&&WPADCanSendStreamData((WPADChan)owned))){
           /* PLAY is the documented sound-enable stage, even when the queue
            reports writable. Acknowledge it, then use enabled+writable as
            the fallback for SDK/controller revisions without PLAY callback. */
           atomic_store(&speaker_play_ack[owned],SPEAKER_WAIT);
           WPADError play=WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_PLAY,speaker_play_result);
           if(play!=WPAD_ERROR_NONE)atomic_store(&speaker_play_ack[owned],SPEAKER_FAIL);
           speaker_stage=3;command_at=now;
       }else if(ack==SPEAKER_FAIL || now-command_at>700u){
           off_channel=owned;off_at=now;atomic_store(&speaker_off_ack[owned],SPEAKER_WAIT);WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,speaker_off_result);
           owned=-1;frames=tail=at=0;seen=0;ready=false;warm=false;reset=true;enc=(WENCParams){0};due_us=0;pace_remainder=0;SDL_Delay(24);continue;
       }
   }
   if(speaker_stage==3){
       const int ack=atomic_load(&speaker_play_ack[owned]);
       if((ack==SPEAKER_OK || now-command_at>=160u)&&WPADIsSpeakerEnabled((WPADChan)owned)&&WPADCanSendStreamData((WPADChan)owned)){
           ready=true;speaker_stage=4;
       }else if(now-command_at>700u){
           off_channel=owned;off_at=now;atomic_store(&speaker_off_ack[owned],SPEAKER_WAIT);
           WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,speaker_off_result);
           owned=-1;frames=tail=at=0;seen=0;ready=false;warm=false;reset=true;enc=(WENCParams){0};due_us=0;pace_remainder=0;SDL_Delay(24);continue;
       }
   }
   /* A rapid sequence adjusts the gain of the samples already being sent,
      then plays the final requested cue in full. Restarting from frame zero
      for every slider step made only its nearly-silent attack audible. */
   const bool continuing_preview=seen!=r&&(seen&REMOTE_PREVIEW_FLAG)&&(r&REMOTE_PREVIEW_FLAG)&&
         ((seen^r)&((1u<<REMOTE_SERIAL_SHIFT)-1u))==0 && (at<frames||tail);
   if(live && r!=seen && !continuing_preview){
      seen=r; const SoundCue cue=(SoundCue)(r&31u); const unsigned bank=(r>>5)&3u;
      const Uint8 *pcm=NULL;unsigned source_frames=0,rate=48000;
      if(!bank_sample(bank,cue,&pcm,&source_frames)){
          if((unsigned)cue>=SOUND_REST_POUR){remote_finish_request(r,REMOTE_SAMPLE_UNAVAILABLE);continue;}
          const unsigned c=cues[cue].clip;pcm=clips[c].data;source_frames=clips[c].size/2;
      }else rate=24000;
      frames=(unsigned)remote_pcm_prepare(pcm,source_frames,rate,prepared,REMOTE_PCM_LIMIT);
      if(!frames){remote_finish_request(r,REMOTE_SAMPLE_UNAVAILABLE);continue;}
      /* Do not RESET the encoder or packet clock on an interrupted cue.
         The physical decoder retains its ADPCM history until OFF/ON. */
      at=0;tail=REMOTE_REPORT_SAMPLES*2u;sent=false;warm=false;
   }
   uint64_t ticks=SDL_GetPerformanceCounter(),us=freq?
       (ticks/freq)*1000000+(ticks%freq)*1000000/freq:(uint64_t)now*1000;
   if(live && atomic_load(&remote_request)==r && (!continuous||atomic_load(&remote_preview_continuous)) && ready && (at<frames||tail) && us>=due_us && WPADCanSendStreamData((WPADChan)owned)){
      _Alignas(32) int16_t mono[REMOTE_REPORT_SAMPLES]={0};
      _Alignas(32) uint8_t packet[32]={0};unsigned next=at,remaining_tail=tail;
      for(unsigned i=0;i<REMOTE_REPORT_SAMPLES;++i){
         if(next<frames)mono[i]=remote_pcm_gain(prepared[next++],gain);
         else if(remaining_tail)--remaining_tail;
      }
      _Alignas(32) WENCParams params=enc;
      uint32_t encoded=WENCGetEncodeData(&params,reset?WENC_MODE_RESET:WENC_MODE_CONTINUE,
                                         mono,REMOTE_REPORT_SAMPLES,packet);
      if(encoded!=REMOTE_REPORT_SAMPLES){
          remote_finish_request(r,REMOTE_SAMPLE_UNAVAILABLE);
          continue;
      }
      WPADError sent_error=WPADSendStreamData((WPADChan)owned,packet,REMOTE_REPORT_BYTES);
      if(sent_error==WPAD_ERROR_NONE){
         sent=true;enc=params;reset=false;at=next;tail=remaining_tail;
         uint64_t accepted=SDL_GetPerformanceCounter();
         uint64_t accepted_us=freq?(accepted/freq)*1000000+(accepted%freq)*1000000/freq:us;
         due_us=remote_next_packet_us(accepted_us,&pace_remainder);
      }else if(sent_error==WPAD_ERROR_NO_CONTROLLER){
         remote_finish_request(r,REMOTE_SAMPLE_NO_REMOTE);continue;
      }else{
         /* A rejected packet does not commit predictor/PCM/frame state. */
         due_us=us+2000u;
      }
   }
   if(live && continuous && frames && at>=frames && !tail && seen==r){
      /* Existing authorized cue repeats as long as the physical contact is
       * alive. Each cycle keeps packet pacing and predictive ADPCM history.
       * The source's tapered edge plus its two zero tail packets avoid clicks. */
      at=0;tail=REMOTE_REPORT_SAMPLES*2u;
      if(sent)atomic_store(&remote_sample_state,REMOTE_SAMPLE_SENT);
   }
   if(live && !continuous && at>=frames && !tail && sent && us>=due_us+60000u && seen==r){
      warm=(r&REMOTE_PREVIEW_FLAG)!=0;warm_at=now;
      remote_finish_request(r,REMOTE_SAMPLE_SENT);sent=false;
   }
   if(live&&(at<frames||tail)){
       uint64_t delay=due_us>us?due_us-us:1000u;
       if(delay>2000u)delay=2000u;
#ifdef CREAM_REMOTE_SLEEP_US
       CREAM_REMOTE_SLEEP_US(delay);
#else
       SDL_Delay((unsigned)((delay+999u)/1000u));
#endif
   }else SDL_Delay(8);
 }
 if(owned>=0)WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,NULL);
 return NULL;
}
/* Both request types share one worker/serial so a same-cue adjustment
 * restarts cleanly, while real alerts retain their independent gate. */
static void remote_audio_enqueue(SoundCue cue,unsigned bank,int channel,uint32_t now,bool preview){
 static unsigned serial;
 if(!remote_running){
    atomic_store(&stop_remote,false);
    remote_running=pthread_create(&remote_worker,NULL,remote_audio_worker,NULL)==0;
 }
 if(remote_running){
    atomic_store(&remote_born,now);
    atomic_store_explicit(&remote_request,(++serial<<REMOTE_SERIAL_SHIFT)|(preview?REMOTE_PREVIEW_FLAG:0u)|
        ((unsigned)channel<<7)|(bank<<5)|(unsigned)cue,memory_order_release);
 }
}
static void remote_audio_request(AudioNotice notice){
 static RemoteNoticeGate gate;
 const int channel=atomic_load(&effect_remote_chan);const uint32_t now=SDL_GetTicks();
 if(channel<0 || !atomic_load(&remote_gain) || atomic_load(&os_audio_suspended) ||
    atomic_load(&video_focus) || !remote_notice_accept(&gate,notice,now))return;
 SoundCue cue=remote_notice_cue(notice);unsigned bank=audio_cue_bank(cue);
 if(bank==AUDIO_BANK_MUTED)return;
 if((atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG)&&atomic_load(&remote_sample_state)==REMOTE_SAMPLE_PENDING)
    atomic_store(&remote_sample_state,REMOTE_SAMPLE_UNAVAILABLE);
 remote_audio_enqueue(cue,bank,channel,now,false);
}
static void remote_audio_preview(void){
 const int channel=atomic_load(&remote_preview_chan);const uint32_t now=SDL_GetTicks();
 if(channel<0){atomic_store(&remote_sample_state,REMOTE_SAMPLE_NO_REMOTE);return;}
 if(!atomic_load(&remote_gain)||!WPADGetSpeakerVolume()){atomic_store(&remote_sample_state,REMOTE_SAMPLE_MUTED);return;}
 if(atomic_load(&os_audio_suspended)||atomic_load(&video_focus)){atomic_store(&remote_sample_state,REMOTE_SAMPLE_UNAVAILABLE);return;}
 /* A slider adjustment evicts an old notification, not the reverse: the
  * user is explicitly previewing the new level, and the next real alert
  * can preempt it. Rapid changes replace the queued sample at the final
  * gain (never discard the final change in a debounce gate). */
 atomic_store(&remote_sample_state,REMOTE_SAMPLE_PENDING);
 SoundCue cue=SOUND_SUCCESS;unsigned bank=audio_cue_bank(cue);
 /* Explicit volume preview uses the existing success cue (long enough to hear
    at a changed level) and remains available even if the cue was
    disabled in customization. It is not a synthesized notification. */
 remote_audio_enqueue(cue,bank==AUDIO_BANK_MUTED?audio_effect_bank():bank,channel,now,true);
 if(!remote_running)atomic_store(&remote_sample_state,REMOTE_SAMPLE_UNAVAILABLE);
}
static void remote_audio_stop(void){if(remote_running){atomic_store(&stop_remote,true);pthread_join(remote_worker,NULL);remote_running=false;}}
#else
static void remote_audio_request(AudioNotice notice){(void)notice;}
static void remote_audio_preview(void){atomic_store(&remote_sample_state,REMOTE_SAMPLE_NO_REMOTE);}
static void remote_audio_stop(void){}
#endif

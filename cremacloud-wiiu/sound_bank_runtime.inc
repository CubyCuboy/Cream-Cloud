/* Only static, verified PCM enters the callback. No allocation or file I/O on playback. */
#include "remote_notice_policy.h"
static atomic_uint effect_bank, remote_gain, remote_request, remote_born,remote_sample_state;

static void remote_audio_forget(void){atomic_store(&remote_request,0);}
enum { REMOTE_PREVIEW_FLAG=1u<<9,REMOTE_SERIAL_SHIFT=10 };
static atomic_int effect_remote_chan=-1,remote_preview_chan=-1;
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
 if(n>=2 && b<4){atomic_store(&effect_bank,b);atomic_store(&remote_gain,remote_volume_read(g,n==3?v:0));}fclose(f);
}
static void sound_prefs_save(void){
 if(!mount_path[0])return;
 char path[440],tmp[450];audio_path(path,"effect-bank.cfg");snprintf(tmp,sizeof(tmp),"%s.tmp",path);
 FILE *f=fopen(tmp,"w");if(!f)return;
 bool ok=fprintf(f,"%u %u 100\n",atomic_load(&effect_bank),atomic_load(&remote_gain))>0;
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
unsigned audio_remote_speaker_level(void){return atomic_load(&remote_gain);}
RemoteSampleStatus audio_remote_sample_status(void){return (RemoteSampleStatus)atomic_load(&remote_sample_state);}
void audio_next_effect_bank(void){atomic_store(&effect_bank,(audio_effect_bank()+1)%4);sound_prefs_save();audio_play(SOUND_ACCEPT);}
bool audio_adjust_remote_speaker(int direction){
 const unsigned old=audio_remote_speaker_level();
 const unsigned next=remote_volume_step(old,direction);
 if(next==old)return false; /* No click at the limits; no redundant SD writes. */
 atomic_store(&remote_gain,next);
 if(next)remote_audio_preview();else {remote_audio_forget();atomic_store(&remote_sample_state,REMOTE_SAMPLE_MUTED);}
 sound_prefs_save();return true;
}
void audio_next_remote_speaker(void){(void)audio_adjust_remote_speaker(0);}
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
static atomic_int speaker_on_ack[4],speaker_unmute_ack[4];
enum { SPEAKER_WAIT=1,SPEAKER_OK=2,SPEAKER_FAIL=3 };
static void speaker_on_result(WPADChan ch,WPADError status)
{
 if(ch>=0&&ch<4)atomic_store(&speaker_on_ack[ch],status==WPAD_ERROR_NONE?SPEAKER_OK:SPEAKER_FAIL);
}
static void speaker_unmute_result(WPADChan ch,WPADError status)
{
 if(ch>=0&&ch<4)atomic_store(&speaker_unmute_ack[ch],status==WPAD_ERROR_NONE?SPEAKER_OK:SPEAKER_FAIL);
}
static void remote_finish_request(unsigned r,RemoteSampleStatus status)
{
 /* Do not overwrite a more recent slider adjustment or a real alert. */
 unsigned expect=r;
 if(atomic_compare_exchange_strong(&remote_request,&expect,0) && (r&REMOTE_PREVIEW_FLAG))
    atomic_store(&remote_sample_state,status);
}
static void *remote_audio_worker(void *arg){
 (void)arg;
 int owned=-1; unsigned seen=0,at=0,frames=0,rate=48000;bool ready=false,sent=false;
 unsigned speaker_stage=0;uint32_t command_at=0;bool play_tried=false;
 const Uint8 *pcm=NULL;uint64_t due_us=0;uint32_t last_try=0;bool tried=false;
 const uint64_t freq=SDL_GetPerformanceFrequency();
 _Alignas(32) WENCParams enc={0};bool reset=true;
 while(!atomic_load(&stop_remote)){
   const unsigned gain=atomic_load(&remote_gain);
   const uint32_t now=SDL_GetTicks();
   const unsigned r=atomic_load_explicit(&remote_request,memory_order_acquire);
   const int channel=atomic_load((r&REMOTE_PREVIEW_FLAG)?&remote_preview_chan:&effect_remote_chan);
   const bool allowed=gain&&!atomic_load(&os_audio_suspended)&&!atomic_load(&video_focus)&&WPADGetSpeakerVolume()>0;
   const bool live=r&&remote_notice_live(now,atomic_load(&remote_born),(r>>7)&3u,channel,allowed);
   const int desired=live?channel:-1;
   if(r&&!live)remote_finish_request(r,(!gain||!WPADGetSpeakerVolume())?REMOTE_SAMPLE_MUTED:
       channel<0?REMOTE_SAMPLE_NO_REMOTE:REMOTE_SAMPLE_UNAVAILABLE);
   if(owned!=desired){
     if(owned>=0)WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,NULL);
     owned=-1;pcm=NULL;ready=false;speaker_stage=0;seen=0;play_tried=false;
     if(desired>=0 && (!tried || now-last_try>=150u)){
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
           WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,NULL);
           owned=-1;pcm=NULL;seen=0;ready=false;SDL_Delay(24);continue;
       }
   }
   if(speaker_stage==2){
       int ack=atomic_load(&speaker_unmute_ack[owned]);
       if(ack==SPEAKER_OK || (ack==SPEAKER_WAIT&&now-command_at>=160u &&
           WPADIsSpeakerEnabled((WPADChan)owned)&&WPADCanSendStreamData((WPADChan)owned))){
           ready=true;speaker_stage=3;command_at=now;
       }else if(ack==SPEAKER_FAIL || now-command_at>700u){
           WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,NULL);
           owned=-1;pcm=NULL;seen=0;ready=false;SDL_Delay(24);continue;
       }
   }
   if(ready&&!play_tried && now-command_at>=250u && !WPADCanSendStreamData((WPADChan)owned)){
      /* Some remote revisions require the explicit PLAY state before
       * the SDK opens its stream-data queue. Never spin/reinitialize. */
      play_tried=true;
      WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_PLAY,NULL);
   }
   if(r!=seen){
      seen=r; const SoundCue cue=(SoundCue)(r&31u); const unsigned bank=(r>>5)&3u;
      if(!bank_sample(bank,cue,&pcm,&frames)){const unsigned c=cues[cue].clip;pcm=clips[c].data;frames=clips[c].size/2;rate=48000;}else rate=24000;
      at=0;reset=true;due_us=0;sent=false;
   }
   /* 40 mono frames at 3000 Hz = 13.33ms per ADPCM report. Align buffers
    * for CafeOS and let the radio accept a report before advancing the PCM. */
   uint64_t ticks=SDL_GetPerformanceCounter(),us=freq?(ticks/freq)*1000000+(ticks%freq)*1000000/freq:(uint64_t)now*1000;
   if(ready && pcm && us>=due_us && WPADCanSendStreamData((WPADChan)owned)){
      _Alignas(32) int16_t mono[40]={0};_Alignas(32) uint8_t packet[32]={0};unsigned next=at,step=rate/3000;
      for(unsigned i=0;i<40 && next<frames;++i){
        int sum=0;unsigned count=0;while(count<step && next<frames){sum+=sample(pcm+2*next++);++count;}
        mono[i]=(int16_t)(sum*(int)gain/(int)(count*100));
      }
      _Alignas(32) WENCParams params=enc;
      WENCGetEncodeData(&params,reset?WENC_MODE_RESET:WENC_MODE_CONTINUE,mono,40,packet);
      if(WPADSendStreamData((WPADChan)owned,packet,20)==WPAD_ERROR_NONE){
         sent=true;enc=params;reset=false;at=next;if(at>=frames)pcm=NULL;
         due_us=(due_us && us<due_us+4500?due_us:us)+13333;
      }
   }
   /* Keep the speaker on long enough for the last report to be played.
    * A completed alert no longer blocks an unrelated settings preview. */
   if(!pcm && sent && us>=due_us+50000u){
      remote_finish_request(r,REMOTE_SAMPLE_SENT);sent=false;
   }
   SDL_Delay(pcm?2:16);
 }
 if(owned>=0)WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,NULL);
 return NULL;
}
/* Both request types share one worker/serial so a same-cue adjustment
 * restarts cleanly, while real alerts retain their independent gate. */
static void remote_audio_enqueue(SoundCue cue,int channel,uint32_t now,bool preview){
 static unsigned serial;
 if(!remote_running){
    atomic_store(&stop_remote,false);
    remote_running=pthread_create(&remote_worker,NULL,remote_audio_worker,NULL)==0;
 }
 if(remote_running){
    atomic_store(&remote_born,now);
    atomic_store_explicit(&remote_request,(++serial<<REMOTE_SERIAL_SHIFT)|(preview?REMOTE_PREVIEW_FLAG:0u)|
        ((unsigned)channel<<7)|(audio_effect_bank()<<5)|(unsigned)cue,memory_order_release);
 }
}
static void remote_audio_request(AudioNotice notice){
 static RemoteNoticeGate gate;
 const int channel=atomic_load(&effect_remote_chan);const uint32_t now=SDL_GetTicks();
 if(channel<0 || !atomic_load(&remote_gain) || atomic_load(&os_audio_suspended) ||
    atomic_load(&video_focus) || !remote_notice_accept(&gate,notice,now))return;
 if((atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG)&&atomic_load(&remote_sample_state)==REMOTE_SAMPLE_PENDING)
    atomic_store(&remote_sample_state,REMOTE_SAMPLE_UNAVAILABLE);
 remote_audio_enqueue(remote_notice_cue(notice),channel,now,false);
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
 remote_audio_enqueue(remote_notice_cue(AUDIO_NOTICE_INFO),channel,now,true);
 if(!remote_running)atomic_store(&remote_sample_state,REMOTE_SAMPLE_UNAVAILABLE);
}
static void remote_audio_stop(void){if(remote_running){atomic_store(&stop_remote,true);pthread_join(remote_worker,NULL);remote_running=false;}}
#else
static void remote_audio_request(AudioNotice notice){(void)notice;}
static void remote_audio_preview(void){atomic_store(&remote_sample_state,REMOTE_SAMPLE_NO_REMOTE);}
static void remote_audio_stop(void){}
#endif

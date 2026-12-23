/* Only static, verified PCM enters the callback. No allocation or file I/O on playback. */
static atomic_uint effect_bank, remote_gain;
static atomic_int effect_remote_chan=-1;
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
 unsigned b,g;if(fscanf(f,"%u %u",&b,&g)==2 && b<4 && g<4){atomic_store(&effect_bank,b);atomic_store(&remote_gain,g);}fclose(f);
}
static void sound_prefs_save(void){
 if(!mount_path[0])return;
 char path[440],tmp[450];audio_path(path,"effect-bank.cfg");snprintf(tmp,sizeof(tmp),"%s.tmp",path);
 FILE *f=fopen(tmp,"w");if(!f)return;
 bool ok=fprintf(f,"%u %u\n",atomic_load(&effect_bank),atomic_load(&remote_gain))>0;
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
void audio_next_effect_bank(void){atomic_store(&effect_bank,(audio_effect_bank()+1)%4);sound_prefs_save();audio_play(SOUND_ACCEPT);}
void audio_next_remote_speaker(void){atomic_store(&remote_gain,(audio_remote_speaker_level()+1)%4);sound_prefs_save();audio_play(SOUND_ACCEPT);}
void audio_remote_channel(int channel){atomic_store(&effect_remote_chan,channel>=0 && channel<4?channel:-1);}
#ifdef __WIIU__
#include <padscore/wpad.h>
static atomic_uint remote_request;
static atomic_bool stop_remote;
static pthread_t remote_worker;
static bool remote_running;
static void *remote_audio_worker(void *arg){
 (void)arg;
 int owned=-1; bool ready=false; unsigned seen=0,at=0,frames=0,rate=48000;
 const Uint8 *pcm=NULL; uint64_t due_us=0,retry_ms=0,deadline=0;
 const uint64_t freq=SDL_GetPerformanceFrequency();
 WENCParams enc={0};bool reset=true;
 while(!atomic_load(&stop_remote)){
   const unsigned gain=atomic_load(&remote_gain);
   const int desired= gain && !atomic_load(&os_audio_suspended) ? atomic_load(&effect_remote_chan) : -1;
   const uint64_t now=(uint64_t)SDL_GetTicks();
   if(owned!=desired){
     if(owned>=0)WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,NULL);
     owned=-1;pcm=NULL;ready=false;
     if(desired>=0 && now>=retry_ms){
       retry_ms=now+350;
       if(WPADControlSpeaker((WPADChan)desired,WPAD_SPEAKER_CMD_ON,NULL)==WPAD_ERROR_NONE)owned=desired;
     }
   }
   if(owned<0){SDL_Delay(20);continue;}
   if(!ready && WPADIsSpeakerEnabled((WPADChan)owned)){
       ready=WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_UNMUTE,NULL)==WPAD_ERROR_NONE;
   }
   const unsigned r=atomic_load_explicit(&remote_request,memory_order_acquire);
   if(r!=seen){
      seen=r; const SoundCue cue=(SoundCue)(r&31u); const unsigned bank=(r>>5)&3u;
      if(!bank_sample(bank,cue,&pcm,&frames)){const unsigned c=cues[cue].clip;pcm=clips[c].data;frames=clips[c].size/2;rate=48000;}else rate=24000;
      at=0; reset=true;due_us=0;deadline=now+900;
   }
   if(now>deadline || atomic_load(&video_focus)){pcm=NULL;}
   /* 40 mono frames at 3000 Hz = 13.33ms per ADPCM report. No sleeps on UI or mixer threads. */
   uint64_t ticks=SDL_GetPerformanceCounter(),us=freq?(ticks/freq)*1000000+(ticks%freq)*1000000/freq:now*1000;
   if(ready && pcm && us>=due_us && WPADCanSendStreamData((WPADChan)owned)){
      int16_t mono[40]={0};uint8_t packet[20];unsigned next=at,step=rate/3000;
      for(unsigned i=0;i<40 && next<frames;++i){
        int sum=0;unsigned count=0;while(count<step && next<frames){sum+=sample(pcm+2*next++);++count;}
        mono[i]=(int16_t)(sum*(int)gain/(int)(count*3));
      }
      WENCParams params=enc;WENCGetEncodeData(&params,reset?WENC_MODE_RESET:WENC_MODE_CONTINUE,mono,40,packet);
      if(WPADSendStreamData((WPADChan)owned,packet,sizeof(packet))==WPAD_ERROR_NONE){
         enc=params;reset=false;at=next;if(at>=frames)pcm=NULL;
         due_us=(due_us && us<due_us+4500?due_us:us)+13333;
      }
   }
   SDL_Delay(pcm?2:16);
 }
 if(owned>=0)WPADControlSpeaker((WPADChan)owned,WPAD_SPEAKER_CMD_OFF,NULL);
 return NULL;
}
static void remote_audio_request(SoundCue cue){
 if(atomic_load(&effect_remote_chan)<0 || !atomic_load(&remote_gain) || atomic_load(&os_audio_suspended))return;
 if(cue!=SOUND_ACCEPT && cue!=SOUND_BACK && cue!=SOUND_SUCCESS && cue!=SOUND_ERROR && cue!=SOUND_START)return;
 if(!remote_running){
    atomic_store(&stop_remote,false);
    remote_running=pthread_create(&remote_worker,NULL,remote_audio_worker,NULL)==0;
 }
 if(remote_running){
    unsigned serial=(atomic_load(&remote_request)>>7)+1;
    atomic_store_explicit(&remote_request,(serial<<7)|(audio_effect_bank()<<5)|(unsigned)cue,memory_order_release);
 }
}
static void remote_audio_stop(void){if(remote_running){atomic_store(&stop_remote,true);pthread_join(remote_worker,NULL);remote_running=false;}}
#else
static void remote_audio_request(SoundCue cue){(void)cue;}
static void remote_audio_stop(void){}
#endif

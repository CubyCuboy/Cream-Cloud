"""Exercise the actual Wii Remote worker and request gate with fake WPAD/SDL (no paired device)."""
from pathlib import Path
import os,shutil,subprocess,tempfile
n=Path(__file__).resolve().parents[1]
a=(n/'audio.c').read_text('utf8');m=(n/'main.c').read_text('utf8')
local=a[a.index('static void audio_play_gain(SoundCue cue,unsigned gain)\n{'):a.index('void audio_pointer_hover(')]
assert 'remote_audio_request' not in local and 'SDL_LockAudioDevice' in local
assert m.count('audio_notice(AUDIO_NOTICE_INCOMING)')==1
offer=m[m.index('if (view.offer_pending !='):m.index('if (link_job.active && (link_job.operation',m.index('if (view.offer_pending !='))]
assert 'offer->serial!=view.offer.serial' in offer and 'audio_notice(AUDIO_NOTICE_INCOMING)' in offer
add=m[m.index('static void add_transfer_issue('):m.index('static void remove_transfer_issue(')]
assert add.index('seen[i] == key) return') < add.index('audio_notice(tone)')
assert 'drive_notice_cleared && !issue' in m and 'was_failed&&received' in m
assert 'audio_notice(' not in (n/'notice_input.inc').read_text('utf8')
with tempfile.TemporaryDirectory() as td:
 t=Path(td);(t/'padscore').mkdir();(t/'padscore/wpad.h').write_text('/* fake SDK */')
 src=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <stdatomic.h>
#include "audio.h"
typedef unsigned char Uint8;
typedef int pthread_t;typedef int WPADChan;typedef int WENCParams;
enum{WPAD_SPEAKER_CMD_ON=1,WPAD_SPEAKER_CMD_UNMUTE,WPAD_SPEAKER_CMD_OFF,WPAD_ERROR_NONE=0,WENC_MODE_RESET,WENC_MODE_CONTINUE};
static int speakerVol=3,packets,powerups,powerdowns,amps;static uint32_t now,until;
static atomic_bool video_focus,os_audio_suspended,stop_remote;
static char mount_path[192];static void audio_path(char p[440],const char *n){snprintf(p,440,"%s",n);}
void audio_play(SoundCue c){}
void audio_notice(AudioNotice n){}
static uint8_t samples[80];static struct{const Uint8 *data;unsigned size;}clips[]={{samples,80}};
static const struct{unsigned clip,pitch;}cues[SOUND_CUE_COUNT]={{0}};
static short sample(const Uint8 *p){return 900;}
static unsigned WPADGetSpeakerVolume(void){return speakerVol;}
static int WPADControlSpeaker(int ch,int op,void *cb){assert(ch==1);if(op==WPAD_SPEAKER_CMD_ON)++powerups;else if(op==WPAD_SPEAKER_CMD_OFF)++powerdowns;return 0;}
static bool WPADIsSpeakerEnabled(int ch){return true;}
static bool WPADCanSendStreamData(int ch){return true;}
static int WPADSendStreamData(int ch,const void *p,unsigned n){assert(ch==1&&n==20);++packets;return 0;}
static void WENCGetEncodeData(WENCParams *enc,int mode,int16_t *m,unsigned n,uint8_t *pkt){assert(n==40);amps=m[0];}
static uint32_t SDL_GetTicks(void){return now;}
static uint64_t SDL_GetPerformanceCounter(void){return (uint64_t)now*1000;}
static uint64_t SDL_GetPerformanceFrequency(void){return 1000000;}
static void SDL_Delay(unsigned d){now+=d;if(now>=until)atomic_store(&stop_remote,true);}
static int pthread_create(pthread_t *t,void *a,void*(*fn)(void*),void*b){return 0;}
static int pthread_join(pthread_t t,void *arg){return 0;}
#define __WIIU__ 1
#include "sound_bank_runtime.inc"
static void turn(unsigned delay){atomic_store(&stop_remote,false);until=now+delay;remote_audio_worker(NULL);}
int main(void){
 RemoteNoticeGate g={0};assert(remote_notice_accept(&g,AUDIO_NOTICE_INFO,0xfffffff0u));
 assert(!remote_notice_accept(&g,AUDIO_NOTICE_INFO,4));assert(remote_notice_accept(&g,AUDIO_NOTICE_INCOMING,4));
 assert(remote_notice_accept(&g,AUDIO_NOTICE_ERROR,4));assert(!remote_notice_accept(&g,AUDIO_NOTICE_RESOLVED,5));
 assert(remote_notice_accept(&g,AUDIO_NOTICE_RESOLVED,500));assert(!remote_notice_accept(&g,AUDIO_NOTICE_COUNT,1000));
 assert(remote_notice_cue(AUDIO_NOTICE_INCOMING)==SOUND_OPEN && remote_notice_cue(AUDIO_NOTICE_RESOLVED)==SOUND_SUCCESS);
 remote_audio_request(AUDIO_NOTICE_INFO);assert(!atomic_load(&remote_request));
 audio_remote_channel(1);remote_audio_request(AUDIO_NOTICE_INFO);assert(!atomic_load(&remote_request)); /* opt-in */
 atomic_store(&remote_gain,1);atomic_store(&remote_effect_muted,true);remote_audio_request(AUDIO_NOTICE_ERROR);assert(!atomic_load(&remote_request));
 atomic_store(&remote_effect_muted,false);atomic_store(&video_focus,true);remote_audio_request(AUDIO_NOTICE_ERROR);assert(!atomic_load(&remote_request));
 atomic_store(&video_focus,false);atomic_store(&os_audio_suspended,true);remote_audio_request(AUDIO_NOTICE_ERROR);assert(!atomic_load(&remote_request));
 atomic_store(&os_audio_suspended,false);remote_audio_request(AUDIO_NOTICE_INFO);assert(atomic_load(&remote_request));turn(1210);
 assert(powerups==1&&powerdowns==1&&packets==1&&amps==300);
 atomic_store(&remote_gain,3);remote_audio_request(AUDIO_NOTICE_ERROR);turn(1250);assert(powerups==2&&powerdowns==2&&packets==2&&amps==900);
 remote_audio_request(AUDIO_NOTICE_RESOLVED);now+=1200;turn(50);assert(powerups==2 && packets==2); /* obsolete request */
 remote_audio_request(AUDIO_NOTICE_INCOMING);audio_remote_channel(0);turn(50);assert(!atomic_load(&remote_request)&&packets==2);
 audio_remote_channel(1);now+=500;remote_audio_request(AUDIO_NOTICE_INFO);speakerVol=0;turn(1200);assert(powerups==2&&packets==2);
 return 0;
}
'''
 (t/'test.c').write_text(src,encoding='utf8')
 cc=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8',f'/I{t}',f'/I{n}','test.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(t),'-I'+str(n),'test.c','-o','test']
 subprocess.run(cc,cwd=t,check=True);subprocess.run([str(t/('test.exe' if os.name=='nt' else 'test'))],cwd=t,check=True)
print('Remote notices: events only, urgency/coalescing, no disabled/stale/switched-peer replay, HOME/video/system mute and 3-level PCM gain passed.')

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
assert 'bool remote_level=view.settings_page==2&&view.settings_selected==10' in m
assert '((level||remote_level) && (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)))' in m
assert 'else audio_adjust_remote_speaker((buttons&VPAD_BUTTON_LEFT)?-1:1)' in m
assert 'audio_remote_preview_channel(controller_preview_remote(controller_now))' in m
route=m[m.index('static int controller_preview_remote('):m.index('static void external_plus_lost(')]
assert 'external_battery[active_controller_channel].kind==CC_PAD_REMOTE' in route and 'now-external_seen[i]<=750u' in route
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
static unsigned local_sounds,local_notices;
void audio_play(SoundCue c){++local_sounds;}
void audio_notice(AudioNotice n){++local_notices;}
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
 RemotePreviewGate pg={0};assert(!remote_preview_accept(&pg,-1,0));
 assert(remote_preview_accept(&pg,1,0xffffffb0u));
 assert(!remote_preview_accept(&pg,1,2u));assert(remote_preview_accept(&pg,1,200u));
 remote_audio_request(AUDIO_NOTICE_INFO);assert(!atomic_load(&remote_request));
 audio_remote_channel(1);remote_audio_request(AUDIO_NOTICE_INFO);assert(!atomic_load(&remote_request)); /* opt-in */
 atomic_store(&remote_gain,1);atomic_store(&video_focus,true);remote_audio_request(AUDIO_NOTICE_ERROR);assert(!atomic_load(&remote_request));
 atomic_store(&video_focus,false);atomic_store(&os_audio_suspended,true);remote_audio_request(AUDIO_NOTICE_ERROR);assert(!atomic_load(&remote_request));
 atomic_store(&os_audio_suspended,false);remote_audio_request(AUDIO_NOTICE_INFO);assert(atomic_load(&remote_request));turn(1210);
 assert(powerups==1&&powerdowns==1&&packets==1&&amps==300);
 atomic_store(&remote_gain,3);remote_audio_request(AUDIO_NOTICE_ERROR);turn(1250);assert(powerups==2&&powerdowns==2&&packets==2&&amps==900);
 remote_audio_request(AUDIO_NOTICE_RESOLVED);now+=1200;turn(50);assert(powerups==2 && packets==2); /* obsolete request */
 remote_audio_request(AUDIO_NOTICE_INCOMING);audio_remote_channel(0);turn(50);assert(!atomic_load(&remote_request)&&packets==2);
 audio_remote_channel(1);now+=500;remote_audio_request(AUDIO_NOTICE_INFO);speakerVol=0;turn(1200);assert(powerups==2&&packets==2);
 // The volume control can be operated with a different controller; preview
 // uses the observed Wiimote only, not the active global notice channel.
 remote_audio_forget();audio_remote_channel(-1);audio_remote_preview_channel(1);speakerVol=3;
 atomic_store(&remote_gain,0);now+=1000;
 assert(audio_adjust_remote_speaker(1)&&audio_remote_speaker_level()==1);
 unsigned r=atomic_load(&remote_request);
 assert((r&REMOTE_PREVIEW_FLAG)&&(r&31u)==SOUND_PROFILE&&((r>>7)&3u)==1);
 turn(1200);assert(packets==3&&amps==300);
 now+=200;assert(audio_adjust_remote_speaker(1)&&audio_remote_speaker_level()==2);
 r=atomic_load(&remote_request);now+=30;assert(audio_adjust_remote_speaker(1)&&audio_remote_speaker_level()==3);
 assert(atomic_load(&remote_request)==r); // No burst when quickly stepping again.
 assert(!audio_adjust_remote_speaker(1)&&atomic_load(&remote_request)==r);
 turn(1200);assert(packets==4&&amps==900);
 assert(audio_adjust_remote_speaker(-1)&&audio_remote_speaker_level()==2);turn(1200);
 assert(packets==5&&amps==600);
 assert(audio_adjust_remote_speaker(-1)&&audio_remote_speaker_level()==1);
 assert(audio_adjust_remote_speaker(-1)&&!audio_remote_speaker_level()&&!atomic_load(&remote_request));
 assert(!audio_adjust_remote_speaker(-1));turn(200);assert(packets==5);
 speakerVol=0;assert(audio_adjust_remote_speaker(1)&&!atomic_load(&remote_request));turn(1200);assert(packets==5);
 speakerVol=3;audio_remote_preview_channel(-1);
 assert(audio_adjust_remote_speaker(1)&&!atomic_load(&remote_request));turn(1200);assert(packets==5);
 audio_remote_preview_channel(1);atomic_store(&video_focus,true);
 assert(audio_adjust_remote_speaker(1)&&!atomic_load(&remote_request));atomic_store(&video_focus,false);
 assert(audio_adjust_remote_speaker(-1));assert(atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG);
 audio_remote_preview_channel(-1);assert(!atomic_load(&remote_request));turn(1200);assert(packets==5);
 audio_remote_preview_channel(1);audio_remote_channel(1);now+=500;
 assert(audio_adjust_remote_speaker(-1));assert(atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG);
 remote_audio_request(AUDIO_NOTICE_ERROR);r=atomic_load(&remote_request);
 assert(!(r&REMOTE_PREVIEW_FLAG)&&(r&31u)==SOUND_ERROR);
 assert(audio_adjust_remote_speaker(1)&&atomic_load(&remote_request)==r); // Real alert is not preempted.
 audio_remote_preview_channel(-1);assert(atomic_load(&remote_request)==r);turn(1200);
 assert(packets==6&&amps==600);
 assert(!local_sounds&&!local_notices); // No TV sound or fabricated notification.
 return 0;
}
'''
 (t/'test.c').write_text(src,encoding='utf8')
 cc=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8',f'/I{t}',f'/I{n}','test.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(t),'-I'+str(n),'test.c','-o','test']
 subprocess.run(cc,cwd=t,check=True);subprocess.run([str(t/('test.exe' if os.name=='nt' else 'test'))],cwd=t,check=True)
# Destination selection uses the real settings helper; it cannot mistake
# stale observations or a Pro controller for a physical remote speaker.
with tempfile.TemporaryDirectory() as td:
 t=Path(td)
 source=r"""
#include <assert.h>
#include <stdint.h>
#include "controller_status.h"
static unsigned active_controller_kind=CC_PAD_GAMEPAD;
static int active_controller_channel=-1;
static uint64_t external_seen[4];
static CcBattery external_battery[4];
"""+route+r"""
int main(void){
 assert(controller_preview_remote(1000)==-1);
 external_seen[0]=900;external_battery[0].kind=CC_PAD_PRO;
 assert(controller_preview_remote(1000)==-1);
 external_seen[1]=950;external_battery[1].kind=CC_PAD_REMOTE;
 external_seen[2]=980;external_battery[2].kind=CC_PAD_REMOTE;
 assert(controller_preview_remote(1000)==2);
 active_controller_kind=CC_PAD_REMOTE;active_controller_channel=1;
 assert(controller_preview_remote(1000)==1);
 external_battery[1].kind=CC_PAD_PRO;
 assert(controller_preview_remote(1000)==2);
 assert(controller_preview_remote(1800)==-1);
 external_seen[2]=0;assert(controller_preview_remote(1000)==-1);
 return 0;
}
"""
 (t/'route.c').write_text(source,encoding='utf8')
 cc=['cl','/nologo','/std:c11','/utf-8',f'/I{n}','route.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(n),'route.c','-o','route']
 subprocess.run(cc,cwd=t,check=True);subprocess.run([str(t/('route.exe' if os.name=='nt' else 'route'))],cwd=t,check=True)
print('Remote notices and settings-only volume preview: independent gates, gains, wrap, mute, connected destination, no TV playback, and real alert priority passed.')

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
add=m[m.index('static bool add_transfer_issue('):m.index('static void remove_transfer_issue_raw(')]
insert=m[m.index('static TransferIssue *issue_insert('):m.index('static bool add_transfer_issue(')]
assert 'e->serial=++transfer_issue_serial' in insert
assert add.index('seen[i] == key) return false;') < add.index('issue=issue_insert()') < add.index('audio_notice(tone)') < add.index('return true;')
assert 'drive_notice_cleared && !issue' in m and 'was_failed&&received' in m
assert 'audio_notice(' not in (n/'notice_input.inc').read_text('utf8')
assert 'bool remote_level=view.settings_page==2&&view.settings_selected==10' in m
assert '((level||remote_level||music_order||effect_page) && (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)))' in m
assert 'if(buttons&(VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))audio_adjust_remote_speaker((buttons&VPAD_BUTTON_LEFT)?-1:1)' in m
assert 'audio_set_remote_speaker_level(d->value,false)' in m
assert 'view.settings_page==2?controller_preview_remote(controller_now):-1' in m
route=m[m.index('static int controller_preview_remote('):m.index('static unsigned rest_probe_controllers(')]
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
typedef int pthread_t;typedef int WPADChan;typedef int WENCParams;typedef int WPADError;typedef void (*WPADCallback)(WPADChan,WPADError);
enum{WPAD_SPEAKER_CMD_ON=1,WPAD_SPEAKER_CMD_UNMUTE,WPAD_SPEAKER_CMD_OFF,WPAD_SPEAKER_CMD_PLAY,WPAD_ERROR_NONE=0,WPAD_ERROR_NOT_READY=-2,WPAD_ERROR_NO_CONTROLLER=-1,WENC_MODE_RESET=0,WENC_MODE_CONTINUE=1};
static int speakerVol=3,packets,powerups,powerdowns,amps,plays,resets,reset_packets,rejections,decoder_state,encoded_state;
static uint32_t now,until,ack_at,last_send,inject_time,hold_until,hold_gain_at;
static bool hold_case;static int released_packets;static unsigned held_request;
static bool inject_new,fail_send,encoded_fail,inject_disconnect,encoded_reset;
static int inject_at;
static void inject(void);static void change_held_gain(void);
static bool enabled,unmuted,requires_play,played;static WPADCallback ack;static int ack_cmd;
static atomic_bool video_focus,os_audio_suspended,stop_remote;
static char mount_path[192];static void audio_path(char p[440],const char *n){snprintf(p,440,"%s",n);}
static unsigned local_sounds,local_notices;
void audio_play(SoundCue c){++local_sounds;}
void audio_notice(AudioNotice n){++local_notices;}
static uint8_t samples[9600];static struct{const Uint8 *data;unsigned size;}clips[]={{samples,sizeof(samples)}};
static const struct{unsigned clip,pitch;}cues[SOUND_CUE_COUNT]={{0}};
static short sample(const Uint8 *p){return 900;}
static unsigned WPADGetSpeakerVolume(void){return speakerVol;}
static int WPADControlSpeaker(int ch,int op,WPADCallback cb){
 assert(ch==1);
 if(op==WPAD_SPEAKER_CMD_ON){assert(!ack);++powerups;decoder_state=0;last_send=0;enabled=unmuted=played=false;ack=cb;ack_cmd=op;ack_at=now+400;}
 else if(op==WPAD_SPEAKER_CMD_UNMUTE){assert(enabled);ack=cb;ack_cmd=op;ack_at=now+180;}
 else if(op==WPAD_SPEAKER_CMD_PLAY){assert(enabled&&unmuted);++plays;ack=cb;ack_cmd=op;ack_at=now+120;}
 else if(op==WPAD_SPEAKER_CMD_OFF){++powerdowns;if(cb){ack=cb;ack_cmd=op;ack_at=now+180;}else{enabled=unmuted=played=false;ack=NULL;}}
 return 0;
}
static bool WPADIsSpeakerEnabled(int ch){return enabled;}
static bool WPADCanSendStreamData(int ch){return enabled&&unmuted&&(!requires_play||played);}
static int WPADSendStreamData(int ch,const void *p,unsigned n){
 assert(ch==1&&n==20&&WPADCanSendStreamData(ch));
 if(fail_send){fail_send=false;++rejections;return WPAD_ERROR_NOT_READY;}
 if(last_send)assert(now-last_send>=13);
 last_send=now;decoder_state=encoded_state;if(encoded_reset)++reset_packets;++packets;return 0;
}
static uint32_t WENCGetEncodeData(WENCParams *enc,int mode,int16_t *m,unsigned n,uint8_t *pkt){
 assert(n==40);
 encoded_reset=mode==WENC_MODE_RESET;
 if(encoded_reset){assert(decoder_state==0);*enc=0;++resets;}
 else assert(mode==WENC_MODE_CONTINUE&&*enc==decoder_state);
 encoded_state=++*enc;
 for(unsigned i=0;i<n;++i){int v=m[i]<0?-m[i]:m[i];assert(v<=30000);if(v>amps)amps=v;}
 if(encoded_fail){encoded_fail=false;return 0;}
 return n;
}
static uint32_t SDL_GetTicks(void){return now;}
static uint64_t SDL_GetPerformanceCounter(void){return (uint64_t)now*1000;}
static uint64_t SDL_GetPerformanceFrequency(void){return 1000000;}
static void SDL_Delay(unsigned d){
 now+=d;
 if(ack&&now>=ack_at){
    if(ack_cmd==WPAD_SPEAKER_CMD_ON)enabled=true;
    else if(ack_cmd==WPAD_SPEAKER_CMD_UNMUTE)unmuted=true;
    else if(ack_cmd==WPAD_SPEAKER_CMD_PLAY)played=true;
    else if(ack_cmd==WPAD_SPEAKER_CMD_OFF)enabled=unmuted=played=false;
    WPADCallback fn=ack;ack=NULL;fn(1,WPAD_ERROR_NONE);
 }
 if(inject_new&&packets>=inject_at&&now>=inject_time){inject_new=false;inject();inject_time=0;}
 if(hold_case){if(now>=hold_until){audio_remote_preview_hold(false);hold_case=false;released_packets=packets;}
    else{audio_remote_preview_hold(true);if(hold_gain_at&&now>=hold_gain_at){hold_gain_at=0;change_held_gain();}}}
 if(now>=until)atomic_store(&stop_remote,true);
}
static int pthread_create(pthread_t *t,void *a,void*(*fn)(void*),void*b){return 0;}
static int pthread_join(pthread_t t,void *arg){return 0;}
#define __WIIU__ 1
#include "sound_bank_runtime.inc"
static void change_held_gain(void){held_request=atomic_load(&remote_request);assert(audio_set_remote_speaker_level(65,false));assert(atomic_load(&remote_request)==held_request);}
static void inject(void){
 if(inject_disconnect)audio_remote_preview_channel(-1);
 else assert(audio_adjust_remote_speaker(1));
}
static void turn(unsigned delay){amps=0;atomic_store(&stop_remote,false);until=now+delay;remote_audio_worker(NULL);}
static void fixture_samples(void){for(unsigned i=0;i<sizeof(samples);i+=2){samples[i]=0x17;samples[i+1]=0x70;}}
int main(void){
 fixture_samples();
 int16_t filtered[600];size_t count=remote_pcm_prepare(samples,sizeof(samples)/2,48000,filtered,600);
 assert(count==300&&filtered[0]==0&&filtered[count-1]==0);
 assert(filtered[50]>=11000&&filtered[50]<=30000);
 // Strong attenuation of samples alternating at source Nyquist (numeric DSP fixture).
 for(unsigned i=0;i<sizeof(samples);i+=2){int16_t v=(i&2)?12000:-12000;samples[i]=(uint16_t)v>>8;samples[i+1]=(uint8_t)v;}
 count=remote_pcm_prepare(samples,sizeof(samples)/2,48000,filtered,600);
 assert(count==300&&filtered[50]>-500&&filtered[50]<500);
 fixture_samples();
 unsigned remainder=0;uint64_t next=0;
 for(unsigned i=0;i<75;++i)next=remote_next_packet_us(next,&remainder);
 assert(next==1000000&&remainder==0);
 RemoteNoticeGate g={0};assert(remote_notice_accept(&g,AUDIO_NOTICE_INFO,0xfffffff0u));
 assert(!remote_notice_accept(&g,AUDIO_NOTICE_INFO,4));assert(remote_notice_accept(&g,AUDIO_NOTICE_INCOMING,4));
 assert(remote_notice_accept(&g,AUDIO_NOTICE_ERROR,4));assert(!remote_notice_accept(&g,AUDIO_NOTICE_RESOLVED,5));
 assert(remote_notice_accept(&g,AUDIO_NOTICE_RESOLVED,500));assert(!remote_notice_accept(&g,AUDIO_NOTICE_COUNT,1000));
 remote_audio_request(AUDIO_NOTICE_INFO);assert(!atomic_load(&remote_request));
 audio_remote_channel(1);remote_audio_request(AUDIO_NOTICE_INFO);assert(!atomic_load(&remote_request));
 atomic_store(&remote_gain,30);atomic_store(&video_focus,true);remote_audio_request(AUDIO_NOTICE_ERROR);assert(!atomic_load(&remote_request));
 atomic_store(&video_focus,false);atomic_store(&os_audio_suspended,true);remote_audio_request(AUDIO_NOTICE_ERROR);assert(!atomic_load(&remote_request));
 atomic_store(&os_audio_suspended,false);remote_audio_request(AUDIO_NOTICE_INFO);turn(2100);
 assert(powerups==1&&powerdowns==1&&packets==10&&amps>3000&&amps<=9000&&resets==1);
 int base=packets;
 atomic_store(&remote_gain,100);remote_audio_request(AUDIO_NOTICE_ERROR);turn(2100);
 assert(powerups==2&&powerdowns==2&&packets==base+10&&amps>=11000&&amps<=30000&&resets==2);
 remote_audio_request(AUDIO_NOTICE_RESOLVED);now+=2800;turn(50);assert(powerups==2);
 remote_audio_request(AUDIO_NOTICE_INCOMING);audio_remote_channel(0);turn(50);assert(!atomic_load(&remote_request));
 base=packets;audio_remote_channel(1);now+=500;remote_audio_request(AUDIO_NOTICE_INFO);speakerVol=0;turn(2100);assert(packets==base);
 remote_audio_forget();audio_remote_channel(-1);audio_remote_preview_channel(1);speakerVol=3;
 atomic_store(&remote_gain,0);now+=1000;
 assert(audio_adjust_remote_speaker(1)&&audio_remote_speaker_level()==10);
 unsigned r=atomic_load(&remote_request);assert((r&REMOTE_PREVIEW_FLAG)&&(r&31u)==SOUND_SUCCESS&&((r>>7)&3u)==1);
 assert(audio_remote_sample_status()==REMOTE_SAMPLE_PENDING);
 requires_play=true;turn(2100);assert(packets==base+10&&amps>1000&&amps<=3000&&plays==3&&audio_remote_sample_status()==REMOTE_SAMPLE_SENT);
 // New cue while speaker stays on: one RESET per hardware ON, previous
 // predictor retained and no too-fast packets; rejected send is not committed.
 base=packets;int before_reset=resets,before_reset_packets=reset_packets;
 now+=200;assert(audio_adjust_remote_speaker(1)&&audio_remote_speaker_level()==20);
 inject_at=packets+2;inject_new=true;fail_send=true;
 turn(2300);assert(audio_remote_speaker_level()==30&&resets==before_reset+2&&reset_packets==before_reset_packets+1&&rejections==1);
 assert(packets==base+20&&amps>3000&&amps<=9000&&audio_remote_sample_status()==REMOTE_SAMPLE_SENT);
 base=packets;assert(audio_adjust_remote_speaker(-1)&&audio_remote_speaker_level()==20);turn(2100);
 assert(packets==base+10&&amps>2000&&amps<=6000);
 // Edit after the first complete sample but before warm ownership expires.
 base=packets;int on_before=powerups;assert(audio_set_remote_speaker_level(10,false));
 inject_at=packets+10;inject_new=true;inject_time=now+1000;
 turn(2300);assert(audio_remote_speaker_level()==20&&powerups==on_before+1&&packets==base+20);
 assert(audio_remote_sample_status()==REMOTE_SAMPLE_SENT);
 assert(remote_volume_step(100,0)==100&&remote_volume_step(0,-1)==0&&remote_volume_step(95,1)==100);
 base=packets;assert(audio_adjust_remote_speaker(-1)&&audio_remote_speaker_level()==10);
 assert(audio_adjust_remote_speaker(-1)&&!audio_remote_speaker_level()&&!atomic_load(&remote_request));
 turn(200);assert(packets==base&&audio_remote_sample_status()==REMOTE_SAMPLE_MUTED);
 speakerVol=0;assert(audio_adjust_remote_speaker(1)&&!atomic_load(&remote_request));turn(2100);assert(packets==base);
 speakerVol=3;audio_remote_preview_channel(-1);
 assert(audio_adjust_remote_speaker(1)&&!atomic_load(&remote_request));turn(2100);
 assert(packets==base&&audio_remote_sample_status()==REMOTE_SAMPLE_NO_REMOTE);
 audio_remote_preview_channel(1);atomic_store(&video_focus,true);
 assert(audio_adjust_remote_speaker(1)&&!atomic_load(&remote_request));atomic_store(&video_focus,false);
 assert(audio_adjust_remote_speaker(-1));assert(atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG);
 audio_remote_preview_channel(-1);assert(!atomic_load(&remote_request));turn(2100);assert(packets==base);
 audio_remote_preview_channel(1);audio_remote_channel(1);now+=500;
 assert(audio_adjust_remote_speaker(-1));assert(atomic_load(&remote_request)&REMOTE_PREVIEW_FLAG);
 remote_audio_request(AUDIO_NOTICE_ERROR);r=atomic_load(&remote_request);assert(!(r&REMOTE_PREVIEW_FLAG));
 assert(audio_adjust_remote_speaker(1)&&atomic_load(&remote_request)!=r);
 encoded_fail=true;turn(2100);assert(packets==base&&audio_remote_sample_status()==REMOTE_SAMPLE_UNAVAILABLE);
 // Disconnection after a real report stops safely, no TV fallback.
 assert(audio_adjust_remote_speaker(1));inject_disconnect=true;inject_at=packets+1;inject_new=true;turn(2100);
 assert(packets==base+1&&audio_remote_sample_status()==REMOTE_SAMPLE_NO_REMOTE);
 // A full physical hold spans multiple actual cue lengths. The series
 // stays on one powered speaker + predictive state; release stops packets.
 inject_disconnect=false;audio_remote_preview_channel(1);atomic_store(&remote_gain,25);
 base=packets;int start_on=powerups,start_reset=resets;audio_remote_preview_hold(true);
 hold_case=true;hold_gain_at=now+1300;hold_until=now+3200;turn(4100);
 assert(!atomic_load(&remote_preview_continuous)&&!atomic_load(&remote_request)&&packets==released_packets&&packets>base+35);
 assert(powerups==start_on+1&&resets==start_reset+1&&audio_remote_speaker_level()==65&&held_request!=0);
 // A zero level is silent even when the user keeps the physical contact down.
 base=packets;assert(audio_set_remote_speaker_level(0,true));audio_remote_preview_hold(true);hold_case=true;hold_gain_at=0;hold_until=now+650;turn(1100);
 assert(packets==base&&!atomic_load(&remote_request));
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
typedef int WPADExtensionType;typedef int WPADChan;
enum{WPAD_EXT_UNKNOWN,WPAD_EXT_CORE,WPAD_EXT_NUNCHUK,WPAD_EXT_MPLUS,WPAD_EXT_MPLUS_NUNCHUK,WPAD_ERROR_NONE=0};
static int physical=-1;
static int WPADProbe(WPADChan i,WPADExtensionType *ext){*ext=i==physical?WPAD_EXT_CORE:WPAD_EXT_UNKNOWN;return i==physical?0:-1;}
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
 physical=3;assert(controller_preview_remote(2100)==3);
 physical=-1;assert(controller_preview_remote(2400)==-1);
 return 0;
}
"""
 (t/'route.c').write_text(source,encoding='utf8')
 cc=['cl','/nologo','/std:c11','/utf-8',f'/I{n}','route.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(n),'route.c','-o','route']
 subprocess.run(cc,cwd=t,check=True);subprocess.run([str(t/('route.exe' if os.name=='nt' else 'route'))],cwd=t,check=True)
print('Remote DSP/ADPCM: anti-alias, safe peak/gain, exact packet math, hardware RESET vs continuation, delayed ACK, retry state, preemption and disconnection passed.')

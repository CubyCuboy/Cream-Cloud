"""Native controller hotplug and Rest-entry policy; uses synthetic samples, never real hardware."""
from pathlib import Path
import os,shutil,subprocess,tempfile,re
r=Path(__file__).resolve().parents[1]
m=(r/'main.c').read_text('utf8');u=(r/'ui.c').read_text('utf8');setup=(r/'setup_ui.inc').read_text('utf8')
def cut(s,a,b):i=s.index(a);return s[i:s.index(b,i+len(a))]
read=cut(m,'static uint32_t controller_buttons(','/* WHB can process')
assert 'KPADReadEx((KPADChan)channel,&pad,1,&error)' in read
assert 'error==KPAD_ERROR_INVALID_CONTROLLER' in read and 'WPAD_ERROR_NO_CONTROLLER' in read
assert 'WPADDisconnect' not in read and 'WPADSetPowerSaveMode' not in read and 'WPADSetAutoSleepTime' not in m
assert 'KPADInit();controller_support_enable();' in m
assert 'if(!WPADIsEnabledURC())WPADEnableURCC(TRUE);' in m and 'WPADEnableWiiRemote(TRUE);' in m
assert 'if (audio_paused || reacquired) {\n            controller_support_enable();' in m
assert 'if(!cc_pad_input(&external_episode[channel],!neutral_held&&!nh))continue;' in read
# IR has a single owner, not the whole set of button paths.
assert 'const bool pointer_owner=remote&&wiimote_owner_accept(&owner,channel,now);' in read
nonowner=cut(read,'if(!pointer_owner) {','controller_external_battery(channel,CC_PAD_REMOTE')
assert 'continue;' not in nonowner and 'const WiiRestChord keys=track->rest;' in nonowner
assert 'const bool combined=physical_plus||cup.held||nunchuk.held' in read
assert 'cc_nunchuk_shortcut(short_plus,cup.minus_tap' in read
assert 'if(short_plus&&ui_workspace_section(layout)>=0)buttons|=VPAD_BUTTON_ZL;' in read
assert 'external_plus_poll(channel,kind,(in&WPAD_PRO_BUTTON_PLUS)!=0,' in read
assert 'rest_apply_entry_preference(&view,gamepad_live,rest_ms);' in m
assert m.index('view.resting=!view.resting;')<m.index('rest_apply_entry_preference(&view,gamepad_live,rest_ms);')
assert 'view.rest_disconnect_target=REST_POWER_PREFERRED;view.rest_power_stage=1;' in m
assert 'rest_remaining_input(current,safe,fresh_gamepad,external_episode,external_seen,controller_now)' in m
assert 'cc_controller_button_style(render_pad_kind,control_prefs.style)' in u
assert 'cc_controller_button_style(render_pad_kind,(ControllerStyle)w->prefs.button_style)' in setup
assert 'render_pad_kind=view->controller_kind;' in u
assert 'view->nunchuk_control?10+2*CONTROL_WIIU' in u
hold=m[m.index('enum { REST_HOLD_MS'):m.index(';',m.index('enum { REST_HOLD_MS'))+1]
rest=hold+cut(m,'typedef struct { uint64_t started_ms; unsigned source;','static char saved_search_previous')
plus=cut(m,'static void external_plus_lost(int channel)\n{','static void controller_rumble_tick')
apply=cut(m,'static void rest_apply_entry_preference(','static uint32_t controller_buttons')
code=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include "rest_controller_power.h"
#include "controller_status.h"
#include "controller_art.h"
#include "wiimote_pointer.h"
static CcPadEpisode external_episode[4];
static uint64_t external_seen[4],gamepad_seen;
static unsigned external_plus_kind,external_plus_epoch;
static int external_plus_channel=-1;
static uint64_t external_plus_seen;
static bool wiimote_plus_held,wiimote_plus_pressed,wiimote_plus_released;
enum{TRANSFER_NONE=0,WPAD_BUTTON_PLUS=0x10,WPAD_BUTTON_MINUS=0x1000,VPAD_BUTTON_L=0x20,VPAD_BUTTON_R=0x40};
typedef struct{
 bool rest_entry_enabled,queue_open,offer_open;
 unsigned rest_entry_keep;uint32_t rest_entry_keep_generation;
 struct{unsigned page;} transfer;
}UiView;
static unsigned actual_mask,asked,drop_keeper_after;
static unsigned rest_probe_controllers(UiView *v){(void)v;return actual_mask;}
static void rest_disconnect_controller(unsigned ch,bool gp){
 (void)gp;assert(actual_mask&(1u<<ch));asked|=1u<<ch;actual_mask&=~(1u<<ch);
 if(drop_keeper_after){
    actual_mask&=~drop_keeper_after;
    for(unsigned i=0;i<4;i++)if(drop_keeper_after&(1u<<i))cc_pad_observe(&external_episode[i],false,0);
 }
}
'''+rest+plus+apply+r'''
static void live(unsigned ch,unsigned ext,uint64_t now){
 cc_pad_observe(&external_episode[ch],true,ext);
 assert(!cc_pad_input(&external_episode[ch],false)); // held sync key must never dispatch
 assert(!cc_pad_input(&external_episode[ch],true));  // neutral fences the episode
 assert(cc_pad_input(&external_episode[ch],false));  // next real button accepted
 external_seen[ch]=now;
}
static void reset_episodes(unsigned mask,uint64_t now){
 for(unsigned ch=0;ch<4;ch++){external_episode[ch]=(CcPadEpisode){0};external_seen[ch]=0;
  if(mask&(1u<<ch))live(ch,7+ch,now);
 }
 actual_mask=mask;asked=0;drop_keeper_after=0;gamepad_seen=now;
}
int main(int argc,char **argv){
 assert(argc==2);
 /* The actual modal-only physical mapper still accepts just these two
    edges after the neutral hotplug episode: no D-pad/rest/notch alias. */
 assert(!setup_remote_page_keys(0)&&!setup_remote_page_keys(0x200));
 assert(setup_remote_page_keys(WPAD_BUTTON_MINUS)==VPAD_BUTTON_L);
 assert(setup_remote_page_keys(WPAD_BUTTON_PLUS)==VPAD_BUTTON_R);
 assert(setup_remote_page_keys(WPAD_BUTTON_MINUS|WPAD_BUTTON_PLUS)==(VPAD_BUTTON_L|VPAD_BUTTON_R));
 bool enabled=true;unsigned keeper=0;
 rest_entry_preference(argv[1],&enabled,&keeper);
 assert(!enabled&&keeper==REST_KEEP_UNSELECTED);
 assert(rest_save_entry_preference(argv[1],true,REST_KEEP_GAMEPAD));
 rest_entry_preference(argv[1],&enabled,&keeper);assert(enabled&&keeper==REST_KEEP_GAMEPAD);
 assert(rest_save_entry_preference(argv[1],true,2));
 rest_entry_preference(argv[1],&enabled,&keeper);assert(enabled&&keeper==REST_KEEP_UNSELECTED);
 reset_episodes(15,1000);
 uint32_t old=external_episode[1].generation;
 assert(!cc_pad_observe(&external_episode[1],true,8)); // unchanged sample
 assert(cc_pad_recent(&external_episode[1],old,1000,1000));
 assert(cc_pad_observe(&external_episode[1],false,0));
 live(1,8,1200);assert(external_episode[1].generation!=old);
 assert(!cc_pad_recent(&external_episode[1],old,1200,1200));
 assert(!cc_pad_recent(&external_episode[1],external_episode[1].generation,1200,2000)); // stale
 for(unsigned mask=0;mask<16;++mask)for(unsigned keep=0;keep<=5;++keep)for(unsigned gp=0;gp<2;gp++){
    reset_episodes(mask,1000);
    unsigned generation=keep>=1&&keep<=4?external_episode[keep-1].generation:0;
    const unsigned want=keep==0?(gp?mask:0):keep<=4&&(mask&(1u<<(keep-1)))?mask&~(1u<<(keep-1)):0;
    assert(rest_entry_plan(true,keep,generation,mask,gp,external_episode,external_seen,1000,false)==want);
    assert(!rest_entry_plan(false,keep,generation,mask,gp,external_episode,external_seen,1000,false));
    assert(!rest_entry_plan(true,keep,generation,mask,gp,external_episode,external_seen,1000,true));
 }
 reset_episodes(15,1000);UiView v={.rest_entry_enabled=true,.rest_entry_keep=2,.rest_entry_keep_generation=external_episode[1].generation};
 rest_apply_entry_preference(&v,false,1000);assert(asked==13&&actual_mask==2);
 reset_episodes(15,1000);v.rest_entry_keep_generation=external_episode[1].generation;
 drop_keeper_after=2;rest_apply_entry_preference(&v,false,1000);assert(asked==1); // unexpected keeper loss: stop the rest
 reset_episodes(15,1000);v.rest_entry_keep=0;rest_apply_entry_preference(&v,true,1000);assert(asked==15);
 reset_episodes(15,1000);v.rest_entry_keep=5;rest_apply_entry_preference(&v,true,1000);assert(!asked);
 reset_episodes(15,1000);v.rest_entry_keep=0;v.queue_open=true;rest_apply_entry_preference(&v,true,1000);assert(!asked);
 reset_episodes(3,1000);assert(rest_remaining_input(3,1,false,external_episode,external_seen,1000));
 assert(!rest_remaining_input(3,3,false,external_episode,external_seen,1000));
 assert(!rest_remaining_input(3,1,false,external_episode,external_seen,2000));
 assert(rest_remaining_input(3,3,true,external_episode,external_seen,2000));
 CcRemotePlusTap tap={0};
 assert(!cc_remote_plus_tap(&tap,true,false,1));
 assert(cc_remote_plus_tap(&tap,false,false,3000)); // 2999 ms: exactly one short tap
 assert(!cc_remote_plus_tap(&tap,false,false,3001));
 assert(!cc_remote_plus_tap(&tap,true,false,4000));
 assert(!cc_remote_plus_tap(&tap,false,false,7000)); // exactly 3s: Rest, never tap
 assert(!cc_remote_plus_tap(&tap,true,false,8000));
 assert(!cc_remote_plus_tap(&tap,true,true,8100));
 assert(!cc_remote_plus_tap(&tap,false,false,8200)); // chord consumes release
 /* Drive the same Plus-owner and long-hold logic from both supported families.
    Release before threshold is a tap, held for 3 sec exactly enters once. */
 for(unsigned kind=CC_PAD_REMOTE;kind<=CC_PAD_CLASSIC;kind++){
    RestHold h={0};external_plus_channel=-1;wiimote_plus_held=wiimote_plus_pressed=wiimote_plus_released=false;
    external_plus_poll(0,kind,true,true,false,100);
    RestInput x=rest_input(&h,100,true,wiimote_plus_pressed,wiimote_plus_held,wiimote_plus_released,false,false);
    assert(x.filling&&x.mute_plus&&!x.enter);
    unsigned entered=0;
    for(uint64_t now=200;now<=3300;now+=100){
      wiimote_plus_pressed=wiimote_plus_released=false;external_plus_poll(0,kind,false,true,false,now);
      x=rest_input(&h,now,true,wiimote_plus_pressed,wiimote_plus_held,wiimote_plus_released,false,false);
      entered+=x.enter;
    }
    assert(entered==1);external_plus_poll(0,kind,false,false,true,3400);
    x=rest_input(&h,3400,true,false,false,true,false,false);assert(!x.short_plus&&!x.enter);
    wiimote_plus_released=false;external_plus_poll(0,kind,true,true,false,4000);
    x=rest_input(&h,4000,true,true,true,false,false,false);assert(x.filling);
    external_plus_lost(0);x=rest_input(&h,4100,true,false,false,false,false,false);assert(!x.enter&&!x.short_plus);
 }
 for(unsigned style=0;style<CONTROL_STYLE_COUNT;++style)
  for(unsigned kind=0;kind<=CC_PAD_UNKNOWN;++kind)
   assert(cc_controller_button_style(kind,style)==(kind==CC_PAD_PRO?style:CONTROL_WIIU));
 puts("Controller episodes, neutral hotplug fence, keeper loss fail-safe, one-shot rest disconnect, config and actual Plus/pad-style entry paths passed.");
}
'''
with tempfile.TemporaryDirectory() as td:
 d=Path(td);mount=d/'sd';(mount/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True);(d/'check.c').write_text(code,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',exe]
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe),str(mount)],cwd=d,check=True)

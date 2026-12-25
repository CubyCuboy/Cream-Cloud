"""Actual Controls LCD branch: consent and safe decline, no Wii U I/O on host."""
from pathlib import Path
import json,os,re,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
def branch(src,anchor):
    start=src.index('{',src.index(anchor));depth=0
    for i in range(start,len(src)):
        if src[i]=='{':depth+=1
        elif src[i]=='}':
            depth-=1
            if depth==0:return src[start:i+1]
    raise AssertionError(anchor)
# Execute the real modal dispatcher with fake hardware calls. This is the
# branch reached by the card's existing touch/IR and controller input routes.
dispatch=branch(main,'}else if(view.rest_disconnect_target){')
assert 'if(allowed&&action==REST_POWER_LCD)' in dispatch
assert 'view.rest_lcd_consent_yes=false; /* every LCD prompt starts on No */' in main
assert 'if(contains(rest_power_row(REST_POWER_LCD),x,y)&&view->rest_gamepad_live)return UI_POWER_LCD;' in ui
assert 'contains(rest_disconnect_yes,x,y))return UI_REST_DISCONNECT_ACCEPT;' in ui
assert 'contains(rest_disconnect_no,x,y))return UI_REST_DISCONNECT_CANCEL;' in ui
assert 'shortcut_state_id(rest_disconnect_no,CC_TX_POWER_LCD_NO,!view->rest_lcd_consent_yes);' in ui
assert 'shortcut_state_id(rest_disconnect_yes,CC_TX_POWER_LCD_YES,view->rest_lcd_consent_yes);' in ui
assert 'if(!view.resting && (active_display || rest_lcd_owned))' in main
assert 'audio_rest_mode(true);rest_display_close(&view.rest_display,controller_now);' in dispatch
entries={}
for row in (root/'localization_catalog.inc').read_text('utf8').splitlines()[1:]:
    m=re.fullmatch(r'CC_ITEM\((\w+), (\d+), (.*)\)',row);entries[m[1]]=json.loads('['+m[3]+']')
def count_lines(text,width,glyph):
    n=1;length=0
    for word in text.split():
        w=len(word)*glyph;assert w<=width
        if length and length+glyph+w>width:n+=1;length=0
        length+=w+(glyph if length else 0)
    return n
for key in ('CC_TX_POWER_LCD_CONFIRM','CC_TX_POWER_LCD_NO_EFFECT'):
    for value in entries[key]:assert count_lines(value,710,12)<=2
for key in ('CC_TX_POWER_LCD_YES','CC_TX_POWER_LCD_NO'):
    for value in entries[key]:assert count_lines(value,330,12)==1
for value in entries['CC_TX_POWER_LCD_ASK']:assert count_lines(value,710,18)==1
code=r"""
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "rest_controller_power.h"
#include "rest_display.h"
enum {UI_NONE=-1,UI_REST_DISCONNECT_ACCEPT=-2,UI_REST_DISCONNECT_CANCEL=-3,
VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_LEFT=4,VPAD_BUTTON_RIGHT=8,VPAD_BUTTON_UP=16,VPAD_BUTTON_DOWN=32,
VPAD_LCD_ON=1,VPAD_CHAN_0=0,TRANSFER_NONE=0,
SOUND_KEY=1,SOUND_BACK,SOUND_ACCEPT,SOUND_ERROR,
CC_TX_POWER_REQUESTED,CC_TX_REST_KEEP_CONTROLLER,CC_TX_POWER_CHANGED};
typedef int VPADLcdMode;
typedef struct {
 unsigned rest_disconnect_target,rest_power_stage,rest_power_keep,rest_controller_cursor;
 uint32_t rest_power_generations[4];
 bool rest_lcd_consent_yes,resting,queue_open,offer_open,workspace_nav,rest_controller_menu;
 bool rest_sleep_disconnect,rest_display_error,rest_seek_open,rest_volume_open,rest_rockola;
 unsigned rest_order_phase;uint64_t rest_started;RestDisplay rest_display;
 struct{unsigned page;}transfer;
 char settings_notice[100];
}UiView;
static UiView view;
static CcPadEpisode external_episode[4];
static uint64_t external_seen[4],gamepad_seen=1000,last_controller_poll=1000;
static unsigned roster=3,power_requests=0,rest_audio_requests=0,disconnect_requests=0,last_audio=0;
static bool roster_ok=true,lcd_ok=true;
static int VPADGetLcdMode(int channel,VPADLcdMode *mode){assert(channel==VPAD_CHAN_0);++power_requests;*mode=VPAD_LCD_ON;return lcd_ok?0:-1;}
static uint64_t OSGetSystemTime(void){return 1100;}
static unsigned rest_probe_controllers(UiView *v){(void)v;return roster;}
static bool rest_power_unchanged(const UiView *v){(void)v;return roster_ok;}
static void rest_disconnect_controller(unsigned ch,bool gp){(void)ch;(void)gp;++disconnect_requests;}
static const char *cc_text(unsigned id){(void)id;return "status";}
static void audio_play(unsigned cue){last_audio=cue;}
static void audio_rest_mode(bool entered){assert(entered);++rest_audio_requests;}
static void run(int hit,unsigned buttons,bool gamepad_live,uint64_t controller_now){
 bool dirty=false;
"""+dispatch+r"""
 (void)dirty;
}
static void prompt(void){
 view=(UiView){.rest_controller_menu=true,.rest_disconnect_target=REST_POWER_LCD,.rest_power_stage=2,.rest_controller_cursor=REST_POWER_LCD,.workspace_nav=true};
 power_requests=rest_audio_requests=disconnect_requests=last_audio=0;
 gamepad_seen=1000;roster=3;roster_ok=lcd_ok=true;
}
static void declined(void){
 assert(!view.resting&&view.rest_controller_menu&&view.workspace_nav&&!view.rest_disconnect_target&&!view.rest_power_stage);
 assert(view.rest_display.phase==REST_DISPLAY_LIVE&&!power_requests&&!rest_audio_requests&&!disconnect_requests);
}
static void accepted(void){
 assert(view.resting&&!view.rest_controller_menu&&!view.workspace_nav&&!view.rest_sleep_disconnect);
 assert(view.rest_display.phase==REST_DISPLAY_CLOSING&&power_requests==1&&rest_audio_requests==1&&!disconnect_requests);
}
int main(void){
 prompt();run(UI_NONE,VPAD_BUTTON_A,true,1100);declined();assert(last_audio==SOUND_BACK);
 prompt();run(UI_NONE,VPAD_BUTTON_RIGHT,true,1100);assert(view.rest_lcd_consent_yes&&!view.resting);
 run(UI_NONE,VPAD_BUTTON_B,true,1100);declined();
 prompt();run(UI_REST_DISCONNECT_CANCEL,0,true,1100);declined();
 prompt();run(UI_NONE,VPAD_BUTTON_RIGHT|VPAD_BUTTON_A,true,1100);
 assert(view.rest_lcd_consent_yes&&!view.resting&&!power_requests);run(UI_NONE,VPAD_BUTTON_A,true,1100);accepted();
 prompt();run(UI_REST_DISCONNECT_ACCEPT,0,true,1100);accepted();
 prompt();run(UI_REST_DISCONNECT_ACCEPT,VPAD_BUTTON_B,true,1100);declined();
 prompt();run(UI_NONE,VPAD_BUTTON_RIGHT,true,1100);run(UI_NONE,VPAD_BUTTON_LEFT,true,1100);
 assert(!view.rest_lcd_consent_yes);run(UI_NONE,VPAD_BUTTON_A,true,1100);declined();
 prompt();run(UI_REST_DISCONNECT_ACCEPT,0,false,1100);assert(!view.resting&&view.rest_controller_menu&&!power_requests&&!rest_audio_requests&&!disconnect_requests);
 prompt();run(UI_REST_DISCONNECT_ACCEPT,0,true,2000);assert(!view.resting&&!power_requests&&!rest_audio_requests&&!disconnect_requests);
 prompt();roster_ok=false;run(UI_REST_DISCONNECT_ACCEPT,0,true,1100);assert(!view.resting&&!power_requests&&!rest_audio_requests&&!disconnect_requests);
 prompt();lcd_ok=false;run(UI_REST_DISCONNECT_ACCEPT,0,true,1100);assert(!view.resting&&view.rest_controller_menu&&power_requests==1&&!rest_audio_requests&&!disconnect_requests);
 prompt();view.queue_open=true;run(UI_REST_DISCONNECT_ACCEPT,0,true,1100);assert(!view.resting&&!power_requests&&!rest_audio_requests&&!disconnect_requests);
 /* Ordinary Rest display control remains unchanged and still has a safe
    firmware wake path. Only consented settings LCD can start closing. */
 RestDisplay display={0};assert(rest_power_action(&display,false,false,true,true)==REST_POWER_NONE);
 assert(rest_power_action(&display,true,false,true,false)==REST_POWER_SLEEP);
 puts("Controls LCD: explicit default-No, touch/IR No/Yes, D-pad+A, B priority, new input, stale hardware guard and Rest wake contract passed.");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(code,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

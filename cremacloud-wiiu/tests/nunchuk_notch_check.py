"""Actual Nunchuk release mapper and notch dispatcher: minus cannot become Delete."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
main=(root/"main.c").read_text("utf8")
ui=(root/"ui.c").read_text("utf8")
def cut(start,end):
 a=main.index(start);return main[a:main.index(end,a)]
mapping=cut("const CcNunchukAction mapped=","if(!cup.held&&!nunchuk.held")
assert "if(!layout->setup.active)switch(mapped)" in mapping
page_keys=cut("static uint32_t setup_remote_page_keys(","static uint32_t controller_buttons(")
page_route="if(layout->setup.active)buttons|=setup_remote_page_keys(in);"
assert page_route in main
first=cut("if ((in & WPAD_BUTTON_1)||near_1)","const bool archive_key=")
second=cut("if ((in & WPAD_BUTTON_2)||near_2)","/* Plus and minus were resolved")
final="return external_nunchuk_notch?VPAD_BUTTON_MINUS:buttons;"
assert final in main
gate=cut("if ((buttons & VPAD_BUTTON_MINUS) && !view.offer_open","if(!view.offer_open && !view.delete_dialog")
assert "!external_nunchuk_notch&&!view.nunchuk_control&&(buttons & VPAD_BUTTON_MINUS)" in main
assert main.count("!external_nunchuk_notch&&!view.nunchuk_control&&(buttons & VPAD_BUTTON_MINUS)")==2
assert main.index(gate)<main.index("if (hit == UI_DRIVE_UNLINK || hit == UI_DRIVE_REMOVE")
assert "if(external_nunchuk_notch&&!gamepad_action){buttons=VPAD_BUTTON_MINUS;hit=UI_NONE;}" in main
assert "if(external_nunchuk_notch&&(buttons&VPAD_BUTTON_MINUS))" in main
assert "render_nunchuk_c_alias=cc_nunchuk_c_alias(view->resting||view->now_playing,view->queue_open,view->notch_preview_level)" in ui
source=r"""
#include <assert.h>
#include <stdbool.h>
#include "control_press.h"
#include "wiimote_pointer.h"
enum{
 VPAD_BUTTON_MINUS=1,VPAD_BUTTON_PLUS=2,VPAD_BUTTON_X=4,VPAD_BUTTON_Y=8,
 VPAD_BUTTON_R=16,VPAD_BUTTON_L=32,VPAD_BUTTON_ZL=64,VPAD_BUTTON_ZR=128,
 WPAD_BUTTON_1=1,WPAD_BUTTON_2=2,WPAD_BUTTON_MINUS=0x1000,WPAD_BUTTON_PLUS=0x10,UI_QUEUE=-22,UI_NONE=-1,UPDATE_LAYER_OFFER=2
};
typedef struct {bool blocked;} Drawer;
typedef struct {bool resting,now_playing,queue_open,lan_ip_open,update_notes_full,offer_open,update_confirm,music_remove,music_exit_prompt;
 struct{bool active;}setup;unsigned notch_preview_level,update_layer;} UiView;
static bool selected_notes=true;
static int update_view(void){return 0;}
static bool update_has_selected_notes(int ignored){(void)ignored;return selected_notes;}
""" + page_keys + r"""
static unsigned route(UiView *layout,WiiRestKeys cup,WiiRestKeys nunchuk,bool captured,
  unsigned in,bool account_keys,bool update_keys,bool gallery_keys,bool archive_key){
 WiiPointerTrack tracker={0},*track=&tracker;Drawer d={0},*drawer=&d;
 track->grab.blocked=captured;
 bool external_nunchuk_notch=false,near_1=false,near_2=false;
 unsigned buttons=0;bool short_plus=cup.plus_tap;
"""+mapping+page_route+first+second+final+r"""
}
static int notch(UiView view,unsigned *keys,bool external_nunchuk_notch){
 unsigned buttons=*keys;int hit=UI_NONE;
"""+gate+r"""
 *keys=buttons;return hit;
}
int main(void){
""" + (r"""
 UiView exit_view={.music_exit_prompt=true};
 unsigned blocked_minus=VPAD_BUTTON_MINUS;
 assert(notch(exit_view,&blocked_minus,true)==UI_NONE&&blocked_minus==VPAD_BUTTON_MINUS);
""" if "music_exit_prompt" in gate else "") + r"""
 WiiRestChord cup={0},ext={0};
 WiiRestKeys idle={0},minus_down=wii_rest_keys(&cup,false,true);
 assert(!minus_down.minus_tap);
 WiiRestKeys minus_up=wii_rest_keys(&cup,false,false);
 assert(minus_up.minus_tap);
 WiiRestKeys c_down=wii_rest_keys(&ext,true,false);assert(!c_down.plus_tap);
 WiiRestKeys c_up=wii_rest_keys(&ext,false,false);assert(c_up.plus_tap);
 UiView view={0};
 for(unsigned ctx=0;ctx<128;ctx++){
  view=(UiView){.resting=!!(ctx&1),.now_playing=!!(ctx&64),.queue_open=!!(ctx&2),.notch_preview_level=ctx&4?2:0,
    .lan_ip_open=!!(ctx&8),.update_layer=ctx&16?UPDATE_LAYER_OFFER:0};
  /* Even a coincident/stale physical 2 or C release cannot become Y/Delete. */
  unsigned keys=route(&view,minus_up,c_up,false,WPAD_BUTTON_2,ctx&8,ctx&16,ctx&32,ctx&4);
  assert(keys==VPAD_BUTTON_MINUS);
  assert(notch(view,&keys,true)==UI_QUEUE&&!keys);
 }
 /* The setup assistant owns these exact physical edges instead of
    allowing a deferred Nunchuk minus or C release into notch/delete. */
 view=(UiView){0};view.setup.active=true;
 assert(route(&view,minus_up,c_up,false,0,false,false,false,false)==0);
 assert(route(&view,minus_up,c_up,false,WPAD_BUTTON_MINUS,false,false,false,false)==VPAD_BUTTON_L);
 assert(route(&view,idle,idle,false,WPAD_BUTTON_PLUS,false,false,false,false)==VPAD_BUTTON_R);
 assert(route(&view,idle,idle,false,WPAD_BUTTON_MINUS|WPAD_BUTTON_PLUS,false,false,false,false)==(VPAD_BUTTON_L|VPAD_BUTTON_R));
 view=(UiView){0};
 assert(route(&view,idle,c_up,false,0,false,false,false,false)==VPAD_BUTTON_Y);
 assert(route(&view,idle,c_up,false,0,true,false,false,false)==VPAD_BUTTON_X);
 assert(route(&view,idle,c_up,false,0,false,false,true,false)==VPAD_BUTTON_R);
 assert(route(&view,idle,c_up,false,0,false,true,false,false)==VPAD_BUTTON_R);
 assert(route(&view,idle,c_up,false,0,false,false,false,true)==VPAD_BUTTON_PLUS);
 view.lan_ip_open=true;assert(route(&view,idle,c_up,false,0,false,false,false,false)==VPAD_BUTTON_PLUS);
 view=(UiView){.resting=true};assert(route(&view,idle,c_up,false,0,false,false,false,false)==VPAD_BUTTON_ZR);
 view=(UiView){.now_playing=true};assert(route(&view,idle,c_up,false,0,false,false,false,false)==VPAD_BUTTON_ZR);
 view=(UiView){.queue_open=true};assert(route(&view,idle,c_up,false,0,false,false,false,false)==VPAD_BUTTON_ZR);
 view=(UiView){.notch_preview_level=2};assert(route(&view,idle,c_up,false,0,false,false,false,false)==VPAD_BUTTON_ZR);
 view=(UiView){0};assert(!route(&view,idle,c_up,true,0,false,false,false,false));
 assert(route(&view,idle,idle,false,WPAD_BUTTON_2,false,false,false,false)==VPAD_BUTTON_Y);
 assert(route(&view,idle,(WiiRestKeys){.minus_tap=true},false,0,false,false,false,false)==VPAD_BUTTON_ZL);
 assert(route(&view,(WiiRestKeys){.plus_tap=true},idle,false,0,false,false,false,false)==VPAD_BUTTON_X);
 assert(route(&view,(WiiRestKeys){.plus_tap=true},idle,false,0,false,false,true,false)==VPAD_BUTTON_L);
 /* Both ways of entering Rest consume both release edges, not a notch or delete. */
 ext=(WiiRestChord){0};
 wii_rest_keys(&ext,true,false);WiiRestKeys both=wii_rest_keys(&ext,true,true);
 assert(both.held&&both.pressed&&!route(&view,idle,both,false,0,false,false,false,false));
 WiiRestKeys half=wii_rest_keys(&ext,false,true);assert(half.released&&!route(&view,idle,half,false,0,false,false,false,false));
 assert(!route(&view,idle,wii_rest_keys(&ext,false,false),false,0,false,false,false,false));
 cup=(WiiRestChord){0};wii_rest_keys(&cup,false,true);both=wii_rest_keys(&cup,true,true);
 assert(both.held&&!route(&view,both,idle,false,0,false,false,false,false));
 half=wii_rest_keys(&cup,true,false);assert(half.released&&!route(&view,half,idle,false,0,false,false,false,false));
 assert(!route(&view,wii_rest_keys(&cup,false,false),idle,false,0,false,false,false,false));
 return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/"check.c").write_text(source,"utf8")
 cl=shutil.which("cl");exe="check.exe" if os.name=="nt" else "check"
 cmd=["cl","/nologo","/std:c11","/I"+str(root),"check.c"] if cl else ["cc","-std=c11","-I",str(root),"check.c","-o",exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Nunchuk notch exclusive in 128 contexts; contextual C aliases, captured input and both Rest chords passed.")

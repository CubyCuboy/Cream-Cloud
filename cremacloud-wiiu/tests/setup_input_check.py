"""Exercise the shipped modal input branch with synthetic controller events, no network/user storage."""
import tempfile,subprocess,shutil,os
from pathlib import Path
root=Path(__file__).resolve().parent.parent
main=(root/'main.c').read_text('utf8')
screen=(root/'setup_ui.inc').read_text('utf8')
def fn(start):
 i=main.index(start);return main[i:main.index('\n}',i)+2]
assert 'if(layout->setup.active)buttons|=setup_remote_page_keys(in);' in main
assert 'if(!layout->setup.active)switch(mapped)' in main
assert 'if (in & WPAD_BUTTON_LEFT) buttons |= VPAD_BUTTON_LEFT;' in main
assert 'if (in & WPAD_BUTTON_RIGHT) buttons |= VPAD_BUTTON_RIGHT;' in main
assert 'PAD_A:render_wiimote?PAD_PLUS:PAD_R' in screen
assert 'prev?(render_wiimote?PAD_MINUS:PAD_L):PAD_B' in screen
src=r'''
#include "setup_wizard.h"
#include "navigation_repeat.h"
static NavRepeat setup_nav_repeat;static uint32_t setup_stick;
#include <assert.h>
#include <stdint.h>
enum {VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_UP=4,VPAD_BUTTON_DOWN=8,VPAD_BUTTON_LEFT=16,VPAD_BUTTON_RIGHT=32,VPAD_BUTTON_L=64,VPAD_BUTTON_R=128,VPAD_CHAN_0,VPAD_TP_854X480,SOUND_OPEN,SOUND_SUCCESS,SOUND_ERROR,SOUND_KEY,SOUND_BACK};
typedef struct{int x,y,w,h;} Rect;
#include "setup_layout.h"
static unsigned ui_setup_move(const SetupWizard *w,int dx,int dy){return setup_move_focus(w,dx,dy);}
enum {WPAD_BUTTON_MINUS=0x1000,WPAD_BUTTON_PLUS=0x2000};
''' + fn('static uint32_t stick_navigation(') + '\n' + fn('static uint32_t setup_remote_page_keys(') + r'''
enum {UI_NONE=-1};typedef struct {int x,y,touched;} VPADTouchData;
typedef struct {bool visible,clicked,held,grab_block,grabbing;int x,y;} Ir;
typedef struct {bool linked,pending,busy;} DriveView;
static DriveView d;static const DriveView *drive_view(void){return &d;}
static bool drive_setup_ready(void){return d.linked;}
static unsigned grants,cancels,lan_requests,lan_cancels;
static bool network,ac;
static void setup_lan_cancel(void){++lan_cancels;}
static void setup_lan_choose(SetupWizard *w,unsigned row,bool *network,bool *ac){(void)network;(void)ac;++lan_requests;if(row==0)w->lan_state=SETUP_LAN_SCANNING;}
static void ui_setup_refresh_notices(SetupOptions *o){if(!o->notices_staged){o->notice_music=o->notice_popups=o->update_auto=1;o->notices_staged=true;}}
static bool drive_setup_begin(void){++grants;return true;}
static bool drive_setup_finish(bool ok){if(!ok)++cancels;return true;}
static struct {SetupWizard setup;Ir controller_pointer;char settings_notice[2],lan_peer_ip_host[2];unsigned lan_peer_ip_port;uint64_t activity_ips[2];bool lan_private_ips,lan_live_status,lan_show_ip,dock_show_ip,lan_rules_show_ip;} view;
static Ir ir;static struct {unsigned hold,trigger,release;VPADTouchData tpNormal;struct {float x,y;}leftStick;} pad;
static bool sd=true,pad_sample=true,dirty;static uint32_t external_buttons;static uint64_t now;
static const char *mount_arg;
static uint64_t OSGetSystemTime(void){return now;}
#define OSTicksToMilliseconds(x) (x)
#define WHBGetSdCardMountPath() mount_arg
#define ui_touch_enabled() true
#define ui_touch(x,y,v) ((x)>=800?UI_NONE:(x))
#define VPADGetTPCalibratedPointEx(c,m,p,in) (*(p)=*(in))
#define audio_play(x) ((void)0)
#define ui_settings_reveal(v) ((void)0)
static unsigned owner;static bool moved;
static bool ui_scroll_at(void *v,int x,int y){return x<100||x>=800;}
static bool ui_scroll_handle_at(void *v,int x,int y){return x>=800;}
static bool ui_scroll_begin(void *v,unsigned id,int x,int y,uint64_t t){assert(!owner);owner=id;moved=x>=800;return true;}
static bool ui_scroll_drag(unsigned id,int x,int y,uint64_t t){assert(owner==id);if(y>=389){moved=true;
 if(view.setup.step==SETUP_CONTROLS)view.setup.control_scroll=CONTROL_DOC_RANGE;
 else view.setup.appearance_scroll=SETUP_APPEARANCE_RANGE;
 }return moved;}
static bool ui_scroll_release(unsigned id,uint64_t t,bool reduce){assert(owner==id);owner=0;return moved;}
static void ui_scroll_abort(unsigned id){assert(owner==id);owner=0;}
static bool ui_scroll_lock_pointer(unsigned id,int *x,int *y){assert(owner==id);return true;}
static void ui_setup_scroll_sync(void *v){setup_focus_visible(&view.setup);}
static bool ui_scroll_frame(void *v,uint64_t t,bool ctl){return false;}
static bool ui_scroll_draw_due(uint64_t t){return true;}

static unsigned applied;static bool ui_setup_apply(const char *m,SetupOptions p){(void)m;(void)p;++applied;return true;}
#define cc_language_set(x) true
#define lan_save_connection_prefs(x,y) true
static int step(unsigned trigger){
 pad.trigger=trigger;dirty=false;
 #include "setup_input.inc"
 return 0;
 update_input_finished:return 1;
}
int main(int argc,char **argv){assert(argc==2);mount_arg=argv[1];
 view.setup=(SetupWizard){.active=true,.first=true};assert(step(VPAD_BUTTON_B)&&view.setup.active&&!view.setup.step);
 assert(step(0x8000)&&view.setup.active); /* HOME belongs to system, not us. */
 ir=(Ir){.visible=true,.clicked=true,.x=2};assert(step(0)&&view.setup.prefs.lang==1);ir=(Ir){0};
 pad.tpNormal=(VPADTouchData){3,1,1};assert(step(0)&&view.setup.step==1);assert(step(0)&&view.setup.step==1);pad.tpNormal.touched=0;step(0);
 step(VPAD_BUTTON_B);assert(view.setup.step==0&&view.setup.active&&!applied);
 view.setup.step=SETUP_DRIVE;view.setup.focus=0;step(VPAD_BUTTON_A);assert(grants==1&&!applied);
 view.setup.focus=1;step(VPAD_BUTTON_A);assert(view.setup.step==SETUP_DRIVE&&view.setup.prefs.cloud_zone.zone==CC_ZONE_UTC&&grants==1);
 view.setup.focus=2;step(VPAD_BUTTON_A);assert(view.setup.prefs.cloud_zone.zone==CC_ZONE_FIXED&&view.setup.prefs.cloud_zone.offset==CC_ZONE_OFF_ZERO-1);
 view.setup.focus=3;step(VPAD_BUTTON_A);assert(view.setup.prefs.cloud_zone.offset==CC_ZONE_OFF_ZERO);
 view.setup.focus=setup_rows(SETUP_DRIVE);step(VPAD_BUTTON_A);assert(view.setup.step==SETUP_LAN && !lan_requests);
 step(VPAD_BUTTON_A);assert(lan_requests==1&&view.setup.lan_state==SETUP_LAN_SCANNING&&!applied);
 step(VPAD_BUTTON_R);assert(view.setup.step==SETUP_NOTIFICATIONS&&lan_cancels==1);
 assert(view.setup.prefs.notice_popups);step(VPAD_BUTTON_A);assert(!view.setup.prefs.notice_popups&&!applied);
 step(VPAD_BUTTON_R);assert(view.setup.step==SETUP_REVIEW&&view.setup.focus==setup_rows(SETUP_REVIEW));
 view.setup.focus=SETUP_NOTIFICATIONS;step(VPAD_BUTTON_A);assert(view.setup.step==SETUP_NOTIFICATIONS&&!applied);
 step(VPAD_BUTTON_R);assert(view.setup.step==SETUP_REVIEW);step(VPAD_BUTTON_A);
 assert(applied==1&&view.setup.step==SETUP_WELCOME);now=100;assert(step(0)&&view.setup.active);
 now=1000;assert(step(0)&&!view.setup.active&&setup_done(mount_arg));assert(step(0)==0);
 /* Manual assistant: horizontal focus uses actual visual neighbours,
    never changes page or preference before A. */
 view.setup=(SetupWizard){.active=true,.first=false,.step=1};step(VPAD_BUTTON_RIGHT);
 assert(view.setup.step==SETUP_APPEARANCE&&view.setup.focus==1&&view.setup.prefs.theme==0);
 step(VPAD_BUTTON_A);assert(view.setup.prefs.theme==1);
 view.setup.focus=SETUP_WALLPAPER_FIRST;step(VPAD_BUTTON_RIGHT);step(VPAD_BUTTON_A);
 assert(view.setup.prefs.wallpaper==1);
 ir=(Ir){.visible=true,.clicked=true,.x=SETUP_WALLPAPER_FIRST+WALLPAPER_CUPS};step(0);ir=(Ir){0};
 assert(view.setup.prefs.wallpaper==WALLPAPER_CUPS);
 pad.tpNormal=(VPADTouchData){SETUP_WALLPAPER_FIRST+WALLPAPER_LEAVES,1,1};step(0);pad.tpNormal.touched=0;step(0);
 assert(view.setup.prefs.wallpaper==WALLPAPER_LEAVES);
 /* Remote page mapping is edge-only and has the same dispatcher as L/R. */
 external_buttons=setup_remote_page_keys(WPAD_BUTTON_PLUS);
 step(0);external_buttons=0;assert(view.setup.step==SETUP_PRIVACY);
 view.setup.focus=2;step(VPAD_BUTTON_A);assert(view.setup.prefs.quiet_notifications==1);
 step(VPAD_BUTTON_R);assert(view.setup.step==SETUP_CONTROLS && view.setup.prefs.theme==1);
 view.setup.focus=1;step(VPAD_BUTTON_A);assert(view.setup.prefs.button_style==1);
 view.setup.focus=11;step(VPAD_BUTTON_RIGHT);assert(view.setup.control_scroll==control_document_top(CONTROL_HOVER)+control_document_height(CONTROL_HOVER)-CONTROL_DOC_H+5 && setup_option_visible(&view.setup,view.setup.focus));
 view.setup.focus=0;ir=(Ir){.visible=true,.clicked=true,.held=true,.x=817,.y=389};step(0);
 assert(owner==2&&view.setup.control_scroll==CONTROL_DOC_RANGE);
 ir.clicked=false;ir.held=false;step(0);
 assert(!owner&&setup_option_visible(&view.setup,view.setup.focus)&&view.setup.prefs.button_style==1);
 /* A+B chord after A-first must claim scrolling without choosing any
    option, and releasing B first (then A) must not leave the wizard. */
 ir=(Ir){.visible=true,.clicked=true,.held=true,.x=4,.y=160};step(0);
 assert(view.setup.scroll_source==3&&view.setup.prefs.button_style==1);
 ir.clicked=false;ir.grab_block=true;ir.grabbing=true;ir.y=389;step(0);assert(owner==2);
 ir.grabbing=false;ir.held=true;step(VPAD_BUTTON_B);assert(view.setup.active&&view.setup.step==SETUP_CONTROLS);
 ir.grab_block=false;ir.held=false;step(0);assert(!owner&&view.setup.active&&view.setup.prefs.button_style==1);
 ir=(Ir){0};step(0);
 /* Minus returns one page without activating the notch or an option. */
 external_buttons=setup_remote_page_keys(WPAD_BUTTON_MINUS);step(0);external_buttons=0;
 assert(view.setup.step==SETUP_PRIVACY);
 step(VPAD_BUTTON_L);assert(view.setup.step==SETUP_APPEARANCE&&view.setup.prefs.theme==1&&view.setup.prefs.button_style==1);
 /* GamePad left stick participates before the modal returns, with repeat. */
 view.setup.focus=0;pad.leftStick.x=.9f;step(0);assert(view.setup.focus==1&&view.setup.step==SETUP_APPEARANCE);
 now+=300;step(0);assert(view.setup.focus==2);pad.leftStick.x=0;step(0);
 /* Both shoulders at once don't choose an option or turn a page. */
 unsigned focus=view.setup.focus;step(VPAD_BUTTON_L|VPAD_BUTTON_R|VPAD_BUTTON_A);
 assert(view.setup.step==SETUP_APPEARANCE&&view.setup.focus==focus&&applied==1);
 /* Music's locked previews are reachable in the wizard, with no edit. */
 view.setup.prefs.solid=MATERIAL_MUSICA;view.setup.focus=SETUP_PATTERN_INTENSITY;step(VPAD_BUTTON_DOWN);
 assert(view.setup.focus>=SETUP_PATTERN_FIRST&&view.setup.focus<SETUP_WALLPAPER_INTENSITY&&setup_option_visible(&view.setup,view.setup.focus));
 unsigned pattern=view.setup.prefs.pattern;step(VPAD_BUTTON_A);assert(view.setup.prefs.pattern==pattern);
 step(VPAD_BUTTON_B);assert(!view.setup.active&&applied==1&&cancels==1);
 /* R does not confirm the final review, even with A in the same frame. */
 view.setup=(SetupWizard){.active=true,.first=true,.step=SETUP_REVIEW};
 step(VPAD_BUTTON_R|VPAD_BUTTON_A);assert(view.setup.step==SETUP_REVIEW&&applied==1);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as t:
 d=Path(t);(d/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True)
 (d/'input.c').write_text(src,encoding='utf8')
 args=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','input.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'input.c','-o','input']
 subprocess.run(args,cwd=d,check=True);subprocess.run([str(d/('input.exe' if os.name=='nt' else 'input')),str(d)],cwd=d,check=True)
print('Setup input: first-run fence, HOME passthrough, touch debounce, IR, no early changes, explicit Drive, commit, welcome and cancel passed.')

"""Exercise proportional drawer input, both gesture owners, animation, reflow, and simulator isolation."""
from pathlib import Path
import tempfile,subprocess,shutil
root=Path(__file__).resolve().parents[1]
code=r"""
#include <assert.h>
#include "drawer_motion.h"
typedef struct {int x,y,w,h;} Rect;
#include "workspace_width.h"
int main(void){
 for(int id=1;id<=2;id++){
    DrawerMotion g={0};
    assert(!drawer_down(&g,id,48,200,1));
    assert(drawer_down(&g,id,45,DRAWER_GRIP_Y+2,2));assert(drawer_up(&g,false,false,3,true));
    assert(drawer_down(&g,id,162+45,DRAWER_GRIP_Y+DRAWER_GRIP_H-1,4));assert(!drawer_up(&g,true,false,5,true));
    assert(drawer_down(&g,id,16,DRAWER_GRIP_Y,5));drawer_drag(&g,24,15);assert(drawer_up(&g,false,false,22,true)); /* a wobbly first tap still opens */
    drawer_target(&g,false,30,true);
    assert(drawer_down(&g,id,14,222,200));
    assert(!drawer_down(&g,3-id,10,230,210));
    drawer_drag(&g,45,320);assert(g.px==31);
    drawer_drag(&g,68,343);assert(g.px==54);
    assert(drawer_up(&g,false,false,350,false)); /* short rapid flick */
    assert(drawer_step(&g,420)&&g.px>54&&g.px<162);
    assert(drawer_step(&g,530)&&g.px==162);
    assert(!drawer_down(&g,id,230,230,540)); /* outside retains open */
    assert(drawer_down(&g,id,172,230,600));drawer_drag(&g,117,720);
    assert(g.px==107 && drawer_up(&g,true,false,850,true)); /* slow partial back */
    assert(g.px==162);assert(drawer_down(&g,id,170,220,900));
    drawer_drag(&g,164,930);drawer_drag(&g,131,950);assert(g.px==123);
    assert(!drawer_up(&g,true,false,970,false)); /* inverse flick */
    drawer_step(&g,1160);assert(g.px==0);
    assert(drawer_down(&g,id,12,260,1200)&&drawer_up(&g,false,false,1220,true));
    assert(drawer_down(&g,id,169,260,1300));drawer_drag(&g,42,1360);
    assert(drawer_up(&g,true,true,1390,true)&&g.px==162); /* signal loss */
    assert(drawer_down(&g,id,169,260,1450)&&!drawer_up(&g,true,false,1470,true));
 }
 for(int eligible=0;eligible<2;eligible++)for(int open=0;open<2;open++){
    assert(drawer_shell(true,true,eligible,open)==RAIL_SKIP);
    assert(drawer_shell(false,false,eligible,open)==RAIL_CLASSIC);
 }
 assert(drawer_shell(true,false,true,false)==RAIL_HANDLE && drawer_shell(true,false,false,false)==RAIL_SKIP);
 for(int wide=0;wide<2;wide++){
    Rect r=pane_rect(wide,(Rect){168,140,672,55});assert(r.x==(wide?48:168)&&r.x+r.w==840);
    for(int a=168;a<=840;a++){
        int x=pane_x(wide,a);
        assert(pane_unx(wide,x)==a);
        if(a<840)assert(pane_unx(wide,pane_x(wide,a+1)-1)==a);
    }
 }
 return 0;
}
"""

# Exercise the real top-level action dispatcher (not a reimplementation of its policy).
main=(root/'main.c').read_text('utf8')
dispatch=main[main.index('        int rail=ui_workspace_section(&view);'):main.index('        if (!view.resting && !view.music_remove',main.index('        int rail=ui_workspace_section(&view);'))]
router=r"""
#include <assert.h>
#include <stdbool.h>
typedef struct {bool workspace_nav,queue_open,dock_details,update_notes_full,alerts_modal,update_confirm,music_remove,settings_open;
unsigned workspace_cursor,settings_page,cache_page,settings_selected,music_count;char settings_notice[32];} View;
enum {UI_NAV0=-100,UI_DRAWER_TOGGLE=-150,UI_QUEUE=-151,UI_DOCK_ALERTS=-152,UI_NONE=-1,
 UI_HOME=0,UI_LOCAL=1,UI_CLOUD=2,UI_SAVED=3,UI_FILES=4,UI_GALLERY=5,UI_HISTORY=6,UI_SETTINGS=7,
 UI_MUSIC_CUSTOM_PAGE=22,VPAD_BUTTON_MINUS=1,VPAD_BUTTON_ZL=2,VPAD_BUTTON_B=4,VPAD_BUTTON_A=8,VPAD_BUTTON_UP=16,VPAD_BUTTON_DOWN=32,SOUND_TAB=0};
static View view;static unsigned requested_exit;static int section;static bool hidden=true,sim_alerts,dirty;
static int ui_workspace_section(View *v){return section;}
static bool ui_drawer_enabled(void){return hidden;}
static int audio_list_tracks(void){return 0;}
static void audio_play(int n){}
static void open_section(int n){section=n;}
static bool ui_music_custom_request_exit(View *v,unsigned destination){requested_exit=destination;v->workspace_nav=false;return true;}
static void route(int hit,int buttons){
"""+dispatch+r"""}
int main(void){
 view.workspace_nav=true;view.queue_open=true;view.dock_details=true;
 route(UI_NONE,VPAD_BUTTON_ZL);assert(!view.workspace_nav&&view.queue_open);
 route(UI_NAV0-3,0);assert(section==0&&!view.workspace_nav&&view.queue_open&&view.dock_details);
 view.queue_open=view.dock_details=false;route(UI_DRAWER_TOGGLE,0);assert(view.workspace_nav);
 route(UI_NAV0-3,0);assert(section==3&&view.workspace_nav&&view.workspace_cursor==3&&!view.queue_open&&!view.dock_details);
 route(UI_NONE,0);assert(view.workspace_nav&&section==3);
 route(UI_NONE,VPAD_BUTTON_B);assert(view.workspace_nav);
 route(UI_NONE,VPAD_BUTTON_DOWN);route(UI_NONE,VPAD_BUTTON_A);assert(section==4&&view.workspace_nav);
 route(UI_NAV0-7,0);assert(view.settings_open&&view.workspace_nav);
 route(UI_NONE,VPAD_BUTTON_ZL);assert(!view.workspace_nav);
 route(UI_DRAWER_TOGGLE,0);assert(view.workspace_nav);
 route(UI_DRAWER_TOGGLE,0);assert(!view.workspace_nav);
 hidden=false;route(UI_NONE,VPAD_BUTTON_ZL);route(UI_NAV0-1,0);assert(section==1&&!view.workspace_nav);
 view.settings_open=true;view.settings_page=UI_MUSIC_CUSTOM_PAGE;section=7;
 route(UI_NAV0-3,0);assert(requested_exit==4&&section==7&&view.settings_page==UI_MUSIC_CUSTOM_PAGE&&!view.workspace_nav);
 return 0;
}
"""
for src in [code,router]:
 with tempfile.TemporaryDirectory() as td:
  d=Path(td);(d/'check.c').write_text(src,'utf8')
  cl=shutil.which('cl')
  args=['cl','/nologo','/std:c11','/I'+str(root),'check.c'] if cl else ['cc','-std=c11','-I'+str(root),'check.c','-o','check']
  subprocess.run(args,cwd=d,check=True);subprocess.run([str(d/('check.exe' if cl else 'check'))],cwd=d,check=True)
ui=(root/'ui.c').read_text('utf8')
assert 'if(!compact_drawer)draw_workspace_rail(view,active);' in ui
assert 'if(shell==RAIL_HANDLE)' in ui
assert 'if(!view->notch_demo||compact_drawer)return;' in ui
assert 'if(fresh_sim)have_frame=false;' in ui
print('Drawer: both inputs, reversible drag, flick, settle, reduced motion, retained selection, no ghost rail, native-width hit bounds passed.')

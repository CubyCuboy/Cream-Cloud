"""Exercise exact physical debug scroll/live synchronization from ui.c."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1]
ui=(r/"ui.c").read_text(encoding="utf8");m=(r/"main.c").read_text(encoding="utf8")
assert m.index("ui_debug_scroll_sync(&view)")>m.index("ui_scroll_drag(2,")
assert m.index("ui_debug_scroll_sync(&view)")<m.index("ui_scroll_draw_due(")
assert ".oldest=true,.follow=true,.focus=DBG_UI_ROW+CC_DBG_ROWS-1" in m
assert "OSTicksToCalendarTime(OSGetTime(),&calendar)" in (r/"debug_ui.inc").read_text(encoding="utf8")
code=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>
#include <math.h>
#include "debug_view.h"
#include "kinetic_scroll.h"
typedef struct {CcDebugView debug;int ctx;} UiView;
enum {SC_NONE=0,SC_DEBUG=1};
static int sc_owner=SC_DEBUG,sc_key=1,sc_output_px;
static KineticScroll sc_pan;
static struct{int pitch;}sc_z[2]={{0},{54}};
static int sc_pos(void){return (int)(sc_pan.p+.5f);}
static int sc_scope(const UiView *v){return SC_DEBUG;}
static int sc_context(const UiView *v){return v->ctx;}
static void sc_reset(void){sc_owner=0;sc_pan=(KineticScroll){0};}
static bool busy;
bool cc_debug_view(CcDebugView *v){
    if(busy)return false;
    if(v->follow)v->offset=cc_debug_latest_offset(v);
    return true;
}
'''+ui[ui.index("void ui_debug_scroll_reset(void)"):ui.index("/* Never consume a movement")]
code+=r'''
static void frame(UiView *v,int p,bool down){
    sc_owner=SC_DEBUG;sc_key=v->ctx;sc_output_px=p;
    sc_pan=(KineticScroll){.p=p,.limit=(float)cc_debug_max_offset(v->debug.window.total)*54,.down=down};
}
static void present(){sc_output_px=sc_pos();}
int main(void){
    UiView v={.debug={.oldest=true,.follow=true,.offset=6,.window={.total=10,.count=4}},.ctx=1};
    frame(&v,324,true);
    // Holding without moving, a live append follows the real new bottom.
    v.debug.window.total=11;v.debug.offset=7;
    assert(ui_debug_scroll_sync(&v)&&v.debug.follow&&sc_pos()==378);present();
    // A single visible pixel into history pauses, even before a row changes.
    sc_pan.p=377;
    assert(ui_debug_scroll_sync(&v)&&!v.debug.follow&&v.debug.offset==6);present();
    // An append while reading history doesn't shove the list to the bottom.
    v.debug.window.total=12;
    assert(!ui_debug_scroll_sync(&v)&&sc_pos()==377&&!v.debug.follow);
    // Ring eviction can shift anchor; keep the same fractional placement.
    v.debug.offset=5;
    assert(ui_debug_scroll_sync(&v)&&sc_pos()==323&&!v.debug.follow);present();
    // Failure to acquire the recorder snapshot doesn't paint the wrong row.
    sc_pan.p=267;busy=true;
    assert(!ui_debug_scroll_sync(&v)&&sc_pos()==323&&v.debug.offset==5);busy=false;
    // Resume only at the exact live end; release relinquishes scroll owner.
    sc_pan.p=432;sc_pan.down=false;
    assert(ui_debug_scroll_sync(&v)&&v.debug.follow&&v.debug.offset==8&&sc_owner==SC_NONE);
    // Reverse ordering is opt-in; latest edge at zero works identically.
    v.debug.oldest=false;v.debug.offset=0;frame(&v,0,true);sc_pan.p=1;
    assert(ui_debug_scroll_sync(&v)&&!v.debug.follow&&v.debug.offset==0);present();
    sc_pan.p=0;sc_pan.down=false;
    assert(ui_debug_scroll_sync(&v)&&v.debug.follow&&sc_owner==SC_NONE);
    // Prior session is not live, even at its boundary.
    v.debug.previous=true;v.debug.follow=false;frame(&v,0,true);sc_pan.p=54;
    assert(ui_debug_scroll_sync(&v)&&!v.debug.follow&&v.debug.offset==1);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/"check.c").write_text(code,encoding="utf8");exe="check.exe" if os.name=="nt" else "check"
 cc=["cl","/nologo","/std:c11","/I"+str(r),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I"+str(r),"check.c","-lm","-o",exe]
 subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Debug live window: appends while stationary, fractional history pause, eviction anchor, exact resume and snapshot-lock fallback passed.")

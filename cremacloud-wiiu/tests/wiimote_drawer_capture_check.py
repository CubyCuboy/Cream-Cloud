"""Wii Remote drawer: actual chord capture + production UI dispatcher under slow/irregular input."""
from pathlib import Path
import os, subprocess, tempfile, shutil

root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
start=main.index('        if(remote_drawer.began&&!ir_grip')
end=main.index('        if(gamepad_action||!ir.visible||ir_drawer||slider_ir){',start)
dispatch=main[start:end]
assert "bool ir_drawer_grip=false;" in main[main.index("static NpContact np_remote_contact;"):start]
assert "if(!cup.held&&!nunchuk.held&&!track->grab.blocked&&!drawer->blocked)" in main
assert "case CC_NC_RAIL:buttons|=VPAD_BUTTON_ZL;" in main
assert "track->grab.blocked||drawer->blocked," in main
ui_impl=ui[ui.index('bool ui_drawer_frame('):ui.index('static Rect action_card',ui.index('bool ui_drawer_frame('))]
src=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include "wiimote_pointer.h"
#include "wiimote_drawer.h"
#include "drawer_motion.h"
typedef struct {bool workspace_nav;unsigned workspace_cursor;} UiView;
static DrawerMotion rail_motion;
static bool available=true,reduced=true;
static bool drawer_available(const UiView *v){(void)v;return available;}
static bool ui_notice_reduced_motion(void){return reduced;}
static int ui_workspace_section(const UiView *v){(void)v;return 3;}
"""+ui_impl+r"""
enum{VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,UI_NONE=-1};
static UiView view;
static bool ir_scroll,ir_grip,ir_rail_grip,dirty;
static unsigned ir_issue_serial;
static int ir_hold_target;
static struct {char path[8];} ir_gallery;
static bool ir_defer;
static WiiDrawerChord chord;
/* Drawer fixture has no audio slider. Exercise the production arbitration
   call and reject any new slider contact during an owned drawer gesture. */
static bool audio_slider_contact(UiView *v,int source,bool pressed,bool held,bool cancel,
                                 int x,int y,uint64_t now,bool *changed){
    (void)v;(void)held;(void)x;(void)y;(void)now;(void)changed;
    assert(source==1);
    if(chord.active||chord.blocked)assert(!pressed&&cancel);
    assert(!cancel||!pressed);
    return false;
}
static void ui_scroll_abort(int source){assert(source==2);}
static void route(uint64_t controller_now,bool visible,bool gamepad_action){
    WiiPointerCursor ir={.visible=visible,.clicked=true,.held=true};
    WiiDrawerContact remote_drawer=wii_drawer_contact(&chord);
    unsigned buttons=VPAD_BUTTON_A|VPAD_BUTTON_B;
    bool ir_drawer_grip=false; /* declared before the Now Playing ownership branch in production */
    ui_drawer_frame(&view,controller_now);
"""+dispatch+r"""
    if(ir_drawer && !gamepad_action){
        assert(buttons==0 && ir.grab_block && !ir.clicked && !ir.held);
        assert(ir_hold_target==UI_NONE && !ir_defer && !ir_issue_serial && !ir_gallery.path[0]);
    }
    if(gamepad_action)assert(buttons==(VPAD_BUTTON_A|VPAD_BUTTON_B)); /* interrupt preserves GamePad */
    (void)ir_drawer_grip;
}
static void sample(uint64_t t,bool point,bool tab,int x,int y,unsigned held,unsigned down,unsigned release){
    wii_drawer_frame(&chord,t);
    wii_drawer_sample(&chord,t,point,tab,x,y,held&1,held&2,down&1,down&2,release&1,release&2);
    route(t,point,false);
}
static void no_packet(uint64_t t,bool visible){
    wii_drawer_frame(&chord,t);
    route(t,visible,false);
}
static void reset(bool open){
    chord=(WiiDrawerChord){0};view=(UiView){.workspace_nav=open};
    rail_motion=(DrawerMotion){0};
    drawer_target(&rail_motion,open,1,true);
    ir_hold_target=5;ir_defer=true;ir_issue_serial=42;ir_gallery.path[0]='x';
    ir_scroll=ir_rail_grip=ir_grip=dirty=false;
}
int main(void){
    /* Both orders: store the initial contact and claim the chord even after
       moving past the tab before the second button. Follow 1px per frame. */
    for(unsigned order=1;order<=2;order++){
        reset(false);
        sample(10,true,true,25,230,order,order,0);
        assert(!chord.active && chord.candidate && rail_motion.px==0);
        sample(50,true,false,48,230,3,3-order,0);
        assert(chord.active && rail_motion.owner==2 && rail_motion.px==23);
        for(int i=1;i<=51;i++){
            sample(50+i*30,true,false,48+i,230,3,0,0);
            assert(chord.active && rail_motion.owner==2 && rail_motion.px==23+i);
            assert(!view.workspace_nav); /* no auto-open/close before release */
        }
        /* Still held through a long pause, render hiccup or momentary bad IR. */
        for(uint64_t t=1600;t<2400;t+=100)sample(t,true,false,99,230,3,0,0);
        assert(rail_motion.px==74 && rail_motion.owner==2);
        sample(2410,false,false,0,0,3,0,0);
        no_packet(2550,false);
        assert(chord.active&&rail_motion.px==74&&rail_motion.owner==2);
        sample(2600,true,false,113,230,3,0,0);
        assert(rail_motion.px==88 && rail_motion.owner==2 && !view.workspace_nav);
        sample(2660,true,false,117,230,2,0,1); /* A released; B fenced */
        assert(!chord.active&&chord.blocked&&!rail_motion.owner&&view.workspace_nav&&rail_motion.px==162);
        sample(2690,true,false,119,230,0,0,2);assert(!chord.blocked);
    }
    /* Reverse while held; release position, not the initial direction, decides. */
    reset(false);sample(10,true,true,20,220,3,3,0);
    sample(300,true,false,130,220,3,0,0);assert(rail_motion.px==110);
    sample(600,true,false,80,220,3,0,0);assert(rail_motion.px==60&&rail_motion.owner);
    sample(700,true,false,80,220,0,0,3);assert(!view.workspace_nav&&!rail_motion.owner&&rail_motion.px==0);
    /* Fast flick and close stay consistent with existing drawer velocity and reduced motion. */
    reset(false);sample(10,true,true,20,220,3,3,0);
    sample(30,true,false,50,220,3,0,0);
    sample(50,true,false,69,220,3,0,0);
    sample(55,true,false,69,220,0,0,3);assert(view.workspace_nav&&rail_motion.px==162);
    reset(true);sample(10,true,true,180,220,3,3,0);
    sample(30,true,false,140,220,3,0,0);
    sample(50,true,false,110,220,3,0,0);
    sample(55,true,false,110,220,0,0,3);assert(!view.workspace_nav&&rail_motion.px==0);
    /* No packet and invalid point: freeze first, cancel only after bounded
       loss (never toggle while held), do not re-grab until all buttons up. */
    reset(false);sample(10,true,true,20,220,3,3,0);
    sample(100,true,false,100,220,3,0,0);
    no_packet(240,false);assert(chord.active&&rail_motion.px==80);
    sample(270,false,false,0,0,3,0,0);assert(chord.active&&rail_motion.px==80);
    sample(459,false,false,0,0,3,0,0);assert(chord.active);
    sample(460,false,false,0,0,3,0,0);assert(chord.blocked&&!chord.active&&!view.workspace_nav&&rail_motion.px==0);
    sample(470,true,true,20,220,3,0,0);assert(!chord.active);
    sample(480,true,true,20,220,0,0,3);
    sample(490,true,true,20,220,3,3,0);assert(chord.active);
    sample(500,true,false,115,220,3,0,0);
    sample(515,false,false,0,0,0,0,3);assert(view.workspace_nav&&rail_motion.px==162); /* release with no IR */
    /* A short missing/contradictory hold isn't a release. A missed edge
       still ends the drag after the finite hold grace; release explicitly wins. */
    reset(false);sample(10,true,true,12,220,3,3,0);
    sample(200,true,false,70,220,3,0,0);
    sample(220,true,false,80,220,2,0,0);assert(chord.active&&rail_motion.px==58);
    sample(250,true,false,90,220,3,0,0);assert(chord.active&&rail_motion.px==78);
    sample(290,true,false,110,220,3,0,0);
    sample(300,true,false,120,220,3,0,1);assert(!chord.active&&chord.blocked&&view.workspace_nav);
    sample(310,true,false,120,220,3,0,0);assert(!chord.active); /* stale bits */
    sample(320,true,false,120,220,0,0,0);
    reset(false);sample(10,true,true,12,220,3,3,0);
    sample(200,true,false,110,220,3,0,0);
    sample(210,true,false,110,220,0,0,0);
    sample(299,true,false,110,220,0,0,0);assert(chord.active);
    sample(300,true,false,110,220,0,0,0);assert(!chord.active&&view.workspace_nav);
    /* A/B over ordinary scroll and ordinary A-only on drawer remain
       outside drawer capture. The production generic chord remains usable. */
    reset(false);sample(10,true,false,500,220,1,1,0);
    sample(20,true,true,20,220,3,2,0);
    assert(!chord.active&&!chord.blocked&&!rail_motion.owner);
    sample(30,true,true,20,220,0,0,3);
    sample(40,true,true,20,220,1,1,0);assert(chord.candidate&&!chord.active);
    sample(60,true,true,20,220,0,0,1);assert(!chord.candidate&&!chord.blocked);
    WiiScrollChord scroll={0};assert(!wiimote_scroll_chord(&scroll,true,true,true,true,true,true)&&scroll.grabbing);
    assert(!wiimote_scroll_chord(&scroll,true,false,true,true,false,false)&&scroll.grabbing);
    assert(!wiimote_scroll_chord(&scroll,true,false,false,true,false,false)&&!scroll.grabbing&&scroll.blocked);
    /* Interruptions leave no re-capture from held buttons; physical action passes. */
    reset(false);sample(10,true,true,12,220,3,3,0);
    sample(100,true,false,100,220,3,0,0);
    wii_drawer_frame(&chord,120);route(120,true,true);
    assert(!rail_motion.owner&&!view.workspace_nav);
    sample(130,true,false,125,220,3,0,0);assert(!rail_motion.owner&&!view.workspace_nav);
    sample(140,true,false,125,220,0,0,3);assert(!view.workspace_nav);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'check.c').write_text(src,'utf8')
    cl=shutil.which('cl')
    cmd=['cl','/nologo','/std:c11','/I'+str(root),'check.c'] if cl else ['cc','-std=c11','-I'+str(root),'check.c','-o','check']
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/('check.exe' if cl else 'check'))],cwd=d,check=True)
print('Dedicated Wii Remote drawer: actual UI dispatcher, anchored A/B order, slow/pause/reverse, flick, transient IR/hold loss, explicit release, disconnection timeout, scroll and physical-input coexistence passed.')

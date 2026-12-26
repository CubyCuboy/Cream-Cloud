"""Native Wii Remote pointer input: coordinate bounds, acquisition and loss of IR."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
main=(root/"main.c").read_text(encoding="utf-8")
ui=(root/"ui.c").read_text(encoding="utf-8")
assert "KPADEnableDPD((KPADChan)channel)" in main
assert "pad.posValid>0" in main and "pad.error!=WPAD_ERROR_NONE" in main
assert "if(graphics && ir.clicked && !gamepad_action)" in main
assert "if(click!=UI_REST_HOLD && click!=UI_REST_RESUME && click!=UI_REST_SLEEP" in main
assert "click==CONTROL_TOUCH_OPTION" in main
assert "wiimote_focus_navigation(track,(pad.trigger&arrows)||nunchuk_nav" in main and "track->seen=false" in (root/"wiimote_pointer.h").read_text("utf8")
remote_input=main[main.index("static bool ir_scroll,ir_defer,ir_grip,ir_rail_grip;"):main.index("view.controller_pointer=ir;",main.index("static bool ir_scroll,ir_defer,ir_grip,ir_rail_grip;"))]
assert "ui_drawer_pointer(&view,2,true,true,false,remote_drawer.anchor_x,remote_drawer.anchor_y" in remote_input
assert "ui_drawer_pointer(&view,2,false,remote_drawer.down" in remote_input
assert "wii_drawer_sample(drawer,now,point,tab" in main
assert "remote_drawer=wii_drawer_contact(drawer)" in main
# Existing A+B region drag must remain distinct from direct A-only thumb.
chord,rail=remote_input.split("if(gamepad_action || !ir.visible || ir_drawer||slider_ir) {",1)
assert chord.count("ui_scroll_drag(2,") == 1
# A volume slider may own the pointer; neither region nor rail may capture
# that same press and drawer capture remains higher priority.
assert "audio_slider_contact(&view,1,ir.clicked&&!ir_drawer&&!gamepad_action" in chord
assert "if(gamepad_action||!ir.visible||ir_drawer||slider_ir){" in chord
assert "if(slider_ir){buttons&=~VPAD_BUTTON_A;ir.clicked=false;ir.grabbing=false;" in chord
assert "!ir_rail_grip && !slider_ir &&" in rail
assert "else if(ir.grab_block && !ir_rail_grip)" in chord
assert "if(ir.grabbing && ir_scroll)" in chord
assert rail.count("ui_scroll_drag(2,") == 1
assert "ir.clicked && ir.held && ui_scroll_handle_at(&view,ir.x,ir.y)" in rail
assert "ui_scroll_lock_pointer(2,&ir.x,&ir.y)" in rail and "ui_scroll_release(2,controller_now" in rail
assert "if(ir.held || ir.grabbing)" in rail and "!ir.grab_block && !ir_rail_grip" in rail
assert "if(!ui_scroll_lock_pointer(2,&ir.x,&ir.y))ir_rail_grip=false" not in rail
assert "if(ir_defer&&!ir.held)" in remote_input
assert "draw_controller_pointer(renderer,view)" in ui and "draw_controller_pointer(pad_renderer,view)" in ui
assert "draw_pointer_os(screen,view" in ui
assert "wiimote_owner_accept(&owner,channel,now)" in main
assert "WIIMOTE_OWNER_TIMEOUT_MS" in (root/"wiimote_pointer.h").read_text(encoding="utf-8")
assert "(in & WPAD_BUTTON_PLUS) buttons |= VPAD_BUTTON_ZL" not in main
assert "external_plus_poll(channel,CC_PAD_REMOTE,combined&&!previous,combined,!combined&&previous,now)" in main
assert "wii_rest_keys(&track->rest,physical_plus,(held&WPAD_BUTTON_MINUS)!=0)" in main
assert "if(remote_rest_hold.source==1)remote_rest_hold=(RestHold){0};" in main
assert "last_external_plus_epoch!=external_plus_epoch" in main
assert "remote_rest.short_plus && !view.resting" in main
assert "if(short_plus&&ui_workspace_section(layout)>=0)buttons|=VPAD_BUTTON_ZL" in main
assert "input_remote_shortcut(buttons,count,join)" in ui
assert "draw_wiimote_dpad(x,y,button,colors)" in ui
assert "if(!visible_pad_button(button))return;" in ui
assert "if(rest.enter || remote_rest.enter)" in main
assert "wiimote_plus_pressed,wiimote_plus_held,wiimote_plus_released,\n                false,false)" in main
assert "ir.pressed_ms!=ir_hold_started" in main
assert "start_multi((size_t)ir_hold_target)" in main
assert 'physical==PAD_X?"1":"2"' in ui
assert "view->wiimote_control?PAD_PLUS:PAD_ZL" in ui
setup=(root/"setup_ui.inc").read_text("utf8")
assert "w->step==SETUP_REVIEW?PAD_A:render_wiimote?PAD_PLUS:PAD_R" in setup
assert "prev?(render_wiimote?PAD_MINUS:PAD_L):PAD_B" in setup
assert "if(layout->setup.active)buttons|=setup_remote_page_keys(in);" in main
assert "if (in & WPAD_BUTTON_LEFT) buttons |= VPAD_BUTTON_LEFT;" in main
assert "if (in & WPAD_BUTTON_RIGHT) buttons |= VPAD_BUTTON_RIGHT;" in main
assert "if(!layout->setup.active)switch(mapped)" in main
assert "if(cup.minus_tap)buttons|=VPAD_BUTTON_MINUS" in main
assert "SDL_RenderCopy(out,(*pose),NULL,&target)" in ui and "&grip_texture[slot]:&pointer_texture[slot]" in ui
assert "hand_fill()" in ui and "cc_point_rgba" in ui

source=r"""
#include "wiimote_pointer.h"
#include "wiimote_hand.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void){
    /* Both A+B orderings and both release orderings own the complete
       sequence. The A+B chord remains independent of the explicit A-only scrollbar thumb, and ordinary B still returns. */
    for(unsigned order=0;order<2;++order)for(unsigned release=0;release<2;++release){
        WiiScrollChord g={0};
        assert(!wiimote_scroll_chord(&g,true,true,order==0,order!=0,order==0,order!=0));
        assert(!g.grabbing);
        assert(!wiimote_scroll_chord(&g,true,true,true,true,order!=0,order==0)&&g.grabbing&&g.blocked);
        assert(!wiimote_scroll_chord(&g,true,false,release==0,release!=0,false,false)&&!g.grabbing&&g.blocked);
        assert(!wiimote_scroll_chord(&g,true,false,false,false,false,false)&&!g.blocked);
    }
    WiiScrollChord b={0};
    assert(!wiimote_scroll_chord(&b,true,true,false,true,false,true));
    assert(wiimote_scroll_chord(&b,true,false,false,false,false,false));
    assert(!wiimote_scroll_chord(&b,true,false,false,false,false,false));
    WiiScrollChord loss={0};
    wiimote_scroll_chord(&loss,true,true,true,true,true,true);
    assert(loss.grabbing);
    assert(!wiimote_scroll_chord(&loss,false,false,true,true,false,false)&&!loss.grabbing);
    assert(!wiimote_scroll_chord(&loss,true,true,true,true,false,false)&&!loss.grabbing);
    assert(!wiimote_scroll_chord(&loss,true,true,false,false,false,false)&&!loss.blocked);
    for(unsigned order=0;order<2;++order){
        WiiRestChord c={0};
        WiiRestKeys k=wii_rest_keys(&c,order==0,order!=0);
        assert(!k.pressed&&!k.held&&!k.plus_tap&&!k.minus_tap);
        k=wii_rest_keys(&c,true,true); assert(k.pressed&&k.held&&!k.released);
        k=wii_rest_keys(&c,true,true); assert(k.held&&!k.pressed);
        k=wii_rest_keys(&c,order!=0,order==0);assert(k.released&&!k.held&&!k.plus_tap&&!k.minus_tap);
        k=wii_rest_keys(&c,false,false);assert(!k.pressed&&!k.released&&!k.plus_tap&&!k.minus_tap);
        wii_rest_keys(&c,true,false);k=wii_rest_keys(&c,false,false);assert(k.plus_tap&&!k.minus_tap);
        wii_rest_keys(&c,false,true);k=wii_rest_keys(&c,false,false);assert(!k.plus_tap&&k.minus_tap);
    }
    WiiRemoteOwner owner={.channel=-1};
    assert(wiimote_owner_accept(&owner,1,100));
    assert(!wiimote_owner_accept(&owner,0,150));
    wiimote_owner_idle(&owner,500);
    assert(owner.channel==1);
    assert(wiimote_owner_accept(&owner,1,600));
    wiimote_owner_disconnect(&owner,0);
    assert(owner.channel==1);
    wiimote_owner_idle(&owner,1799);
    assert(owner.channel==1);
    wiimote_owner_idle(&owner,1800);
    assert(owner.channel==-1);
    assert(wiimote_owner_accept(&owner,3,1801));
    wiimote_owner_disconnect(&owner,3);
    assert(wiimote_owner_accept(&owner,0,1802));
    unsigned solid=0,edge=0,clear=0;
    for(unsigned i=0;i<sizeof(wii_hand_mask)/sizeof(wii_hand_mask[0]);++i) {
        const unsigned a=wii_hand_mask[i]>>8,inner=wii_hand_mask[i]&255;
        assert(inner<=a);
        if(a==255)++solid;else if(a)++edge;else ++clear;
    }
    assert(solid>1000 && edge>100 && clear>100);
    assert((wii_hand_mask[(WII_HAND_Y*2)*(WII_HAND_W*2)+WII_HAND_X*2]>>8)>100);
    int x=-1,y=-1;
    assert(wiimote_pointer_xy(-1.f,-1.f,&x,&y) && x==0 && y==0);
    assert(wiimote_pointer_xy(1.f,1.f,&x,&y) && x==853 && y==479);
    assert(wiimote_pointer_xy(0.f,0.f,&x,&y) && x==427 && y==240);
    assert(!wiimote_pointer_xy(NAN,0.f,&x,&y));
    assert(!wiimote_pointer_xy(0.f,INFINITY,&x,&y));
    assert(!wiimote_pointer_xy(1.01f,0.f,&x,&y));
    WiiPointerTrack p={0};
    assert(!wiimote_pointer_read(&p,20,false,0,0,true,true) && !p.cursor.clicked);
    assert(wiimote_pointer_read(&p,40,true,0,0,true,true) && !p.cursor.clicked);
    assert(wiimote_pointer_read(&p,60,true,0,0,false,true) && !p.cursor.clicked);
    assert(wiimote_pointer_read(&p,80,true,0,0,false,false) && !p.cursor.clicked);
    assert(wiimote_pointer_read(&p,100,true,0,0,true,true) && p.cursor.clicked);
    wiimote_pointer_idle(&p,105);assert(p.cursor.visible && !p.cursor.clicked && p.cursor.held);
    assert(p.cursor.pressed_ms==100);
    assert(wiimote_pointer_read(&p,120,true,0,0,false,true) && !p.cursor.clicked);
    assert(wiimote_pointer_read(&p,140,false,0,0,true,true) && !p.cursor.visible && !p.cursor.clicked);
    assert(!p.cursor.pressed_ms && !p.cursor.held);
    assert(wiimote_pointer_read(&p,4000,false,0,0,true,true) && !p.cursor.clicked);
    assert(wiimote_pointer_read(&p,4020,true,0,0,true,true) && !p.cursor.clicked && !p.cursor.held);
    assert(wiimote_pointer_read(&p,4040,true,0,0,false,false) && !p.cursor.clicked);
    assert(wiimote_pointer_read(&p,4060,true,0,0,true,true) && p.cursor.clicked);
    assert(wiimote_pointer_read(&p,4080,true,0,0,false,false) && !p.cursor.clicked && !p.cursor.held);
    assert(p.cursor.pressed_ms==4060);
    wiimote_pointer_idle(&p,4205);assert(!p.cursor.visible && !p.armed);
    assert(wiimote_pointer_read(&p,4210,true,0,0,true,true) && !p.cursor.clicked);
    WiiPointerTrack q={0};
    wiimote_pointer_sample(&q,10,true,0,0,false,false,false);
    wiimote_pointer_sample(&q,20,true,0,0,false,true,false); /* missed edge report */
    assert(q.cursor.clicked&&q.cursor.held&&q.cursor.pressed_ms==20);
    wiimote_pointer_sample(&q,21,true,0,0,false,true,false);assert(!q.cursor.clicked&&q.cursor.held);
    wiimote_pointer_sample(&q,22,true,0,0,false,true,true); /* release wins over stale hold */
    assert(!q.cursor.held&&!q.cursor.clicked&&q.cursor.pressed_ms==20);
    wiimote_pointer_sample(&q,23,true,0,0,false,true,false);assert(!q.cursor.held&&!q.cursor.clicked);
    wiimote_pointer_sample(&q,24,true,0,0,false,false,false);
    wiimote_pointer_sample(&q,25,true,0,0,true,true,false);assert(q.cursor.held&&q.cursor.clicked);
    wiimote_pointer_sample(&q,26,true,0,0,false,false,true);assert(!q.cursor.held&&!q.cursor.clicked);
    puts("Wii Remote: 854×480 projection, press/release clicks, safe IR loss and coordinate validation passed.");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    folder=Path(d)
    (folder/"check.c").write_text(source,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else [
        "cc","-std=c11","-I",str(root),"check.c","-o",exe]
    subprocess.run(cmd,cwd=folder,check=True)
    subprocess.run([str(folder/exe)],cwd=folder,check=True)

assert "WPAD_NUNCHUK_BUTTON_C" in main and "WPAD_NUNCHUK_BUTTON_Z" in main and "pad.nunchuk.stick.x" in main
assert "case CC_NC_DETAIL:buttons|=VPAD_BUTTON_ZR" in main and "case CC_NC_RAIL:buttons|=VPAD_BUTTON_ZL" in main

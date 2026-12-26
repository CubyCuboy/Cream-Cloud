"""Exercise real time-based notes hold and shared native touch/IR viewport."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
assert 'gamepad_notes_hold_fenced' in main and 'external_note_held[channel]' in main
assert main.index('ui_update_notes_hold(&view,scroll_now,source')<main.index('goto update_modal_workers;',main.index('ui_update_notes_hold(&view,scroll_now,source'))
assert 'fit_label(update_reader_range.x,update_reader_range.y,update_reader_range.w,1,muted,range)' in ui
assert 'first+rows+partial' in ui
code=r"""
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>
#include <stdlib.h>
#include <math.h>
typedef struct{int x,y,w,h;}Rect;
typedef struct{int k,ctx;size_t update_scroll;}UiView;
enum{WIDTH=854,HEIGHT=480};
static void audio_scroll_step(bool horizontal,int delta){(void)horizontal;(void)delta;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return v->k;}
static int sc_context(const UiView *v){return v->ctx;}
static int ui_update_sheet(const UiView *v){return v->k==SC_NOTES_FULL?1:0;}
static size_t ui_update_full_limit(const UiView *v){(void)v;return 34;}
""" + ui[ui.index("void ui_update_notes_reset(void){"):ui.index("/* Debug has a bounded event window.")] + r"""
static const Rect notes={92,116,597,230};
static void paint(UiView*v){
    size_t first=sc_open(SC_NOTES_FULL,notes,20,1,11,0,45,v->update_scroll);
    assert(first<=34&&sc_diff>=0&&sc_diff<20);
    if(sc_owner==SC_NOTES_FULL)assert(first*20+sc_diff==(size_t)sc_pos());
    if(sc_extra)assert(sc_diff>0&&first+11<45);
    sc_close();sc_output_px=sc_pos();
}
int main(void){
    UiView v={SC_NOTES_FULL,0,0};
    paint(&v);
    /* One tap advances one row; release has no extra travel. */
    ui_update_notes_step(&v,1);ui_update_notes_hold(&v,100,0,1,true);paint(&v);
    ui_update_notes_hold(&v,200,0,1,false);assert(v.update_scroll==1&&!sc_notes_running);
    ui_update_notes_hold(&v,210,0,0,false);
    ui_update_notes_hold(&v,1000,0,1,false);assert(!sc_owner&&v.update_scroll==1);
    /* A held key begins after a short interval and then advances fractional
       pixels (not rows) on the exact viewport across render intervals. */
    ui_update_notes_step(&v,1);ui_update_notes_hold(&v,1100,0,1,true);paint(&v);
    ui_update_notes_hold(&v,1349,0,1,false);assert(!sc_owner);
    ui_update_notes_hold(&v,1365,0,1,false);assert(sc_owner==SC_NOTES_FULL&&sc_pos()>40&&sc_pos()<60);
    int before=sc_pos();paint(&v);
    for(uint64_t t=1381;t<1900;t+=16){
        ui_update_notes_hold(&v,t,0,1,false);
        assert(sc_pos()>=before&&sc_pos()-before<20);before=sc_pos();paint(&v);
    }
    int released=sc_pos();ui_update_notes_hold(&v,1900,0,0,false);
    assert(!sc_notes_running&&sc_pos()==released&&!sc_pan.v);
    ui_update_notes_hold(&v,2100,0,1,false);assert(sc_pos()==released);
    /* Fresh reverse press from an external controller. */
    ui_update_notes_step(&v,-1);ui_update_notes_hold(&v,2200,2,-1,true);paint(&v);
    for(uint64_t t=2470;t<8000;t+=33){ui_update_notes_hold(&v,t,2,-1,false);paint(&v);}
    assert(sc_pos()==0);
    /* Touch takes ownership and disables the key hold until a new edge. */
    assert(ui_scroll_begin(&v,1,300,240,8100));
    assert(ui_scroll_drag(1,300,200,8150));
    int finger=sc_pos();ui_update_notes_hold(&v,8160,2,-1,false);assert(sc_pos()==finger);
    assert(ui_scroll_release(1,8170,true));
    ui_update_notes_hold(&v,8180,2,-1,false);assert(sc_pos()==finger);
    /* Switch selected notes / close modal. No old viewport or key state. */
    ui_update_notes_reset();v.ctx=1;v.update_scroll=0;paint(&v);
    ui_update_notes_hold(&v,8500,2,-1,false);assert(!sc_owner);
    ui_update_notes_step(&v,1);ui_update_notes_hold(&v,8600,1,1,true);paint(&v);
    for(uint64_t t=8870;t<14000;t+=33){ui_update_notes_hold(&v,t,1,1,false);paint(&v);}
    assert(sc_pos()==680&&v.update_scroll==34);
    ui_update_notes_reset();v.k=SC_SETTINGS;ui_update_notes_hold(&v,14100,1,1,true);
    assert(!sc_owner&&!sc_notes_running&&!sc_notes_hold.armed);
    /* Frame stall is bounded and clock rewind cancels. */
    CcNotesHold h={0};cc_notes_hold_tick(&h,100,0,1,true,20);
    assert(cc_notes_hold_tick(&h,10000,0,1,false,20)<=12.001f);
    assert(cc_notes_hold_tick(&h,20,0,1,false,20)==0&&!h.armed);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp); (d/'check.c').write_text(code,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(d/exe)],cwd=d,check=True)
print('Notes: held pixel movement, single tap, source/release/gesture interruption, bounds and modal scope passed.')

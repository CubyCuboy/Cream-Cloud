"""Execute the native shared viewport on host; input and geometry must agree."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
code=r'''
#include <assert.h>
#include <stddef.h>
#include <math.h>
typedef struct{int x,y,w,h;}Rect;
typedef struct{int k,ctx;}UiView;
enum{WIDTH=854,HEIGHT=480};
#include "scroll_viewport.inc"
#include "wiimote_pointer.h"
static int sc_scope(const UiView *v){return v->k;}
static int sc_context(const UiView *v){return v->ctx;}
static int travel(int advance,int dt,int frame,bool reduce){
 KineticScroll k={0};ks_begin(&k,50,5000,250,100,0);
 int t;for(t=1;t<=8;t++)ks_drag(&k,250-t*advance,100,t*dt);
 assert(ks_release(&k,8*dt,reduce));
 int start=(int)k.p,elapsed;for(elapsed=frame;elapsed<3000;elapsed+=frame)ks_tick(&k,8*dt+elapsed);
 assert(k.v==0);return (int)k.p-start;
}
int main(void){
 WiiScrollChord chord={0};
 /* B-first, A-first and simultaneous: no back/click on release,
  * single B keeps its ordinary meaning, no pending back survives IR loss. */
 assert(!wiimote_scroll_chord(&chord,1,1,0,1,0,1) && chord.waiting_b);
 assert(!wiimote_scroll_chord(&chord,1,1,1,1,1,0) && chord.grabbing && chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,0,0,1,0,0) && !chord.grabbing && chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,0,0,0,0,0) && !chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,1,1,0,1,0) && !chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,1,1,1,0,1) && chord.grabbing);
 assert(!wiimote_scroll_chord(&chord,1,1,0,0,0,0) && !chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,1,1,1,1,1) && chord.grabbing);
 assert(!wiimote_scroll_chord(&chord,0,0,1,1,0,0) && !chord.grabbing && chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,1,1,0,0,0) && chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,1,0,0,0,0) && !chord.blocked);
 assert(!wiimote_scroll_chord(&chord,1,1,0,1,0,1));assert(wiimote_scroll_chord(&chord,1,1,0,0,0,0));
 assert(wiimote_scroll_chord(&chord,1,0,0,1,0,1)); /* Back outside scrollers remains immediate */
 assert(!wiimote_scroll_chord(&chord,1,1,0,1,0,1));assert(!wiimote_scroll_chord(&chord,0,0,0,0,0,0));
 assert(travel(2,28,16,0)==0);
 int long_fling=travel(18,9,16,0);
 assert(long_fling>160 && long_fling<1550);
 assert(abs(long_fling-travel(18,9,33,0))<=2);
 assert(travel(18,9,33,1)==0);
 UiView v={SC_GALLERY,2};Rect viewport={167,164,673,234};
 sc_open(v.k,viewport,120,3,2,0,50,6);sc_close();
 assert(!ui_scroll_begin(&v,1,200,140,10));
 assert(ui_scroll_at(&v,201,248) && !ui_scroll_at(&v,0,0));
 assert(ui_scroll_begin(&v,1,200,250,10));assert(!ui_scroll_drag(1,201,251,20));
 assert(ui_scroll_drag(1,200,210,40));assert(sc_pos()==280);
 assert(ui_scroll_release(1,50,true));
 assert(sc_open(v.k,viewport,120,3,2,0,50,6)==6);
 assert(sc_box((Rect){167,164,220,114}).y==124 && sc_extra==3);
 assert(!sc_point(167,163)&&!sc_point(167,398)&&sc_point(167,164));sc_close();
 int x=230,y=265;assert(sc_map(&v,&x,&y));assert(sc_index(6)==9&&y==185);
 sc_hit=0;assert(sc_reveal_target(49,&sc_z[v.k])<50);
 assert(ui_scroll_begin(&v,2,210,200,60));assert(!ui_scroll_drag(2,242,201,75));assert(!ui_scroll_release(2,82,false));
 assert(ui_scroll_begin(&v,2,210,205,100));
 {int x=500,y=170;assert(ui_scroll_lock_pointer(2,&x,&y)&&x==210&&y==170);assert(ui_scroll_drag(2,x,y,125));}
 sc_reset();assert(ui_scroll_release(2,150,0));
 v=(UiView){SC_ACCOUNTS,1};sc_open(v.k,(Rect){169,140,669,251},169,1,4,1,12,0);sc_close();
 assert(ui_scroll_begin(&v,2,345,180,200));int lx=210,ly=410;assert(ui_scroll_lock_pointer(2,&lx,&ly)&&lx==210&&ly==180);
 assert(ui_scroll_drag(2,lx,ly,285));
 assert(ui_scroll_release(2,290,false));assert(!ui_scroll_lock_pointer(2,&lx,&ly));assert(ks_tick(&sc_pan,325));assert(sc_pos()>135);
 assert(ui_scroll_begin(&v,2,230,180,340));assert(ui_scroll_release(2,350,false)); /* catch coast, not a tap */
 ks_begin(&sc_pan,2,40,100,1,0);assert(ks_drag(&sc_pan,300,2,10));ks_release(&sc_pan,20,0);ks_tick(&sc_pan,50);assert(sc_pan.p==0&&sc_pan.v==0);
 ks_begin(&sc_pan,3,40,100,2,0);ks_drag(&sc_pan,30,1,15);ks_release(&sc_pan,200,0);assert(sc_pan.p==40&&sc_pan.v==0);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as temp:
 p=Path(temp)
 cpp='cl' if os.name=='nt' and shutil.which('cl') else (shutil.which('cc') or shutil.which('gcc') or 'clang')
 file=p/'check.c';file.write_text('#include <stdlib.h>\n'+code)
 exe=p/('check.exe' if os.name=='nt' else 'check')
 args=[cpp,'/nologo','/std:c11','/O2','/I'+str(root),str(file),'/Fe:'+str(exe)] if cpp=='cl' else [cpp,'-std=c11','-O2','-I',str(root),str(file),'-lm','-o',str(exe)]
 subprocess.run(args,cwd=p,check=True);subprocess.run([str(exe)],cwd=p,check=True)
print('Native kinetic scroll: gesture velocity, drag threshold, bounded fling, clipped pixels, mapped taps, cancellation, reduced motion and pointer parity OK')

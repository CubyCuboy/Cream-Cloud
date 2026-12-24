"""Execute the native shared viewport on host; input and geometry must agree."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
code=r'''
#include <assert.h>
#include <stddef.h>
#include <math.h>
#include <stdbool.h>
typedef struct{int x,y,w,h;}Rect;
typedef struct{int k,ctx;}UiView;
enum{WIDTH=854,HEIGHT=480};
static void audio_scroll_step(bool horizontal,int direction){(void)horizontal;(void)direction;}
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
 // At most one render per poll, target 150 unique samples over five seconds,
 // even with a few 45 ms stalls. Deadlines follow start, not end of render.
 unsigned draws=0;uint64_t due=0;
 for(uint64_t now=100;now<5100;){
    if(cc_scroll_due(due,now)){++draws;due=cc_scroll_presented(due,now);now+=draws%23==0?45:19;}
    else now++;
 }
 assert(draws>=148&&draws<=151);
 assert(cc_scroll_presented(600,105)==600); /* unrelated early redraw */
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
 int x=230,y=265;assert(sc_map(&v,&x,&y));assert(sc_index(6)==6&&y==265);
 sc_hit=0;sc_output_px=sc_pos();x=230;y=265;assert(sc_map(&v,&x,&y));assert(sc_index(6)==9&&y==185);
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
 // The visible rail and both input sources share the same viewport, including
 // IR-first/touch takeover, touch-first/IR suppression, D-pad then a new drag.
 sc_reset();v=(UiView){SC_DOCK_PEER,9};Rect pr={37,106,775,257};
 sc_open(v.k,pr,132,1,2,0,5,0);sc_close();assert(ui_scroll_at(&v,826,250));
 assert(ui_scroll_begin(&v,2,826,106,10));assert(ui_scroll_drag(2,826,362,20));assert(sc_pos()==396);
 assert(ui_scroll_begin(&v,1,600,280,25));assert(ui_scroll_drag(1,600,340,31));assert(sc_pos()==336);
 assert(ui_scroll_release(2,32,0) && sc_pointer==1); /* stale IR cannot activate device */
 assert(ui_scroll_begin(&v,2,620,245,34));assert(ui_scroll_drag(2,620,120,35) && sc_pos()==336);
 assert(ui_scroll_release(2,36,0) && ui_scroll_release(1,37,1));
 assert(ui_scroll_begin(&v,2,826,120,38));sc_reset(); /* D-pad */
 assert(ui_scroll_begin(&v,1,826,300,39));assert(ui_scroll_release(2,40,0) && sc_pointer==1);
 // Device departure while grabbed: remaining rows fit; no latent offset or click.
 sc_open(v.k,pr,132,1,2,0,2,0);sc_close();assert(!sc_owner && ui_scroll_release(1,42,0));
 sc_open(v.k,pr,132,1,2,0,3,0);sc_close();assert(ui_scroll_begin(&v,2,826,362,43));
 assert(sc_pos()==132 && ui_scroll_release(2,44,1));sc_reset();
 // Every registered viewport exposes a common rail whose thumb uses scroll extent.
 v=(UiView){SC_GALLERY,1};sc_open(v.k,(Rect){48,164,797,234},120,3,2,0,30,0);sc_close();
 assert(ui_scroll_handle_at(&v,841,181));
 assert(ui_scroll_begin(&v,2,841,181,200));
 int xx=300,yy=395;assert(ui_scroll_lock_pointer(2,&xx,&yy)&&xx==843);
 assert(ui_scroll_drag(2,xx,yy,230)&&sc_pos()==960);
 assert(ui_scroll_release(2,240,0)&&sc_pan.v==0);sc_reset();
 v=(UiView){SC_ACCOUNTS,1};sc_open(v.k,(Rect){169,140,669,251},169,1,4,1,12,0);sc_close();
 Rect horizontal=sc_track(v.k,&sc_z[v.k].r);
 assert(ui_scroll_handle_at(&v,horizontal.x+25,horizontal.y+2));
 assert(ui_scroll_begin(&v,1,horizontal.x+25,horizontal.y+2,250));
 xx=horizontal.x+horizontal.w-1;yy=120;
 assert(ui_scroll_lock_pointer(1,&xx,&yy)&&yy==horizontal.y+horizontal.h/2);
 assert(ui_scroll_drag(1,xx,yy,270)&&sc_pos()==1352);
 assert(ui_scroll_release(1,280,0)&&sc_pan.v==0);sc_reset();
 // Two pages of LAN devices; map remains hit-testable in its original coordinates.
 v=(UiView){SC_LAN_MAP,1};sc_lan_register(pr,8,0,6);assert(ui_scroll_begin(&v,1,500,300,10));
 assert(ui_scroll_drag(1,500,212,40));assert(sc_lan_target(8,0,6)==6);
 x=501;y=209;assert(!sc_map(&v,&x,&y)&&y==209);assert(ui_scroll_release(1,51,1));
 assert(ui_scroll_begin(&v,2,500,220,60));assert(ui_scroll_drag(2,500,320,98));
 assert(sc_lan_target(8,7,6)==1);sc_lan_register(pr,6,1,6);assert(!sc_owner && ui_scroll_release(2,110,0));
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

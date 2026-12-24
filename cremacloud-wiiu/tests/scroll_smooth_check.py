"""Native scroll: measured cadence, exact axis/position, short D-pad viewport follow."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
assert 'cc_scroll_observe(&sc_pacing,total>wait?total-wait:0,total)' in ui
assert 'cc_scroll_advance(sc_deadline30,ms,cc_scroll_period(&sc_pacing))' in ui
assert 'const float shown=(float)sc_output_px;' in ui and 'sc_nav_capture(v,ms,shown)' in ui
assert 'sc_nav.velocity=velocity' in ui
assert 'renderer&&sc_nav.active&&!sc_pacing.cooldown)sc_pacing.fast=true' in ui
assert 'const int target=(int)(ks_clamp(sc_follow.to,sc_pan.limit)+.5f)' in ui
assert 'case SC_SETTINGS:case SC_APPEARANCE:case SC_INPUT_SETTINGS:case SC_CONNECTION_SETTINGS:' in ui
assert 'case SC_CACHE_SETTINGS:case SC_PRIVACY:case SC_SETTINGS_OTHER:draw_settings(v);break;' in ui
assert main.index('ui_scroll_draw_due(')>main.index('ui_scroll_drag(2,')
code=r"""
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <assert.h>
#include <stdlib.h>
#include <math.h>
typedef struct{int x,y,w,h;}Rect;
typedef struct{int k,ctx;}UiView;
enum{WIDTH=854,HEIGHT=480};
static unsigned sounds;static int sound_direction;static bool sound_h;
static void audio_scroll_step(bool horizontal,int delta){++sounds;sound_direction=delta;sound_h=horizontal;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return v->k;}
static int sc_context(const UiView *v){return v->ctx;}
static void timing(void){
 CcScrollPacing p={0};
 assert(cc_scroll_period(&p)==100);
 for(unsigned i=0;i<3;i++){cc_scroll_observe(&p,4000,16800);assert(!p.fast);}
 cc_scroll_observe(&p,4000,16800);assert(p.fast&&cc_scroll_period(&p)==50);
 cc_scroll_observe(&p,19000,36000);assert(!p.fast&&p.cooldown==8);
 for(unsigned i=0;i<8;i++){cc_scroll_observe(&p,5000,17000);assert(!p.fast);}
 for(unsigned i=0;i<4;i++)cc_scroll_observe(&p,5000,17000);
 assert(p.fast);
 cc_scroll_observe(&p,5000,40000);assert(!p.fast); /* compositor stall matters too */
 for(unsigned period=50;period<=100;period+=50){
   uint64_t due=0;unsigned frames=0;
   for(uint64_t t=0;t<2000;t++)if(cc_scroll_due(due,t)){
      uint64_t prev=due;due=cc_scroll_advance(due,t,period);assert(due>prev);
      ++frames;
   }
   assert(period==50?(frames>=119&&frames<=121):(frames>=59&&frames<=61));
   assert(cc_scroll_advance(150,1000,period)==3000+period);
   assert(cc_scroll_advance(300,100+period/3-1,period)==(100+period/3-1)*3u+period);
 }
}
int main(void){
 timing();
 /* Continuous held navigation inherits the previous derivative, preserving
    real displayed position; both directions remain monotone and bounded. */
 CcScrollFollow f={0};cc_scroll_follow_begin(&f,0,49,100);
 float shownf=cc_scroll_follow_at(&f,145),vf=cc_scroll_follow_velocity(&f,145);
 assert(shownf>0&&shownf<49&&vf>0);
 cc_scroll_follow_retarget(&f,shownf,98,145,vf);
 assert(cc_scroll_follow_at(&f,145)==shownf&&f.velocity>0);
 float pp=shownf;
 for(unsigned m=146;m<330;m++){float pos=cc_scroll_follow_at(&f,m);assert(pos>=pp-.001f&&pos<=98.001f);pp=pos;}
 assert(!f.active&&fabsf(pp-98)<.001f);
 cc_scroll_follow_retarget(&f,98,49,330,vf);
 assert(f.velocity<0&&cc_scroll_follow_at(&f,330)==98);
 pp=98;for(unsigned m=331;m<520;m++){float pos=cc_scroll_follow_at(&f,m);assert(pos<=pp+.001f&&pos>=48.999f);pp=pos;}
 assert(!f.active&&fabsf(pp-49)<.001f);
 /* Direct finger contact remains exact. Reverse movement releases in the
    new direction and a pause before lift does not amplify a fling. */
 KineticScroll k={0};ks_begin(&k,100,1000,300,20,0);
 assert(ks_drag(&k,260,20,25));assert(k.p==140&&k.v>0);
 assert(ks_drag(&k,275,20,40));assert(k.p==125&&k.v<0);
 float speed=fabsf(k.v);ks_release(&k,100,false);assert(fabsf(k.v)<speed);
 ks_begin(&k,10,50,300,20,200);assert(ks_drag(&k,200,20,240)&&k.p==50&&k.v==0);

 /* Real pixel document registration, native D-pad target, fractional render
    and pointer ownership all use the exact same scroll viewport. */
 Rect r={168,145,654,280};UiView v={SC_INPUT_SETTINGS,9};
 sc_open(v.k,r,1,1,280,0,900,0);sc_close();
 sc_nav_capture(&v,100,-1.f);assert(sc_nav.active);
 sc_nav_validate(&v,105);
 assert(sc_open(v.k,r,1,1,280,0,900,180)==0);sc_close();
 assert(sc_follow_owned&&sc_follow.active&&sc_follow.to==180.f);
 int prev=0;for(uint64_t t=116;t<300;t+=16){
   sc_pan.p=cc_scroll_follow_at(&sc_follow,t);
   int pos=sc_pos();assert(pos>=prev&&pos<=180);
   assert(sc_open(v.k,r,1,1,280,0,900,180)==(size_t)pos);sc_close();prev=pos;
 }
 assert(sc_pos()==180&&!sc_follow.active);
 sc_reset();
 sc_open(v.k,r,1,1,280,0,900,180);sc_close();
 sc_nav_capture(&v,300,-1.f);sc_open(v.k,r,1,1,280,0,900,350);sc_close();
 sc_pan.p=cc_scroll_follow_at(&sc_follow,350);sc_output_px=sc_pos();
 assert(sc_output_px>180&&sc_output_px<350);
 const int shown=sc_output_px;sc_pan.p=cc_scroll_follow_at(&sc_follow,369);assert(sc_pos()>shown);
 assert(ui_scroll_begin(&v,2,340,260,370));assert(!sc_follow_owned&&!sc_follow.active&&sc_pos()==shown);
 assert(ui_scroll_drag(2,340,230,400)&&sc_pos()==shown+30);assert(ui_scroll_release(2,410,true));
 sc_reset();
 /* Filter, model count and expiry may not turn a later update into another scroll. */
 sc_open(v.k,r,1,1,280,0,900,100);sc_close();
 sc_nav_capture(&v,500,-1.f);v.ctx=10;sc_nav_validate(&v,505);assert(!sc_nav.active);
 sc_open(v.k,r,1,1,280,0,900,200);sc_close();assert(!sc_owner);
 sc_nav_capture(&v,600,-1.f);sc_nav_validate(&v,799);assert(!sc_nav.active);
 sc_nav_capture(&v,800,-1.f);sc_open(v.k,r,1,1,280,0,901,400);sc_close();assert(!sc_owner);
 /* Long jumps, existing shelves and topology skip the follow instead of
    forcing a costly multi-page animation. */
 sc_nav_capture(&v,810,0);sc_open(v.k,r,1,1,280,0,901,620);sc_close();assert(!sc_owner);
 v.k=SC_GALLERY;sc_open(v.k,r,120,3,2,0,60,0);sc_close();
 sc_nav_capture(&v,820,-1.f);assert(sc_nav.active);
 sc_open(v.k,r,120,3,2,0,60,3);sc_close();
 assert(sc_follow_owned&&sc_follow.active&&sc_follow.to==120);
 sc_pan.p=cc_scroll_follow_at(&sc_follow,880);assert(sc_pos()>0&&sc_pos()<120);
 sc_reset();
 v.k=SC_SAVES;sc_open(v.k,r,120,3,2,1,60,0);sc_close();sc_nav_capture(&v,900,-1.f);assert(!sc_nav.active);
 /* One quiet feedback per distance and interval, not per pixel/audio lock. */
 v.k=SC_SETTINGS_OTHER;sc_open(v.k,r,1,1,280,0,900,0);sc_close();
 sounds=0;sc_sound_played=false;
 for(unsigned ms=1;ms<=300;ms++)sc_feedback(&sc_z[v.k],(int)ms-1,(int)ms,ms);
 assert(sounds>=3&&sounds<=6&&sound_direction>0&&!sound_h);
 sc_feedback(&sc_z[v.k],300,4,600);assert(sound_direction<0);
 v.k=SC_ACCOUNTS;sc_open(v.k,r,100,1,3,1,12,0);sc_close();
 sc_feedback(&sc_z[v.k],0,500,700);assert(sound_h&&sound_direction==5);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(code,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Adaptive 30/60 pacing, time-based follow, precise interrupt and rail handoff, and bounded scroll audio all passed.')
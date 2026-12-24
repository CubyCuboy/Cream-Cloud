"""The native rail uses the same leading/trailing/squeeze envelope as the companion."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
code=r'''
#include "elastic_rail.h"
#include <assert.h>
int main(void){
  ElasticRail a={79,118},b={355,394};
  for(int reverse=0;reverse<2;++reverse){
    ElasticRail start=reverse?b:a,end=reverse?a:b;
    ElasticRail f=elastic_rail_frame(start,end,0);
    assert(f.top==start.top&&f.bottom==start.bottom);
    f=elastic_rail_frame(start,end,.40f);
    assert(f.bottom-f.top>39);
    f=elastic_rail_frame(start,end,.85f);
    assert(f.bottom-f.top<39&&f.top+f.bottom==end.top+end.bottom);
    for(int n=0;n<=100;++n){
      f=elastic_rail_frame(start,end,n/100.f);
      assert(f.top>=79 && f.bottom<=394 && f.top<f.bottom);
    }
    f=elastic_rail_frame(start,end,1);
    assert(f.top==end.top&&f.bottom==end.bottom);
    ElasticRail middle=elastic_rail_frame(start,end,.4f);
    f=elastic_rail_frame(middle,start,0);
    assert(f.top==middle.top&&f.bottom==middle.bottom);
  }
  NavMark selected={0},focus={0};
  nav_mark_update(&selected,2,100,NAV_SELECTION_MS,false);
  nav_mark_update(&focus,2,100,NAV_FOCUS_MS,false);
  nav_mark_update(&focus,5,120,NAV_FOCUS_MS,false);
  nav_mark_update(&selected,2,120,NAV_SELECTION_MS,false);
  assert(!nav_mark_active(&selected,140,NAV_SELECTION_MS)&&nav_mark_active(&focus,140,NAV_FOCUS_MS));
  ElasticRail mark=nav_mark_frame(&selected,140,NAV_SELECTION_MS);
  assert(mark.top==171&&mark.bottom==210);
  nav_mark_update(&selected,5,175,NAV_SELECTION_MS,false);
  assert(nav_mark_frame(&selected,174,NAV_SELECTION_MS).top==171);
  assert(nav_mark_frame(&selected,295,NAV_SELECTION_MS).top>171);
  nav_mark_update(&selected,5,500,NAV_SELECTION_MS,false);
  assert(!nav_mark_active(&selected,500,NAV_SELECTION_MS)&&nav_mark_frame(&selected,500,NAV_SELECTION_MS).top==309);
  nav_mark_update(&focus,1,550,NAV_FOCUS_MS,true);
  assert(nav_mark_frame(&focus,550,NAV_FOCUS_MS).top==125&&!nav_mark_active(&focus,550,NAV_FOCUS_MS));
}
'''
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d);p=tmp/'check.c';p.write_text(code);exe=tmp/('check.exe' if os.name=='nt' else 'check')
    if os.name=='nt' and shutil.which('cl'):
        cmd=['cl','/nologo','/std:c11','/I'+str(root),str(p),'/Fe:'+str(exe)]
    else:
        cmd=[os.environ.get('CC','cc'),'-std=c11','-Wall','-Wextra','-I',str(root),str(p),'-o',str(exe)]
    subprocess.run(cmd,cwd=tmp,check=True);subprocess.run([str(exe)],cwd=tmp,check=True)
print("Elastic native rail: leads/stretches/squeezes in both directions, bounded and retargetable.")

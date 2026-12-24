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

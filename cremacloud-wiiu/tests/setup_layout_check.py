"""Exercise the same hitboxes as the renderer and prove both locales fit with wide bitmap fallback metrics."""
import json, os, re, shutil, subprocess, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
source=r'''
#include "setup_wizard.h"
#include <assert.h>
typedef struct { int x,y,w,h; } Rect;
#include "setup_layout.h"
static int collides(Rect a,Rect b){return a.x<b.x+b.w && a.x+a.w>b.x && a.y<b.y+b.h && a.y+a.h>b.y;}
int main(void){
 for(unsigned first=0;first<2;++first)for(unsigned p=0;p<SETUP_PAGES;++p){
  SetupWizard w={0};w.first=first;w.step=p;
  unsigned n=setup_rows(p),k=setup_items(&w);
  for(unsigned i=0;i<k;++i){
   Rect r=setup_box(&w,i);assert(r.x>=24&&r.y>=110&&r.x+r.w<=830&&r.y+r.h<=467&&r.h>=41);
   if(i<n){assert(r.w>=262 && r.y+r.h<=390);if(p==1&&i<7)assert(r.w==262&&r.h==65);else if(p==2)assert(r.w==800&&r.h==41);}
   else assert(r.y>=407 && r.w>=181);
   for(unsigned j=i+1;j<k;++j)assert(!collides(r,setup_box(&w,j)));
   if(i>=n){
    unsigned l=setup_footer_move(&w,i,-1),h=setup_footer_move(&w,i,1);
    assert(l>=n&&l<k && h>=n&&h<k);
    assert(setup_box(&w,l).x<=r.x && setup_box(&w,h).x>=r.x);
    if(i!=l)assert(setup_footer_move(&w,l,1)==i);
    if(i!=h)assert(setup_footer_move(&w,h,-1)==i);
   }
  }
  assert(k==n+1+(p!=0)+(!first));
 }
}
'''
with tempfile.TemporaryDirectory() as tmp:
 t=Path(tmp);(t/'test.c').write_text(source)
 if shutil.which('cl'):cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','test.c']
 else:cmd=['cc','-std=c11','-I',str(root),'test.c','-o','test']
 subprocess.run(cmd,cwd=t,check=True)
 subprocess.run([str(t/('test.exe' if os.name=='nt' else 'test'))],cwd=t,check=True)
pairs={}
for l in (root/'localization_catalog.inc').read_text('utf8').splitlines()[1:]:
 m=re.fullmatch(r'CC_ITEM\(\w+, (\d+), (.*)\)',l)
 if m:pairs[int(m[1])]=json.loads('['+m[2]+']')
def fits_both(ids,width,size,maxlines):
 for id in ids:
  for value in pairs[id]:
   cols=width//(6*size);count=1;used=0
   for word in value.split():
    assert len(word)<=cols,(value,cols)
    if used and used+1+len(word)>cols:count+=1;used=0
    used+=int(bool(used))+len(word)
   assert count<=maxlines,(value,cols,count,maxlines)
fits_both((2019,2033),298,2,2)
fits_both((2020,),161,2,2)
fits_both((2032,),251,2,2)
fits_both(range(2002,2007),625,3,1)
fits_both(range(2007,2012),717,1,2)
fits_both((*range(2015,2019),*range(2025,2029)),478,2,2)
fits_both((2012,1226,1227,2029,2030,2031),695,3,2)
fits_both((2037,2038,2039),794,1,2)
screen=(root/'setup_ui.inc').read_text()
assert 'fit_label(' not in screen and 'font_display_text' not in screen and 'cloud_line(' in screen
assert 'shared_palette_tile' in screen and 'shared_language_tile' in screen
assert 'contains(setup_box(w,i)' in screen
print('Setup layout: all 10 first-run/settings flows, hit targets, footer focus/order and complete ES/EN control labels passed.')

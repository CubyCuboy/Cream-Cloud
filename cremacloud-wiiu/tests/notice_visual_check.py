"""Exercise the native inbox row/hit geometry, supersampled glyphs and localized label widths."""
from pathlib import Path
import json,os,re,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1];ui=(root/'ui.c').read_text('utf8')
def cut(a,b):
 start=ui.index(a);return ui[start:ui.index(b,start)]
code=r'''
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <assert.h>
#include "notice_center.h"
typedef struct {int x,y,w,h;} Rect;
'''+cut('enum { ALERT_VIEWS=','static Rect alert_foot(')+cut('static bool icon_circle(','#define LINE(')+r'''
#include "notice_visual.h"
static bool contains(Rect a,Rect b){return b.x>=a.x&&b.y>=a.y&&b.x+b.w<=a.x+a.w&&b.y+b.h<=a.y+a.h;}
static bool overlap(Rect a,Rect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
int main(void){
 for(unsigned i=0;i<ALERT_VIEWS;++i){
  Rect r=alerts_row(i),buttons[4];
  assert(contains(alerts_panel,r)&&contains(alerts_clip,r));
  for(unsigned j=0;j<4;++j){buttons[j]=alert_btn(r,j);assert(contains(r,buttons[j])&&buttons[j].h>=38&&buttons[j].w>=38);}
  for(unsigned j=0;j<4;++j)for(unsigned k=j+1;k<4;++k)assert(!overlap(buttons[j],buttons[k]));
  for(unsigned j=0;j<4;++j)assert(!overlap(buttons[j],(Rect){r.x+107,r.y+7,369,60}));
  assert(buttons[NC_READ].w-16>=185&&buttons[NC_MENU].w-16>=185);
  unsigned side=notice_symbol_size(NV_BIN);assert(side>=32&&buttons[NC_DELETE].w>=(int)side+10&&buttons[NC_DELETE].h>=(int)side+10);
 }
 uint32_t hash[NV_COUNT]={0};
 for(unsigned k=0;k<NV_COUNT;k++){
  unsigned n=notice_symbol_size(k),ink=0,antialiased=0;
  for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
   unsigned a=notice_coverage(k,x,y);ink+=a==255;antialiased+=a>0&&a<255;
   if(!x||!y||x==n-1||y==n-1)assert(!a);
   hash[k]=(hash[k]^a)*16777619u;
  }
  assert(ink>=9&&antialiased>=15);for(unsigned j=0;j<k;++j)assert(hash[k]!=hash[j]);
 }
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-lm','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
catalog=(root/'localization_catalog.inc').read_text('utf8')
aliases=['CC_TX_NC_READ','CC_TX_NC_UNREAD','CC_TX_NC_OPTIONS'];labels=[]
for name in aliases:
 m=re.search(r'^CC_ITEM\('+name+r', \d+, (.+)\)$',catalog,re.M);assert m;labels.extend(json.loads('['+m[1]+']'))
assert 'Marcar como no leído' in labels and 'Mark as unread' in labels
assert all(6*len(t)<=185 for t in labels) # built-in bitmap fallback
try:
 from PIL import ImageFont
except ImportError:
 ImageFont=None
paths=[Path(os.environ.get('WINDIR','/none'))/'Fonts'/'segoeui.ttf',Path('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf')]
if ImageFont:
 for path in paths:
  if path.is_file():
   face=ImageFont.truetype(str(path),16);width=max(face.getlength(t) for t in labels);assert width<=185,(labels,width)
   print(f'{path.name} 16px: longest bilingual action {width:.1f}px / 185px.')
assert 'notice_cloud||row.kind==NC_DRIVE' in ui and 'row.kind==NC_SEND_FAIL||e->direction==ISSUE_SENT' in ui and 'NV_WARNING' in ui
assert 'draw_font_mode(body_font,left,b.y,w,b.h,enabled?ink:muted,text,false,true)' in ui
print('Notifications: no row/action collisions, distinct read/wait/error masks, full trash bounds, ES/EN fit verified.')

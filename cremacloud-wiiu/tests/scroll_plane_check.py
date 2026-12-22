"""Verify strip rendering is pixel-exact, bounded and not proportional to list size."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
assert 'ir.grabbing!=pointer_presented.grabbing' in ui
assert '&grip_texture[slot]:&pointer_texture[slot]' in ui
assert 'cursor.grabbing?grip_pixel(ix,iy):pointer_tex_pixel(ix,iy)' in ui
assert main.index('ui_scroll_draw_due(')>main.index('ui_scroll_drag(2')
assert main.index('ui_scroll_did_draw(')>main.index('if(dirty)ui_draw(&view);else ui_draw_scroll(&view);')
code=r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include "scroll_plane.h"
#include "wiimote_grip.h"
enum{W=77,H=41,P=93,N=P*H};
static uint32_t ring[W*H],frame[N];
static unsigned paint(int x,int y,int h,int pos){return 1u+(unsigned)(h?x+pos:x)*31u+(unsigned)(h?y:y+pos)*2371u;}
static void run(bool horiz){
 int seq[]={0,4,9,15,14,12,90,460,451,365,361,360,359,360,360,358,0};unsigned savings=0;
 size_t count=sizeof(seq)/sizeof(*seq);
 for(size_t i=0;i<count;++i){int p=seq[i];
    memset(frame,0,sizeof(frame));
    CcStripe edge={0,0,W,H};
    if(i){
        int old=seq[i-1];edge=cc_scroll_exposed(W,H,horiz,old,p);
        CcStripe overlap=cc_scroll_kept(W,H,horiz,old,p);
        cc_scroll_blit(ring,frame,P,W,H,p,horiz,overlap,false);
        assert(edge.w*edge.h+overlap.w*overlap.h==W*H);
        if(abs(p-old)<=3)savings+=(unsigned)(overlap.w*overlap.h);
    }
    for(int y=edge.y;y<edge.y+edge.h;y++)for(int x=edge.x;x<edge.x+edge.w;x++)frame[y*P+x]=paint(x,y,horiz,p);
    cc_scroll_blit(ring,frame,P,W,H,p,horiz,edge,true);
    for(int y=0;y<H;y++){for(int x=0;x<W;x++)assert(frame[y*P+x]==paint(x,y,horiz,p));
        for(int x=W;x<P;x++)assert(frame[y*P+x]==0);}
 }
 assert(savings>6*W*H);
}
int main(void){run(0);run(1);unsigned solid=0,ink=0,edge=0;
 for(unsigned i=0;i<sizeof(cc_grab_mask)/sizeof(*cc_grab_mask);i++){
   unsigned alpha=cc_grab_mask[i]>>8,fill=cc_grab_mask[i]&255;assert(fill<=alpha);
   solid+=alpha==255&&fill>240;ink+=alpha==255&&fill<64;edge+=alpha>0&&alpha<255;
 }
 assert(solid>1200 && ink>150 && edge>120);return 0;}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,encoding='utf8');exe='check.exe' if os.name=='nt' else 'check'
 cc=['cl','/nologo','/std:c11','/O2','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I',str(root),'check.c','-o',exe]
 subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Exact scroll pixels and bounded damage for two axes, reversing, skipping and both grip render paths passed')

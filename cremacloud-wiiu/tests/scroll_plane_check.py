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
assert ui.count('if(cursor.grabbing)grip_metrics(&w,&h,&tx,&ty)')==2
assert '*x=CC_GRAB_PALM_X;*y=CC_GRAB_PALM_Y;return;' in ui
assert 'if(cursor.grabbing)ox=oy=0' not in ui
import hashlib
assert hashlib.sha256((root/'licenses/drmr-generic-grab.png').read_bytes()).hexdigest() == "82c5235665800ab6b1e11d6af28228e530c98dd6f7b3a85e25a3dc581a3baff3"
assert 'cc_grab_rgba+4*(y*CC_GRAB_W+x)' in ui and 'return pointer_art_tint(p,accent);' in ui
assert 'load_private_grip(mount)' in ui and 'wiimote-grab.png' in ui and 'finish_private_hand(&image,3)' in ui
assert not list((root/'content').glob('wiimote-grab*.png'))
assert 'hover_gpu(out);' in ui and 'hover_probe=true' in ui and 'ui_touch(x,y,view)' in ui
assert 'sc_hit=prev_hit;sc_hit_first=prev_first;sc_mapped_base=prev_base;sc_dock_target=prev_target' in ui
assert 'audio_pointer_hover(control_prefs.hover==1);sound_after=' in ui and 'ms-next<period' in ui
assert 'sc_output_px!=sc_pos())return false' in ui
assert 'if(sc_card_copy(r,idx,focused?accent:border,fill)){' in ui
assert 'sc_card_store(r,idx); /* Cache the card without the live favorite marker. */' in ui
assert 'if(favorite)draw_favorite_star(r.x+r.w-28,r.y+10);' in ui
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
 for(unsigned i=0;i<sizeof(cc_grab_rgba);i+=4){
   unsigned alpha=cc_grab_rgba[i+3],red=cc_grab_rgba[i];solid+=alpha==255&&red>235;
   ink+=alpha==255&&red<40;edge+=alpha>0&&alpha<255;
 }
 assert(CC_GRAB_W==37&&CC_GRAB_H==39&&CC_GRAB_PALM_X==11&&CC_GRAB_PALM_Y==6);
 assert(solid>100 && ink>100 && edge>100);return 0;}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,encoding='utf8');exe='check.exe' if os.name=='nt' else 'check'
 cc=['cl','/nologo','/std:c11','/O2','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I',str(root),'check.c','-o',exe]
 subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Exact scroll pixels and bounded damage for two axes, reversing, skipping and both grip render paths passed')

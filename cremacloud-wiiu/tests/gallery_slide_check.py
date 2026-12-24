"""Exercise exact horizontal renderer geometry and rapid visual retargets."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8')
start=u.index('    if(transition_local==6 || transition_local==2){',u.index('static unsigned copy_scene('))
copy=u[start:u.index('    if(transition_local==17)',start)]
# Non-Music copy must forward the exact source/destination to SDL; the separate
# Music renderer test executes the reactive branch itself.
music=(root/'music_visualizer_ui.inc').read_text('utf8')
assert 'return SDL_RenderCopy(out,tex,from,to);' in music
assert 'music_scene_copy(renderer,previous_texture,&src,&dst);' in copy
assert 'gallery_interrupt=gallery_inflight&&((gallery_same&&last_focus!=media_now)||chrome_change)&&redraw' in u
assert 'redraw=ws_repaint(gallery_inflight,gallery_same&&last_focus==media_now,gallery_same,' in u
assert 'gs_freeze_slide(workspace_previous,canvas,WIDTH,from,transition_direction,gallery_presented_elapsed)' in u
assert 'gallery_motion' in u and 'body_moving=cloud_dissolving||body_sliding||gallery_moving' in u
assert 'gallery_painted_mode==view->gallery_pair_mode' in u
assert 'ordinary_photo&&!dual_photo' in u and '!clip_now&&!was_clip_playing' in u
assert '(transition_local==12||transition_local==14)?GS_REVEAL_MS:GS_SLIDE_MS' in u
assert 'gallery_ready&&!gallery_painted_ready' in u
assert 'context_interrupt=context_inflight&&context_changed&&redraw' in u
assert 'kind==2?context_zone:kind==14?(WsRect){0,DOCK_TOP,WIDTH,HEIGHT-DOCK_TOP}:gallery_zone' in u
assert 'context_zone=context_game_changed?context_game_zone:context_actions_zone' in u
assert 'context_game_zone={cp.x+6,cp.y+8,cp.w-12,200}' in u
assert 'context_actions_zone={cr.x-4,cr.y-5,cr.w+8,4*48+2}' in u
assert '(WsRect){compact_drawer?48:viewer_picture.x-6,105,848-(compact_drawer?48:viewer_picture.x-6),265}' in u
assert 'film_chrome?14:film_move?6' in u
assert 'gallery_mini_placeholder(mini,item,media_thumbnail_pending(index))' in u
assert 'pending?gallery_loading_label(item)' in u
source=r"""
#include <assert.h>
#include <stdio.h>
#include "gallery_slide.h"
typedef WsRect SDL_Rect;typedef int SDL_Texture,SDL_Renderer;
static SDL_Texture old_tex=1,new_tex=2;
static SDL_Rect src[3],dst[3];
static int layer[3],copied;
static void SDL_RenderCopy(SDL_Renderer*out,SDL_Texture*t,const SDL_Rect*s,const SDL_Rect*d){
    (void)out;assert(copied<3);layer[copied]=*t;if(s)src[copied]=*s;if(d)dst[copied]=*d;copied++;
}
#define music_scene_copy SDL_RenderCopy
static int transition_local=6,transition_direction;
static WsRect gallery_transition_zone;
static unsigned compose(unsigned elapsed){
    SDL_Renderer *renderer=NULL;SDL_Texture *texture=&new_tex,*previous_texture=&old_tex;copied=0;
"""+copy+r"""
    return 0;
}
enum { W=854,H=480 };
static uint32_t old[W*H],fresh[W*H],third[W*H],base[W*H],expect[W*H];
static uint32_t pos(unsigned id,int x,int y){return (id<<24)|((unsigned)y<<10)|x;}
static void init(void){
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        old[y*W+x]=base[y*W+x]=pos(1,x,y);
        fresh[y*W+x]=pos(2,x,y);third[y*W+x]=pos(3,x,y);
    }
}
static void synth(const uint32_t *a,const uint32_t *b,WsSlideFrame f,WsRect z){
    memcpy(expect,a,sizeof(expect));
    for(int y=z.y;y<z.y+z.h;++y){
        memcpy(expect+y*W+f.old_dst.x,a+y*W+f.old_src.x,(size_t)f.old_dst.w*4);
        memcpy(expect+y*W+f.new_dst.x,b+y*W+f.new_src.x,(size_t)f.new_dst.w*4);
    }
}
int main(void){
    WsRect zones[]={{12,109,830,257},{48,109,794,257},{0,93,854,319},{248,118,235,237},{509,179,261,146}};
    for(unsigned k=0;k<sizeof(zones)/sizeof(zones[0]);++k){
        const WsRect z=zones[k];gallery_transition_zone=z;
        for(int dir=-1;dir<=1;dir+=2){
            transition_direction=dir;int prev=-1;
            for(unsigned ms=0;ms<=GS_SLIDE_MS;++ms){
                WsSlideFrame f=gs_slide_frame(z,dir,ms);
                assert(f.old_dst.w+f.new_dst.w==z.w);
                assert(f.new_dst.w>=prev);prev=f.new_dst.w;
                assert(f.old_src.w==f.old_dst.w&&f.new_src.w==f.new_dst.w);
                assert(f.old_src.h==z.h&&f.new_src.h==z.h);
                assert(f.old_src.x>=z.x&&f.old_src.x+f.old_src.w<=z.x+z.w);
                assert(f.new_src.x>=z.x&&f.new_src.x+f.new_src.w<=z.x+z.w);
                assert(dir>0?f.old_dst.x+f.old_dst.w==f.new_dst.x:f.new_dst.x+f.new_dst.w==f.old_dst.x);
                assert(compose(ms)==(unsigned)(1+(f.old_dst.w>0)+(f.new_dst.w>0)));
                assert(layer[0]==2);
                if(f.old_dst.w){assert(layer[1]==1&&memcmp(&src[1],&f.old_src,sizeof(WsRect))==0&&memcmp(&dst[1],&f.old_dst,sizeof(WsRect))==0);}
                if(f.new_dst.w){int i=1+(f.old_dst.w>0);assert(layer[i]==2&&memcmp(&src[i],&f.new_src,sizeof(WsRect))==0&&memcmp(&dst[i],&f.new_dst,sizeof(WsRect))==0);}
            }
            init();WsSlideFrame f=gs_slide_frame(z,dir,73);
            synth(base,fresh,f,z);gs_freeze_slide(old,fresh,W,z,dir,73);assert(!memcmp(expect,old,sizeof(old)));
            memcpy(base,old,sizeof(base));gs_freeze_slide(old,third,W,z,-dir,0);assert(!memcmp(base,old,sizeof(old)));
            f=gs_slide_frame(z,-dir,108);synth(base,third,f,z);gs_freeze_slide(old,third,W,z,-dir,108);
            assert(!memcmp(expect,old,sizeof(old)));
        }
    }
    transition_local=2;gallery_transition_zone=(WsRect){167,95,673,385};transition_direction=1;assert(compose(90)==3);
    assert(gs_reveal_alpha(0)==255&&gs_reveal_alpha(GS_REVEAL_MS)==0);
    for(unsigned i=1;i<=GS_REVEAL_MS;i++)assert(gs_reveal_alpha(i)<=gs_reveal_alpha(i-1));
    puts("Gallery: native horizontal slices, exact retarget, 150ms ready reveal, video/dual guard.");
}
"""
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'check.c').write_text(source,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)

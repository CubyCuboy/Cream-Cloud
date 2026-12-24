"""Production chrome compositor, alpha-only bands, and exact movie exclusion."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8')
def cut(a,b):
    i=u.index(a)
    return u[i:u.index(b,i+len(a))]
bands=cut('static const WsRect player_chrome_bands[]','static unsigned copy_scene')
paint=cut('    if(transition_local==17){','    if(transition_local==12||transition_local==14){')
assert 'player_chrome_safe&&controls_now!=was_controls' in u
assert 'player_chrome_inflight=transition_start&&transition_local==17' in u
assert 'ws_repaint(player_chrome_inflight,player_chrome_safe&&!player_chrome_change' in u
assert 'player_chrome_change?17:film_chrome?14' in u
assert 'kind==17&&!player_chrome_source(player_chrome_inflight)' in u
assert 'ws_freeze_dissolve(workspace_previous,canvas,WIDTH,player_chrome_bands[i]' in u
assert 'draw_gpu_clip(renderer)' in u and 'draw_gpu_clip(pad_renderer)' in u
# Live video cannot use the reactive material compositor. Its ordinary copy
# fallback is the exact route exercised by this chrome-band regression.
music=(root/'music_visualizer_ui.inc').read_text('utf8')
assert 'if(!s||!(s->model.background_pixels||s->model.panel_pixels))return SDL_RenderCopy(out,tex,from,to);' in music
assert 'if(!clip_view_playing(view) || (!visible&&!fading)' in u
src=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gallery_slide.h"
enum {WIDTH=854,HEIGHT=480,DOCK_TOP=49,SDL_BLENDMODE_BLEND=1};
typedef WsRect SDL_Rect;
typedef int SDL_Renderer,SDL_BlendMode;
typedef unsigned char Uint8;
typedef struct {unsigned id;SDL_BlendMode blend;Uint8 alpha;} SDL_Texture;
static SDL_Texture a={1,0,255},b={2,5,173};
static unsigned transition_local=17;
static unsigned calls;
static SDL_Rect regions[3];static unsigned opacity[3],which[3];
static void SDL_GetTextureBlendMode(SDL_Texture*t,SDL_BlendMode*m){*m=t->blend;}
static void SDL_GetTextureAlphaMod(SDL_Texture*t,Uint8*v){*v=t->alpha;}
static void SDL_SetTextureBlendMode(SDL_Texture*t,SDL_BlendMode m){t->blend=m;}
static void SDL_SetTextureAlphaMod(SDL_Texture*t,Uint8 v){t->alpha=v;}
static void SDL_RenderCopy(SDL_Renderer*out,SDL_Texture*t,const SDL_Rect*src,const SDL_Rect*dst){
  assert(calls<3);
  if(calls==0)assert(!src&&!dst&&t==&a);
  else assert(src&&dst&&!memcmp(src,dst,sizeof(*src))&&t==&b&&t->blend==SDL_BLENDMODE_BLEND);
  regions[calls]=src?*src:(WsRect){0,0,WIDTH,HEIGHT};
  opacity[calls]=t->alpha;which[calls]=t->id;calls++;
}
static void music_scene_copy(SDL_Renderer*out,SDL_Texture*t,const SDL_Rect*src,const SDL_Rect*dst){
  SDL_RenderCopy(out,t,src,dst);
}
"""+bands+r"""
static unsigned composite(unsigned elapsed){
  SDL_Renderer *renderer=NULL;SDL_Texture *texture=&a,*previous_texture=&b;calls=0;
"""+paint+r"""
  return 0;
}
static uint32_t old[WIDTH*HEIGHT],fresh[WIDTH*HEIGHT];
int main(void){
  const WsRect movie={95,99,664,269};
  for(unsigned t=0;t<=GS_REVEAL_MS;t++){
    assert(composite(t)==3&&calls==3&&which[0]==1&&which[1]==2&&which[2]==2);
    for(unsigned i=1;i<=2;i++){
      WsRect r=regions[i];
      assert(r.x==0&&r.w==WIDTH&&r.y>=DOCK_TOP&&r.y+r.h<=HEIGHT);
      assert(r.y+r.h<=movie.y||r.y>=movie.y+movie.h);
      assert(opacity[i]==gs_reveal_alpha(t));
    }
    assert(b.alpha==173&&b.blend==5); /* does not contaminate actual video textures */
  }
  for(unsigned i=0;i<WIDTH*HEIGHT;i++){old[i]=0x151515ff;fresh[i]=0xd0d0d0ff;}
  for(unsigned i=0;i<2;i++)ws_freeze_dissolve(old,fresh,WIDTH,player_chrome_bands[i],gs_reveal_alpha(75));
  for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++){
    unsigned inside=y>=DOCK_TOP&&y<99||y>=369;
    if(inside)assert(old[y*WIDTH+x]!=0x151515ff);
    else assert(old[y*WIDTH+x]==0x151515ff);
  }
  /* Zero-time reversal preserves the exact intermediate chrome; the
     central decoded picture is deliberately never blended. */
  uint32_t before=old[55*WIDTH+15];
  for(unsigned i=0;i<2;i++)ws_freeze_dissolve(old,fresh,WIDTH,player_chrome_bands[i],255);
  assert(before==old[55*WIDTH+15]);
  puts("Fullscreen music/video chrome: exact static bands, native geometry, alpha/retarget, independent decoded picture.");
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(src,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

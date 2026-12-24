"""Exercise real GPU concentration sprite geometry, alpha extraction and frame composition."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1]
s=(r/'concentration_ui.inc').read_text('utf8');u=(r/'ui.c').read_text('utf8')
def cut(a,b):i=s.index(a);return s[i:s.index(b,i+len(a))]
geom=cut('static Rect concentration_center(','static uint32_t concentration_pixel')
flight=cut('static Rect concentration_flight(','static void draw_concentration')
types=cut('enum { FOCUS_AW=','static void focus_gpu_release_output')
alpha=cut('static uint32_t focus_alpha_pixel(','static bool focus_sample_sprite')
sample=cut('static bool focus_sample_sprite(','static uint64_t focus_signature')
copy=cut('static void focus_sprite_copy(','bool ui_concentration_first_painted')
assert 'SDL_UpdateTexture' not in copy and 'concentration_card_image' not in copy
assert 'focus_gpu_build(view)' in u and 'focus_accel=focus_gpu_valid&&focus_gpu_open==opened' in u
assert 'upload_scene_part(NULL,focus_blur_pixels)' in s
assert 'if(view->concentration.target.kind)focus_gpu_draw(renderer,view,now)' in u
assert 'if(view->concentration.target.kind)focus_gpu_draw(pad_renderer,view,now)' in u
src=r"""
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <assert.h>
#include <stdlib.h>
#include "concentration.h"
enum {WIDTH=854,HEIGHT=480};
typedef struct {int x,y,w,h;} Rect;
typedef Rect SDL_Rect;typedef unsigned char Uint8;typedef unsigned SDL_Renderer;
typedef struct {unsigned alpha,id;} SDL_Texture;
typedef struct {CcFocusModal concentration;} UiView;
typedef uint64_t OSTime;
#define OSTicksToMilliseconds(n) (n)
static bool reduce;static int focus_card_w=124,focus_card_h=90;
static uint64_t focus_painted_open;static unsigned focus_painted_ease;
static uint32_t canvas[WIDTH*HEIGHT];static Rect sc_clip={0,0,WIDTH,HEIGHT};
static SDL_Renderer tv=1,pad=2,*renderer=&tv;
static SDL_Texture a={255,1},b={255,2},c={255,3},d={255,4};
static unsigned copies,images,modifications;
static bool ui_notice_reduced_motion(void){return reduce;}
static void SDL_SetTextureAlphaMod(SDL_Texture *t,Uint8 v){t->alpha=v;++modifications;}
static void SDL_RenderCopy(SDL_Renderer *out,SDL_Texture*t,const SDL_Rect*src,const SDL_Rect*dest){
 assert(dest&&dest->w>0&&dest->h>0);++copies;
 if(t==&b||t==&d){assert(!src&&t->alpha==255);++images;}
 else{assert(src&&src->x>=0&&src->y>=0&&src->x+src->w<=1024&&src->y+src->h<=768);}
}
/* Fixture renders one opaque and one half-alpha pixel over the genuine
   black/white sample backgrounds. Not a mocked alpha extraction. */
static void focus_sprite_draw(const CcFocusTarget*t,unsigned id){
 canvas[sc_clip.y*WIDTH+sc_clip.x]=0x123456ff;
 uint32_t under=canvas[sc_clip.y*WIDTH+sc_clip.x+1];
 canvas[sc_clip.y*WIDTH+sc_clip.x+1]=(((under>>24)/2+100)<<24)|((((under>>16)&255)/2+50)<<16)|((((under>>8)&255)/2+25)<<8)|255;
}
"""+geom+flight+types+alpha+sample+copy+r"""
int main(void){
 uint32_t *atlas=calloc(1024*768,4),black[12];
 assert(focus_alpha_pixel(0x000000ff,0xffffffff)==0);
 assert(focus_alpha_pixel(0x123456ff,0x123456ff)==0x123456ff);
 uint32_t half=focus_alpha_pixel(0x643219ff,0xe3b198ff);
 assert((half&255)>=127&&(half&255)<=129);
 CcFocusTarget t={.kind=CC_FOCUS_GAME,.count=9,.identity=1};
 assert(focus_sample_sprite(&t,0,(Rect){17,80,4,3},20,30,atlas,black));
 assert(atlas[30*1024+20]==0x123456ff&&(atlas[30*1024+21]&255)>=127);
 assert(!atlas[31*1024+20]&&sc_clip.x==0&&sc_clip.w==854);
 assert(!focus_sample_sprite(&t,0,(Rect){17,80,4,3},1022,30,atlas,black));
 free(atlas);
 UiView v={.concentration={.target=t,.opened=10,.visual_started=100,.source={200,170,124,90}}};
 focus_gpu_valid=true;focus_gpu_open=10;focus_outputs[0]=(FocusOutput){&tv,&a,&b};focus_outputs[1]=(FocusOutput){&pad,&c,&d};
 for(unsigned i=0;i<18;i++){
   CcFocusRect q=cc_focus_action_rect(9,i/2);focus_sprites[i]=(FocusSprite){{q.x-12,q.y-12,q.w+24,q.h+24},{(int)(i%4)*240,(int)(i/4)*76,240,76}};
 }
 focus_sprites[FOCUS_SHELL]=(FocusSprite){{237,89,380,302},{0,390,380,302}};
 focus_sprites[FOCUS_SHELL_ACTIVE]=(FocusSprite){{237,89,380,302},{380,390,380,302}};
 focus_sprites[FOCUS_HEADING]=(FocusSprite){{239,38,376,63},{0,700,376,63}};
 focus_sprites[FOCUS_CLOSE]=(FocusSprite){{335,402,184,64},{400,700,184,64}};
 focus_gpu_draw(&tv,&v,100);assert(copies==1&&images==1&&focus_painted_ease==0);
 copies=images=0;focus_gpu_draw(&tv,&v,600);
 assert(copies==13&&images==1&&focus_painted_ease==256&&a.alpha==255);
 copies=images=0;focus_gpu_draw(&pad,&v,600);assert(copies==13&&images==1&&c.alpha==255);
 cc_focus_close(&v.concentration,700,-1,false);
 copies=images=0;focus_gpu_draw(&tv,&v,750);assert(copies<=14&&images==1);
 puts("Concentration GPU: real transparent sprite extraction, atlas bounds, same source flight and nine staggered actions on TV/DRC; no per-frame upload.");
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(src,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

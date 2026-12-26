"""Native Music input effects: actual frame strength, per-channel controls and safe rim compositing."""
from pathlib import Path
import os,re,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
a=ui.index('/* Shared actual spectrum frame')
b=ui.index('static unsigned pointer_motion(',a)
actual=ui[a:b]
assert 'music_input_strength(CC_MUSIC_INPUT_POINTER,tick,reduce)' in ui
assert 'music_input_strength(CC_MUSIC_INPUT_TOUCH,tick,reduce)' in ui
assert ui.count('music_input_strength(CC_MUSIC_INPUT_TRAIL,tick,reduce)')>=3
assert 'pointer_trail_batch(out,segments,segment_count,trail_glow' in ui
assert 'hud_round_stroke(out,a->x,a->y,b->x,b->y,trail_glow' in ui
assert 'if(!cursor.visible)return button_draws;' in ui
assert re.search(r'if\s*\(!capture\)\s*\{?\s*music_input_count=0;',ui) and 'music_input_count=0; /* retained moving rows' in ui
assert 'music_input_rim_pixel(x+(int)px,y+(int)py,col[CC_KEY_RIM])' in ui
assert 'music_input_rim_pixel(rect.x+x,rect.y+y,tone)' in ui
src=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include "music_input_fx.h"
typedef uint64_t OSTime;
typedef int SDL_Renderer,SDL_BlendMode;
typedef struct{int x,y,w,h;} SDL_Rect;
typedef struct{bool allowed;} UiView;
enum {WIDTH=30,HEIGHT=20,MATERIAL_MUSICA=5,SDL_BLENDMODE_BLEND};
static unsigned solid_style=5,energy=0,draws,pixels;
static bool capture,sc_frame_only,sc_partial_rows,reduced,stable=true;
static SDL_BlendMode blend;
static uint32_t canvas[WIDTH*HEIGHT],last_color;
static CcMusicPrefs prefs;
const CcMusicPrefs *cc_music_prefs(void){return &prefs;}
static unsigned music_frame_energy(OSTime now){return energy;}
static uint32_t music_frame_tint(OSTime now,unsigned slot){return 0x33aa77ffu+slot*0x100u;}
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned k){uint32_t c=255;for(unsigned s=8;s<=24;s+=8)c|=(((a>>s&255)*(255-k)+(b>>s&255)*k)/255)<<s;return c;}
static bool music_visual_allowed(const UiView *v){return v->allowed&&solid_style==5&&!reduced;}
static bool music_visual_stable(void){return stable;}
static bool ui_notice_reduced_motion(void){return reduced;}
static bool sc_point(int x,int y){return x>=2&&x<WIDTH-2&&y>=2&&y<HEIGHT-2;}
static int SDL_GetRenderDrawBlendMode(SDL_Renderer*out,SDL_BlendMode*p){*p=blend;return 0;}
static int SDL_SetRenderDrawBlendMode(SDL_Renderer*out,SDL_BlendMode n){blend=n;return 0;}
static int SDL_SetRenderDrawColor(SDL_Renderer*out,unsigned r,unsigned g,unsigned b,unsigned a){
    last_color=(r<<24)|(g<<16)|(b<<8)|a;return 0;
}
static int SDL_RenderFillRects(SDL_Renderer*out,const SDL_Rect*r,int n){
    assert(n>0);++draws;
    for(int i=0;i<n;i++){
        assert(r[i].h==1&&r[i].w>0);
        for(int k=0;k<r[i].w;k++){
            assert(canvas[r[i].y*WIDTH+r[i].x+k]==0x227799ffu);
            pixels++;
        }
    }return 0;
}
"""+actual+r"""
int main(void){
    prefs=cc_music_defaults();
    prefs.button_enabled=prefs.pointer_enabled=prefs.touch_enabled=prefs.trail_enabled=1;
    prefs.button_intensity=prefs.pointer_intensity=prefs.touch_intensity=prefs.trail_intensity=50;
    for(unsigned k=0;k<4;k++){
        assert(!cc_music_input_strength(&prefs,k,5,false,0));
        assert(!cc_music_input_strength(&prefs,k,4,false,100));
        assert(!cc_music_input_strength(&prefs,k,5,true,100));
        assert(cc_music_input_strength(&prefs,k,5,false,80)==40);
        assert(cc_music_input_strength(&prefs,k,5,false,500)==50);
    }
    prefs.pointer_enabled=0;prefs.touch_intensity=0;
    assert(!cc_music_input_strength(&prefs,CC_MUSIC_INPUT_POINTER,5,false,100));
    assert(!cc_music_input_strength(&prefs,CC_MUSIC_INPUT_TOUCH,5,false,100));
    assert(cc_music_input_strength(&prefs,CC_MUSIC_INPUT_TRAIL,5,false,100)==50);
    assert(cc_music_input_strength(&prefs,CC_MUSIC_INPUT_BUTTON,5,false,100)==50);
    assert(!cc_music_input_alpha(0,100)&&cc_music_input_alpha(100,0)==100&&cc_music_input_alpha(100,100)>100);
    UiView v={true};SDL_Renderer out=0;
    for(int x=4;x<12;x++){canvas[8*WIDTH+x]=0x227799ffu;music_input_rim_pixel(x,8,0x227799ffu);}
    assert(music_input_count==1&&music_input_rims[0].r.w==8);
    /* An overlapping card/label changed one pixel after the original rim. */
    canvas[8*WIDTH+8]=0x556688ff;
    assert(!music_input_buttons(&out,&v,100)&&!draws);
    energy=80;assert(music_input_buttons(&out,&v,100)==1&&draws==1&&pixels==7);
    assert((last_color&255)==60&&blend==0);
    prefs.button_enabled=0;assert(!music_input_buttons(&out,&v,101));
    prefs.button_enabled=1;reduced=true;assert(!music_input_buttons(&out,&v,102));
    reduced=false;stable=false;assert(!music_input_buttons(&out,&v,103));
    stable=true;v.allowed=false;assert(!music_input_buttons(&out,&v,104));
    capture=true;music_input_rim_pixel(7,8,0x227799ffu);assert(music_input_count==1);
    capture=false;sc_frame_only=true;music_input_rim_pixel(7,8,0x227799ffu);assert(music_input_count==1);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(src,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Music input: actual sample strength, independent switches/intensities, silence/reduced gates, bounded single rim batch with overlap revalidation.")

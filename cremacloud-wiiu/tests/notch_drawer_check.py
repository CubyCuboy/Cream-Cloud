"""Exercise the real drawer compositor and the real input wiring shared by both notches."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1];u=(r/'ui.c').read_text('utf8');m=(r/'main.c').read_text('utf8')
def part(a,b):i=u.index(a);return u[i:u.index(b,i+len(a))]
preview=m[m.index('/* Dedicated preview consumes every interaction'):m.index('int rail=ui_workspace_section')]
assert 'hit==UI_NOTCH_DEMO_PLAY || (buttons&VPAD_BUTTON_MINUS)' in preview
assert 'view.notch_preview_level && (hit==UI_DOCK_DETAILS || (buttons&VPAD_BUTTON_ZR))' in preview
assert 'view.notch_preview_level=view.notch_preview_level==2?1:2' in preview
assert 'if(detail && peers && (hit==UI_ALL || (buttons&VPAD_BUTTON_Y)))' in preview
assert 'demo_drop_all_open();' in preview
real=m[m.index('if ((buttons & VPAD_BUTTON_MINUS)'):m.index('if(view.resting && !view.queue_open')]
assert 'hit = UI_QUEUE;' in real and 'view.queue_open = !view.queue_open;' in real
assert 'view.dock_details = false;' in real
assert 'if(n && !view.dock_close_confirm && !view.queue_detail && ui_dock_allows_expansion() && (hit==UI_DOCK_DETAILS || (buttons&VPAD_BUTTON_ZR)))' in m
header=part('static void draw_notch_controls(const UiView *view)\n{','static void draw_queue_detail')
assert 'draw_pad_button(cx-pad_width(PAD_MINUS)/2,cy-14,PAD_MINUS' in header
assert 'PAD_ZR' not in header
assert 'if(level==2 && contains(dock_link_button(DOCK_SESSION_CLOSE),x,y))' in u
assert 'if(ui_dock_link_action(view,DOCK_SESSION_CLOSE)!=UI_NONE)shortcut_state_id' in u
# Both outputs now route through the common material compositor; verify the
# exact same post-upload visual timestamp is supplied to the actual drawer.
assert u.index('scroll_upload_us=(unsigned)OSTicksToMicroseconds(OSGetSystemTime()-upload_begin)')<u.index('if(notch_restart && gpu_notch_started)gpu_notch_started=notch_present')<u.index('unsigned draws=music_scene_or_default(renderer,texture,previous_texture,view,scene_now,notch_present,start)')
assert 'gpu_notch_pending_redraw|=redraw;redraw=false;' in u
route=part('static unsigned music_scene_or_default(', 'static void gpu_frame(')
assert 'gpu_notch_started?composite_notch(out,scene,prior,notch_now)' in route
assert 'music_scene_or_default(pad_renderer,pad_texture,pad_previous,view,scene_now,notch_present,start)' in u
assert 'music_scene_or_default(renderer,texture,previous_texture,view,scene_now,notch_present,start)' in u
# Non-Music copies preserve the original SDL rectangle path under test.
assert 'if(!s||!(s->model.background_pixels||s->model.panel_pixels))return SDL_RenderCopy(out,tex,from,to);' in (r/'music_visualizer_ui.inc').read_text('utf8')
code=r"""
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stddef.h>
#include <math.h>
typedef struct{int x,y,w,h;}SDL_Rect;
typedef SDL_Rect Rect;
typedef struct{float x,y;} SDL_FPoint;
typedef int SDL_Renderer,SDL_BlendMode;
typedef uint8_t Uint8;
typedef struct{Uint8 r,g,b,a;}SDL_Color;
typedef struct{SDL_FPoint position;SDL_Color color;SDL_FPoint tex_coord;}SDL_Vertex;
typedef uint64_t OSTime;
typedef struct{int blend;Uint8 alpha;}SDL_Texture;
enum {WIDTH=854,HEIGHT=480,DOCK_TOP=49,DRAWER_GRIP_W=46,SDL_BLENDMODE_NONE=0,SDL_BLENDMODE_BLEND=1};
static int gpu_notch_goal,gpu_notch_from,gpu_notch_back_extent;
static OSTime gpu_notch_started,gpu_dock_exit_started;
static bool compact_drawer=true;
enum{MATERIAL_ENAMEL=2};static unsigned solid_style;
static unsigned shape_draws;static int drawn_bottom,renderer_blend=3;
static uint32_t notch_face_tone(bool retro){return retro?0x304030ff:0xf2e7d7ff;}
static uint32_t notch_rim_tone(bool retro){return retro?0x102a20ff:0x697a6aff;}
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned n){
    uint32_t c=255;for(unsigned sh=8;sh<=24;sh+=8)c|=(((((a>>sh)&255)*(255-n)+((b>>sh)&255)*n)+127)/255)<<sh;return c;
}
static void SDL_GetRenderDrawBlendMode(SDL_Renderer*r,SDL_BlendMode*b){*b=renderer_blend;}
static void SDL_SetRenderDrawBlendMode(SDL_Renderer*r,SDL_BlendMode b){renderer_blend=b;}
static void SDL_SetRenderDrawColor(SDL_Renderer*r,Uint8 a,Uint8 b,Uint8 c,Uint8 d){}
static void SDL_RenderFillRects(SDL_Renderer*r,const SDL_Rect *p,unsigned n){
    ++shape_draws;for(unsigned i=0;i<n;i++){
        assert(p[i].x>=20&&p[i].x+p[i].w<=WIDTH-20&&p[i].y>=DOCK_TOP&&p[i].y+p[i].h<=HEIGHT);
        if(p[i].y+p[i].h>drawn_bottom)drawn_bottom=p[i].y+p[i].h;
    }
}
static int SDL_RenderGeometry(SDL_Renderer*r,SDL_Texture*t,SDL_Vertex*v,unsigned n,int*idx,unsigned k){
    ++shape_draws;assert(!t&&n>0&&k>0);
    for(unsigned i=0;i<n;i++){assert(v[i].position.x>=20&&v[i].position.x<=WIDTH-20&&v[i].position.y>=DOCK_TOP&&v[i].position.y<=HEIGHT);if(v[i].position.y>drawn_bottom)drawn_bottom=(int)v[i].position.y;}
    for(unsigned i=0;i<k;i++)assert(idx[i]>=0&&(unsigned)idx[i]<n);
    return 0;
}
static void SDL_RenderDrawPoint(SDL_Renderer*r,int x,int y){assert(0); /* geometry stub succeeds */}
#define OSTicksToMilliseconds(t) (t)
static SDL_Rect last_src,last_dst;static SDL_Texture *last_texture;static unsigned copies;
static void SDL_RenderCopy(SDL_Renderer *r,SDL_Texture*t,const SDL_Rect*s,const SDL_Rect*d){
    copies++;last_texture=t;if(s){assert(d&&s->w>0&&s->h>0&&d->w>0&&d->h>0);
      assert(s->x>=0&&s->y>=0&&s->x+s->w<=WIDTH&&s->y+s->h<=HEIGHT);
      assert(d->x>=0&&d->y>=0&&d->x+d->w<=WIDTH&&d->y+d->h<=HEIGHT);
      last_src=*s;last_dst=*d;
    }
}
static int music_scene_copy(SDL_Renderer *r,SDL_Texture*t,const SDL_Rect*s,const SDL_Rect*d){SDL_RenderCopy(r,t,s,d);return 0;}
static void SDL_GetTextureBlendMode(SDL_Texture*t,SDL_BlendMode*b){*b=t->blend;}
static void SDL_GetTextureAlphaMod(SDL_Texture*t,Uint8*a){*a=t->alpha;}
static void SDL_SetTextureBlendMode(SDL_Texture*t,SDL_BlendMode b){t->blend=b;}
static void SDL_SetTextureAlphaMod(SDL_Texture*t,Uint8 a){t->alpha=a;}
""" + part('enum { NOTCH_MOTION_MS=', '\nstatic OSTime notch_motion_started') + part('static int notch_height_at(', 'static int notch_morph_height(') + part('enum { NOTCH_EDGE_HEIGHT=', 'static uint32_t notch_under_pixel') + part('typedef struct {int lo,hi;NotchCoverage edge[24];} NotchRow;','static uint32_t notch_face_tone(') + part('static unsigned notch_short_gpu(', '/* The Wii U SDL') + r"""
int main(void){
    SDL_Renderer r=0;SDL_Texture front={3,197},back={4,239};
    const int small=198,large=416;assert(NOTCH_MOTION_MS>=220&&NOTCH_MOTION_MS<=300);
    for(int close=0;close<2;++close){
        gpu_notch_from=close?large:small;gpu_notch_goal=close?small:large;gpu_notch_back_extent=gpu_notch_from;gpu_notch_started=1000;
        int prior=gpu_notch_from;unsigned distinct=0;
        for(unsigned ms=16;ms<NOTCH_MOTION_MS;ms+=16){
            int h=notch_height_at(gpu_notch_from,gpu_notch_goal,ms);
            assert(close?h<=prior:h>=prior);if(h!=prior)distinct++;
            prior=h;copies=0;
            composite_notch(&r,&front,&back,gpu_notch_started+ms);
            assert(back.blend==4&&back.alpha==239);
            if(h!=gpu_notch_back_extent && h!=gpu_notch_goal){
                assert(last_texture==(close?&back:&front));
                assert(last_dst.y+last_dst.h==DOCK_TOP+h && last_dst.h==48);
                assert(last_src.y+last_src.h==DOCK_TOP+(close?large:large));
            }
        }
        assert(distinct>=12);
        assert(notch_height_at(gpu_notch_from,gpu_notch_goal,NOTCH_MOTION_MS)==gpu_notch_goal);
    }
    /* Reverse while moving: use the old detailed endpoint as footer source,
       not an arbitrary crop at the halfway height. */
    gpu_notch_from=305;gpu_notch_goal=small;gpu_notch_back_extent=large;
    composite_notch(&r,&front,&back,gpu_notch_started+80);
    assert(last_src.y+last_src.h==DOCK_TOP+large);
    assert(last_dst.y+last_dst.h<DOCK_TOP+305);
    /* Short entrance/exit must execute the actual silhouette, not paint
       a cropped full-width slab. Both materials finish at precisely h. */
    for(solid_style=0;solid_style<3;solid_style++)for(int close=0;close<2;close++){
        gpu_notch_from=close?small:0;gpu_notch_goal=close?0:small;gpu_notch_back_extent=gpu_notch_from;
        unsigned short_frames=0;
        for(unsigned ms=1;ms<NOTCH_MOTION_MS;ms++){
            int h=notch_height_at(gpu_notch_from,gpu_notch_goal,ms);
            if(h<=0||h>=48)continue;
            shape_draws=0;drawn_bottom=0;
            composite_notch(&r,&front,&back,gpu_notch_started+ms);
            assert(shape_draws>0&&drawn_bottom==DOCK_TOP+h&&renderer_blend==3);
            assert(last_texture==(close?&front:&back)&&last_dst.y==DOCK_TOP&&last_dst.h==h);
            assert(back.blend==4&&back.alpha==239);++short_frames;
        }
        assert(short_frames>0);
    }
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-lm','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print("Minus opens the real and simulated notch; ZR drawer renders distinct intermediate heights in both directions, including reversal and exact footer source. Sample close-all wiring verified.")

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
assert u.index('scroll_upload_us=(unsigned)OSTicksToMicroseconds(OSGetSystemTime()-upload_begin)')<u.index('if(notch_restart && gpu_notch_started)gpu_notch_started=notch_present')<u.index('unsigned draws = gpu_notch_started ? composite_notch')
assert 'gpu_notch_pending_redraw|=redraw;redraw=false;' in u
assert 'composite_notch(pad_renderer,pad_texture,pad_previous,notch_present)' in u
assert 'composite_notch(renderer,texture,previous_texture,notch_present)' in u
code=r"""
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stddef.h>
typedef struct{int x,y,w,h;}SDL_Rect;
typedef int SDL_Renderer,SDL_BlendMode;
typedef uint8_t Uint8;
typedef uint64_t OSTime;
typedef struct{int blend;Uint8 alpha;}SDL_Texture;
enum {WIDTH=854,HEIGHT=480,DOCK_TOP=49,DRAWER_GRIP_W=46,SDL_BLENDMODE_NONE=0,SDL_BLENDMODE_BLEND=1};
static int gpu_notch_goal,gpu_notch_from,gpu_notch_back_extent;
static OSTime gpu_notch_started,gpu_dock_exit_started;
static bool compact_drawer=true;
#define OSTicksToMilliseconds(t) (t)
static SDL_Rect last_src,last_dst;static SDL_Texture *last_texture;static unsigned copies;
static void SDL_RenderCopy(SDL_Renderer *r,SDL_Texture*t,const SDL_Rect*s,const SDL_Rect*d){
    copies++;last_texture=t;if(s){assert(d&&s->w>0&&s->h>0&&d->w>0&&d->h>0);
      assert(s->x>=0&&s->y>=0&&s->x+s->w<=WIDTH&&s->y+s->h<=HEIGHT);
      assert(d->x>=0&&d->y>=0&&d->x+d->w<=WIDTH&&d->y+d->h<=HEIGHT);
      last_src=*s;last_dst=*d;
    }
}
static void SDL_GetTextureBlendMode(SDL_Texture*t,SDL_BlendMode*b){*b=t->blend;}
static void SDL_GetTextureAlphaMod(SDL_Texture*t,Uint8*a){*a=t->alpha;}
static void SDL_SetTextureBlendMode(SDL_Texture*t,SDL_BlendMode b){t->blend=b;}
static void SDL_SetTextureAlphaMod(SDL_Texture*t,Uint8 a){t->alpha=a;}
""" + part('enum { NOTCH_MOTION_MS=', '\nstatic OSTime notch_motion_started') + part('static int notch_height_at(', 'static int notch_morph_height(') + part('static unsigned composite_notch(', '/* The Wii U SDL') + r"""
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
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print("Minus opens the real and simulated notch; ZR drawer renders distinct intermediate heights in both directions, including reversal and exact footer source. Sample close-all wiring verified.")

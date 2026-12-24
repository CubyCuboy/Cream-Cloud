"""Ensure the native GX2 pointer submits two bounded batches and a safe fallback."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
a=ui.index('typedef struct { int ax,ay,bx,by; unsigned alpha; } PointerTrailSegment;')
b=ui.index('/* Shared actual spectrum frame',a)
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
typedef uint8_t Uint8;
typedef struct {float x,y;} SDL_FPoint;
typedef struct {Uint8 r,g,b,a;} SDL_Color;
typedef struct {SDL_FPoint position;SDL_Color color;SDL_FPoint tex_coord;} SDL_Vertex;
typedef struct {int id;} SDL_Renderer;
typedef struct {int id;} SDL_Texture;
enum {WII_FX_TRAIL=8};
static SDL_Renderer tv,pad,*pad_renderer=&pad;
static SDL_Texture strip={2},cap={1};
static unsigned batches,strokes;static bool fail;
static SDL_Texture *hud_fx_mask(SDL_Renderer *out,unsigned kind){assert(out);return kind==2?&strip:&cap;}
static void hud_fx_color(SDL_Texture *t,uint32_t c,unsigned a){assert(t&&c==0xffffffffu&&a==255);}
static unsigned hud_round_stroke(SDL_Renderer *out,int ax,int ay,int bx,int by,uint32_t c,unsigned a,int r){
    assert(out&&c==0x123456ffu&&a&&r==5);++strokes;return 3;
}
static int SDL_RenderGeometry(SDL_Renderer *out,SDL_Texture *t,const SDL_Vertex *v,int n,const int *indices,int ni){
    assert(out&&t&&n>0&&ni==n*6/4);++batches;
    assert(n<=(t->id==2?32:8)); /* exactly two caps for a contiguous trail */
    for(int i=0;i<ni;++i)assert(indices[i]>=0&&indices[i]<n);
    for(int i=0;i<n;++i)assert(v[i].color.r==0x12&&v[i].color.g==0x34&&v[i].color.b==0x56&&v[i].color.a>0);
    if(t->id==2){
        assert(v[0].position.x==10 && v[0].position.y>10 && v[0].position.y<15);
        assert(v[0].color.a<v[1].color.a);
        for(int i=4;i<n;i+=4){
            assert(fabsf(v[i-3].position.x-v[i].position.x)<0.001f);
            assert(fabsf(v[i-3].position.y-v[i].position.y)<0.001f);
            assert(v[i-3].color.a==v[i].color.a);
            assert(fabsf(v[i-2].position.y-v[i+3].position.y)<0.001f);
        }
    }
    return fail?-1:0;
}
"""+ui[a:b]+r"""
int main(void){
    PointerTrailSegment s[8];
    for(unsigned i=0;i<8;++i)s[i]=(PointerTrailSegment){10+(int)i*4,10,14+(int)i*4,10,200-i};
    assert(pointer_trail_batch(&tv,s,8,0x123456ffu,5)==2);
    assert(batches==2&&strokes==0);
    assert(pointer_trail_batch(&pad,s,8,0x123456ffu,5)==2);
    assert(batches==4&&strokes==0);
    fail=true;assert(pointer_trail_batch(&tv,s,8,0x123456ffu,5)==24);
    assert(batches==5&&strokes==8);
    fail=false;assert(pointer_trail_batch(&tv,s,8,0x123456ffu,5)==24);
    assert(batches==5&&strokes==16);
    assert(pointer_trail_batch(&pad,s,8,0x123456ffu,5)==2);
    assert(batches==7&&strokes==16);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(code,encoding="utf8")
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Wiimote tapered, continuous trail: one connected ribbon, only terminal caps, two batches and per-output fallback.')

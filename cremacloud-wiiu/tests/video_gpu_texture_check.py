"""Exercise the exact GPU clip texture policy using a deterministic SDL fixture."""
from pathlib import Path
import os,shutil,subprocess,tempfile

base=Path(__file__).resolve().parents[1]
source=(base/'ui.c').read_text(encoding='utf8')
def cut(a,b):
 i=source.index(a)
 return source[i:source.index(b,i)]
decl=cut('typedef struct {\n    SDL_Texture *texture[2];','static Rect gpu_clip_picture;')
drawing=cut('static SDL_Texture *clip_texture(SDL_Renderer *out,unsigned width,unsigned height)','static unsigned draw_lan_close_exit(')+cut('static bool clip_update(SDL_Renderer *out,ClipGpuSurface *surface,unsigned w,unsigned h,unsigned revision)','static unsigned draw_gpu_clip_progress(')
assert 'clip_pacer_due(&gpu_clip_pacer' in source
assert 'video_note_present(video_frame_revision())' in source
assert 'SDL_UpdateYUVTexture' not in drawing
assert 'SDL_PIXELFORMAT_ARGB1555' not in drawing
assert 'video_frame_native' not in drawing
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
typedef uint32_t Uint32;
typedef struct {unsigned slot;} SDL_Renderer;
typedef struct {unsigned id;Uint32 format;unsigned width,height;} SDL_Texture;
typedef struct {int x,y,w,h;} Rect;
typedef Rect SDL_Rect;
enum {SDL_PIXELFORMAT_RGBA8888=0x16462004,SDL_TEXTUREACCESS_STREAMING=1,SDL_BLENDMODE_NONE=0,
      SDL_ScaleModeLinear=1,VIDEO_FRAME_MAX_W=640,VIDEO_FRAME_MAX_H=360};
static unsigned creates,updates,renders,rgba_reads,revision=1,last_render;
static unsigned fw=320,fh=180;static unsigned fail_updates;
static SDL_Texture *last_upload;
static Rect gpu_clip_picture={0,0,854,480};static bool gpu_clip_failed,gpu_clip_repaint;
static SDL_Renderer tv={0},pad={1},*pad_renderer=&pad;
static uint32_t rgba_pixels[640*360];
typedef uint64_t OSTime;
static OSTime OSGetSystemTime(void){return 12;}
static OSTime OSTicksToMicroseconds(OSTime dt){return dt;}
static void video_note_upload(unsigned us){(void)us;}
static unsigned clip_upload_width(unsigned w){return (w+63u)&~63u;}
static SDL_Texture *SDL_CreateTexture(SDL_Renderer *out,Uint32 fmt,int access,int w,int h){
    (void)out;assert(access==1 && w==(int)clip_upload_width(fw) && h==(int)fh && fmt==SDL_PIXELFORMAT_RGBA8888);
    SDL_Texture *t=malloc(sizeof(*t));assert(t);*t=(SDL_Texture){++creates,fmt,(unsigned)w,(unsigned)h};return t;
}
static void SDL_DestroyTexture(SDL_Texture *t){free(t);}
static int SDL_SetTextureBlendMode(SDL_Texture *t,int mode){assert(t&&mode==0);return 0;}
static int SDL_SetTextureScaleMode(SDL_Texture *t,int mode){assert(t&&mode==1);return 0;}
static bool video_frame_dimensions(unsigned *w,unsigned *h){*w=fw;*h=fh;return fw&&fh;}
static const uint32_t *video_frame_upload(unsigned *w,unsigned *h,unsigned *stride){video_frame_dimensions(w,h);*stride=clip_upload_width(fw);++rgba_reads;return rgba_pixels;}
static unsigned video_frame_revision(void){return revision;}
static int SDL_UpdateTexture(SDL_Texture *t,const SDL_Rect *src,const void *pixels,int pitch){
    assert(t&&!src&&t->width==clip_upload_width(fw)&&t->height==fh);
    assert(t->format==SDL_PIXELFORMAT_RGBA8888 && pixels==rgba_pixels && pitch==(int)(clip_upload_width(fw)*4));
    if(fail_updates){--fail_updates;return -1;}
    ++updates;last_upload=t;return 0;
}
static Rect gallery_fit(Rect area,unsigned w,unsigned h){assert(w&&h);return area;}
static int SDL_RenderCopy(SDL_Renderer *out,SDL_Texture *texture,const SDL_Rect *src,const SDL_Rect *dst){
    (void)out;assert(texture&&src->w==(int)fw&&src->h==(int)fh&&dst->w==854);
    ++renders;last_render=texture->id;return 0;
}
"""+decl+drawing+r"""
int main(void){
    assert(draw_gpu_clip(&tv)==1);unsigned first=last_render;
    assert(creates==1&&updates==1&&rgba_reads==1);
    assert(draw_gpu_clip(&tv)==1&&last_render==first&&updates==1);
    ++revision;assert(draw_gpu_clip(&tv)==1&&last_render!=first);
    assert(creates==2&&updates==2&&rgba_reads==2);
    fw=288;fh=162;++revision;
    assert(draw_gpu_clip(&tv)==1&&last_render!=first&&creates==3&&updates==3);
    assert(draw_gpu_clip(&pad)==1&&rgba_reads==4&&updates==4);
    unsigned before=creates;
    fail_updates=1;++revision;assert(draw_gpu_clip(&tv)==1);
    assert(rgba_reads==6&&creates==before+2&&!gpu_clip_failed);
    fail_updates=2;++revision;assert(draw_gpu_clip(&tv)==0&&gpu_clip_failed);
    for(unsigned i=0;i<2;++i)clip_texture_reset(&clip_surface[i]);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp);(path/'check.c').write_text(fixture,encoding='ascii')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe]
    subprocess.run(cmd,cwd=path,check=True)
    subprocess.run([str(path/exe)],cwd=path,check=True)
print("GPU clip safe RGBA8888, texture reuse, revision, crop, upload failure handling passed.")

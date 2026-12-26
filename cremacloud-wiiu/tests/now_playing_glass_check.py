"""Rasterize the real Now Playing detached tile in day/night glass material."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text("utf8");np=(root/"now_playing_ui.inc").read_text("utf8")
def part(src,a,b):
 i=src.index(a);return src[i:src.index(b,i)]
src=r"""
#include "now_playing_state.h"
#include "appearance_theme.h"
#include "album_raster.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define WIDTH 854
#define HEIGHT 480
#define CAPTURE_STRIDE (WIDTH*3)
typedef struct {int x,y,w,h;} Rect;
typedef struct {unsigned count;} CcContentClip;
typedef struct {NowPlayingState now_music;bool gamepad_control,wiimote_control;} UiView;
static CcContentClip content_clip;
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static uint32_t canvas[WIDTH*HEIGHT],np_tile[NP_W*NP_H],np_backup[NP_W*NP_H],np_blur_h[NP_W*NP_H],np_blur[NP_W*NP_H];
static uint8_t *capture;
static unsigned solid_style,appearance_rev,current_pattern,np_tile_generation,np_tile_rev,np_tile_appearance,np_tile_art_rev,np_tile_aw,np_tile_ah,np_blur_revision,np_blur_appearance;
static uint64_t np_blur_since;static bool dark_mode,np_tile_ready,np_tile_hint;
static const uint32_t *np_tile_art;
static uint32_t cream,accent,border,beige,ink,muted;

static unsigned shadows,cards,current_glass_transparency;
static bool material_shadow_skip;
static bool cc_content_span(CcContentClip *c,int y,int *a,int *b){(void)c;(void)y;return *a<*b;}
static void horizontal(int x,int y,int w,uint32_t color){
 assert(y>=0&&y<HEIGHT);if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h)return;
 for(int i=x;i<x+w;++i)if(i>=sc_clip.x&&i<sc_clip.x+sc_clip.w)canvas[y*WIDTH+i]=color;
}
static void surface_shadow(Rect p,uint32_t fill){(void)p;(void)fill;++shadows;canvas[0]=0x000000ff;}
/* Deliberately permit the footer child to draw into a corner; the real
   final toast alpha mask must clip it, independent of child's style. */
static void material_footer_pattern(Rect p,unsigned pat,uint32_t tone){(void)pat;canvas[(p.y+p.h-1)*WIDTH+p.x]=tone;}
static void card(Rect p,uint32_t edge,uint32_t fill){(void)edge;++cards;if(solid_style==MATERIAL_LIQUID_GLASS){assert(material_shadow_skip);assert(canvas[p.y*WIDTH+p.x]&&canvas[(p.y+p.h-1)*WIDTH+p.x]);}for(int y=p.y;y<p.y+p.h;++y)horizontal(p.x,y,p.w,fill);}
static void pill(Rect r,int radius,uint32_t fill){(void)radius;for(int y=r.y;y<r.y+r.h;++y)horizontal(r.x,y,r.w,fill);}
static void album_blit(Rect r,const uint32_t *p,unsigned w,unsigned h){
 for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)
   horizontal(r.x+(r.w-(int)w)/2+x,r.y+(r.h-(int)h)/2+y,1,p[(size_t)y*w+x]);
}
const char *cc_text(CcTextId i){(void)i;return "Ahora suena";}
static void fit_label(int x,int y,int w,int font,uint32_t color,const char *text){(void)text;(void)font;horizontal(x,y,w,color);}
static uint32_t art[68*68];
static bool art_pending,art_missing;
static bool audio_music_art_pending(void){return art_pending;}
static const uint32_t *audio_music_art_toast(unsigned *w,unsigned *h){
 if(art_pending||art_missing){*w=*h=0;return NULL;}
 *w=*h=68;return art;
}
static const char *audio_music_title(void){return "Track";}
static const char *audio_music_artist(void){return "Artist";}
"""+part(ui,"static unsigned pill_coverage(","static void pill_span_except(")+part(ui,"static int material_radius(Rect r,unsigned material,bool control)\n{","static int rounded_opaque_inset(")+part(ui,"static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{","static uint32_t theme_fill(")+part(ui,"static uint32_t over_text(","static void font_display_text(")+part(np,"static uint32_t np_pixel(","static void np_draw_overlay(")+r"""
int main(void){
 for(unsigned i=0;i<68*68;++i)art[i]=0xd53f74ff;
 UiView v={0};v.now_music.revision=7;v.now_music.since=100;
 const Rect tile={0,0,NP_W,NP_H};
 assert(material_radius(tile,MATERIAL_AERO,false)==20);
 assert(material_radius(tile,MATERIAL_LIQUID_GLASS,false)==28);
 assert(material_radius((Rect){0,0,18,12},MATERIAL_LIQUID_GLASS,false)==6);
 for(unsigned i=0;i<NP_W*NP_H;++i)np_tile[i]=0x123456ff;
 np_glass_tile_alpha(np_tile,NP_W,NP_H,material_radius(tile,MATERIAL_LIQUID_GLASS,false));
 assert(np_tile[0]==0&&np_tile[NP_W-1]==0&&np_tile[NP_W*NP_H-1]==0);
 assert(np_tile[NP_W/2]==0x123456ff);
 const unsigned cov20=pill_coverage(28,20,0);assert(np_tile[20]==(cov20?(0x12345600u|((cov20*255u+8u)/16u)):0u));
 solid_style=MATERIAL_AERO;
 for(unsigned mode=0;mode<2;++mode){
   dark_mode=mode;cream=mode?0x493a52ff:0xead6c8ff;accent=mode?0xc4aedbff:0x866040ff;
   border=mode?0x8c799dff:0xbfa092ff;beige=mode?0x695676ff:0xf2e5ddff;ink=0xffffffffu;muted=ink;
   for(unsigned i=0;i<WIDTH*HEIGHT;++i)canvas[i]=mode?0x324052ff:0x9dc6deff;
   ++appearance_rev;np_cache_toast(&v);
   assert(!shadows&&!cards);
   assert(np_tile[0]==0&&np_tile[NP_W-1]==0&&np_tile[(NP_H-1)*NP_W]==0&&np_tile[NP_W*NP_H-1]==0);
   const int radius=material_radius((Rect){0,0,NP_W,NP_H},MATERIAL_AERO,false);
   unsigned partial=0;
   FILE *f=fopen(mode?"night.ppm":"day.ppm","wb");assert(f);fprintf(f,"P6\n%d %d\n255\n",NP_W,NP_H);
   for(int y=0;y<NP_H;++y)for(int x=0;x<NP_W;++x){
     int ex=x<NP_W-1-x?x:NP_W-1-x,ey=y<NP_H-1-y?y:NP_H-1-y;
     unsigned cov=ex<radius&&ey<radius?pill_coverage(radius,ex,ey):16;
     uint32_t px=np_tile[y*NP_W+x];unsigned a=px&255;
     assert(a==(cov*255+8)/16);
     if(cov>0&&cov<16){++partial;assert((px>>24)>20);}
     uint32_t result=album_on(px,mode?0x324052ff:0x9dc6deff);
     if(!cov)assert(result==(mode?0x324052ff:0x9dc6deff));
     unsigned char rgb[]={result>>24,result>>16,result>>8};assert(fwrite(rgb,1,3,f)==3);
   }
   fclose(f);assert(partial>20);assert(np_tile[45*NP_W+44]==0xd53f74ff);
   // Tile building must not modify the caller's original backdrop.
   assert(canvas[0]==(mode?0x324052ff:0x9dc6deff));
 }
 // A legitimate asynchronous art request reserves the normal cover slot,
 // but the cached base must not bake the no-art icon under the live dots.
 const unsigned old_generation=np_tile_generation;
 art_pending=true;++v.now_music.art_revision;np_cache_toast(&v);
 assert(np_tile_generation!=old_generation);
 assert(np_tile[45*NP_W+44]==beige);
 for(int y=11;y<79;++y)for(int x=10;x<78;++x)assert(np_tile[y*NP_W+x]==beige);
 const unsigned pending_generation=np_tile_generation;
 np_cache_toast(&v);assert(np_tile_generation==pending_generation);
 // Completed request with no cover must replace the empty pending base,
 // even though the cover pointer is NULL in both states.
 art_pending=false;art_missing=true;++v.now_music.art_revision;np_cache_toast(&v);
 assert(np_tile_generation!=pending_generation&&np_tile[45*NP_W+44]==accent);
 // Authentic artwork wins over the fallback once available.
 art_missing=false;++v.now_music.art_revision;np_cache_toast(&v);
 assert(np_tile[45*NP_W+44]==0xd53f74ff);
 // Liquid Glass retains its static material face with correctly masked
 // translucent edges on the detached tile. No sampled backdrop blur.
 solid_style=MATERIAL_LIQUID_GLASS;
 const unsigned blur_revision=np_blur_revision,blur_appearance=np_blur_appearance;
 const uint64_t blur_since=np_blur_since;
 for(unsigned mode=0;mode<2;++mode)for(unsigned level=0;level<GLASS_TRANSPARENCY_COUNT;++level){
   dark_mode=mode;current_glass_transparency=level;
   const Palette *palette=appearance_material_palette(0,mode,solid_style);
   cream=palette->surface;accent=palette->primary;border=palette->outline;beige=palette->panel;
   const uint32_t backdrop=mode?0x324052ff:0x9dc6deff;
   for(unsigned i=0;i<WIDTH*HEIGHT;++i)canvas[i]=backdrop;
   const bool skip=material_shadow_skip=level==GLASS_FROSTED;
   ++appearance_rev;np_cache_toast(&v);
   assert(material_shadow_skip==skip);
   assert(np_blur_revision==blur_revision&&np_blur_appearance==blur_appearance&&np_blur_since==blur_since);
   unsigned partial=0;
   for(int y=0;y<NP_H;++y)for(int x=0;x<NP_W;++x){
     const int ex=x<NP_W-1-x?x:NP_W-1-x,ey=y<NP_H-1-y?y:NP_H-1-y;
     const unsigned cov=ex<28&&ey<28?pill_coverage(28,ex,ey):16;
     const uint32_t px=np_tile[y*NP_W+x];
     assert((px&255u)==(cov*255u+8u)/16u);
     if(cov>0&&cov<16){++partial;assert((px>>24)>20);}
     if(!cov)assert(album_on(px,backdrop)==backdrop);
     assert(canvas[y*WIDTH+x]==backdrop);
   }
   assert(partial>20&&np_tile[45*NP_W+44]==0xd53f74ff);
 }
 material_shadow_skip=false;
 assert(cards==6);
 // Non-Aero/non-Liquid uses the existing material card path, without the glass mask.
 solid_style=MATERIAL_SOLID;++appearance_rev;np_cache_toast(&v);
 assert(cards==7&&np_tile[0]==cream);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/"check.c").write_text(src,encoding="utf8")
 exe=p/("check.exe" if os.name=="nt" else "check")
 cmd=["cl","/nologo","/std:c11","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I",str(root),"check.c","-o",str(exe)]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(exe)],cwd=p,check=True)
 for name in ["day.ppm","night.ppm"]:
  data=(p/name).read_bytes();assert data.startswith(b"P6\n356 96\n255\n") and len(data)==len(b"P6\n356 96\n255\n")+356*96*3
print("Aero detached tile raster + actual compositor, Liquid Glass 28px radius and static masked toast in all six tint/mode combinations: day/night rounded transparent corners, preserved RGB/cover, smooth edges, no black shadow; solid path unchanged; genuine pending/absent/real cover cache transitions.")

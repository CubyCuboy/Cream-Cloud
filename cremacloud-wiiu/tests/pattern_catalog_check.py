"""Exercise production footer painter and seamless wallpaper sampler.
Optional --proof DIR writes native raster snapshots, never touches a console."""
from pathlib import Path
import os, shutil, subprocess, tempfile, sys
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
blend=ui[ui.index('static uint32_t shadow_over('):ui.index('/* Rounded silhouette distance bands')]
radius_start=ui.index('static int material_radius(Rect r,unsigned material,bool control)\n')
radius=ui[radius_start:ui.index('static int rounded_opaque_inset(',radius_start)]
footer=ui[ui.index('static unsigned graphite_pattern_budget('):ui.index('static void card(Rect rect',ui.index('static unsigned graphite_pattern_budget('))]
code=r'''
#include "wallpaper_render.h"
#include "music_visualizer.h"
#include "panel_pattern_render.h"
#include "graphite_material.h"
#include <assert.h>
#include <string.h>
typedef struct {int x,y,w,h;} Rect;
#include "material_clip.h"
enum {WIDTH=854,HEIGHT=480,CAPTURE_STRIDE=WIDTH*3};
static uint32_t canvas[WIDTH*HEIGHT];static Rect sc_clip;static CcContentClip content_clip;
static uint8_t *capture;
static unsigned solid_style,current_pattern_intensity;
static bool dark_mode;
static bool large_surface(Rect r){return r.h>=100&&r.w>=145;}
'''+blend+radius+footer+r'''
_Static_assert(WALLPAPER_DECO==5&&WALLPAPER_LEAVES==10&&WALLPAPER_FOLDED_PAPER==11,"wallpaper preference IDs");
_Static_assert(PANEL_PATTERN_SCANLINES==5&&PANEL_PATTERN_HERRINGBONE==6&&PANEL_PATTERN_FEATHERS==10,"pattern preference IDs");
static void assert_lattice(void){
    for(int y=-2*DECO_PITCH_Y;y<3*DECO_PITCH_Y;y++){
        /* Every strand is uninterrupted from top to bottom: the actual nearest
         * pixel in each row stays on a high-coverage connected path, including
         * the period edge. The center displacement never skips a pixel row. */
        int delta=abs(wallpaper_deco_bend(y+1)-wallpaper_deco_bend(y));
        assert(delta<=32);
        for(unsigned family=0;family<2;family++)for(int shift=-10;shift<=10;shift+=10){
            int center=(family?-wallpaper_deco_bend(y):wallpaper_deco_bend(y))+shift*16;
            int x=center<0?(center-8)/16:(center+8)/16;
            assert(wallpaper_pattern(WALLPAPER_DECO,x,y)>=110);
            for(int k=-2;k<=2;k++)assert(wallpaper_pattern(WALLPAPER_DECO,x+k*DECO_PITCH_X,y)>=110);
        }
        for(int x=-2*DECO_PITCH_X;x<3*DECO_PITCH_X;x++){
            unsigned tone=wallpaper_pattern(WALLPAPER_DECO,x,y);
            assert(tone==wallpaper_pattern(WALLPAPER_DECO,x+DECO_PITCH_X,y));
            assert(tone==wallpaper_pattern(WALLPAPER_DECO,x,y+DECO_PITCH_Y));
            assert(tone==wallpaper_pattern(WALLPAPER_DECO,x-2*DECO_PITCH_X,y-2*DECO_PITCH_Y));
        }
    }
    for(int y=-FOLD_PITCH_Y;y<2*FOLD_PITCH_Y;y++)for(int x=-FOLD_PITCH_X;x<2*FOLD_PITCH_X;x++){
        unsigned tone=wallpaper_pattern(WALLPAPER_FOLDED_PAPER,x,y);
        assert(tone==wallpaper_pattern(WALLPAPER_FOLDED_PAPER,x+FOLD_PITCH_X,y));
        assert(tone==wallpaper_pattern(WALLPAPER_FOLDED_PAPER,x,y-FOLD_PITCH_Y));
        assert(tone==wallpaper_pattern(WALLPAPER_FOLDED_PAPER,x+FOLD_PITCH_X*3,y+FOLD_PITCH_Y*2));
    }
}
static Rect rect={12,8,312,142};
static void clear(uint32_t color){for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=color;}
static unsigned paint_and_check(const Palette *p,unsigned id,unsigned level,Rect box){
    current_pattern_intensity=level;clear(p->surface);
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};
    unsigned scope=cc_content_begin(&content_clip,cc_content_mask(box,10,2,0,solid_style==MATERIAL_ENAMEL));
    material_footer_pattern(box,id,p->primary);
    unsigned diff=0,top=(unsigned)(box.y+box.h-box.h*16/100);
    const double fg[]={wallpaper_luminance(p->text),wallpaper_luminance(p->secondary),wallpaper_luminance(p->primary),wallpaper_luminance(p->success)};
    for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++)if(canvas[y*WIDTH+x]!=p->surface){
        /* Exact native production pixels remain strictly within 16% footer,
         * margin and material content mask, never the card outline or text area. */
        assert((unsigned)y>top&&y<box.y+box.h-5 && x>=box.x+12&&x<box.x+box.w-12);
        int lo=x,hi=x+1;assert(cc_content_span(&content_clip,y,&lo,&hi));
        assert(wallpaper_tone_safe(canvas[y*WIDTH+x],fg));
        diff++;
    }
    cc_content_end(&content_clip,scope);
    return diff;
}
static void ppm(const char *name,const uint32_t *px,int w,int h,int stride){
    FILE *f=fopen(name,"wb");assert(f);fprintf(f,"P6\n%d %d\n255\n",w,h);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        uint32_t c=px[y*stride+x];fputc(c>>24,f);fputc((c>>16)&255,f);fputc((c>>8)&255,f);
    }fclose(f);
}
static void proof(const char *dir){
    char filename[1024];
    for(unsigned t=0;t<2;t++)for(unsigned d=0;d<2;d++){
        const unsigned theme=t?2:0;dark_mode=d!=0;solid_style=MATERIAL_AERO;
        const Palette *p=appearance_material_palette(theme,dark_mode,solid_style);
        unsigned wallpaper[]={WALLPAPER_DECO,WALLPAPER_FOLDED_PAPER};
        for(unsigned i=0;i<2;i++){
            wallpaper_raster_level(canvas,WIDTH,HEIGHT,wallpaper[i],p,dark_mode,DECOR_NORMAL);
            snprintf(filename,sizeof filename,"%s/wall-%u-%u-%u.ppm",dir,i,t,d);ppm(filename,canvas,WIDTH,HEIGHT,WIDTH);
        }
        for(unsigned id=PANEL_PATTERN_HERRINGBONE;id<PANEL_PATTERN_COUNT;id++){
            paint_and_check(p,id,DECOR_STRONG,rect);
            snprintf(filename,sizeof filename,"%s/footer-%u-%u-%u.ppm",dir,id,t,d);
            ppm(filename,canvas+rect.x+rect.y*WIDTH,rect.w,rect.h,WIDTH);
        }
    }
}
int main(int argc,char**argv){
    assert_lattice();
    for(unsigned t=0;t<THEME_COUNT;t++)for(solid_style=0;solid_style<MATERIAL_COUNT;solid_style++)for(unsigned d=0;d<2;d++){
        dark_mode=d!=0;const Palette *p=appearance_material_palette(t,dark_mode,solid_style);
        uint64_t hashes[PANEL_PATTERN_COUNT]={0};
        const bool locked=appearance_patterns_locked(solid_style);
        for(unsigned id=PANEL_PATTERN_HERRINGBONE;id<PANEL_PATTERN_COUNT;id++){
            /* Packages own their decoration. Keep the saved selection, but
               never paint the ordinary footer over either package. */
            assert((paint_and_check(p,id,DECOR_NORMAL,rect)>0)==!locked);
            uint64_t h=1469598103934665603ULL;
            for(int y=rect.y;y<rect.y+rect.h;y++)for(int x=rect.x;x<rect.x+rect.w;x++)
                h=(h^canvas[y*WIDTH+x])*1099511628211ULL;
            hashes[id]=h;if(!locked)for(unsigned k=PANEL_PATTERN_HERRINGBONE;k<id;k++)assert(hashes[k]!=h);
            assert((paint_and_check(p,id,DECOR_SOFT,rect)>0)==!locked);
            assert((paint_and_check(p,id,DECOR_STRONG,rect)>0)==!locked);
            assert(paint_and_check(p,id,DECOR_OFF,rect)==0);
            assert((paint_and_check(p,id,DECOR_NORMAL,(Rect){12,8,145,100})>0)==!locked);
            AppearancePrefs prefs={.theme=t,.solid=solid_style,.dark=dark_mode,.wallpaper=WALLPAPER_FOLDED_PAPER,.pattern=id};
            FILE *f=tmpfile();assert(f&&appearance_write(f,prefs));rewind(f);
            AppearancePrefs got=appearance_read(f);fclose(f);assert(got.pattern==id&&got.wallpaper==WALLPAPER_FOLDED_PAPER&&got.solid==solid_style&&got.dark==dark_mode);
        }
    }
    if(argc==2)proof(argv[1]);
    puts("Seamless Art Deco and folded-paper periodicity, connected strands, all 84 palette/material/mode combinations, locked-package zero paint, 5 distinct production footer motifs, small/large cards, intensity/off, clipping and persisted IDs passed.");
}
'''
with tempfile.TemporaryDirectory(prefix='cc-patterns-') as tmp:
    d=Path(tmp);src=d/'check.c';src.write_text(code,encoding='utf8')
    exe=d/('check.exe' if os.name=='nt' else 'check')
    if shutil.which('cl'):
        cmd=['cl','/nologo','/std:c11','/O2','/utf-8','/I'+str(root),str(src),'/Fe:'+str(exe)]
    else:
        cmd=['cc','-O2','-std=c11','-I',str(root),str(src),'-lm','-o',str(exe)]
    subprocess.run(cmd,cwd=d,check=True)
    args=[str(exe)]
    if len(sys.argv)==3 and sys.argv[1]=='--proof':
        out=Path(sys.argv[2]).resolve();out.mkdir(parents=True,exist_ok=True);args+=[str(out)]
    subprocess.run(args,cwd=d,check=True)

"""Picker captions, real shared shape clips and material-dependent focus outlines."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]; ui=(root/'ui.c').read_text('utf8'); setup=(root/'setup_ui.inc').read_text('utf8')
def cut(src,a,b): i=src.index(a); return src[i:src.index(b,i)]
base=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "appearance_theme.h"
typedef struct{int x,y,w,h;}Rect;
#include "appearance_document.h"
#include "material_clip.h"
#include "hover_contour.h"
#include "switch_motion.h"
#include "setup_wizard.h"
#include "setup_layout.h"
typedef int TTF_Font; static TTF_Font fake_font,*title_font=&fake_font,*body_font=&fake_font;
enum {ICON_CHECK=1,WALL_THUMB_W=152,WALL_THUMB_H=80};
static CcContentClip content_clip;
static Rect sc_clip={0,0,854,480},expected_row;
static unsigned shown,full_labels;static char text_out[256];
static int cloud_font_height(int size){return size==3?29:22;}
static int cloud_measure(const char *s,int size){int n=0;for(;*s;s++)if(((unsigned char)*s&0xc0)!=0x80)n+=9;return n;}
static void cloud_top_label(int x,int y,int w,int size,uint32_t c,const char *str){
    const int h=cloud_font_height(size);
    assert(y>=expected_row.y+91&&y+h<=expected_row.y+expected_row.h-5);
    int lo=x,hi=x+cloud_measure(str,size);
    for(int dy=0;dy<h;dy++){int l=lo,r=hi;assert(cc_content_span(&content_clip,y+dy,&l,&r)&&l==lo&&r==hi);}
    if(shown++)strcat(text_out," ");strcat(text_out,str);
}
#define settings_panel_choice(...) ((void)0)
#define material_face(...) ((void)0)
#define draw_wallpaper_sample(...) ((void)0)
#define material_footer_pattern(...) ((void)0)
#define pill(...) ((void)0)
#define action_icon(...) ((void)0)
#define horizontal(...) ((void)0)
'''+cut(ui,'static int material_radius(Rect r,unsigned material,bool control)\n{','static int rounded_opaque_inset(int radius,int edge)\n{')+cut(ui,'static unsigned material_content_begin(Rect r,','static int rounded_opaque_inset(int radius,int edge);')+cut(ui,'static size_t cloud_line(char line[192],const char *text,int width,int size)\n{','static int cloud_wrap(')+cut(setup,'static void setup_copy(Rect r,','static void setup_outline(')+cut(setup,'static const CcTextId wallpaper_names','static void shared_language_tile(')+r'''
static void verify_label(Rect r,unsigned id,unsigned style,CcLanguageMode locale,bool pattern,bool selected){
    expected_row=r;shown=0;text_out[0]=0;
    const Palette *p=appearance_material_palette(0,false,style);
    if(pattern)shared_pattern_tile(r,p,style,id,selected,selected,locale);
    else shared_wallpaper_tile(r,p,style,id,selected,selected,locale);
    assert(shown>=1 && !strcmp(text_out,cc_text_in(pattern?pattern_names[id]:wallpaper_names[id],locale)));
    assert(content_clip.count==0);
}
int main(void){
    for(unsigned style=0;style<MATERIAL_COUNT;++style){
        for(unsigned selected=0;selected<2;selected++){
            for(unsigned lng=CC_LANG_ENGLISH;lng<=CC_LANG_SPANISH;++lng){
                for(unsigned id=0;id<WALLPAPER_COUNT;++id){
                    Rect r=app_wallpaper_card(id);r.y=60;verify_label(r,id,style,lng,false,selected);
                    r=(Rect){28,60,245,SETUP_WALLPAPER_H};verify_label(r,id,style,lng,false,selected);
                }
                for(unsigned id=0;id<PANEL_PATTERN_COUNT;++id){
                    Rect r=app_pattern_card(id);r.y=60;verify_label(r,id,style,lng,true,selected);
                    r=(Rect){28,60,245,SETUP_WALLPAPER_H};verify_label(r,id,style,lng,true,selected);
                }
            }
        }
        Rect r={15,15,140,65};
        CcContentMask mask=cc_content_mask(r,material_radius(r,style,false),3,2,style==MATERIAL_ENAMEL);
        unsigned outer=cc_content_begin(&content_clip,mask);
        for(int y=0;y<100;++y){
            int lo=-100,hi=200;
            bool visible=cc_content_span(&content_clip,y,&lo,&hi);
            assert(visible==(y>=mask.box.y&&y<mask.box.y+mask.box.h));
            if(visible)assert(lo>=r.x+5 && hi<=r.x+r.w-5 && lo<hi);
            if(y==mask.box.y&&mask.radius)assert(lo==mask.box.x+mask.radius);
        }
        unsigned inner=cc_content_begin(&content_clip,(CcContentMask){{50,25,20,6},0,false});
        int lo=0,hi=854;assert(cc_content_span(&content_clip,26,&lo,&hi)&&lo==50&&hi==70);
        cc_content_end(&content_clip,inner);lo=0;hi=854;assert(cc_content_span(&content_clip,26,&lo,&hi)&&lo<50&&hi>70);
        cc_content_end(&content_clip,outer);assert(!content_clip.count);
        HcStroke st[4];int n=hc_strokes(style,2,5,st);
        assert(n==(style==MATERIAL_AERO?4:style==MATERIAL_SOLID?3:2));
        HcPoint pts[HC_POINTS];n=hc_material_contour(r,material_radius(r,style,false),0,style==MATERIAL_ENAMEL,pts);
        assert(n>4&&n<HC_POINTS&&pts[0].x==pts[n-1].x&&pts[0].y==pts[n-1].y);
        if(style==MATERIAL_ENAMEL){for(int i=1;i<n;i++)assert(pts[i].x==pts[i-1].x||pts[i].y==pts[i-1].y);}
    }
    CcSwitchMotion motion={0};assert(cc_switch_update(&motion,false,false,100).progress==0);
    cc_switch_update(&motion,true,false,101);CcSwitchPose before=cc_switch_pose(&motion,179);
    assert(before.progress>0&&before.progress<CC_SWITCH_ONE);
    CcSwitchPose retarget=cc_switch_update(&motion,false,false,179);assert(retarget.progress==before.progress);
    assert(cc_switch_update(&motion,false,true,180).progress==0&&!cc_switch_due(&motion,180));
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(base,encoding='utf8')
 cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(root),'check.c',str(root/'localization.c')] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c',str(root/'localization.c'),'-o','check']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
assert 'const unsigned panel_clip=material_content_begin(' in ui
assert 'surface_shadow_profile(face,radius,false,dark_mode,solid_style)' in ui
assert ui.index('surface_shadow_profile(face,radius,false,dark_mode,solid_style)') < ui.index('material_content_begin(face,solid_style,true,open,0)')
print('Native appearance: complete named ES/EN picker captions with production layout, nested material clips, stepped focus, shared tab shadow, elastic retarget/reduced motion.')


"""Actual notch silhouette raster at every early drawer frame and the AA hover vector mesh."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1];s=(root/'ui.c').read_text('utf8')
def cut(a,b):i=s.index(a);return s[i:s.index(b,i+1)]
code=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct{int x,y,w,h;}Rect;
#include "hover_contour.h"
enum{WIDTH=854,HEIGHT=480,DOCK_TOP=49};
static uint32_t canvas[WIDTH*HEIGHT];
static void horizontal(int x,int y,int w,uint32_t col){assert(x>=0&&x+w<=WIDTH&&y>=0&&y<HEIGHT&&w>=0);for(int i=0;i<w;i++)canvas[y*WIDTH+x+i]=col;}
static uint32_t notch_under_pixel(int x,int y){return canvas[y*WIDTH+x];}
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned amount){
 uint32_t c=255;for(unsigned shift=8;shift<=24;shift+=8)c|=(((((a>>shift)&255)*(255-amount)+((b>>shift)&255)*amount)+127)/255)<<shift;return c;
}
'''+cut('enum { NOTCH_EDGE_HEIGHT=','static uint32_t notch_under_pixel')+cut('typedef struct {int lo,hi;NotchCoverage edge[24];} NotchRow;','static uint32_t notch_face_tone(')+cut('static void draw_notch_rows(','static void draw_notch_surface(')+r'''
static void notch_test(void){
 const uint32_t bg=0x32435aff, shell=0xb7dbd1ff, rim=0x18545fff;
 for(unsigned style=0;style<=2;++style){
   for(int extension=0;extension<=120;++extension){
     int height=DOCK_TOP+extension;
     for(unsigned i=0;i<WIDTH*HEIGHT;i++)canvas[i]=bg;
     draw_notch_rows(height,0,style==2,shell,rim);
     assert(canvas[WIDTH/2]==shell); /* attached screen edge has NO top border */
     assert(canvas[(height-1)*WIDTH+WIDTH/2]==rim);
     assert(canvas[height*WIDTH+WIDTH/2]==bg);
     for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH/2;++x){
       assert(canvas[y*WIDTH+x]==canvas[y*WIDTH+WIDTH-1-x]);
       if(y<DOCK_TOP&&x<74)assert(canvas[y*WIDTH+x]==bg); /* cup/clock free */
       if(y>=height)assert(canvas[y*WIDTH+x]==bg);
     }
     for(int y=DOCK_TOP;y<height;y++){
       NotchRow row=notch_scanline(y,height,style==2);
       assert(row.lo>=20&&row.lo<=100&&row.hi>=row.lo);
       if(style!=2)for(int x=row.lo;x<row.hi;x++)assert(row.edge[x-row.lo].inner<=row.edge[x-row.lo].outer&&row.edge[x-row.lo].outer<=16);
     }
   }
 }
 NotchCoverage mask[NOTCH_EDGE_HEIGHT][NOTCH_EDGE_WIDTH];notch_edge_coverage(mask);
 assert(mask[0][NOTCH_EDGE_WIDTH-1].inner==16); /* side mask has no top rim */
}
static void hover_test(void){
 Rect r={23,31,210,68};
 for(unsigned style=0;style<5;++style){
    HcStroke stroke[4];assert(hc_hover_strokes(style,0,2,stroke)==0);
    unsigned low=hc_hover_strokes(style,1,1,stroke);
    unsigned normal=hc_hover_strokes(style,2,1,stroke);
    assert(normal>low&&low>=1&&normal<=3);
    assert(hc_effect_phase(style,0,100,110,false)==0);
    assert(hc_effect_phase(style,2,100,110,true)==0);
    assert(hc_effect_phase(style,2,100,110,false)>0);
    assert(hc_effect_phase(style,2,100,325,false)==0);
    if(style!=2){
        HcAA v[HC_AA_POINTS*HC_AA_LANES];int indices[HC_AA_INDEXES];
        for(int inset=0;inset<3;inset++){
            int n=hc_aa_mesh(r,style==0?16:style==3?12:5,inset,v,indices);assert(n==HC_AA_INDEXES);
            for(int i=0;i<n;i++)assert(indices[i]>=0&&indices[i]<HC_AA_POINTS*HC_AA_LANES);
            for(int i=0;i<HC_AA_POINTS*HC_AA_LANES;i++){
                assert(v[i].x>=r.x-1&&v[i].x<=r.x+r.w+1&&v[i].y>=r.y-1&&v[i].y<=r.y+r.h+1);
                assert(v[i].coverage==(i%4==1||i%4==2?255:0));
            }
        }
    }else{
        HcPoint pts[HC_POINTS];int n=hc_material_contour(r,6,0,true,pts);
        for(int i=1;i<n;i++)assert(pts[i].x==pts[i-1].x||pts[i].y==pts[i-1].y);
    }
 }
}
int main(void){notch_test();hover_test();}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'c.c').write_text(code,'utf8')
 exe='c.exe' if os.name=='nt' else 'c'
 cmd=['cl','/nologo','/std:c11','/O2','/I'+str(root),'c.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I',str(root),'c.c','-lm','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
assert 'hc_effect_phase(solid_style,control_prefs.hover,hover_started,pointer_ms,reduce_hud)' in s
assert 'centered_notch_label(slide+81,slide+12,slide+150,454,1,printed?rail_ink:muted,CREAM_UPDATE_VERSION)' in s
assert 'heading_font_hd=open_font(custom_font,TITLE_FONT_PT*2)' in s and 'a+2)/4' in s
assert 'clock_cache[slot].material!=solid_style' in s
assert 'ICON_NETWORK,ICON_INFO,ICON_NOTCH,ICON_CONTROLLER' in s
print('Real notch raster 363 heights/materials: mirrored, flush top, moving bottom, safe clock and cup. Hover exact three states, vector AA geometry and finite settle.')

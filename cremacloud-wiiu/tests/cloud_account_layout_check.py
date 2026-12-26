"""Real account-zone geometry and clock format; no network or Wii U required."""
from pathlib import Path
from locale_fixture import spanish_c
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
def span(a,b):
 i=ui.index(a);return ui[i:ui.index(b,i+len(a))]
source=r"""
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "cloud_zone.h"
#include "status_hud.h"
typedef struct {int x,y,w,h;} Rect;
typedef struct {bool cloud_timezone_unsaved;} UiView;
typedef int PadButton;
enum {PAD_X,PAD_LEFT,PAD_RIGHT};
static bool compact_drawer;
static unsigned clock_mode=CLOCK_24H;
static uint32_t border,cream,ink,muted,accent;
static const CloudZonePreference pref={CC_ZONE_FIXED,48+8};
static CloudZonePreference drive_timezone(void){return pref;}
static unsigned cc_language_mode(void){return 1;}
static void drive_timezone_label(CloudZonePreference p,unsigned locale,char *out,size_t max){snprintf(out,max,"UTC+02:00");}
static const char *drive_timezone_hint(void){return cc_text(CC_TX_CLOUD_TZ_FIXED_HINT);}
static CloudZoneComparison drive_timezone_comparison(CloudZonePreference p){
    int64_t utc;assert(cloud_iso_epoch("2026-07-15T01:15:00Z",&utc));
    return cloud_zone_compare(p,(CloudCivil){2026,7,14,22,15,0},true,utc);
}
static int current_y,max_y,min_x,max_x,clock_labels;
static int cloud_font_height(int size){return size==1?20:24;}
static int cloud_measure(const char *s,int size){int n=0;for(;*s;s++)if(((unsigned char)*s&192)!=128)++n;return n*(size==1?8:10);}
static void fit_label(int x,int y,int w,int size,uint32_t col,const char *text){
    assert(w>0&&x>=min_x&&x+w<=max_x&&y>=current_y&&y+cloud_font_height(size)<=max_y);
    if(strstr(text,"UTC+02:00"))assert(w>=cloud_measure(text,size));
}
static void cloud_top_label(int x,int y,int w,int size,uint32_t col,const char *text){
    assert(x>=min_x&&x+w<=max_x&&y>=current_y&&y+cloud_font_height(size)<=max_y);
    assert(w>=cloud_measure(text,size));++clock_labels;
}
static void centered_notch_label(int center,int left,int right,int y,int size,uint32_t col,const char *text){
    assert(left>=min_x&&right<=max_x&&center>left&&center<right&&right-left>=cloud_measure(text,size));
}
static int pad_colors(bool a){return 0;}
static void draw_pad_button(int x,int y,PadButton b,int c){assert(x>=min_x&&y>=current_y&&x+22<=max_x&&y+22<=max_y);}
static void card(Rect box,uint32_t stroke,uint32_t fill){assert(box.x>=min_x&&box.x+box.w<=max_x&&box.y>=current_y&&box.y+box.h<=max_y);}
"""+span('static Rect cloud_zone_rect(', 'static int cloud_zone_hit(')+span('static void cloud_clock_text(', 'static void cloud_empty_state(')+r"""
int main(void){
 UiView v={0};
 for(unsigned mode=0;mode<3;mode++)for(unsigned wide=0;wide<2;wide++)for(unsigned account=0;account<2;account++){
   clock_mode=mode;compact_drawer=wide;current_y=account?244:260;max_y=420;
   min_x=wide?48:168;max_x=840;clock_labels=0;
   Rect a=cloud_zone_rect(0,current_y),b=cloud_zone_rect(1,current_y),c=cloud_zone_rect(2,current_y);
   assert(a.w>300&&a.x+a.w+8==b.x&&b.x+b.w+8==c.x&&c.x+c.w<=max_x);
   draw_cloud_zone_controls(&v,current_y);assert(clock_labels==3);
 }
 char out[16];CloudCivil t={2026,7,15,0,15,0};
 clock_mode=CLOCK_12H;cloud_clock_text(t,true,out);assert(!strcmp(out,"12:15 AM"));
 t.hour=22;cloud_clock_text(t,true,out);assert(!strcmp(out,"10:15 PM"));
 clock_mode=CLOCK_24H;cloud_clock_text(t,true,out);assert(!strcmp(out,"22:15"));
 cloud_clock_text(t,false,out);assert(!strcmp(out,"--:--"));
 puts("Cloud account: wider independent timezone controls, three vertical current-clock rows and 12/24-hour display passed.");
}
"""
with tempfile.TemporaryDirectory() as td:
 d=Path(td);(d/'check.c').write_text(spanish_c(source),'utf8');exe=d/('check.exe' if os.name=='nt' else 'check')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',str(exe)]
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(exe)],cwd=d,check=True)

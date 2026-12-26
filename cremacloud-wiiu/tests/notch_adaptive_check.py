"""Exercise the actual header width interpolation and scrolling boundaries without Wii U I/O."""
from pathlib import Path
import os, subprocess, tempfile, shutil
root=Path(__file__).resolve().parents[1]
src=(root/'ui.c').read_text('utf8')
def cut(start,end):
 i=src.index(start);return src[i:src.index(end,i+len(start))]
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct {int x,y,w,h;} Rect;
enum { WIDTH=854, HEIGHT=480, DOCK_TOP=49,DOCK_LINKS,DOCK_TRANSFERS,DOCK_DOWNLOADS,DOCK_ALERTS,NOTCH_REDUCE_MOTION=64 };
enum { UI_NONE=-1, DOCK_PEER_IP=1,DOCK_PEER_TEST=0 };
typedef int64_t OSTime;
#define OSTicksToMilliseconds(x) (x)
static unsigned notch_options;
typedef struct{size_t connection_count;unsigned dock_tab;bool dock_details;} UiView;
static size_t dock_count_for(const UiView *v,unsigned tab){return v->connection_count;}
static unsigned ui_dock_tabs(const UiView *v,unsigned tabs[3]){return v->connection_count?1:0;}
""" + cut('static unsigned notch_device_kind(', 'static size_t dock_count_for(const UiView *view,unsigned tab){') + cut('static int notch_header_goal=', 'static void draw_notch_controls(const UiView *view)\n{') + cut('static Rect dock_live_tab(', 'static Rect dock_card_action(') + cut('enum { DOCK_SUMMARY_ROWS=', 'static unsigned dock_summary_height(const UiView *view);') + cut('static unsigned dock_summary_height(const UiView *view)\n{', 'static void draw_dock_more(') + cut('static int dock_scroll_touch(', 'static bool diagnostic_activity_route(') + r"""
int main(void){
    UiView v={.dock_tab=DOCK_DOWNLOADS};
    for(unsigned n=0;n<12;n++){
        v.connection_count=n;
        unsigned h=dock_summary_height(&v);
        assert(h<416);
        if(n){unsigned vis=n<3?n:3;Rect row=dock_summary_row(vis-1);
          assert(row.y+row.h<=49+(int)h-38);
          assert(dock_summary_first(n-1)+vis==n);
        }
    }
    for(unsigned n=1;n<=3;n++){
        Rect first=dock_live_tab(0,n),last=dock_live_tab(n-1,n);
        assert(first.x+last.x+last.w==WIDTH);
        Rect left=dock_shoulder(n,false),right=dock_shoulder(n,true);
        assert(first.x-left.x-left.w==4 && right.x-last.x-last.w==4);
        assert(left.w>=48 && left.h>=34 && right.x+right.w<=WIDTH);
    }
    assert(notch_device_kind("windows")==notch_device_kind("pc"));
    assert(notch_device_kind("android")!=notch_device_kind("windows"));
    assert(notch_device_kind("tablet")!=notch_device_kind("pc"));
    assert(notch_header_width(614,1000)==614);
    assert(notch_header_width(206,1010)==614); /* no one-frame jump */
    int w=notch_header_width(206,1060);assert(w>206&&w<614);
    assert(notch_header_width(206,1251)==206);
    assert(notch_cell_width(280,1000)==280);assert(notch_cell_width(168,1010)==280);
    w=notch_cell_width(168,1060);assert(w>168&&w<280);
    assert(notch_cell_width(168,1241)==168);
    notch_options=NOTCH_REDUCE_MOTION;
    assert(notch_cell_width(614,1300)==614 && !notch_cells_changed);
    assert(notch_header_width(614,1300)==614 && !notch_header_changed);
    v.connection_count=9;
    for(int detail=0;detail<=1;detail++)for(int tab=DOCK_LINKS;tab<=DOCK_DOWNLOADS;tab++){
      v.dock_details=detail;v.dock_tab=tab;
      int h=detail?(tab==DOCK_LINKS?257:300):151;
      assert(dock_scroll_touch(&v,815,104)==0);
      assert(dock_scroll_touch(&v,815,104+h-1)==8);
      assert(dock_scroll_touch(&v,500,125)==UI_NONE);
      assert(dock_scroll_touch(&v,815,104+h)==UI_NONE);
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(source,encoding="utf8");exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print("Content-fit notch, centered shoulder hitboxes, elastic widths/reduced motion and three-tab internal scrolling passed.")

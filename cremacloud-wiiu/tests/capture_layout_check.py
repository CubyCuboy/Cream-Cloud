"""Still-capture layout: maximize real 16:9/portrait shapes without clipping either source."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
assert "viewer_picture={12,109,830,257}" in ui
assert "viewer_info={32,63,42,34}" in ui
assert "viewer_zoom" not in ui and "capture_frame_art" not in ui
assert "gallery_capture_film(false,0),x,y" in ui and "gallery_capture_film(true,0),x,y" in ui
assert "gallery_capture_arrow(previous_button,false)" in ui
assert "gallery_capture_chrome(view)?(Rect){6,97,WIDTH-12,311}" in ui
assert "if(show_icons)gallery_capture_badge(pane,drc)" in ui
assert "if(icons)capture_drc_gpu_badge(out,area)" in ui
assert "capture_gpu_pixels(out,2,drc,dw,dh,true,df)" in ui
assert "capture_swipe?(view.gallery_full?49:109)" in main
logic=ui[ui.index("static Rect gallery_capture_badge_rect("):ui.index("static void gallery_capture_badge(")]
code=r"""
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
typedef struct { int x,y,w,h; } Rect;
#include "capture_layout.h"
""" + logic + r"""
static bool within(Rect a,Rect b) {
    return a.x>=b.x&&a.y>=b.y&&a.w>0&&a.h>0&&a.x+a.w<=b.x+b.w&&a.y+a.h<=b.y+b.h;
}
static bool disjoint(Rect a,Rect b) {
    return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;
}
static bool aspect(Rect r,unsigned w,unsigned h) {
    int64_t error=(int64_t)r.w*h-(int64_t)r.h*w;
    return llabs(error)<=((int64_t)(w>h?w:h)+1);
}
int main(void){
    const Rect settings[]={ {20,113,814,241},{6,97,842,311},{0,49,854,431} };
    const unsigned input[][2]={{1920,1080},{854,480},{720,1280},{1080,1080},{2560,640},{100,1000}};
    for(unsigned i=0;i<3;++i){
        Rect view=settings[i];
        for(unsigned j=0;j<6;++j){
            Rect single=capture_fit(gallery_capture_content(view,input[j][0],input[j][1],i<2,false),input[j][0],input[j][1]);
            assert(within(single,view)&&aspect(single,input[j][0],input[j][1]));
            if(i<2)assert(disjoint(single,gallery_capture_badge_rect(view,false)));
            for(unsigned k=0;k<6;++k){
                Rect panes[2];capture_pair_layout(view,input[j][0],input[j][1],input[k][0],input[k][1],true,panes);
                assert(within(panes[0],view)&&within(panes[1],view)&&disjoint(panes[0],panes[1]));
                Rect tv=capture_fit(gallery_capture_content(panes[0],input[j][0],input[j][1],i<2,false),input[j][0],input[j][1]);
                Rect pad=capture_fit(gallery_capture_content(panes[1],input[k][0],input[k][1],i<2,true),input[k][0],input[k][1]);
                if(i<2)assert(disjoint(tv,gallery_capture_badge_rect(panes[0],false))&&disjoint(pad,gallery_capture_badge_rect(panes[1],true)));
                assert(within(tv,panes[0])&&within(pad,panes[1])&&disjoint(tv,pad));
                assert(aspect(tv,input[j][0],input[j][1])&&aspect(pad,input[k][0],input[k][1]));
            }
        }
    }
    Rect panes[2];capture_pair_layout(settings[2],1920,1080,854,480,true,panes);
    Rect tv=capture_fit(panes[0],1920,1080),pad=capture_fit(panes[1],854,480);
    assert(tv.w>=420&&pad.w>=420);
    Rect single=capture_fit(settings[2],1920,1080);assert(single.h>=430);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);shutil.copyfile(root/"capture_layout.h",p/"capture_layout.h")
    (p/"check.c").write_text(code,encoding="ascii")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
print("Capture single/dual device aspect, portrait/landscape paired geometry, chrome and native output routes passed.")

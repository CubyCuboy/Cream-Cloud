"""Check the native idle heartbeat, stylus badge and clip compositing decisions."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
source=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
def span(start,stop,offset=0):
    begin=source.index(start,offset)
    return source[begin:source.index(stop,begin)]
badge=span("enum { STYLUS_BADGE_SIDE", "static void draw_stylus_notice")
notice=span("static void draw_stylus_notice","\n}\n",source.index(badge))
assert "WIDTH-HUD_SIDE-HUD_EDGE,HUD_TOP,HUD_SIDE,HUD_SIDE" in notice
hold=next(line for line in source.splitlines() if line.startswith("static const Rect rest_hold_button="))
assert "HUD_EDGE=8, HUD_TOP=4, HUD_SIDE=44" in source
lcd=span("static const Rect rest_lcd_button=", "static const Rect rest_sleep_window=")
eye_art=next(line for line in (root/"rest_skin_masks.inc").read_text("utf8").splitlines() if "EYE_MASK_W=" in line)
key_enum=re.search(r"typedef enum \{\s*PAD_NONE,.*?\} PadButton;", (root/"input_preferences.h").read_text("utf8"),re.S).group()
key_width=span("static int pad_width(", "\n}\n")+"\n}\n"
rest_player=next(line for line in source.splitlines() if line.startswith("static const Rect rest_player="))
lcd_render=span("static void draw_rest_lcd_control(", "static void rest_hint_button(")
assert "y=r.y+REST_LCD_EYE_H+3" in lcd_render
assert "legend_w=left+right+8" in lcd_render and "x=r.x+(r.w-legend_w)/2" in lcd_render
assert "if(!rest_eye_visible(view))return;" in lcd_render
assert "if(rest_eye_visible(view)&&!ui_rockola_transition_active()) {\n        unsigned cover=rest_lid_coverage(view,now);" in source
assert "(rest_eye_visible(view) &&" in source
contains=span("static bool contains(Rect rect, int x, int y)", "\n}\n")+"\n}\n"
assert "if(rest_eye_visible(view)&&!ui_rockola_transition_active()&&contains(rest_lcd_button,x,y))return UI_REST_SLEEP;" in source
assert "TTF_" not in notice and "fit_label" not in notice
assert "ui_video_needs_redraw(&view)" in main
clip=span("static bool clip_controls_visible(", "\n}\n")+"\n}\n"+span("bool ui_video_needs_redraw(", "\n}\n")+"\n}\n"
idle=source[source.rfind("void ui_idle("):source.rfind("#endif",0,source.index("const char *ui_backend"))]
fixture=r"""
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>
typedef long long OSTime;
enum {SCREEN_DRC,SCREEN_TV};
typedef struct {int x,y,w,h;} Rect;
static bool hover_probe;static Rect hover_probe_box;static int hover_x,hover_y;
typedef struct {bool gallery_full,resting,queue_open,offer_open,rest_rockola;OSTime gallery_controls_until;} UiView;
static void *renderer=(void*)1,*frames[]={ (void*)1,(void*)1 };
static OSTime now,last_present,last_tv_present;
static bool needs_buffers,have_frame=true,foreground=true,ready=true,gpu_clip_failed,gpu_clip_repaint;
static Rect gpu_clip_picture={0,0,500,100};
static int status=1,position=300,draws,swaps,redraws;
static unsigned revision=1;
static OSTime OSGetSystemTime(void){return now;}
static OSTime OSMillisecondsToTicks(OSTime ms){return ms;}
static bool ui_ready(void){return ready;}
static const UiView *notch_preview_view(const UiView *v){return v;}
static bool ProcUIInForeground(void){return foreground;}
static void gpu_frame(const UiView *v,bool redraw){(void)v; ++draws;if(redraw)++redraws;last_present=now;}
static void present(int i,const UiView *v){(void)i;(void)v;++swaps;}
static int video_status(void){return status;}
static int video_position(void){return position;}
static unsigned video_frame_revision(void){return revision;}
"""+badge+clip+idle+lcd+"\n"+eye_art+"\n"+key_enum+"\n"+key_width+"\n"+rest_player+"\n"+hold+"\n"+contains+r"""
int main(void) {
    /* Larger cup and + key remain one hit region, left of the notch's
       74px shoulder and inside the reserved 59px-high corner. */
    assert(rest_hold_button.x==10&&rest_hold_button.y==3&&rest_hold_button.w==52&&rest_hold_button.h==56);
    assert(rest_hold_button.x+rest_hold_button.w<74&&rest_hold_button.y+rest_hold_button.h<=59);
    assert(contains(rest_hold_button,rest_hold_button.x,rest_hold_button.y));
    assert(contains(rest_hold_button,rest_hold_button.x+rest_hold_button.w-1,rest_hold_button.y+rest_hold_button.h-1));
    assert(!contains(rest_hold_button,rest_hold_button.x+rest_hold_button.w,rest_hold_button.y));
    /* Preserve the original eye mask/top; the chord now has a reserved
       row below, centered inside the same real hit box. */
    assert(rest_lcd_button.y==54 && REST_LCD_EYE_H==35 && rest_lcd_button.h>REST_LCD_EYE_H);
    assert(rest_lcd_button.x+rest_lcd_button.w==849);
    const Rect eye={rest_lcd_button.x+(rest_lcd_button.w-EYE_MASK_W)/2,
        rest_lcd_button.y+(REST_LCD_EYE_H-EYE_MASK_H)/2,EYE_MASK_W,EYE_MASK_H};
    const int chord_w=pad_width(PAD_L3)+pad_width(PAD_R3)+8;
    const Rect chord={rest_lcd_button.x+(rest_lcd_button.w-chord_w)/2,
        rest_lcd_button.y+REST_LCD_EYE_H+3,chord_w,22};
    assert(contains(rest_lcd_button,eye.x,eye.y) &&
           contains(rest_lcd_button,eye.x+eye.w-1,eye.y+eye.h-1));
    assert(contains(rest_lcd_button,chord.x,chord.y) &&
           contains(rest_lcd_button,chord.x+chord.w-1,chord.y+chord.h-1));
    assert(eye.y+eye.h<chord.y&&rest_lcd_button.x+rest_lcd_button.w<=854);
    assert(rest_battery_badge.x+rest_battery_badge.w<=rest_lcd_button.x);
    assert(rest_lcd_button.y+rest_lcd_button.h<rest_player.y);
    UiView rest={.resting=true};
    assert(rest_eye_visible(&rest));
    rest.rest_rockola=true;assert(!rest_eye_visible(&rest));
    rest.rest_rockola=false;rest.queue_open=true;assert(!rest_eye_visible(&rest));
    rest.queue_open=false;rest.offer_open=true;assert(!rest_eye_visible(&rest));
    rest.offer_open=false;rest.resting=false;assert(!rest_eye_visible(&rest));
    const int x=rest_lcd_button.x,y=rest_lcd_button.y;
    assert(contains(rest_lcd_button,x,y));
    assert(contains(rest_lcd_button,x+rest_lcd_button.w-1,y+rest_lcd_button.h-1));
    assert(!contains(rest_lcd_button,x-1,y) && !contains(rest_lcd_button,x,y-1));
    assert(!contains(rest_lcd_button,x+rest_lcd_button.w,y) &&
           !contains(rest_lcd_button,x,y+rest_lcd_button.h));
    assert(hover_probe_box.w==0); /* real input does not collect hover bounds */
    hover_probe=true;hover_x=x+4;hover_y=y+2;
    assert(contains(rest_lcd_button,x,y));
    assert(hover_probe_box.x==x+4 && hover_probe_box.y==y+2 && hover_probe_box.w==rest_lcd_button.w);
    const Rect nested={x,y,8,6};
    assert(contains(nested,x,y));
    assert(contains(rest_lcd_button,x,y)); /* keep the inner control, not its panel */
    assert(hover_probe_box.w==8 && hover_probe_box.h==6);
    hover_probe=false;
    UiView v={0};
    now=984;ui_idle(&v);assert(draws==0);
    now=985;ui_idle(&v);assert(draws==1 && redraws==0);
    ui_idle(&v);assert(draws==1);
    now=2000;foreground=false;ui_idle(&v);assert(draws==1);
    foreground=true;renderer=0;ui_idle(&v);assert(swaps==2 && last_tv_present==2000);
    renderer=(void*)1;needs_buffers=true;ui_idle(&v);assert(redraws==1);
    assert(ui_video_needs_redraw(&v));
    ++revision;position=331;assert(!ui_video_needs_redraw(&v) && gpu_clip_repaint);
    gpu_clip_repaint=false;position=553;assert(!ui_video_needs_redraw(&v));
    position=1100;assert(ui_video_needs_redraw(&v));
    v.gallery_full=true;position=1500;++revision;
    assert(!ui_video_needs_redraw(&v) && gpu_clip_repaint);
    ++status;assert(ui_video_needs_redraw(&v));
    gpu_clip_picture.w=0;assert(ui_video_needs_redraw(&v));
    const uint32_t fill=0xEEEEEEFF,pen=0x141414FF,mark=0xAA3258FF;
    assert(!stylus_badge_pixel(0,0,fill,pen,mark));
    assert(stylus_badge_pixel(22,22,fill,pen,mark)==mark);
    int aa=0,pen_count=0;
    for(int y=0;y<STYLUS_BADGE_SIDE;++y)for(int x=0;x<STYLUS_BADGE_SIDE;++x){
        uint32_t p=stylus_badge_pixel(x,y,fill,pen,mark);
        if((p&255)>0 && (p&255)<255)++aa;
        if(p==pen)++pen_count;
    }
    assert(aa>40 && pen_count>20);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp)/"check.c").write_text(fixture, encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(Path(tmp)/exe)],cwd=tmp,check=True)
print("Idle heartbeat, cached video refresh and icon-only stylus badge passed.")

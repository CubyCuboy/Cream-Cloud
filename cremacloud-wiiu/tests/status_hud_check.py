"""Wii U corner clock choices, controller charge categories and HUD geometry."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf8")
def line(prefix):
    return next(s for s in ui.splitlines() if s.startswith(prefix))
battery=ui[ui.index("static void draw_rest_battery("):ui.index("static void draw_rest(const UiView")]
icon=battery[battery.index("    const Rect icon="):battery.index("\n",battery.index("    const Rect icon="))]
cell=battery[battery.index("    const Rect cell="):battery.index("\n",battery.index("    const Rect cell="))]
caption_frag=battery[battery.index("    fit_label(r.x+",battery.index(cell)):battery.index("\n",battery.index("    fit_label(r.x+",battery.index(cell)))].strip()
caption_args=caption_frag.removeprefix("fit_label(").split(",2,ink,")[0]
source=r"""
#include "status_hud.h"
#include <assert.h>
#include <string.h>
typedef struct {int x,y,w,h;} Rect;
#include "appearance_document.h"
enum {WIDTH=854,HEIGHT=480};
"""+ "\n".join(line(prefix) for prefix in [
    "static const Rect rest_lcd_button","static const Rect rest_battery_badge",
    "static const Rect corner_clock","enum { HUD_EDGE","static const Rect rest_hold_button",
    "static const Rect notch_bell","static const Rect notch_toggle",
    "static const Rect appearance_resolution","static const Rect appearance_save_grid",
    "static const Rect appearance_clock"
])+r"""
static bool distinct(Rect a,Rect b){
    return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;
}
static bool distinct(Rect a,Rect b);
static int caption_x,caption_y,caption_w;
static void capture_caption(int x,int y,int w){caption_x=x;caption_y=y;caption_w=w;}
static void battery_geometry(bool nunchuk){
    const Rect r=rest_battery_badge;
    const struct{bool nunchuk_control;} input={nunchuk},*view=&input;
"""+icon+"\n"+cell+"\n    capture_caption("+caption_args+");\n"+r"""
    Rect terminal={cell.x+cell.w,cell.y+5,3,6};
    Rect caption={caption_x,caption_y,caption_w,20};
    assert(distinct(icon,cell)&&distinct(cell,caption)&&distinct(terminal,caption));
    assert(cell.x>=r.x&&caption.w>=120&&caption.x+caption.w<=r.x+r.w&&caption.y+caption.h<=r.y+r.h);
    assert(terminal.x+terminal.w+4<=caption.x&&cell.x>=icon.x+icon.w+3);
}
static AppearancePrefs read(const char *s){
    FILE *f=tmpfile();assert(f&&fputs(s,f)>=0);rewind(f);
    AppearancePrefs p=appearance_read(f);fclose(f);return p;
}
int main(void){
    assert(read("6 1 32 1 1\n").clock==CLOCK_24H);
    assert(read("6 1 32 1 1 999\n").clock==CLOCK_24H);
    for(unsigned mode=0;mode<CLOCK_MODE_COUNT;++mode){
        AppearancePrefs p={.theme=6,.notch=12,.solid=true,.dark=true,.save_grid=true,.clock=mode};
        FILE *f=tmpfile();assert(f&&appearance_write(f,p));rewind(f);AppearancePrefs r=appearance_read(f);fclose(f);
        assert(r.theme==6&&r.notch==12&&r.solid&&r.dark&&r.save_grid&&r.clock==mode);
    }
    char time[8],suffix[3];
    assert(status_clock_text(CLOCK_24H,0,0,true,time,suffix)&&!strcmp(time,"00:00")&&!suffix[0]);
    assert(status_clock_text(CLOCK_24H,23,59,true,time,suffix)&&!strcmp(time,"23:59"));
    assert(status_clock_text(CLOCK_12H,0,1,true,time,suffix)&&!strcmp(time,"12:01")&&!strcmp(suffix,"AM"));
    assert(status_clock_text(CLOCK_12H,12,0,true,time,suffix)&&!strcmp(time,"12:00")&&!strcmp(suffix,"PM"));
    assert(status_clock_text(CLOCK_12H,23,59,true,time,suffix)&&!strcmp(time,"11:59")&&!strcmp(suffix,"PM"));
    assert(!status_clock_text(CLOCK_HIDDEN,23,59,true,time,suffix));
    assert(!status_clock_text(CLOCK_24H,25,59,true,time,suffix));
    assert(!status_clock_text(CLOCK_24H,5,60,true,time,suffix));
    assert(!status_clock_text(CLOCK_24H,5,40,false,time,suffix));
    assert(status_battery_segments(0,4,true)==0);
    assert(status_battery_segments(4,4,true)==4);
    assert(status_battery_segments(0,0,true)==-1&&status_battery_segments(8,4,true)==-1);
    assert(status_battery_segments(0,4,false)==-1);
    for(unsigned max=1;max<255;++max) {
        int prev=0;
        for(unsigned level=0;level<=max;++level) {
            int now=status_battery_segments(level,max,true);
            assert(now>=prev&&now<=4);prev=now;
        }
        assert(prev==4);
    }
    assert(corner_clock.x+corner_clock.w<WIDTH&&corner_clock.y==HUD_TOP);
    assert(distinct(corner_clock,notch_bell)&&distinct(corner_clock,notch_toggle));
    assert(distinct(corner_clock,rest_hold_button)&&distinct(corner_clock,rest_lcd_button));
    assert(distinct(rest_battery_badge,rest_lcd_button)&&distinct(rest_battery_badge,corner_clock));
    assert(rest_battery_badge.w>=200 && rest_battery_badge.x>=WIDTH/2+80);
    battery_geometry(false);battery_geometry(true);
    assert(distinct(appearance_clock,appearance_save_grid)&&distinct(appearance_clock,appearance_resolution));
    puts("24h/12h/hidden preferences, clock format, unknown/charging-safe battery categories and HUD geometry passed");
}
"""
clock=ui[ui.index("static void draw_clock_layer(SDL_Renderer *out"):ui.index("static void draw_rest_controls_layer(SDL_Renderer *out")]
assert "touch_fx_warning" in clock and "view->gallery_full" in clock
assert "clock_cache[slot].key!=key" in clock and "SDL_CreateTextureFromSurface" in clock
assert "draw_clock_layer(pad_renderer,view,start);" in ui
assert "CLOCK_RASTER_SCALE=3" in ui and "area.w*CLOCK_RASTER_SCALE" in clock
assert "SDL_ScaleModeLinear" in clock and "clock_small_font" in ui
battery=ui[ui.index("static void draw_rest_battery("):ui.index("static void draw_rest(const UiView")]
assert "if(!view->resting || view->queue_open || view->offer_open)return;" in battery
assert "status_battery_segments" in battery and "controller_charging" in battery and tx("?") in battery
assert tx("Wii U Pro Controller") in battery and tx("Wii U GamePad") in battery
assert "cell.x+15" in battery and "cell.y+3" in battery
assert "draw_pro_family_icon" in battery and "cc_controller_depiction" in battery and "CC_TX_REMOTE_NUNCHUK_NAME" in battery
setup=(root/'setup_ui.inc').read_text(encoding='utf8')
display=setup[setup.index('static void shared_appearance_display('):setup.index('static void shared_control_tile(')]
assert tx("Resolución: %up") in display
assert "const unsigned heights[]={480,720,1080}" in display and "heights[o->tv]" in display
assert "shared_appearance_display(pane_rect(pane_wide,opt)" in ui
assert "shared_appearance_display(r,p,focus,i-10,o" in setup
assert tx("Wii U Pro Controller") in battery
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp);(tmp/"test.c").write_text(source,encoding="utf8")
    exe=tmp/("check.exe" if os.name=="nt" else "check")
    if shutil.which("cl"):
        cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"test.c","/Fe:"+str(exe)]
    else:
        cmd=["cc","-std=c11","-I"+str(root),"test.c","-o",str(exe)]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(exe)],cwd=tmp,check=True)

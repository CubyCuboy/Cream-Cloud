"""Steam shape stays tied to the filled Rest cup; idle workspace has no vapor."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
assert "edge=y<10?0:rest_cup_outline[i]" in ui
idx=ui.index("rest_cup_draw(out,rest_hold_button")
assert ui.index("if(view->resting && fill==100u)rest_steam(out,rest_hold_button,100u,ms)",idx)>idx
assert "const bool steam_due=view->resting && !view->rest_progress" in ui
assert "if(notch_options&NOTCH_REDUCE_MOTION)ms=0;" in ui
assert "SDL_DestroyTexture(rest_steam_layers[output])" in ui
panel=ui[ui.index("static void draw_rest_lcd_control("):ui.index("static void rest_hint_button(")]
assert "draw_pad_button_as" in panel and "PAD_L3" in panel and "PAD_R3" in panel and "\"zZ\"" not in panel
assert "CC_TX_LCD_CHORD_WAKE" in panel and "CC_TX_GAMEPAD_1246" in panel and "r.y+REST_LCD_EYE_H+3" in panel
assert "REST_DISPLAY_ASLEEP" in panel
assert "rest_display_update_wake_hint(display,view.resting,vpad_plus_held || wiimote_plus_held,display_now)" in main

source=r"""
#include "rest_steam.h"
#include <stdbool.h>
#include <assert.h>
int main(void){
    for(unsigned lane=0;lane<REST_STEAM_LANES;++lane)
        for(unsigned ms=0;ms<3600;ms+=17) {
            RestSteamShape full=rest_steam_shape(lane,100,ms);
            RestSteamShape half=rest_steam_shape(lane,50,ms);
            assert(full.y+full.h==11 && half.y+half.h==11 && full.y>=-1);
            assert(full.x>=0 && full.x+full.w<=44 && full.w>=8 && full.h>=8);
            assert(full.alpha>=174 && half.alpha>=59 && full.alpha>half.alpha);
            assert(!rest_steam_shape(lane,0,ms).alpha);
            unsigned last=0;
            for(unsigned fill=1;fill<=100;++fill) {
                unsigned current=rest_steam_shape(lane,fill,ms).alpha;
                assert(current>=last);last=current;
            }
        }
    for(unsigned y=0;y<REST_STEAM_H;++y){
        unsigned strong=0;
        for(unsigned x=0;x<REST_STEAM_W;++x)strong+=rest_steam_mask(x,y)>=100;
        if(y>=5)assert(strong>=3);
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    folder=Path(d)
    (folder/"check.c").write_text(source,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else [
        "cc","-std=c11","-I",str(root),"check.c","-o",exe]
    subprocess.run(cmd,cwd=folder,check=True)
    subprocess.run([str(folder/exe)],cwd=folder,check=True)
print("Rest steam: thick traced plumes remain at the rim, smoothly fade with the cup and become still with reduced motion.")

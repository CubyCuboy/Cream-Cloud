"""Check the Wii U rest gesture and welcome animation timing on the host."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import struct
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
main = (root / 'main.c').read_text(encoding='utf-8')
ui = (root / 'ui.c').read_text(encoding='utf-8')


def extract(source, start, end):
    return source[source.index(start):source.index(end, source.index(start))]


start = main.index('enum { REST_HOLD_MS')
hold_enum = main[start:main.index(';', start)+1]
step = hold_enum + extract(main, 'typedef struct { uint64_t started_ms; unsigned source;', 'static char saved_search_previous')
phase = extract(ui, 'static const struct { CcTextId kind,text; int key; } rest_hints', 'static void rest_center')
atlas_def = extract(ui, 'enum { REST_ART_COLS=', 'static uint8_t *rest_art;')
atlas_file = root.parent / 'shared/src/commonMain/composeResources/drawable/welcome_cafe_solid.png'
atlas_bytes = atlas_file.read_bytes()
assert struct.unpack('>II', atlas_bytes[16:24]) == (960, 480)
assert 'view.workspace_nav=false;dirty=true;' in main
assert 'draw_rest(view);\n        draw_notch(view);' in ui
assert 'return UI_DOCK_ALERTS;' in extract(ui, 'if(view->resting && !view->queue_open) {', 'if (view->gallery && view->media_detail')

# Prepared frames cover the entire display before switching scene, and reveal it at both ends.
import re
surface = (root / 'rest_pour_frames.inc').read_text(encoding='utf-8')
frames = [[int(x) for x in row.split(',')] for row in re.findall(r'\{([-\d,]+)\}', surface)]
assert len(frames) == 49 and all(len(row) == 56 for row in frames)
assert min(frames[0]) >= 480 and min(frames[-1]) >= 480
assert max(frames[len(frames)//2]) + 11 <= 0
assert 'view.resting=!view.resting;' in main and 'elapsed>=450' in main
assert 'audio_play(SOUND_REST_POUR);' in main
pcm = (root / 'content/rest-pour.pcm').read_bytes()
assert len(pcm) == 2*48000*900//1000
samples = struct.unpack(f'>{len(pcm)//2}h', pcm)
assert max(samples) > 2000 and min(samples) < -2000
assert abs(samples[0]) < 20 and abs(samples[-1]) < 20
skin = (root / 'rest_skin_masks.inc').read_text(encoding='utf-8')
assert 'EYE_MASK_FRAMES=33' in skin
assert all(name in skin for name in ('rest_cup_outline','rest_cup_inside','rest_eye_mask'))
cup = extract(ui, 'static void rest_cup_draw', '/* One HUD')
assert 'card(' not in cup and 'label(' not in cup
hud = extract(ui, 'static void draw_rest_controls_layer(SDL_Renderer *out', 'static void draw_launcher')
assert 'rest_cup_draw(out,rest_hold_button,cup_progress,view->resting);' in hud
assert "draw_rest_key(out,key,view,view->controller_kind<4,false);" in hud
assert "audio_rest_fill(!(rest.enter || remote_rest.enter) &&" in main
assert "rest_audio_ready(&rest_hold,&rest,rest_ms)" in main and "rest_audio_ready(&remote_rest_hold,&remote_rest,rest_ms)" in main
# New Now Playing slider guards join, rather than replace, the original
# Rest cup ownership check. Neither special control may become a saved-row drag.
touch_owner = next(line for line in main.splitlines() if "touch_started_in_saves = !view.now_playing" in line)
assert "!touch_rest_held && !view.resting" in touch_owner
assert "!view.now_playing && rest_touch!=UI_NOW_OPEN" in touch_owner
assert "touch_rest_held=!scroll_touch && (rest_touch==UI_REST_HOLD || rest_touch==UI_REST_RESUME)" in main
assert "draw_rest_logo(out" not in cup and "rest_glyph_draw(out,false" in cup
assert "const bool chord=view->wiimote_control;" in hud
assert "draw_rest_key(out,key,view,true,true);" in hud
assert "if(cup.plus_tap && ui_workspace_section(layout)>=0)buttons|=VPAD_BUTTON_ZL" in main
assert "if(remote_rest.short_plus && !view.resting && external_plus_kind!=CC_PAD_REMOTE)" in main
cap = extract(ui, "enum { REST_PLUS_W", "static void draw_rest_key")
layout = "typedef struct { int x,y,w,h; } Rect;\n" + extract(ui, "enum { HUD_EDGE", "static const Rect rest_player")
liquid = extract((root/'rest_steam.h').read_text(encoding='utf-8'), 'static inline unsigned rest_cup_liquid_alpha', 'static inline unsigned rest_steam_mask')
assert 'if(view->home)' not in hud and 'if(!ui_accelerated())dirty=true;' in main
rail = extract(main, 'const bool rail_touch', 'if (!view.resting &&')
assert 'VPAD_BUTTON_ZL' in rail and 'VPAD_BUTTON_ZR' not in rail
inspect = extract(main, 'static bool cloud_browser_input', 'static void toggle_mark')
assert 'hit==UI_CLOUD_INSPECT || (buttons&VPAD_BUTTON_ZR)' in inspect and 'VPAD_BUTTON_ZL' not in inspect


c = """
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "audio.h"
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned t)
{
    uint32_t c=255;
    for(int i=8;i<=24;i+=8)c|=((((a>>i)&255)*(255-t)+((b>>i)&255)*t)/255)<<i;
    return c;
}
#include "control_key_art.h"
#include "appearance_theme.h"
#include "graphite_material.h"
""" + step + atlas_def + phase + cap + layout + liquid + r"""
int main(void)
{
    RestHold h={0};
    RestInput r=rest_input(&h,1000,true,true,true,false,false,false);
    assert(r.mute_plus && !r.enter && !r.short_plus && r.progress==0 && r.filling);
    assert(!rest_audio_ready(&h,&r,1000));
    r=rest_input(&h,1149,true,false,true,false,false,false);
    assert(r.filling&&!rest_audio_ready(&h,&r,1149));
    r=rest_input(&h,1150,true,false,true,false,false,false);
    assert(r.filling&&rest_audio_ready(&h,&r,1150));
    r=rest_input(&h,2500,true,false,true,false,false,false);
    assert(r.mute_plus && !r.enter && r.progress==50 && r.arc_progress==1200 && r.filling);
    r=rest_input(&h,3999,true,false,true,false,false,false);
    assert(!r.enter && r.progress==99 && r.arc_progress==2399);
    r=rest_input(&h,4000,true,false,true,false,false,false);
    assert(r.enter && r.progress==0 && !r.filling);
    assert(!rest_audio_ready(&h,&r,4000));
    assert(!rest_input(&h,4200,false,false,true,false,false,false).enter);
    assert(!rest_input(&h,4300,false,false,false,true,false,false).short_plus);

    /* A quick tap keeps the original shortcut, an actual disconnect does not. */
    assert(rest_input(&h,6000,true,true,true,false,false,false).mute_plus);
    r=rest_input(&h,6030,true,false,false,true,false,false);
    assert(r.short_plus&&!rest_audio_ready(&h,&r,6030));
    assert(rest_input(&h,7000,true,true,true,false,false,false).mute_plus);
    assert(!rest_input(&h,7030,true,false,false,false,false,false).short_plus);
    assert(!rest_input(&h,7100,false,true,true,false,false,false).mute_plus);

    /* Swiping off the touch target cancels, and going back without retapping does not restart. */
    r=rest_input(&h,8000,true,false,false,false,true,true);
    assert(!rest_audio_ready(&h,&r,8000));
    r=rest_input(&h,8149,true,false,false,false,false,true);
    assert(!rest_audio_ready(&h,&r,8149));
    r=rest_input(&h,8150,true,false,false,false,false,true);
    assert(rest_audio_ready(&h,&r,8150));
    r=rest_input(&h,9500,true,false,false,false,false,true);
    assert(r.progress==50 && r.filling);
    r=rest_input(&h,9600,true,false,false,false,false,false);
    assert(!r.enter && !r.filling && !rest_audio_ready(&h,&r,9600));
    assert(!rest_input(&h,12000,true,false,false,false,false,true).enter);
    rest_input(&h,14000,true,false,false,false,true,true);
    assert(rest_input(&h,17000,true,false,false,false,false,true).enter);
    assert(!rest_input(&h,22000,false,false,false,false,false,false).enter);
    /* A modal appearing while the button is held cancels that entire gesture. */
    rest_input(&h,23000,true,true,true,false,false,false);
    assert(!rest_input(&h,23500,false,false,true,false,false,false).enter);
    assert(!rest_input(&h,27000,true,false,true,false,false,false).enter);
    assert(!rest_input(&h,28000,true,false,false,true,false,false).short_plus);
    r=rest_input(&h,29000,true,true,true,false,false,false);
    assert(!rest_audio_ready(&h,&r,29000));
    rest_abort_hold(&h);
    r=rest_input(&h,29200,true,false,true,false,false,false);
    assert(!r.filling&&!rest_audio_ready(&h,&r,29200));
    assert(!rest_input(&h,33000,true,false,true,false,false,false).enter);
    assert(!rest_input(&h,33010,true,false,false,true,false,false).short_plus);

    unsigned f,t;
    rest_phase(0,false,&f,&t); assert(f==0 && t==0);
    rest_phase(36,false,&f,&t); assert(f==0 && t==0);
    rest_phase(37,false,&f,&t); assert(f==1 && t==0);
    /* Wiimote uses independent RestHold; no lateral menu on press or after a consumed hold. */
    RestHold remote={0};
    r=rest_input(&remote,100000,true,true,true,false,false,false);
    assert(r.mute_plus && !r.short_plus && !r.enter && !rest_audio_ready(&remote,&r,100000));
    r=rest_input(&remote,100149,true,false,true,false,false,false);
    assert(!rest_audio_ready(&remote,&r,100149));
    r=rest_input(&remote,100150,true,false,true,false,false,false);
    assert(rest_audio_ready(&remote,&r,100150));
    r=rest_input(&remote,100230,true,false,false,true,false,false);
    assert(r.short_plus && !r.enter && !rest_audio_ready(&remote,&r,100230));
    assert(!rest_input(&remote,100250,true,false,false,false,false,false).short_plus);
    assert(!rest_input(&remote,101000,true,true,true,false,false,false).enter);
    assert(rest_input(&remote,104000,true,false,true,false,false,false).enter);
    assert(!rest_input(&remote,104010,true,false,false,true,false,false).short_plus);
    assert(!rest_input(&remote,106000,false,true,true,false,false,false).mute_plus);
    assert(!rest_input(&remote,109000,true,false,true,false,false,false).enter);
    assert(!rest_input(&remote,109100,true,false,false,true,false,false).short_plus);
    assert(!rest_input(&remote,110000,true,false,false,false,true,true).enter);
    assert(rest_input(&remote,113000,true,false,false,false,false,true).enter);
    r=rest_input(&remote,113020,true,false,false,false,false,false);
    assert(!r.short_plus && !r.enter);

    rest_phase(1000,false,&f,&t); assert(f==17 && t==0);
    rest_phase(12000,false,&f,&t); assert(f==0 && t==1);
    rest_phase(12000,true,&f,&t); assert(f==17 && t==1);
    rest_phase(72000,false,&f,&t); assert(f==0 && t==6 && rest_hints[t].key==PAD_A);
    rest_phase(132000,true,&f,&t); assert(f==17 && t==11);
    rest_phase((sizeof(rest_hints)/sizeof(rest_hints[0]))*12000,false,&f,&t); assert(f==0 && t==0);
    const uint32_t face=0xEEEEEEFF,edge=0x935121FF,legend=0x221106FF;
    assert(!rest_plus_pixel(0,0,0,CC_KEY_AERO,0,face,edge,legend));
    assert(rest_plus_pixel(REST_PLUS_W/2,REST_PLUS_H/2,0,CC_KEY_AERO,0,face,edge,legend)==legend);
    Rect plus=rest_plus_rect(rest_hold_button);
    assert(plus.x*2+plus.w==rest_hold_button.x*2+rest_hold_button.w);
    const int cup_y=rest_hold_button.y+1;
    assert(plus.y>=cup_y+REST_CUP_SHOWN_H+2 && plus.y+plus.h<=rest_hold_button.y+rest_hold_button.h);
    assert(rest_hold_button.y+rest_hold_button.h<=59 && rest_hold_button.x+rest_hold_button.w<=64);
    assert(rest_cup_liquid_alpha(30,0)==0 && rest_cup_liquid_alpha(30,1)>0);
    assert(rest_cup_liquid_alpha(12,99)<255 && rest_cup_liquid_alpha(12,100)==255);
    for(unsigned y=12;y<=30;++y)for(unsigned n=1;n<=100;++n)
        assert(rest_cup_liquid_alpha(y,n)>=rest_cup_liquid_alpha(y,n-1));
    unsigned dif=0;
    for(int y=0;y<REST_PLUS_H;++y)for(int x=0;x<REST_PLUS_W;++x)
        dif+=rest_plus_pixel(x,y,1,CC_KEY_AERO,0,face,edge,legend)!=rest_plus_pixel(x,y,2,CC_KEY_AERO,0,face,edge,legend);
    assert(dif>=5);
    /* C and Z remain physical labels under each of the three chosen schemes. */
    for(unsigned material=0;material<CC_KEY_MATERIALS;++material)for(unsigned family=0;family<3;++family){
        unsigned changed=0,opaque=0,pressed=0;
        for(int y=0;y<REST_PLUS_H;++y)for(int x=0;x<REST_PLUS_W;++x){
            uint32_t c=rest_plus_pixel(x,y,10+family*2,material,0,face,edge,legend),z=rest_plus_pixel(x,y,11+family*2,material,0,face,edge,legend);
            changed+=c!=z;opaque+=(c&255)>0;
            pressed+=c!=rest_plus_pixel(x,y,10+family*2,material,255,face,edge,legend);
        }
        assert(changed>12&&opaque>200&&pressed>0);
    }

    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    (path / 'check.c').write_text(spanish_c(c), encoding='utf-8')
    exe = 'check.exe' if os.name == 'nt' else 'check'
    args = ['cl', '/nologo', '/std:c11', '/utf-8', f'/I{root}', 'check.c'] if shutil.which('cl') else ['cc', '-std=c11', f'-I{root}', 'check.c', '-o', exe]
    subprocess.run(args, cwd=path, check=True)
    subprocess.run([str(path / exe)], cwd=path, check=True)
print('Rest gesture, original shortcut, touch cancellation and shared welcome atlas passed.')

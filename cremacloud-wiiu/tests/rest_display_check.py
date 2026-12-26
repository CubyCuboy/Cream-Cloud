"""Portable clock/state check for the Wii U rest-mode GamePad eyelids."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = r"""
#include "rest_display.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    RestDisplay display={0};
    assert(rest_display_coverage(&display,255)==0);
    assert(rest_power_action(&display,false,false,true,true)==REST_POWER_NONE);
    assert(rest_power_action(&display,true,false,false,false)==REST_POWER_NONE);
    assert(rest_power_action(&display,true,true,true,true)==REST_POWER_NONE);
    assert(rest_power_action(&display,true,false,true,false)==REST_POWER_SLEEP);
    assert(rest_power_action(&display,true,false,false,true)==REST_POWER_SLEEP);
    rest_display_close(&display,1000);
    unsigned prev=0;
    for(unsigned t=0;t<=REST_DISPLAY_CLOSE_MS;++t) {
        unsigned cover=rest_display_coverage(&display,1000+t);
        assert(cover>=prev && cover<=255);
        prev=cover;
    }
    rest_display_presented(&display,1000+REST_DISPLAY_CLOSE_MS-1);
    assert(!rest_display_can_sleep(&display,true));
    rest_display_presented(&display,1000+REST_DISPLAY_CLOSE_MS);
    assert(!rest_display_can_sleep(&display,false));
    assert(rest_display_can_sleep(&display,true));
    assert(rest_power_action(&display,true,false,false,true)==REST_POWER_NONE);
    assert(rest_power_action(&display,true,false,true,false)==REST_POWER_WAKE);
    display.phase=REST_DISPLAY_ASLEEP;
    assert(rest_power_action(&display,true,false,false,true)==REST_POWER_NONE);
    assert(rest_power_action(&display,true,true,true,false)==REST_POWER_WAKE);
    assert(rest_display_coverage(&display,2000)==255);
    assert(!rest_display_can_sleep(&display,true));
    assert(!rest_display_update_wake_hint(&display,true,true,1500));
    assert(!rest_display_update_wake_hint(&display,true,true,1500+REST_WAKE_HOLD_HINT_MS-1));
    assert(rest_display_update_wake_hint(&display,true,true,1500+REST_WAKE_HOLD_HINT_MS));
    assert(display.phase==REST_DISPLAY_ASLEEP && display.wake_hint_until_ms==1500+REST_WAKE_HOLD_HINT_MS+REST_WAKE_HINT_DURATION_MS);
    assert(!rest_display_update_wake_hint(&display,true,false,2020));
    rest_display_open(&display,2050);
    assert(!display.wake_hint_until_ms && !display.blocked_plus_held);
    assert(rest_display_coverage(&display,2050)==255);
    prev=255;
    for(unsigned t=0;t<=REST_DISPLAY_OPEN_MS;++t) {
        unsigned cover=rest_display_coverage(&display,2050+t);
        assert(cover<=prev);
        prev=cover;
    }
    assert(!prev);
    rest_display_close(&display,3000);
    prev=rest_display_coverage(&display,3100);
    assert(prev>0 && prev<255);
    rest_display_open(&display,3100);
    assert(rest_display_coverage(&display,3100)==prev);
    assert(rest_display_coverage(&display,3100+REST_DISPLAY_OPEN_MS)==0);
    assert(!rest_display_can_sleep(&display,true));
    display.phase=REST_DISPLAY_ASLEEP;
    assert(!rest_display_update_wake_hint(&display,true,true,4000));
    assert(rest_display_update_wake_hint(&display,true,true,4450));
    assert(rest_display_update_wake_hint(&display,true,true,7150));
    assert(!display.wake_hint_until_ms && !rest_display_update_wake_hint(&display,true,true,7200));
    assert(!rest_display_update_wake_hint(&display,true,false,7250));
    assert(!rest_display_update_wake_hint(&display,true,true,7300));
    assert(rest_display_update_wake_hint(&display,true,true,7750));
    bool latched=false;
    assert(!rest_lcd_chord_edge(true,true,false,&latched));
    assert(rest_lcd_chord_edge(true,true,true,&latched));
    assert(!rest_lcd_chord_edge(true,true,true,&latched));
    assert(!rest_lcd_chord_edge(false,false,false,&latched) && latched);
    assert(!rest_lcd_chord_edge(true,true,true,&latched));
    assert(!rest_lcd_chord_edge(true,false,false,&latched));
    assert(rest_lcd_chord_edge(true,true,true,&latched));
    puts("GamePad eyelids, stick chord edge and bounded keep-+ wake advisory passed.");
    return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="cream-rest-display-") as path:
    tmp = Path(path)
    test = tmp / "test.c"
    test.write_text(source, encoding="utf-8")
    exe = tmp / ("check.exe" if os.name == "nt" else "check")
    if os.name == "nt" and shutil.which("cl"):
        cmd=["cl", "/nologo", "/std:c11", "/W4", "/I" + str(root), str(test), "/Fe:" + str(exe)]
    else:
        cmd=[os.environ.get("CC","cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(root), str(test), "-o", str(exe)]
    subprocess.run(cmd, cwd=tmp, check=True)
    subprocess.run([str(exe)], cwd=tmp, check=True)
main=(root / "main.c").read_text(encoding="utf-8")
ui=(root / "ui.c").read_text(encoding="utf-8")
assert "VPADSetLcdMode(VPAD_CHAN_0,VPAD_LCD_OFF)" in main
assert "VPAD_LCD_STANDBY" not in main
assert "VPADSetLcdMode(VPAD_CHAN_0,VPAD_LCD_ON)" in main
assert "rest_display_can_sleep(display,lcd_trigger_released)" in main
assert "draw_gamepad_eyelids(pad_renderer,view,start)" in ui
assert "draw_gamepad_eyelids(renderer,view,start)" not in ui
assert "const uint32_t lcd_chord=VPAD_BUTTON_STICK_L|VPAD_BUTTON_STICK_R;" in main
assert "gamepad_chord=rest_lcd_chord_edge(pad_sample" in main
assert "gamepad_chord,gamepad_live && (hit==UI_REST_SLEEP||external_lcd_request)" in main
assert "buttons=(buttons&~lcd_chord)|(external_buttons&lcd_chord)" in main
assert "gamepad_plus=pad_sample && (pad.trigger&VPAD_BUTTON_PLUS)" in main
assert "gamepad_plus,vpad_plus_held,gamepad_plus_release" in main
assert "index==CONTROL_TOUCH_OPTION && !gamepad_a && !gamepad_touch_hit" in main
assert "(view.resting || !audio_picker_busy())" in main
assert "can_rest && (view.resting || !action_plus)" in main
assert "view.rest_display.phase==REST_DISPLAY_LIVE && !view.rest_pour_started && !view.queue_open" in main
assert "can_rest = !view.music_exit_prompt && !view.setup.active && !view.drop_plan && !view.alerts_modal && !(view.settings_open && view.settings_page==UI_NOTCH_PREVIEW_PAGE)" in main
assert "rest_lcd_owned && retry<4" in main

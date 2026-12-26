"""Real sampled controller data; diagnostics are passive unless explicitly requested."""
import tempfile, subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[1]
src=r'''
#include <assert.h>
#include "diagnostics.h"
int main(void){
    CcBattery b=cc_gamepad_battery(4);
    CcDiagPad p=cc_diag_pad(b,100,100,CC_PAD_BIT(PAD_A)|CC_PAD_BIT(PAD_B),false);
    assert(p.live&&p.battery.valid&&p.battery.level==4&&p.battery.max==6);
    char out[64];cc_diag_buttons(out,sizeof(out),p);assert(!strcmp(out,"A B"));
    p=cc_diag_pad(b,100,400,CC_PAD_BIT(PAD_A),false);assert(p.live&&!p.buttons);
    p=cc_diag_pad(b,100,2601,CC_PAD_BIT(PAD_A),false);assert(!p.live&&!p.battery.valid&&!p.buttons);
    p=cc_diag_pad(b,100,1,0,false);assert(!p.live);
    b=cc_external_battery(CC_PAD_REMOTE,3,false);
    p=cc_diag_pad(b,100,100,CC_PAD_BIT(PAD_X)|CC_PAD_BIT(PAD_Y)|CC_PAD_BIT(PAD_ZR)|CC_PAD_BIT(PAD_ZL),true);
    cc_diag_buttons(out,sizeof(out),p);assert(!strcmp(out,"1 2 Z C"));
    b=cc_external_battery(CC_PAD_PRO,8,false);p=cc_diag_pad(b,100,100,0,false);assert(p.live&&!p.battery.valid);
}
'''
with tempfile.TemporaryDirectory() as d:
    f=Path(d)/'test.c';f.write_text(src);out=Path(d)/'check'
    subprocess.run(['cc','-std=c11','-Wall','-Wextra','-I',str(root),str(f),'-o',str(out)],check=True)
    subprocess.run([str(out)],check=True)
m=(root/'main.c').read_text();ui=(root/'ui.c').read_text();inp=(root/'diagnostics_input.inc').read_text()
assert m.index('if(update_ready_fence()){')<m.index('The raw action test owns input')<m.index('const uint32_t scroll_nav=')
assert 'scroll_now-d->escape_since>=1000' in m and 'goto update_input_finished' in m
assert 'live&&audio_level(2)>0' in inp and 'controller_rumble_pulse(pulse,12' in inp
assert 'drive_diagnostic_start()' in inp and 'history_pending_entry=true;open_section(UI_HISTORY)' in m
assert 'current_transfer!=view.dock_transfer_key' in m and 'hit==UI_DOCK_OPERATION_OPEN' in m
assert 'ui_notch_music_available(view)&&contains(notch_music_button,x,y)' in ui
print('Observed controller freshness/battery/button mappings, input priority, bounded explicit vibration, Drive/network actions, and Notch direct activity/music routes passed.')

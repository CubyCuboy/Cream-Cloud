"""Battery readings and haptic pacing; no hardware used by this host test."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text(encoding='utf8')
plus=main[main.index("static void external_plus_lost(int channel)\n{"):main.index("static void controller_rumble_tick")]
code=r"""
#include <assert.h>
#include "controller_status.h"
static unsigned external_plus_kind,external_plus_epoch;
static int external_plus_channel=-1;
static uint64_t external_plus_seen;
static bool wiimote_plus_held,wiimote_plus_pressed,wiimote_plus_released;
"""+plus+r"""
int main(void){
    external_plus_poll(1,CC_PAD_PRO,true,true,false,100);
    assert(wiimote_plus_pressed && wiimote_plus_held && external_plus_channel==1);
    wiimote_plus_pressed=false;
    external_plus_poll(2,CC_PAD_REMOTE,true,true,false,110);
    assert(external_plus_channel==1 && !wiimote_plus_pressed && external_plus_kind==CC_PAD_PRO);
    external_plus_poll(1,CC_PAD_PRO,false,true,false,120);
    assert(wiimote_plus_held && external_plus_seen==120);
    external_plus_poll(1,CC_PAD_PRO,false,false,true,140);
    assert(wiimote_plus_released && !wiimote_plus_held && external_plus_channel==-1);
    external_plus_poll(2,CC_PAD_REMOTE,true,true,false,140);
    assert(external_plus_channel==-1);
    wiimote_plus_released=false;
    external_plus_poll(2,CC_PAD_REMOTE,true,true,false,150);
    unsigned before=external_plus_epoch;
    external_plus_lost(2);
    assert(external_plus_epoch==before+1);
    assert(!wiimote_plus_held && external_plus_channel==-1);

    CcBattery b=cc_gamepad_battery(0);
    assert(b.valid && b.charging && b.max==6);
    b=cc_gamepad_battery(6);assert(b.valid && !b.charging && b.level==6);
    assert(!cc_gamepad_battery(7).valid);
    b=cc_external_battery(CC_PAD_REMOTE,0,false);
    assert(b.valid && !b.charging && b.level==0 && b.max==4);
    b=cc_external_battery(CC_PAD_PRO,2,true);assert(b.valid && b.charging && b.level==2);
    assert(!cc_external_battery(CC_PAD_CLASSIC,5,false).valid);
    const uint8_t source[2]={0xff,0x00};
    uint8_t a[15],c[15];
    assert(cc_scale_motor(source,16,0,a)==0);
    assert(cc_scale_motor(source,16,50,a)==4);
    assert(cc_scale_motor(source,16,100,c)==8);
    assert(c[0]==255 && c[1]==0);
    CcRumble r={.bits=16,.began=100,.enabled=true};
    memcpy(r.pattern,c,sizeof(c));
    assert(!cc_rumble_state(&r,99) && r.enabled);
    assert(cc_rumble_state(&r,100));assert(cc_rumble_state(&r,211));
    assert(!cc_rumble_state(&r,228));assert(r.enabled);
    assert(!cc_rumble_state(&r,356));assert(!r.enabled);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    d=Path(d);(d/'check.c').write_text(code)
    exe=d/('check.exe' if os.name=='nt' else 'check')
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c','/Fe:'+str(exe)] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',str(exe)]
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(exe)],cwd=d,check=True)
main=(root/'main.c').read_text(encoding='utf8')
assert 'WPADGetBatteryLevel((WPADChan)channel)' in main
assert 'WPADControlMotor((WPADChan)rumble_channel,motor)' in main
assert 'if(!audio_paused)controller_rumble_stop();' in main
assert main.rindex('controller_rumble_stop();') < main.rindex('send_queue_shutdown();')
assert 'controller_select(CC_PAD_GAMEPAD,-1)' in main
assert 'OSTicksToCalendarTime(OSGetTime(),&calendar)' in main
assert 'external_plus_poll(channel,kind,' in main
print("Battery levels, charging, pulse duty, end cutoff, active routing and Wii U clock passed.")

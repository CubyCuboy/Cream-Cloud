"""Rest controller opt-in, physical disconnect safety and order/effect geometry."""
from pathlib import Path
import os,shutil,subprocess,tempfile,re
root=Path(__file__).resolve().parents[1]
m=(root/'main.c').read_text('utf8');u=(root/'ui.c').read_text('utf8')
auto=m[m.index('if(VPADSetLcdMode(VPAD_CHAN_0,VPAD_LCD_OFF)==0)'):m.index('display->phase==REST_DISPLAY_ASLEEP && power==REST_POWER_WAKE')]
assert auto.index('display->phase=REST_DISPLAY_ASLEEP;')<auto.index('rest_controller_auto_allowed')
assert 'WPADDisconnect' not in auto and 'rest_disconnect_controller(ch,gamepad_live)' in auto
helper=m[m.index('static void rest_disconnect_controller('):m.index('static void external_plus_lost(int channel)\n{')]
assert 'WPADDisconnect((WPADChan)channel);' in helper and 'VPADSetLcdMode' not in helper and 'OSShutdown' not in helper
assert 'rest_controller_plan(action,mask,(int)view.rest_power_keep,fresh_gamepad,' in m and 'rest_power_unchanged(&view)' in m and 'rest_power_generations[ch]!=external_episode[ch].generation' in m
assert "if(index==CONTROL_POWER_SETTINGS)" in m
assert "if(index==CONTROL_SENSOR_BAR)" in m
assert "VPADSetSensorBar(VPAD_CHAN_0,TRUE)" in m and "VPADSetSensorBar(VPAD_CHAN_0,FALSE)" not in m
assert "view.settings_page!=UI_INPUT_SETTINGS_PAGE" in m
assert "hit==UI_REST_CONTROLLERS" not in m
assert 'view.rest_order_phase=before==1?2:1' in m and 'view.rest_order_since=rest_order_reverse_since' in m
assert 'audio_set_music_order((MusicOrder)view.rest_order_selected)' in m
assert 'UI_REST_ORDER_OPEN' in u and 'UI_REST_ORDER_0-(int)i' in u
assert 'view->rest_order_phase' in u and 'rest_order_offset(view,' in u
assert 'audio_preview_cue((SoundCue)(view.settings_selected-2))' in m
assert 'audio_cycle_effect_choice((SoundCue)(index-2),dir)' in m
assert 'UI_EFFECT_PREVIEW_0-(int)(first+i-2)' in u
def extract(name):
    match=re.search(r'\b'+name+r'=\{(-?\d+,-?\d+,\d+,\d+)\}',u)
    assert match,name
    return tuple(map(int,match.group(1).split(',')))
def contains(a,b):return a[0]<=b[0] and a[1]<=b[1] and a[0]+a[2]>=b[0]+b[2] and a[1]+a[3]>=b[1]+b[3]
def disjoint(a,b):return a[0]+a[2]<=b[0] or b[0]+b[2]<=a[0] or a[1]+a[3]<=b[1] or b[1]+b[3]<=a[1]
bars=[extract(name) for name in ['rest_music_prev','rest_music_play','rest_music_next','rest_music_mute','rest_music_loop','rest_music_order','rest_music_rockola']]
outer=extract('rest_player')
for i,b in enumerate(bars):
    assert contains(outer,b)
    assert all(disjoint(b,a) for a in bars[:i])
order=extract('rest_order_panel');controller=extract('rest_controller_panel')
row_policy=re.search(r'static Rect rest_order_row\(unsigned i,int dy\)\{return \(Rect\)\{(\d+),(\d+)\+\(int\)i\*(\d+)\+dy,(\d+),(\d+)\};\}',u)
assert row_policy
rx,ry,rstep,rw,rh=map(int,row_policy.groups())
for i in range(3):assert contains(order,(rx,ry+rstep*i,rw,rh))
assert controller[2]>=790 and controller[3]>=420 and contains((0,48,854,432),controller)
def repeat_rect(name,anchor):
    pattern=(r"static Rect "+name+r"\(unsigned i\)\{return \(Rect\)\{(\d+),(\d+)\+\(int\)"+anchor+r"\*(\d+),(\d+),(\d+)\};\}")
    match=re.search(pattern,u);assert match,name
    x,y,p,w,h=map(int,match.groups());return lambda i:(x,y+p*i,w,h)
left=repeat_rect("rest_controller_row","i");right=repeat_rect("rest_power_row",r"\(i-REST_POWER_ALL\)")
rows=[left(i) for i in range(5)]+[right(i) for i in range(4)]
for i,r in enumerate(rows):
    assert contains(controller,r) and r[3]>=50
    assert all(disjoint(r,a) for a in rows[:i])
confirm=extract("rest_disconnect_panel")
assert contains(controller,confirm)
assert contains(confirm,extract("rest_disconnect_no")) and contains(confirm,extract("rest_disconnect_yes"))
assert disjoint(extract("rest_disconnect_no"),extract("rest_disconnect_yes"))
assert 'if(power){sc_close();alerts_blur();draw_rest_controllers(view);}' in u
assert 'view.rest_sleep_disconnect=view.rest_sleep_choice!=0;' in m
assert 'rest_controller_auto_allowed(view.rest_sleep_disconnect,true,gamepad_live,' in m
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include "rest_controller_power.h"
int main(int argc,char **argv){
 assert(argc==2);
 assert(!rest_disconnect_preference(argv[1]));
 assert(rest_save_disconnect_preference(argv[1],true)&&rest_disconnect_preference(argv[1]));
 assert(rest_save_disconnect_preference(argv[1],false)&&!rest_disconnect_preference(argv[1]));
 assert(!rest_sensor_preference(argv[1]));
 assert(rest_save_sensor_preference(argv[1],true)&&rest_sensor_preference(argv[1]));
 assert(!rest_disconnect_preference(argv[1]));
 assert(rest_save_sensor_preference(argv[1],false)&&!rest_sensor_preference(argv[1]));
 RestSensorAuto sensor={0};
 assert(!rest_sensor_should_enable(&sensor,false,true,true));
 assert(!rest_sensor_should_enable(&sensor,true,true,false));
 assert(rest_sensor_should_enable(&sensor,true,true,true));
 assert(!rest_sensor_should_enable(&sensor,true,true,true));
 assert(!rest_sensor_should_enable(&sensor,true,false,true));
 assert(rest_sensor_should_enable(&sensor,true,true,true));
 assert(!rest_sensor_should_enable(&sensor,true,true,false));
 assert(rest_sensor_should_enable(&sensor,true,true,true));
 assert(!rest_sensor_should_enable(&sensor,false,true,true));
 assert(rest_sensor_should_enable(&sensor,true,true,true));
 for(unsigned e=0;e<2;++e)for(unsigned l=0;l<2;++l)for(unsigned g=0;g<2;++g)for(unsigned o=0;o<2;++o)
    assert(rest_controller_auto_allowed(e,l,g,o)==(e&&l&&g&&!o));
 for(unsigned mask=0;mask<16;++mask)for(unsigned channel=0;channel<5;++channel)
 for(unsigned g=0;g<2;++g)for(unsigned live=0;live<2;++live){
    bool allowed=channel<4&&live&&(mask&(1u<<channel))&&(g||(mask&~(1u<<channel)));
    assert(rest_controller_single_allowed(mask,channel,g,live)==allowed);
 }
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    path=Path(d); mount=path/'sd';(mount/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True)
    (path/'check.c').write_text(fixture,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=path,check=True);subprocess.run([str(path/exe),str(mount)],cwd=path,check=True)
print('Rest: opt-in LCD-only disconnect, individual last-controller guard, order popup input and non-overlapping playback bar passed.')

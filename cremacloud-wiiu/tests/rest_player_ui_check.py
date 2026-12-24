"""Rest player interaction and cache management: use actual UI and main handlers."""
from pathlib import Path
import os, re, tempfile, shutil, subprocess
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text(encoding='utf-8')
ui=(root/'ui.c').read_text(encoding='utf-8')
start=main.index('                    if(view.rest_volume_tap &&')
end=main.index('                } else if(view.rest_volume_open',start)
button=main[start:end]
tick_start=main.index('            if(view.rest_volume_tap && rest_now-view.rest_volume_tap>370)')
tick_end=main.index('            if(view.rest_order_phase==2)',tick_start)
tick=main[tick_start:tick_end]
fixture=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
static struct {uint64_t rest_volume_tap;bool rest_volume_open,rest_rockola,rest_seek_open;} view;
static bool dirty;
static bool audio_has_tracks(void){return true;}
static bool audio_music_output_available(void){return true;}
static unsigned mutes;
enum{SOUND_TAB,SOUND_OPEN};
static void audio_play(int cue){(void)cue;}
static void audio_toggle_music_silence(void){++mutes;}
static void tick(uint64_t rest_now) {
'''+tick+r'''
}
static void press(uint64_t now) {
    tick(now);
'''+button+r'''
}
int main(void) {
    press(1000);assert(!view.rest_volume_open && mutes==0);
    press(1250);assert(!view.rest_volume_open && mutes==1 && !view.rest_volume_tap);
    press(3000);assert(!view.rest_volume_open && mutes==1);
    tick(3371);assert(view.rest_volume_open && mutes==1);
    press(4000);press(4200);assert(view.rest_volume_open && mutes==2);
    press(5000);tick(5371);assert(!view.rest_volume_open && mutes==2);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(fixture,encoding='utf-8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
boxes={k:tuple(map(int,v.split(','))) for k,v in re.findall(r'(rockola_frame|rockola_back|rockola_parent|rockola_library|rest_music_rockola|rest_volume_panel|rest_volume_down|rest_volume_up)=\{([\d,]+)\}',ui)}
def in_rect(a,b):
    x,y,w,h=a; X,Y,W,H=b
    return X<=x<x+w<=X+W and Y<=y<y+h<=Y+H
for x in ('rockola_back','rockola_parent','rockola_library'):assert in_rect(boxes[x],boxes['rockola_frame'])
for x in ('rest_volume_down','rest_volume_up'):assert in_rect(boxes[x],boxes['rest_volume_panel'])
assert 'if(view.rest_rockola)' in main and 'audio_rockola_select(index)' in main
assert 'audio_rockola_stop();view.rest_rockola=false' not in main
assert 'if(imported==1&&!automatic_rockola)view.rest_rockola=false' in main
assert 'media_cache_slice(&maintenance,group)' in main and 'maintenance_group==4' in main
assert 'view.media_cache_count=maintenance.files[4]' in main
assert 'if(view->resting && fill==100u)rest_steam(out,rest_hold_button,100u,ms)' in ui and 'steam_due || meter_due' in ui
print('Rest: single A opens volume, double tap mute, Rockola, persistent gallery cache controls and steam hook passed.')

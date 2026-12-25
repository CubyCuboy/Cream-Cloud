"""IPv4 keyboard is a closed input alphabet; demo cannot invoke live transfer actions."""
from pathlib import Path
import os, subprocess, tempfile, shutil
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
header=(root/'ui.h').read_text(encoding='utf8')
def cut(s,a,b):
    i=s.index(a)
    return s[i:s.index(b,i)]
codes=cut(header,'enum { UI_KEY_LAYER','size_t ui_move_key')
source=r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include "search_suggestions.h"
typedef struct{int x,y,w,h;}Rect;
enum{WIDTH=854,HEIGHT=480};
static const Rect saved_button={36,408,177,44};
typedef struct{bool lan_ip_open,numeric_keys,drive_rename_open,save_search;char lan_ip[24],rename[241],query[41];CcSearchSuggestions search_suggestions;unsigned upload_prompt_step,shift_mode;size_t key_selected;uint64_t last_shift;bool settings_open;unsigned settings_page;struct {bool keyboard;char draft[64];} help;}UiView;
enum {UI_HELP_PAGE=24};
#define OSMillisecondsToTicks(x) (x)
static uint64_t OSGetSystemTime(void){return 100;}
""" + codes + cut(ui,'static bool search_keyboard_context(','bool ui_search_pick(') + r"""
int main(void){
    UiView v={.lan_ip_open=true,.numeric_keys=true};
    for(unsigned i=0;i<UI_KEY_COUNT;++i){
        bool expected=i<=10||i==UI_KEY_ERASE||i==UI_KEY_SPACE||i==UI_KEY_SUBMIT||i==UI_KEY_CLOSE;
        assert(key_visible(&v,i)==expected);
    }
    assert(!ui_edit_query(&v,11)&&!ui_edit_query(&v,UI_KEY_LAYER)&&!ui_edit_query(&v,UI_KEY_SHIFT));
    assert(ui_edit_query(&v,UI_KEY_SPACE));
    unsigned addr[]={0,10,1,10,2,10,3};
    for(unsigned i=0;i<sizeof(addr)/sizeof(addr[0]);++i)assert(ui_edit_query(&v,addr[i]));
    assert(ui_edit_query(&v,UI_KEY_SPACE));
    assert(!strcmp(v.lan_ip," 1.2.3.4 "));
    assert(ui_edit_query(&v,UI_KEY_ERASE)&&!strcmp(v.lan_ip," 1.2.3.4"));
    for(unsigned i=0;i<UI_KEY_COUNT;++i)if(key_visible(&v,i)){
        Rect a=key_rect_for(&v,i);
        for(unsigned j=0;j<i;++j)if(key_visible(&v,j)){
            Rect b=key_rect_for(&v,j);
            assert(a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y);
        }
    }
    return 0;
}
"""
assert 'inet_pton(AF_INET,normalized,&address)==1' in main
assert 'while(digits && start[digits-1]==' in main
demo=cut(ui,'static const UiView *notch_preview_view(const UiView *view)\n{','enum { NOTCH_MOTION_MS=')
assert 'demo.notch_demo=true;demo.queue=&simulated_queue' in demo
assert 'return &demo;' in demo and 'draw_notch(view);' in demo
assert 'view=notch_preview_view(view);' in ui
assert 'draw_dock_panel(view)' in ui and 'const int notch=notch_goal(view)' in ui
assert 'ui_toggle_notch_setting' in main
assert '192.0.2.1' in demo and '192.0.2.2' in demo
assert 'return view->notch_demo?&simulated:drive_view()' in ui
handler=cut(main,'/* Dedicated preview consumes every interaction','int rail=ui_workspace_section')
assert 'buttons=0;hit=UI_NONE;' in handler
for forbidden in ('connection_request_', 'connection_queue_', 'send_queue_', 'lan_resolve_offer', 'drive_upload', 'open_section('):
    assert forbidden not in handler
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(source,encoding='utf8')
    name='check.exe' if os.name=='nt' else 'check'
    args=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',name]
    subprocess.run(args,cwd=tmp,check=True)
    subprocess.run([str(p/name)],cwd=tmp,check=True)
print("Dedicated IPv4 keypad alphabet/geometry, trimming and isolated notch simulation passed.")

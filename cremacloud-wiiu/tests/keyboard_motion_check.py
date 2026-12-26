"""Immediate query edits and one bounded, non-queued animation for the latest key."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
main=(root/"main.c").read_text("utf8");ui=(root/"ui.c").read_text("utf8")
def fn(src,name):
    a=src.index(name);return src[a:src.index("\n}",a)+2]
edit=fn(ui,"bool ui_edit_query(")
wrapper=fn(main,"static bool keyboard_edit(")
motion=ui[ui.index("enum { KEY_PULSE_MS="):ui.index("static int cloud_measure(const char *text,int size);",ui.index("enum { KEY_PULSE_MS="))]
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
enum {UI_KEY_LAYER=26,UI_KEY_SHIFT,UI_KEY_ERASE,UI_KEY_SPACE,UI_KEY_SUBMIT,UI_KEY_CLOSE,UI_KEY_CLEAR,UI_KEY_SUGGEST0,UI_KEY_COUNT=UI_KEY_SUGGEST0+3,NOTCH_REDUCE_MOTION=1};
enum {UI_HELP_PAGE=24};
typedef uint64_t OSTime;
typedef struct {
    char lan_ip[41],rename[241],query[41];
    bool lan_ip_open,drive_rename_open,save_search,numeric_keys;
    unsigned upload_prompt_step,shift_mode;
    uint64_t last_shift,key_pulse_at;size_t key_selected,key_pulse_key;
    bool settings_open;unsigned settings_page;struct {bool keyboard;char draft[64];} help;
} UiView;
static OSTime now=100;
static OSTime OSGetSystemTime(void){return now;}
#define OSMillisecondsToTicks(a) (a)
#define OSTicksToMilliseconds(a) (a)
static unsigned notch_options;
static bool key_visible(const UiView *v,size_t key){(void)v;(void)key;return true;}
static char key_char(const UiView *v,size_t key){(void)v;return 'a'+(char)key;}
"""+edit+"\n"+wrapper+"\n"+motion+r"""
int main(void){
 UiView v={.save_search=true};
 assert(keyboard_edit(&v,0)&&!strcmp(v.query,"a")&&v.key_pulse_at==100&&v.key_pulse_key==0);
 now=101;assert(keyboard_edit(&v,1)&&!strcmp(v.query,"ab")&&v.key_pulse_at==101&&v.key_pulse_key==1);
 now=102;assert(keyboard_edit(&v,UI_KEY_SPACE)&&!strcmp(v.query,"ab ")&&v.key_pulse_key==UI_KEY_SPACE);
 now=103;assert(keyboard_edit(&v,UI_KEY_ERASE)&&!strcmp(v.query,"ab")&&v.key_pulse_key==UI_KEY_ERASE);
 assert(keyboard_motion_due(&v,103));key_pulse_painted=103;key_pulse_live=true;
 assert(keyboard_motion_due(&v,202)&&keyboard_motion_due(&v,203)); /* final settled paint */
 key_pulse_live=false;assert(!keyboard_motion_due(&v,203));
 notch_options=NOTCH_REDUCE_MOTION;
 now=300;assert(keyboard_edit(&v,2)&&!strcmp(v.query,"abc")&&!keyboard_motion_due(&v,300));
 notch_options=0;v.save_search=false;v.settings_open=true;v.settings_page=UI_HELP_PAGE;v.help.keyboard=true;
 now=301;assert(keyboard_edit(&v,0)&&!strcmp(v.help.draft,"a")&&!strcmp(v.query,"abc")&&keyboard_motion_due(&v,301));
 now=302;assert(keyboard_edit(&v,UI_KEY_CLEAR)&&!v.help.draft[0]&&v.key_pulse_key==UI_KEY_CLEAR&&keyboard_motion_due(&v,302));
 v.help.keyboard=false;assert(!keyboard_motion_due(&v,302));
 puts("Immediate typing, space, erase, latest-key pulse and reduced-motion bypass passed.");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/"check.c").write_text(source,"utf8")
    args=["cl","/nologo","/std:c11","/utf-8","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o","check"]
    subprocess.run(args,cwd=p,check=True)
    subprocess.run([str(p/("check.exe" if os.name=="nt" else "check"))],cwd=p,check=True)

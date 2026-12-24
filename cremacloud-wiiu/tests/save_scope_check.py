'''Run real Wii U save scope helpers against synthetic game/profile data.'''
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text(encoding='utf8')
ui=(root/'ui.c').read_text(encoding='utf8')
queue=(root/'send_queue.c').read_text(encoding='utf8')
drive=(root/'drive.c').read_text(encoding='utf8')
scope=main[main.index('static bool begin_save_scope('):main.index('/* Use the existing slot creation/verified upload path,')]
# No direct-all branch: all contextual operations enter scope, and target SEND enters confirm.
assert 'begin_save_scope(destination,action!=UI_SAVE_MANAGE)' in main
assert '.page=TRANSFER_TARGETS,.all=true' not in main
assert 'drive_upload_save(view.game_selected,0,true' not in main
assert 't->action=1;t->page=TRANSFER_CONFIRM;' in main
assert 'if(!chosen){free(catalog);' in queue
assert 'drive_confirm_upload("","");' not in main and 'drive_slot_accept()' in main
assert 'drive_transfer_control(TRANSFER_CANCEL)' in main and 'view.transfer_cancelling=true' in drive
assert 'view.trash_state=trash_confirmed&&ok()?CLOUD_TRASH_OK:CLOUD_TRASH_FAILED;' in drive
assert 'proto_save_date' not in ui
assert '{UI_SAVE_REVIEW,UI_SAVE_VERSION_HISTORY,UI_SAVE_FAVORITE,UI_NONE}' in ui
source=r'''
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
typedef struct {uint64_t title_id;bool usb;} SaveExport;
enum {TRANSFER_SCOPE=1};
typedef struct {unsigned page,action,scope_choice;bool fixed_action,scope_required,scope_confirmed,scope_usb,all,scope_favorite_pending;uint64_t scope_title;uint32_t scope_profile_id;size_t scope_profile_count;} UiTransfer;
static struct {size_t game_selected,profile_selected;UiTransfer transfer;} view;
static SaveExport current={.title_id=44,.usb=true};
static bool loading=false;
static size_t available=3;
static uint32_t profiles[]={0x80000001,0x80000002,0};
static bool saves_export_info(size_t i,SaveExport *info){if(i>0)return false;*info=current;return true;}
static bool saves_select_game(size_t i){if(i>0)return false;loading=true;return true;}
static bool saves_loading(void){return loading;}
static size_t saves_profile_count(void){return loading?0:available;}
static bool saves_export_profile(size_t i,uint32_t *id,const char **name){if(i>=available)return false;*id=profiles[i];*name="Synthetic";return true;}
'''+scope+r'''
int main(void){
 for(unsigned action=0;action<3;++action){
    assert(begin_save_scope(action,true));
    UiTransfer *t=&view.transfer;
    assert(t->page==TRANSFER_SCOPE && t->action==action && t->fixed_action);
    assert(t->scope_choice==0 && !t->all && !t->scope_confirmed);
    assert(!choose_save_scope(t)); /* Never accept implicit scope. */
    loading=false;
    assert(!choose_save_scope(t));
    view.profile_selected=1;
    t->scope_choice=1;
    assert(choose_save_scope(t) && !t->all && t->scope_profile_id==profiles[1]);
    assert(save_scope_valid(t));
    profiles[1]++; assert(!save_scope_valid(t)); profiles[1]--;
    current.usb=false; assert(!save_scope_valid(t)); current.usb=true;
    current.title_id++; assert(!save_scope_valid(t)); current.title_id--;
    t->scope_choice=2;
    assert(choose_save_scope(t) && t->all && save_scope_valid(t));
    available--;assert(!save_scope_valid(t));available++;
 }
 available=0; assert(!choose_save_scope(&view.transfer));
 return 0;
}
'''
with tempfile.TemporaryDirectory() as td:
    td=Path(td);(td/'scope.c').write_text(source,encoding='utf8')
    if shutil.which('cl'):
        command=['cl','/nologo','/std:c11','/utf-8','scope.c']; exe=td/'scope.exe'
    else:
        command=['cc','-std=c11','scope.c','-o','scope'];exe=td/'scope'
    subprocess.run(command,cwd=td,check=True)
    subprocess.run([str(exe)],cwd=td,check=True)
print('save scope: explicit selection, identity and inventory checks PASS')

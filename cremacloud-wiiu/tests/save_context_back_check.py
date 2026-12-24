"""Real context-return helpers and routed exits; synthetic games, no I/O or transfers."""
from pathlib import Path
import shutil,subprocess,tempfile,os
r=Path(__file__).resolve().parents[1]
m=(r/'main.c').read_text('utf8');u=(r/'ui.c').read_text('utf8')
helpers=m[m.index('typedef enum { SAVE_PARENT_NONE,'):m.index('#include "lan_slot_review.inc"')]
menu=u[u.index('unsigned ui_save_actions('):u.index('static Rect save_panel_button(')]
# Validate all actual shared touch / IR / controller Back routes, and that
# completion discards pending transfer fields rather than dispatching again.
assert 'const bool back = hit == UI_BACK || (buttons & VPAD_BUTTON_B);' in m
assert 'if (t->page == TRANSFER_SCOPE) {\n                if (back) {\n                    save_parent_finish_transfer();' in m
assert 'if(t->selection||t->profile_backup)save_parent_finish_transfer();' in m
assert 'if(back&&save_parent.kind==SAVE_PARENT_TRANSFER)save_parent_finish_transfer();' in m
assert 't->page=t->fixed_action?TRANSFER_SCOPE:TRANSFER_ACTIONS;' in m
assert 'if(save_parent.kind==SAVE_PARENT_PROFILES)save_parent_return();' in m
assert m.count('if(save_parent.kind==SAVE_PARENT_CLOUD)save_parent_return();')==3
# Newly added slot chooser has the same parent return at its root, while a
# nested slot page calls drive_slot_back without abandoning the parent.
assert 'drive_slot_back();audio_play(SOUND_BACK);\n            if(!d->slot_chooser){if(save_parent.kind==SAVE_PARENT_CLOUD)save_parent_return();else drive_refresh();}' in m
assert 'view.cloud_progress==1 && (hit==UI_BACK || (buttons&VPAD_BUTTON_B))' in m
assert 'else if(drive->page==DRIVE_HISTORY)open_section(UI_SAVED)' in m
assert 'save_parent_cloud_section(UI_SAVE_VERSION_HISTORY);' in m
assert 'save_parent_cloud_section(UI_RECEIVED);' in m
assert 'save_parent_cloud_section(UI_CLOUD);' in m
assert 'if (queued) {\n        save_parent_finish_transfer();' in m
assert 'save_parent_capture(&origin,action,SAVE_PARENT_TRANSFER)&&begin_save_scope(' in m
assert 'save_parent_capture(&origin,action,SAVE_PARENT_PROFILES)&&saves_select_game(' in m
assert 'dirty|=save_parent_poll();' in m
assert 'save_parent=(SaveParent){0};' in m[m.index('static void open_section(int section)\n{'):m.index('static bool begin_save_scope(')]
# UI hit-testing remains centralized and both pointer and physical Back
# produce the exact same UI_BACK / VPAD_BUTTON_B handler.
assert 'if(view->transfer.page!=TRANSFER_NONE)' in u or 'if (view->transfer.page != TRANSFER_NONE)' in u
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef struct {uint64_t title_id;bool usb;} SaveExport;
enum { UI_NONE=-1,UI_COPY=-2,UI_SEND_LAN=-3,UI_DRIVE_UPLOAD=-4,
 UI_SAVE_MANAGE=-5,UI_SAVE_PANEL_PROFILES=-6,UI_SAVE_REVIEW=-7,UI_SAVE_VERSION_HISTORY=-8,UI_SAVE_FAVORITE=-9,
 UI_SAVED=-10,UI_CLOUD=-11,UI_RECEIVED=-12,UI_SAVE_VERSION_HISTORY_SECTION=-13,UI_HOME=-14,SAVE_CONTEXT_LAYERS=3};
enum {TRANSFER_NONE,TRANSFER_SCOPE,TRANSFER_TARGETS,TRANSFER_CONFIRM,TRANSFER_RESULT,TRANSFER_LAN_REVIEW};
typedef struct {unsigned page,checked,scope_choice;bool scope_confirmed;} UiTransfer;
static struct {
 bool saved,save_panel,account_panel,account_games,save_detail,save_search,save_accounts,multi;
 size_t game_selected,account_selected;
 unsigned save_panel_layer,save_panel_choice,save_control,marked;
 uint64_t save_panel_start;
 UiTransfer transfer;
 char query[41];
} view;
static SaveExport items[5]={{44,true},{44,false},{77,false},{88,true}};
static size_t total=4,account_count=2;
static uint32_t account_ids[2]={0x80000001,0x80000002};
static bool loading,filter_busy;
static uint32_t active_filter;
static unsigned filter_calls,open_calls;
static uint64_t OSGetSystemTime(void){return 1234;}
static bool saves_loading(void){return loading;}
static bool saves_filter_busy(void){return filter_busy;}
static size_t saves_game_count(void){return filter_busy?0:total;}
static bool saves_export_info(size_t i,SaveExport *out){if(i>=saves_game_count())return false;*out=items[i];return true;}
static size_t saves_accounts(uint32_t ids[12],char names[12][64]){(void)names;memcpy(ids,account_ids,account_count*sizeof(*ids));return account_count;}
static void saves_filter_account(uint32_t id,const char *q){(void)q;active_filter=id;++filter_calls;filter_busy=true;}
static void saves_set_filter(const char *q){saves_filter_account(active_filter,q);}
"""+menu+helpers+r"""
static void open_section(int section){
 ++open_calls;save_parent=(SaveParent){0};
 view.saved=section==UI_SAVED;
 view.save_panel=view.account_panel=view.account_games=false;
 active_filter=0;view.account_selected=0;
}
static void capture(int action,SaveParentKind kind,unsigned layer,size_t selected){
 view.saved=view.save_panel=true;view.game_selected=selected;
 view.save_panel_layer=layer;view.save_panel_choice=0;
 assert(save_parent_capture(&save_parent,action,kind));
 view.save_panel=false;
}
int main(void){
 /* Touch activated the second item; current controller focus was still
    the first. Return must highlight the actual touched action. */
 capture(UI_SEND_LAN,SAVE_PARENT_TRANSFER,0,0);
 assert(save_parent.choice==1);
 view.transfer=(UiTransfer){.page=TRANSFER_LAN_REVIEW,.checked=3,.scope_choice=2,.scope_confirmed=true};
 SaveExport tmp=items[0];items[0]=items[3];items[3]=tmp;
 save_parent_finish_transfer();
 assert(view.save_panel&&view.game_selected==3&&view.save_panel_layer==0&&view.save_panel_choice==1);
 assert(save_parent.kind==SAVE_PARENT_NONE&&view.transfer.page==TRANSFER_NONE&&!view.transfer.checked&&!view.transfer.scope_confirmed);
 assert(!save_parent_poll()); /* no repeat */
 /* A different device copy of the same title cannot be selected on a
    missing target. */
 capture(UI_COPY,SAVE_PARENT_TRANSFER,0,3);
 total=3;save_parent_finish_transfer();
 assert(!view.save_panel&&view.game_selected==2&&save_parent.kind==SAVE_PARENT_NONE);
 total=4;
 /* Profiles own their transfer children. Exiting that wizard goes to the
    profile list; then Back returns to the game's context, not root. */
 capture(UI_SAVE_PANEL_PROFILES,SAVE_PARENT_PROFILES,1,1);
 view.save_detail=true;view.transfer.page=TRANSFER_SCOPE;
 save_parent_finish_transfer();
 assert(view.save_detail&&!view.save_panel&&save_parent.kind==SAVE_PARENT_PROFILES);
 loading=true;save_parent_return();
 assert(!view.save_panel&&!view.save_detail&&save_parent.kind==SAVE_PARENT_PENDING);
 assert(!save_parent_poll());loading=false;assert(save_parent_poll());
 assert(view.save_panel&&view.game_selected==1&&view.save_panel_layer==1&&view.save_panel_choice==1);
 /* History/review/cloud progress preserve the origin even across section
    resets and a reloaded account list. Filter completes asynchronously. */
 view.account_games=true;view.account_selected=1;strcpy(view.query,"Mario");
 capture(UI_SAVE_VERSION_HISTORY,SAVE_PARENT_CLOUD,2,2);
 assert(save_parent.account_id==0x80000002&&save_parent.choice==1);
 save_parent_cloud_section(UI_CLOUD);
 assert(!view.saved&&save_parent.kind==SAVE_PARENT_CLOUD&&open_calls==1);
 strcpy(view.query,"different");account_ids[0]=0x80000002;account_ids[1]=0x80000001;
 save_parent_return();
 assert(view.saved&&view.account_games&&view.account_selected==0&&active_filter==0x80000002);
 assert(!strcmp(view.query,"Mario")&&filter_busy&&!view.save_panel&&save_parent.kind==SAVE_PARENT_PENDING);
 filter_busy=false;assert(save_parent_poll());assert(view.save_panel&&view.game_selected==2&&view.save_panel_layer==2&&view.save_panel_choice==1);
 /* Manual navigation drops the return, so an unrelated Back has no effect. */
 capture(UI_SAVE_REVIEW,SAVE_PARENT_CLOUD,2,2);save_parent_cloud_section(UI_RECEIVED);
 open_section(UI_HOME);assert(save_parent.kind==SAVE_PARENT_NONE);
 save_parent_return();assert(!view.saved);
 /* Removed account falls back safely to the list rather than restoring
    a different account/game's action panel. */
 view.account_games=true;view.account_selected=0;
 capture(UI_SAVE_REVIEW,SAVE_PARENT_CLOUD,2,2);save_parent_cloud_section(UI_RECEIVED);
 account_ids[0]=0x80000001;account_count=1;
 save_parent_return();assert(!view.account_games&&active_filter==0&&save_parent.kind==SAVE_PARENT_PENDING);
 filter_busy=false;assert(save_parent_poll());assert(!view.save_panel);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Save-context returns: same stable title/storage/action, nested profile/transfer, account filter and no stale or repeated action.')

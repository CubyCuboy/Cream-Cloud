"""Exercise the native update input path without touching GitHub, the SD, or a console."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import subprocess
import tempfile

base=Path(__file__).resolve().parents[1]
s=(base/"main.c").read_text(encoding="utf-8")
start=s.index("static bool update_return_to_notice(")
end=s.index("\n}",s.index("static bool update_input(",start))+2
router=s[start:end]
assert 'update_init(sd ? WHBGetSdCardMountPath() : NULL);' in s
assert s.index("    update_shutdown();") < s.index("    if (network) curl_global_cleanup();")
assert 'dirty|=update_input(hit,buttons,&network,&ac,busy);' in s
assert 'index==UI_UPDATE_SETTINGS_TILE?UI_UPDATE_PAGE:' in s
assert 'phase==UPDATE_AVAILABLE) audio_play(SOUND_RESULTS)' in s
assert 'update_staging(update_view()->phase)' in s
fixture=r"""
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "update.h"
#include "notice_center.h"
enum { UI_NONE=-1, UI_BACK=-2, UI_UPDATE_CHECK=-203, UI_UPDATE_INSTALL,
       UI_UPDATE_CANCEL, UI_UPDATE_EXIT, UI_UPDATE_NOTES_UP, UI_UPDATE_NOTES_DOWN,UI_UPDATE_NOTES_FULL,UI_UPDATE_NOTES_INSTALLED,UI_UPDATE_RESTART,UI_UPDATE_VERSION_PREV,UI_UPDATE_VERSION_NEXT,UI_UPDATE_NOTES_GO,UI_UPDATE_DOWNLOAD_BG,UI_UPDATE_LATER,UI_SETTINGS };
enum { UI_UPDATE_SETTINGS_TILE=8, UI_UPDATE_PAGE=16,UPDATE_LAYER_OFFER=1 };
enum { VPAD_BUTTON_A=1, VPAD_BUTTON_B=2,
       VPAD_BUTTON_LEFT=4, VPAD_BUTTON_RIGHT=8, VPAD_BUTTON_UP=16, VPAD_BUTTON_DOWN=32,VPAD_BUTTON_X=64,VPAD_BUTTON_L=128,VPAD_BUTTON_R=256 };
enum { SOUND_BACK,SOUND_MOVE,SOUND_ERROR,SOUND_START,SOUND_OPEN,SOUND_ACCEPT,SOUND_TAB };
static struct {
    bool update_confirm,update_notes_full,update_notes_current,update_notes_from_offer,home,settings_open;
    bool alerts_modal,offer_pending,workspace_nav,queue_open,update_notice_notes,update_notice_started;
    char update_notice_return[32],update_notice_previous_message[120],update_notice_request[32];
    unsigned issue_count,alerts_cursor;NoticeNav inbox;
    struct{unsigned notice_kind;char update_version[32];}issues[4];
    size_t settings_selected,update_scroll;
    unsigned settings_page,update_layer;
    char settings_notice[160];
} view={.settings_page=UI_UPDATE_PAGE};
static UpdateView fake;
static bool parked;static unsigned background_installs,authorized;
bool update_ready_fence(void){return fake.phase==UPDATE_READY&&!parked;}
bool update_park_ready(void){if(fake.phase!=UPDATE_READY)return false;parked=true;return true;}
bool update_background_active(void){return parked&&fake.phase==UPDATE_DOWNLOADING;}
bool update_authorize_apply(void){++authorized;return fake.phase==UPDATE_READY;}
bool update_install_background(void){++background_installs;fake.phase=UPDATE_DOWNLOADING;parked=true;return true;}
static bool ui_music_custom_is_dirty(const void *v){(void)v;return false;}
static bool ui_music_custom_request_exit(void *v,unsigned d){(void)v;(void)d;return false;}
static bool system_exit,update_exit_requested,update_restart_requested,link_success=true,restart_supported;
static int checks,installs,cancels,protected_home,cue,open_count,offer_open_count;
static void open_section(int section){assert(section==UI_SETTINGS);++open_count;}
bool update_offer_action(UpdateOfferAction action){assert(action==UPDATE_OFFER_OPEN);++offer_open_count;return true;}
static const UpdateView *mock_update_view(void){return &fake;}
static bool mock_update_check(void){++checks;fake.phase=UPDATE_CHECKING;return true;}
static bool mock_update_install(void){++installs;fake.phase=UPDATE_DOWNLOADING;return true;}
bool update_install_older(void){return mock_update_install();}
bool update_release_step(int direction){(void)direction;return false;}
static bool mock_update_cancel(void){++cancels;fake.phase=UPDATE_IDLE;return true;}
#define update_view mock_update_view
#define update_check mock_update_check
#define update_install mock_update_install
#define update_cancel mock_update_cancel
static void home_menu_protect(void){++protected_home;}
static void audio_play(int c){cue=c;}
static bool start_network(bool *ac){*ac=true;return link_success;}
static void ui_update_notes_reset(void){}
#define ui_update_notes_step(v,d) do{if((d)<0&&(v)->update_scroll)--(v)->update_scroll;else if((d)>0&&(v)->update_scroll<12)++(v)->update_scroll;}while(0)
bool update_restart_supported(void){return restart_supported;}
bool update_is_recovery(void){return false;}
void update_recovery_authorize(void){}
#define ui_update_primary(v) ((v)->update_confirm?((v)->settings_selected?UI_UPDATE_INSTALL:UI_UPDATE_CANCEL): \
 fake.phase==UPDATE_AVAILABLE?UI_UPDATE_INSTALL:fake.phase==UPDATE_READY?UI_UPDATE_EXIT: \
 fake.phase==UPDATE_DOWNLOADING||fake.phase==UPDATE_CHECKING?UI_UPDATE_CANCEL: \
 fake.phase==UPDATE_INSTALLING||fake.phase==UPDATE_VERIFYING?UI_NONE:UI_UPDATE_CHECK)
"""+router+r"""
int main(void) {
    bool net=false,ac=false;
    link_success=false;
    assert(update_input(UI_NONE,VPAD_BUTTON_A,&net,&ac,false));
    assert(ac && checks==0 && !net && cue==SOUND_ERROR && view.settings_notice[0]);
    link_success=true;
    assert(update_input(UI_UPDATE_CHECK,0,&net,&ac,false));
    assert(net && checks==1 && fake.phase==UPDATE_CHECKING);
    assert(update_input(UI_BACK,0,&net,&ac,false) && cancels==1 && fake.phase==UPDATE_IDLE);
    fake.phase=UPDATE_AVAILABLE;strcpy(fake.version,"0.10.1");strcpy(fake.notes,"new");
    assert(update_input(UI_UPDATE_DOWNLOAD_BG,0,&net,&ac,false)&&!background_installs); /* no confirmation */
    assert(update_input(UI_UPDATE_INSTALL,0,&net,&ac,false)&&view.update_confirm);
    assert(update_input(UI_UPDATE_DOWNLOAD_BG,0,&net,&ac,false)&&background_installs==1&&parked&&!view.update_confirm);
    assert(update_input(UI_BACK,0,&net,&ac,false)&&cancels==1&&view.settings_page==0);
    parked=false;fake.phase=UPDATE_AVAILABLE;view.settings_page=UI_UPDATE_PAGE;
    protected_home=0;
    assert(update_input(UI_UPDATE_NOTES_INSTALLED,0,&net,&ac,false)&&view.update_notes_full&&view.update_notes_current);
    for(unsigned i=0;i<30;++i)update_input(UI_UPDATE_NOTES_DOWN,0,&net,&ac,false);
    assert(view.update_scroll==12);
    update_input(UI_NONE,VPAD_BUTTON_UP,&net,&ac,false);
    assert(view.update_scroll==11);
    assert(update_input(UI_BACK,0,&net,&ac,false)&&!view.update_notes_full);
    assert(update_input(UI_NONE,VPAD_BUTTON_R,&net,&ac,false)&&view.update_notes_full&&!view.update_notes_current);
    view.update_notes_from_offer=true;
    assert(update_input(UI_BACK,0,&net,&ac,false)&&view.update_layer==UPDATE_LAYER_OFFER&&view.home&&!view.settings_open);
    view.update_layer=0;view.home=true;view.settings_open=false;view.update_notes_full=true;view.update_notice_notes=true;
    strcpy(view.update_notice_return,"0.10.1");strcpy(view.update_notice_previous_message,"Original");
    view.issue_count=2;view.issues[1].notice_kind=NC_UPDATE;strcpy(view.issues[1].update_version,"0.10.1");view.offer_pending=true;
    assert(update_input(UI_BACK,0,&net,&ac,false)&&view.alerts_modal&&view.alerts_cursor==2&&view.inbox.col==NC_MENU&&view.home&&!view.settings_open&&!view.update_notice_return[0]&&!strcmp(view.settings_notice,"Original")&&!open_count);
    view.alerts_modal=false;view.update_notes_full=true;strcpy(view.update_notice_return,"0.10.1");
    assert(update_input(UI_UPDATE_NOTES_GO,0,&net,&ac,false)&&open_count==1&&view.settings_open&&!view.home&&!view.update_notes_full&&!view.update_notice_return[0]&&!installs);
    view.update_notes_full=true;view.update_notes_from_offer=true;
    assert(update_input(UI_NONE,VPAD_BUTTON_A,&net,&ac,false)&&offer_open_count==1&&!view.update_notes_full&&!view.update_notes_from_offer&&!installs);
    view.update_layer=0;view.home=false;view.settings_open=true;
    update_input(UI_NONE,VPAD_BUTTON_A,&net,&ac,false);
    assert(view.update_confirm && view.settings_selected==0 && installs==0);
    update_input(UI_NONE,VPAD_BUTTON_A,&net,&ac,false);
    assert(!view.update_confirm && installs==0);
    update_input(UI_UPDATE_INSTALL,0,&net,&ac,false);
    update_input(UI_NONE,VPAD_BUTTON_RIGHT,&net,&ac,false);
    assert(view.update_confirm && view.settings_selected==1 && installs==0);
    update_input(UI_NONE,VPAD_BUTTON_A,&net,&ac,false);
    assert(!view.update_confirm && installs==1 && protected_home==1 && fake.phase==UPDATE_DOWNLOADING);
    fake.phase=UPDATE_VERIFYING;
    update_input(UI_BACK,0,&net,&ac,false);
    assert(cancels==1 && !system_exit && view.settings_page==UI_UPDATE_PAGE);
    fake.phase=UPDATE_INSTALLING;
    update_input(UI_UPDATE_CANCEL,0,&net,&ac,false);
    assert(cancels==1 && !system_exit);
    fake.phase=UPDATE_READY;
    update_input(UI_UPDATE_EXIT,0,&net,&ac,true);
    assert(!system_exit && view.settings_notice[0]);
    assert(!update_input(UI_UPDATE_RESTART,0,&net,&ac,false)&&!update_exit_requested);
    restart_supported=true;
    update_input(UI_UPDATE_RESTART,0,&net,&ac,true);
    assert(!system_exit&&!update_restart_requested);
    update_input(UI_UPDATE_EXIT,0,&net,&ac,false);
    assert(system_exit && update_exit_requested&&!update_restart_requested);
    system_exit=update_exit_requested=false;
    assert(update_input(UI_UPDATE_RESTART,0,&net,&ac,false)&&system_exit&&update_exit_requested&&update_restart_requested);
    system_exit=false;
    assert(!update_input(UI_NONE,VPAD_BUTTON_A,&net,&ac,false));
    assert(!update_input(UI_BACK,0,&net,&ac,false) && view.settings_page==UI_UPDATE_PAGE);
    assert(!system_exit && update_exit_requested);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    (tmp/"check.c").write_text(spanish_c(fixture),encoding="utf8")
    shutil.copyfile(base/"update.h",tmp/"update.h")
    shutil.copyfile(base/"update_policy.h",tmp/"update_policy.h")
    shutil.copyfile(base/"notice_center.h",tmp/"notice_center.h")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/exe)],cwd=tmp,check=True)
print("Updater: offline, two-step consent, cancel, notes and protected exit passed.")

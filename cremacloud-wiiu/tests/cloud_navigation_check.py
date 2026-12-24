"""Route real Wii U Cloud control code through mocked Drive and GamePad inputs."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
main = (root / "main.c").read_text(encoding="utf-8")
ui = (root / "ui.c").read_text(encoding="utf-8")
header = (root / "ui.h").read_text(encoding="utf-8")
drive = (root / "drive.c").read_text(encoding="utf-8")

def cut(text,start,end):
    i=text.index(start)
    return text[i:text.index(end,i)]

def line(text,start):
    return next(s for s in text.splitlines() if s.startswith(start))

assert main.index("if(cloud_browser_input(&hit,&buttons,&network,&ac))") < main.index("int received_tab=ui_received_tab(&view);")
assert "view->cloud_workspace" in cut(ui,"int ui_received_tab(","static Rect history_tab_rect(")
assert "ensure_folder(" not in cut(drive,"static void list_drive(","static void set_download_space_limit")
assert "cloud_sd" not in ui
assert "if(!n)caption=text;" in cut(ui,"static void cloud_action(","static void draw_cloud_overview(")
assert "find_folder(" not in cut(drive,"static void list_drive(","static void set_download_space_limit")
assert "view.page = DRIVE_RECEIVED" not in cut(drive,"} else if(action==DOWNLOAD && ok())", "\n        } else {")
assert "view.selected=i;break;" in cut(drive,"    if(reselect_on_up[0]) {","\n    cJSON_Delete(remote_entries);")
assert "pending_cloud_back=true" in cut(drive,"void drive_back(void)","void drive_next_game(void)")
assert "contains(view->dock_details?dock_detail_footer(view):dock_summary_footer(dock_summary_height(view)),x,y))return UI_DOCK_DETAILS" in ui
assert "if(view->dock_tab==DOCK_LINKS)" in ui and "const int codes[]={UI_DOCK_CARD_TEST0,UI_DOCK_PEER_IP_ROW0,UI_DOCK_CARD_DROP0};" in ui and "return codes[a]-(int)row;" in ui

sc_fn=next(l for l in (root/'scroll_viewport.inc').read_text(encoding='utf8').splitlines() if l.startswith('static size_t sc_index('))
sc_idle='static int sc_hit; static size_t sc_hit_first;\n'+sc_fn+'\n'
decl=r"""
#include <assert.h>
#include <stdbool.h>
static bool compact_drawer;
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cloud_zone.h"
enum { DRIVE_LOCAL,DRIVE_CLOUD,DRIVE_RECEIVED,DRIVE_INCIDENTS };
enum { DRIVE_FILE,DRIVE_FOLDER,DRIVE_ZIP,DRIVE_SAVE_FOLDER,DRIVE_MEDIA };
enum { DRIVE_LIB_SAVES,DRIVE_LIB_MEDIA,DRIVE_LIB_ACCOUNTS,DRIVE_LIB_DEBUG,DRIVE_LIB_COUNT };
enum { UI_CLOUD_DEBUG=-1830 };
enum { TRANSFER_NONE,TRANSFER_TARGETS };
enum { ROWS_SHOWN=4 };
enum { VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_DOWN=4,VPAD_BUTTON_UP=8,
       VPAD_BUTTON_LEFT=16,VPAD_BUTTON_RIGHT=32,VPAD_BUTTON_ZR=64,VPAD_BUTTON_X=128,
       VPAD_BUTTON_Y=256,VPAD_BUTTON_PLUS=512 };
enum { SOUND_TAB,SOUND_BACK,SOUND_OPEN,SOUND_ACCEPT,SOUND_KEY,SOUND_ERROR };
typedef struct { int x,y,w,h; } Rect;
#include "workspace_width.h"
typedef struct {
    bool cloud,cloud_workspace,workspace_nav,queue_open,offer_open,settings_open,delete_dialog,target,
      drive_rename_open,upload_prompt_step,cloud_inspect,numeric_keys,cloud_account_open,cloud_account_confirm,cloud_timezone_unsaved;
    unsigned cloud_progress,cloud_column,cloud_location,shift_mode,last_shift,key_selected;
    char rename[241];
    struct { unsigned page; } transfer;
} UiView;
typedef struct {
    bool busy,transfer,list_error,auth_error,linked,slot_source,detail,pending,slot_chooser,slot_loading,slot_confirm;
    size_t slot_choice,slot_choice_count;
    unsigned page,count,selected,kinds[13];
    char folder[160];
} DriveView;
static UiView view;
static DriveView state;
enum {CC_SLOT_LIMIT=24,SAVE_PARENT_CLOUD=2};static struct{unsigned kind;}save_parent;
static void save_parent_return(void){}
static void drive_slot_move(int dir){size_t n=state.slot_choice_count+1;state.slot_choice=(state.slot_choice+n+(dir<0?n-1:1))%n;}
static void drive_slot_choose(size_t index){if(index<=state.slot_choice_count&&!state.slot_confirm)state.slot_choice=index;}
static bool drive_slot_accept(void){if(state.slot_choice&&!state.slot_confirm){state.slot_confirm=true;return true;}state.slot_chooser=state.slot_confirm=false;return true;}
static bool drive_slot_back(void){if(state.slot_confirm)state.slot_confirm=false;else state.slot_chooser=false;return true;}

static unsigned current_library, loads, opened, downloaded, backs, section, refreshed, unlinked;
static CloudZonePreference zone={CC_ZONE_CONSOLE,CC_ZONE_OFF_ZERO};
static CloudZonePreference drive_timezone(void){return zone;}
static bool drive_timezone_set(CloudZonePreference p){zone=p;return true;}
static bool listing,entering;
static bool ui_cloud_entrance_active(const UiView *v){return entering;}
static const DriveView *drive_view(void){return &state;}
static void drive_select(int dir){state.selected=dir<0?state.selected-1:state.selected+1;}
static void drive_choose(size_t index){state.selected=(unsigned)index;}
static unsigned drive_cloud_library(void){return current_library;}
static void drive_library(unsigned n){current_library=n;++loads;state.folder[0]=0;}
static bool drive_cloud_loading(void){return listing;}
static bool drive_cloud_media(void){return current_library==DRIVE_LIB_MEDIA;}
static bool drive_name_available(void){return true;}
static bool drive_trash_available(void){return true;}
static void drive_unlink(void){++unlinked;state.linked=false;}
static void drive_back(void){++backs;}
static void drive_refresh(void){++refreshed;}
static void drive_action(void){++downloaded;}
static bool drive_open_cloud_folder(void){++opened;return true;}
static void open_section(int n){section=n;}
static bool start_network(bool *ac){*ac=true;return true;}
static void audio_play(unsigned sound){(void)sound;}
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static size_t visible_start(size_t i){return i<ROWS_SHOWN?0:i-ROWS_SHOWN+1;}
"""
declarations = line(header,"enum { CLOUD_FOCUS_LOCATIONS")+"\n" + cut(header,"enum { UI_LOCAL","};")+"};\n"+line(header,"enum { UI_CLOUD_ACCOUNT=")+"\n"+line(header,"enum { UI_SLOT_PICK_ROW0=")+"\n"
rects = "\n".join(line(ui,prefix) for prefix in (
    "static const Rect cloud_library_buttons[]=", "static const Rect cloud_inspect=",
    "static const Rect cloud_inspect_download=", "static const Rect cloud_rename=",
    "static const Rect cloud_back=", "static const Rect cloud_refresh=", "static Rect cloud_library_row(", "static Rect cloud_location_tab(",
    "static Rect cloud_profile_rect(", "static Rect cloud_profile_back(", "static const Rect cloud_profile_change=",
)) + "\n" + cut(ui,"static Rect cloud_zone_rect(","static bool cloud_empty_layout(")
handlers = cut(main,"static bool cloud_selection_is_folder(","static void toggle_mark(") + cut(ui,"static int cloud_library_touch(","/* Shared by touch, stylus and pointer")
tests = r"""
static void input(int hit,uint32_t buttons) {
    bool online=true,ac=true;
    assert(cloud_browser_input(&hit,&buttons,&online,&ac));
    assert(hit==UI_NONE && !buttons);
}
static int touch(Rect r){return cloud_library_touch(&view,&state,r.x+r.w/2,r.y+r.h/2);}
int main(void)
{
    view=(UiView){.cloud=true,.cloud_workspace=true,.cloud_column=CLOUD_FOCUS_FILES};
    state.slot_chooser=true;state.slot_choice_count=2;state.slot_loading=true;
    input(UI_SLOT_PICK_ACCEPT,0);assert(state.slot_chooser&&!state.slot_confirm);
    state.slot_loading=false;input(UI_SLOT_PICK_ROW0,0);assert(state.slot_chooser&&state.slot_confirm&&state.slot_choice==1);
    input(UI_SLOT_PICK_CANCEL,0);assert(state.slot_chooser&&!state.slot_confirm);
    input(UI_SLOT_PICK_NEW,0);assert(!state.slot_chooser);
    state.slot_choice_count=state.slot_choice=0;
    state=(DriveView){.linked=true,.page=DRIVE_CLOUD,.count=3,
                      .kinds={DRIVE_FOLDER,DRIVE_SAVE_FOLDER,DRIVE_MEDIA}};
    strcpy(state.folder,"Juego / Slots");
    input(UI_NONE,VPAD_BUTTON_RIGHT);
    assert(view.cloud_column==CLOUD_FOCUS_DETAILS && !loads && !opened && !downloaded);
    input(UI_NONE,VPAD_BUTTON_ZR);
    assert(view.cloud_inspect && !opened && !downloaded);
    input(UI_NONE,VPAD_BUTTON_ZR);
    assert(!view.cloud_inspect && !backs);
    input(UI_NONE,VPAD_BUTTON_LEFT);input(UI_NONE,VPAD_BUTTON_LEFT);
    assert(view.cloud_column==CLOUD_FOCUS_LOCATIONS);
    input(UI_NONE,VPAD_BUTTON_DOWN);
    assert(view.cloud_location==DRIVE_LIB_ACCOUNTS && !loads);
    input(UI_NONE,VPAD_BUTTON_DOWN);
    assert(view.cloud_location==DRIVE_LIB_MEDIA && !loads);
    input(UI_NONE,VPAD_BUTTON_DOWN);assert(view.cloud_location==DRIVE_LIB_DEBUG);
    assert(touch(cloud_library_buttons[DRIVE_LIB_DEBUG])==UI_CLOUD_DEBUG);
    compact_drawer=true;assert(touch(cloud_location_tab(DRIVE_LIB_DEBUG))==UI_CLOUD_DEBUG);compact_drawer=false;
    input(UI_NONE,VPAD_BUTTON_UP);assert(view.cloud_location==DRIVE_LIB_MEDIA);
    input(UI_NONE,VPAD_BUTTON_A);
    assert(loads==1 && current_library==DRIVE_LIB_MEDIA && view.cloud_column==CLOUD_FOCUS_FILES);
    strcpy(state.folder,"Multimedia / Capturas");state.busy=listing=true;
    assert(touch(cloud_library_buttons[DRIVE_LIB_ACCOUNTS])==UI_CLOUD_ACCOUNTS);
    input(touch(cloud_library_buttons[DRIVE_LIB_ACCOUNTS]),0);
    assert(loads==2 && current_library==DRIVE_LIB_ACCOUNTS);
    state.busy=listing=false;
    strcpy(state.folder,"Cuentas / Juego / Slot");
    input(touch(cloud_library_row(0)),0);
    assert(opened==1);
    input(UI_NONE,VPAD_BUTTON_B);
    assert(backs==1 && !section && view.cloud_column==CLOUD_FOCUS_FILES);
    input(UI_NONE,VPAD_BUTTON_DOWN);
    assert(state.selected==1);
    input(UI_NONE,VPAD_BUTTON_A);
    assert(opened==2 && downloaded==0);
    input(touch(cloud_inspect),0);
    assert(view.cloud_inspect && opened==2);
    input(touch(cloud_inspect_download),0);
    assert(view.cloud_inspect && downloaded==1 && opened==2);
    input(touch(cloud_inspect_action),0);
    assert(!view.cloud_inspect && opened==3);
    input(touch(cloud_library_row(2)),0);
    assert(state.selected==2 && downloaded==1 && opened==3);
    input(touch(cloud_primary),0);
    assert(downloaded==2 && opened==3 && state.page==DRIVE_CLOUD);
    entering=true;input(UI_DRIVE,VPAD_BUTTON_A);assert(downloaded==2&&opened==3);
    input(UI_CLOUD_INSPECT,VPAD_BUTTON_ZR);assert(!view.cloud_inspect);
    entering=false;
    listing=true;state.busy=true;state.page=DRIVE_RECEIVED;state.detail=true;
    input(0,VPAD_BUTTON_A);assert(downloaded==2&&opened==3&&state.selected==2);
    state.page=DRIVE_CLOUD;state.detail=false;state.busy=listing=false;
    state.list_error=true;
    assert(touch(cloud_library_row(2))==2);
    input(touch(cloud_inspect),0);
    assert(view.cloud_inspect && touch(cloud_inspect_action)==UI_NONE);
    input(UI_NONE,VPAD_BUTTON_A);
    assert(downloaded==2 && opened==3);
    input(UI_NONE,VPAD_BUTTON_B);
    assert(!view.cloud_inspect && backs==1);
    state.list_error=false;state.page=DRIVE_RECEIVED;
    int h=UI_NONE;uint32_t b=VPAD_BUTTON_RIGHT;bool online=true,ac=true;
    assert(!cloud_browser_input(&h,&b,&online,&ac) && h==UI_NONE && !b);
    assert(!section && loads==2 && downloaded==2);
    state.page=DRIVE_CLOUD;
    view.queue_open=true;h=UI_NONE;b=VPAD_BUTTON_ZR;
    assert(!cloud_browser_input(&h,&b,&online,&ac) && b==VPAD_BUTTON_ZR);
    view.queue_open=false;
    state=(DriveView){.linked=true,.page=DRIVE_CLOUD,.busy=true,.transfer=true};
    current_library=DRIVE_LIB_SAVES;
    assert(touch(cloud_library_buttons[DRIVE_LIB_ACCOUNTS])==UI_CLOUD_ACCOUNTS);
    assert(cloud_library_touch(&view,&state,466,455)==UI_NONE); /* Deleted empty shortcut. */
    input(touch(cloud_library_buttons[DRIVE_LIB_ACCOUNTS]),0);
    assert(loads==3 && current_library==DRIVE_LIB_ACCOUNTS);
    current_library=DRIVE_LIB_SAVES;
    view.cloud_column=CLOUD_FOCUS_FILES;
    input(UI_NONE,VPAD_BUTTON_LEFT);
    input(UI_NONE,VPAD_BUTTON_DOWN);
    assert(view.cloud_location==DRIVE_LIB_ACCOUNTS);
    input(UI_NONE,VPAD_BUTTON_UP);
    assert(view.cloud_location==DRIVE_LIB_SAVES);
    input(UI_NONE,VPAD_BUTTON_DOWN);
    input(UI_NONE,VPAD_BUTTON_A);
    assert(loads==4 && current_library==DRIVE_LIB_ACCOUNTS);
    /* Account modal has no background actions. A busy transfer cannot be unlinked. */
    assert(touch(cloud_profile_rect())==UI_CLOUD_ACCOUNT);
    input(touch(cloud_profile_rect()),0);assert(view.cloud_account_open&&!unlinked);
    assert(touch(cloud_library_buttons[DRIVE_LIB_ACCOUNTS])!=UI_CLOUD_ACCOUNTS);
    assert(touch(cloud_library_buttons[DRIVE_LIB_SAVES])==UI_NONE);
    assert(touch(cloud_profile_change)==UI_NONE);
    input(UI_NONE,VPAD_BUTTON_A);assert(!view.cloud_account_confirm&&!unlinked);
    state.busy=state.transfer=false;
    assert(touch(cloud_zone_rect(0,244))==UI_CLOUD_TZ_CYCLE);
    input(touch(cloud_zone_rect(0,244)),0);assert(zone.zone==CC_ZONE_UTC&&!unlinked);
    input(UI_NONE,VPAD_BUTTON_LEFT);assert(zone.zone==CC_ZONE_FIXED&&zone.offset==CC_ZONE_OFF_ZERO-1);
    input(UI_NONE,VPAD_BUTTON_RIGHT);assert(zone.offset==CC_ZONE_OFF_ZERO);
    input(touch(cloud_profile_change),0);assert(view.cloud_account_confirm&&!unlinked);
    assert(touch(cloud_zone_rect(0,244))==UI_NONE);
    input(UI_NONE,VPAD_BUTTON_B);assert(view.cloud_account_open&&!view.cloud_account_confirm&&!unlinked);
    input(UI_NONE,VPAD_BUTTON_B);assert(!view.cloud_account_open);
    /* D-pad focus and explicit confirmation match touch. */
    view.cloud_column=CLOUD_FOCUS_FILES;
    input(UI_NONE,VPAD_BUTTON_RIGHT);input(UI_NONE,VPAD_BUTTON_RIGHT);
    assert(view.cloud_column==CLOUD_FOCUS_PROFILE);
    input(UI_NONE,VPAD_BUTTON_A);assert(view.cloud_account_open);
    input(UI_NONE,VPAD_BUTTON_A);assert(view.cloud_account_confirm&&!unlinked);
    input(UI_NONE,VPAD_BUTTON_A);assert(!view.cloud_account_open&&unlinked==1&&!state.linked&&loads==5&&downloaded==3);
    input(UI_CLOUD_TZ_CYCLE,0);assert(zone.zone==CC_ZONE_CONSOLE&&unlinked==1&&downloaded==3);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    tmp=Path(d)
    (tmp/"check.c").write_text(decl+sc_idle+declarations+rects+"\n"+handlers+tests,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    command=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I",str(root),"check.c","-o",exe]
    subprocess.run(command,cwd=tmp,check=True)
    subprocess.run([str(tmp/exe)],cwd=tmp,check=True)
print("Nube: bounded D-pad focus, Ubicaciones, deep-folder tap/A/back, ZR details, downloads and offline isolation passed.")

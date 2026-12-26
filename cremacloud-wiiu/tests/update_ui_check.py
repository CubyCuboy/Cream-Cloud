"""Native Wii U updater settings: geometry, notes and real consent/input policy."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
ui, header, main=((root/f).read_text(encoding="utf-8") for f in ("ui.c","ui.h","main.c"))

# Render matches the touch and controller direction, and chronological position.
assert "glossy_button_state(update_version_prev,older)" in ui
assert "glossy_button_state(update_version_next,newer)" in ui
assert "update->release_count-update->release_index,update->release_count" in ui

def cut(text,a,b):
    start=text.index(a)
    return text[start:text.index(b,start)]

decl=r"""
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "update.h"
#include "notice_center.h"
#include "update_motion.h"
static UpdateNotesMotion up_notes_motion;
typedef struct { int x,y,w,h; } Rect;
#include "workspace_width.h"
static bool compact_drawer;
typedef struct {
    bool update_confirm,update_notes_full,update_notes_current,update_notes_from_offer,home,settings_open;unsigned cache_page,update_layer;
    size_t settings_selected,update_scroll;
    unsigned settings_page,rest_progress,rest_arc_progress,issue_count,alerts_cursor;
    bool alerts_modal,offer_pending,workspace_nav,queue_open,update_notice_notes,update_notice_started;
    char update_notice_return[32],update_notice_previous_message[120],update_notice_request[32];
    NoticeNav inbox;struct{unsigned notice_kind;char update_version[32];}issues[4];
    char settings_notice[120];
} UiView;
enum { UI_NONE=-1, UI_BACK=-2,UI_UP_DIAG=-3100,UI_UPDATE_NOTES_INSTALLED=-3110,UI_UPDATE_RESTART=-3111,UI_UPDATE_VERSION_PREV=-3112,UI_UPDATE_VERSION_NEXT=-3113,UI_UPDATE_NOTES_GO=-3114,UI_UPDATE_DOWNLOAD_BG=-3115,UI_UPDATE_LATER=-3116,UI_SETTINGS=-6,UPDATE_LAYER_OFFER=1, VPAD_BUTTON_B=1, VPAD_BUTTON_A=2,
       VPAD_BUTTON_LEFT=4, VPAD_BUTTON_RIGHT=8, VPAD_BUTTON_UP=16, VPAD_BUTTON_DOWN=32, VPAD_BUTTON_X=64,VPAD_BUTTON_Y=128,VPAD_BUTTON_L=256,VPAD_BUTTON_R=512 };
enum { SOUND_BACK,SOUND_MOVE,SOUND_ERROR,SOUND_START,SOUND_OPEN,SOUND_ACCEPT,SOUND_TAB };
static void audio_play(int sound) {(void)sound;}
static void home_menu_protect(void){}
typedef struct {unsigned source;bool settled;} RestHold;
static RestHold rest_hold,remote_rest_hold;
static void rest_abort_hold(RestHold*h){h->settled=true;}
static void audio_rest_fill(bool enabled){assert(!enabled);}
static bool system_exit,update_exit_requested,update_restart_requested,restart_supported;
static UiView view;
static void open_section(int section){assert(section==UI_SETTINGS);}
bool update_offer_action(UpdateOfferAction action){return action==UPDATE_OFFER_OPEN;}
static UpdateView doc;
static bool parked;static unsigned background_installs;
bool update_ready_fence(void){return doc.phase==UPDATE_READY&&!parked;}
bool update_ready_available(void){return doc.phase==UPDATE_READY&&!doc.downgrade;}
bool update_park_ready(void){if(!update_ready_available())return false;parked=true;return true;}
bool update_background_active(void){return parked&&doc.phase==UPDATE_DOWNLOADING;}
bool update_authorize_apply(void){return doc.phase==UPDATE_READY;}
bool update_install_background(void){++background_installs;parked=true;doc.phase=UPDATE_DOWNLOADING;return true;}
static bool ui_music_custom_is_dirty(const UiView *v){(void)v;return false;}
static bool ui_music_custom_request_exit(UiView *v,unsigned d){(void)v;(void)d;return false;}
static int checks,installs,cancels,older_installs,steps;
static bool network_expected;static struct{bool busy,loading;}other;
#define drive_view() (&other)
#define file_browser_view() (&other)
#define lan_transfer_active() false
#define send_queue_busy() false
#define saves_background_busy() false
#define audio_picker_busy() false
const UpdateView *update_view(void){return &doc;}
bool update_check(void){++checks;doc.phase=UPDATE_CHECKING;return true;}
bool update_install(void){assert(!doc.downgrade);++installs;doc.phase=UPDATE_DOWNLOADING;return true;}
bool update_install_older(void){assert(doc.downgrade);++older_installs;doc.phase=UPDATE_DOWNLOADING;return true;}
bool update_release_step(int direction){
    int i=(int)doc.release_index+direction;
    if(i<0||i>=(int)doc.release_count)return false;
    doc.release_index=i;doc.downgrade=i>1;doc.phase=i==1?UPDATE_CURRENT:UPDATE_AVAILABLE;
    const char *versions[]={"0.10.1",CREAM_UPDATE_VERSION,"0.10.0"};
    snprintf(doc.version,sizeof(doc.version),"%s",versions[i]);
    snprintf(doc.notes,sizeof(doc.notes),"Exact tagged notes %d",i);
    ++steps;return true;
}
bool update_cancel(void){++cancels;return true;}
static bool start_network(bool *ac){(void)ac;return network_expected;}
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static bool disjoint(Rect a,Rect b){return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;}
static int cloud_font_height(int size){(void)size;return 17;}
static int cloud_measure(const char *s,int size){
    int width=0;
    for(;*s;++s)if(((unsigned char)*s&0xc0)!=0x80)width+=7*size;
    return width;
}
size_t ui_update_full_limit(const UiView *v);
static void ui_update_notes_reset(void){}
static void ui_update_notes_step(UiView *v,int d){size_t max=ui_update_full_limit(v);if(d<0&&v->update_scroll)--v->update_scroll;else if(d>0&&v->update_scroll<max)++v->update_scroll;}
static void ui_update_notes_hold(UiView *v,uint64_t ms,int source,int d,bool press){(void)v;(void)ms;(void)source;(void)d;(void)press;}
enum {CC_PAD_GAMEPAD=0, REST_INPUT_STALE_MS=350};
static int active_controller_channel=-1,active_controller_kind=CC_PAD_GAMEPAD;
static uint64_t external_seen[4],scroll_now;
static uint32_t external_note_held[4],gamepad_note_held;
const char *update_installed_notes(void){return "installed notes\nkeep original";}
bool update_restart_supported(void){return restart_supported;}
bool update_is_recovery(void){return false;}
void update_recovery_authorize(void){}
"""
constants=cut(header,"enum { UI_UPDATE_PAGE","int ui_update_primary")
rects="\n".join(s for s in ui.splitlines() if s.startswith("static const Rect update_"))
helpers=cut(ui,"int ui_update_primary(const UiView *view)\n{","enum { NOTCH_DOC_TOP=")
measure=cut(ui,"static size_t cloud_line(char line[192],const char *text,int width,int size)\n{",
    "static int cloud_wrap(int x,int y,int width,int size,uint32_t color,const char *text,int max_lines)\n{")
notes=cut(ui,"enum { UPDATE_NOTES_WIDTH","static const char *update_phase_title")
input_start=main.index("static bool update_return_to_notice(void)")
input_end=main.index("\n}",main.index("static bool update_input(",input_start))+2
input_impl=main[input_start:input_end]
gate=cut(main,'        if(ui_update_sheet(&view)){','        if(view.rest_sleep_prompt){')
release=cut(main,'                /* Neither a press that opened the sheet', '            } else if(touched && notice_contact)')
harness=r"""
typedef struct {bool visible,clicked,held,grab_block,grabbing;} FakeIR;
static bool dispatch_modal(int hit,uint32_t buttons,FakeIR ir){
 bool dirty=false,network=true,ac=true,gamepad_action=false,action_plus=false,touch_rest_held=false;
"""+gate+r"""
 return false;
 update_modal_workers: return true;
}
static bool used_drag;static int end_action;
#define ui_scroll_release(...) used_drag
#define ui_touch(...) end_action
static int release_tap(unsigned contact_sheet,int notice_start,int released_at,bool moved,bool dragged){
 int hit=UI_NONE,last_touch_x=moved?18:0,last_touch_y=0,touch_x=0,touch_y=0;
 bool long_touch=false,scroll_touch=dragged,notice_contact=false;
 used_drag=dragged;end_action=released_at;
"""+release+r"""
 return hit;
}
"""
source=decl+constants+rects+"\n"+measure+helpers+notes+input_impl+harness+r"""
static int tap(Rect r){return update_page_touch(&view,r.x+r.w/2,r.y+r.h/2);}
int main(void){
    assert(disjoint(update_notes_open,update_back) && disjoint(update_notes_open,update_primary_button));
    assert(disjoint(update_card,update_notes_open) && disjoint(update_reader_installed,update_reader_new));
    assert(disjoint(update_notes_open,update_primary_button));
    assert(disjoint(update_confirm_cancel,update_confirm_ok));
    assert(disjoint(update_reader_body,update_reader_back)&&disjoint(update_reader_body,update_reader_up)&&disjoint(update_reader_body,update_reader_down));
    assert(update_reader.x*2+update_reader.w==854 && update_confirm_panel.x*2+update_confirm_panel.w==854);
    assert(update_reader_body.w>=UPDATE_NOTES_WIDTH && update_reader_back.y>update_reader_body.y+update_reader_body.h);
    Rect footer[]={update_reader_back,update_reader_installed,update_reader_new,update_reader_range,update_reader_go};
    for(unsigned i=0;i<5;++i){
        assert(disjoint(footer[i],update_reader_body)&&disjoint(footer[i],update_reader_up)&&disjoint(footer[i],update_reader_down));
        assert(contains(update_reader,footer[i].x,footer[i].y)&&contains(update_reader,footer[i].x+footer[i].w-1,footer[i].y+footer[i].h-1));
        for(unsigned j=i+1;j<5;++j)assert(disjoint(footer[i],footer[j]));
    }
    assert(update_confirm_panel.w>=700&&update_confirm_cancel.h>=48&&update_confirm_ok.w>=340);
    assert(disjoint(update_ready_menu_choice,update_ready_restart));
    assert(disjoint(update_version_prev,update_back)&&disjoint(update_version_next,update_primary_button));
    assert(disjoint(update_version_prev,update_version_next));
    bool network=false,ac=false;
    strcpy(view.update_notice_return,"9.8.7");
    assert(ui_update_sheet(&view)==4&&tap(update_reader_go)==UI_NONE&&tap(update_reader_back)==UI_BACK);
    view.update_notice_return[0]=0;
    view.settings_page=UI_UPDATE_PAGE;
    doc.phase=UPDATE_IDLE;
    assert(tap(update_primary_button)==UI_UPDATE_CHECK && tap(update_back)==UI_BACK);
    assert(tap(update_notes_open)==UI_UPDATE_NOTES_INSTALLED);
    assert(update_input(UI_NONE,VPAD_BUTTON_L,&network,&ac,false)&&view.update_notes_full&&view.update_notes_current);
    assert(tap(update_reader_go)==UI_UPDATE_NOTES_GO);
    assert(update_input(UI_BACK,0,&network,&ac,false)&&!view.update_notes_full);
    assert(update_input(UI_NONE,VPAD_BUTTON_R,&network,&ac,false)&&!view.update_notes_full);
    assert(update_input(UI_NONE,VPAD_BUTTON_A,&network,&ac,false));
    assert(!checks && strstr(view.settings_notice,"Sin red"));
    network_expected=true;
    assert(update_input(tap(update_primary_button),0,&network,&ac,false));
    assert(checks==1 && installs==0 && doc.phase==UPDATE_CHECKING && network);
    assert(tap(update_primary_button)==UI_UPDATE_CANCEL);
    assert(update_input(UI_NONE,VPAD_BUTTON_B,&network,&ac,false) && cancels==1);
    doc.phase=UPDATE_AVAILABLE;snprintf(doc.version,sizeof(doc.version),"0.10.1");
    snprintf(doc.notes,sizeof(doc.notes),"%s","Cambios\r\nPrimera línea\nÑandú\nRetoques\nNube\nGalería\nLAN");
    assert(update_page_touch(&view,200,360)==UI_UPDATE_NOTES_INSTALLED);
    assert(update_page_touch(&view,650,360)==UI_UPDATE_NOTES_FULL);
    assert(update_page_touch(&view,427,360)==UI_NONE);
    /* Actual painted widths drive pointer hit testing throughout the morph. */
    for(unsigned q=0;q<=1000;q+=25){
      up_notes_motion.initialized=true;up_notes_motion.painted=q;
      UpdateNotesWidths w=update_notes_widths(q);
      assert(update_page_touch(&view,24+(int)w.left-1,360)==UI_UPDATE_NOTES_INSTALLED);
      if(w.gap)assert(update_page_touch(&view,24+(int)w.left,360)==UI_NONE);
      if(w.right>=44)assert(update_page_touch(&view,829,360)==UI_UPDATE_NOTES_FULL);
      else if(w.right)assert(update_page_touch(&view,829,360)==UI_NONE);
    }
    up_notes_motion=(UpdateNotesMotion){0};
    assert(update_input(update_page_touch(&view,650,360),0,&network,&ac,false)&&view.update_notes_full&&!view.update_notes_current);
    assert(update_input(tap(update_reader_installed),0,&network,&ac,false)&&view.update_notes_current);
    ui_update_full_limit(&view);
    assert(!strcmp(update_notes_cache.raw,update_installed_notes()));
    assert(tap(update_reader_up)==UI_NONE&&tap(update_reader_down)==UI_NONE);
    assert(update_input(UI_NONE,VPAD_BUTTON_RIGHT,&network,&ac,false)&&!view.update_notes_current);
    assert(update_input(UI_NONE,VPAD_BUTTON_LEFT,&network,&ac,false)&&view.update_notes_current);
    assert(update_input(UI_BACK,0,&network,&ac,false)&&!view.update_notes_full);
    assert(update_input(update_page_touch(&view,650,360),0,&network,&ac,false));
    assert(view.update_notes_full && update_input(UI_NONE,VPAD_BUTTON_X,&network,&ac,false) && view.update_notes_full);
    assert(update_input(UI_NONE,VPAD_BUTTON_B,&network,&ac,false)&&!view.update_notes_full);
    char orig[120];snprintf(orig,sizeof(orig),"%s",doc.notes);doc.notes[0]=0;
    for(unsigned row=0;row<80;++row)strcat(doc.notes,"SD / LAN\n");
    assert(update_input(UI_NONE,VPAD_BUTTON_X,&network,&ac,false)&&!view.update_notes_full);
    assert(update_input(UI_NONE,VPAD_BUTTON_R,&network,&ac,false) && view.update_notes_full);
    assert(tap(update_primary_button)==UI_NONE && ui_update_full_limit(&view)>50);
    for(unsigned i=0;i<100;++i)assert(update_input(tap(update_reader_down),0,&network,&ac,false));
    assert(view.update_scroll==ui_update_full_limit(&view));
    /* The same full reader has identical geometry in classic/drawer modes. */
    char original_notes[sizeof(doc.notes)];memcpy(original_notes,doc.notes,sizeof doc.notes);
    memset(doc.notes,0,sizeof doc.notes); for(unsigned i=0;i<89;++i)strcat(doc.notes,i%2?"archivo ":"profile ");
    compact_drawer=false;ui_update_full_limit(&view);size_t narrow=update_notes_cache.count;
    compact_drawer=true;ui_update_full_limit(&view);size_t wide=update_notes_cache.count;
    assert(wide==narrow && update_notes_cache.width==update_reader_body.w);
    compact_drawer=false;memcpy(doc.notes,original_notes,sizeof doc.notes);

    view.settings_open=true;
    assert(dispatch_modal(UI_NONE,2048,(FakeIR){0})&&view.update_notes_full); /* other shortcuts swallowed */
    assert(release_tap(0,UI_BACK,UI_BACK,false,false)==UI_NONE); /* pressed before reader opened */
    assert(release_tap(1,UI_NONE,UI_BACK,false,false)==UI_NONE);
    assert(release_tap(1,UI_BACK,UI_BACK,false,true)==UI_NONE);
    assert(release_tap(1,UI_BACK,UI_BACK,true,false)==UI_NONE);
    assert(release_tap(1,UI_BACK,UI_BACK,false,false)==UI_BACK);
    for(int y=0;y<480;y+=8)for(int x=0;x<854;x+=9)
        if(!contains(update_reader,x,y))assert(update_page_touch(&view,x,y)==UI_NONE);
    assert(update_input(tap(update_reader_back),0,&network,&ac,false) && !view.update_notes_full && !view.update_scroll);
    assert(installs==0 && cancels==1);
    snprintf(doc.notes,sizeof(doc.notes),"%s",orig);
    assert(ui_update_sheet(&view)==3); /* base wizard fenced too */
    assert(update_page_touch(&view,200,360)==UI_UPDATE_NOTES_INSTALLED);
    assert(update_page_touch(&view,650,360)==UI_UPDATE_NOTES_FULL);
    assert(update_page_touch(&view,427,360)==UI_NONE);
    for(int x=0;x<854;x+=11)assert(update_page_touch(&view,x,224)==UI_NONE); /* status rail inert */
    assert(update_input(tap(update_primary_button),0,&network,&ac,false));
    assert(view.update_confirm && !installs && view.settings_selected==0);
    view.settings_selected=1;assert(dispatch_modal(UI_NONE,VPAD_BUTTON_A,(FakeIR){.visible=true,.clicked=true})&&!installs&&view.update_confirm);
    view.settings_selected=0;assert(release_tap(1,UI_UPDATE_INSTALL,UI_UPDATE_INSTALL,false,false)==UI_NONE);
    assert(tap(update_back)==UI_NONE && update_page_touch(&view,update_notes_open.x+update_notes_open.w-1,360)==UI_NONE &&
           update_page_touch(&view,45,150)==UI_NONE);
    assert(update_input(UI_NONE,VPAD_BUTTON_A,&network,&ac,false) && !view.update_confirm && !installs);
    assert(update_input(UI_UPDATE_INSTALL,0,&network,&ac,false) && view.update_confirm && !installs);
    assert(tap(update_confirm_alt_cancel)==UI_UPDATE_CANCEL && tap(update_confirm_alt_ok)==UI_UPDATE_INSTALL && tap(update_confirm_bg)==UI_UPDATE_DOWNLOAD_BG);
    for(int y=0;y<480;y+=8)for(int x=0;x<854;x+=9){
        const int expected=contains(update_confirm_alt_cancel,x,y)?UI_UPDATE_CANCEL:contains(update_confirm_alt_ok,x,y)?UI_UPDATE_INSTALL:contains(update_confirm_bg,x,y)?UI_UPDATE_DOWNLOAD_BG:UI_NONE;
        assert(update_page_touch(&view,x,y)==expected);
    }
    assert(update_input(UI_NONE,VPAD_BUTTON_RIGHT,&network,&ac,false) && view.settings_selected==1);
    assert(update_input(UI_NONE,VPAD_BUTTON_A,&network,&ac,false) && !view.update_confirm && installs==1);
    doc.phase=UPDATE_AVAILABLE;doc.release_count=3;doc.release_index=0;
    assert(tap(update_version_prev)==UI_UPDATE_VERSION_PREV&&tap(update_version_next)==UI_NONE);
    assert(update_input(UI_NONE,VPAD_BUTTON_RIGHT|VPAD_BUTTON_A,&network,&ac,false)&&doc.release_index==0&&steps==0&&!view.update_confirm);
    assert(update_input(tap(update_version_prev),0,&network,&ac,false)&&doc.phase==UPDATE_CURRENT&&doc.release_index==1);
    assert(tap(update_version_prev)==UI_UPDATE_VERSION_PREV&&tap(update_version_next)==UI_UPDATE_VERSION_NEXT); /* installed is reachable from both directions */
    assert(update_input(UI_NONE,VPAD_BUTTON_LEFT|VPAD_BUTTON_A,&network,&ac,false)&&doc.downgrade&&!view.update_confirm&&steps==2);
    assert(tap(update_version_prev)==UI_NONE&&tap(update_version_next)==UI_UPDATE_VERSION_NEXT&&installs==1);
    assert(update_input(UI_NONE,VPAD_BUTTON_LEFT,&network,&ac,false)&&doc.release_index==2&&steps==2);
    assert(update_input(tap(update_version_next),0,&network,&ac,false)&&doc.phase==UPDATE_CURRENT&&doc.release_index==1&&steps==3);
    assert(update_input(UI_NONE,VPAD_BUTTON_RIGHT,&network,&ac,false)&&doc.release_index==0&&!doc.downgrade&&steps==4);
    assert(update_input(UI_NONE,VPAD_BUTTON_LEFT,&network,&ac,false)&&doc.release_index==1&&steps==5);
    assert(update_input(tap(update_version_prev),0,&network,&ac,false)&&doc.release_index==2&&doc.downgrade&&steps==6);
    assert(update_input(update_page_touch(&view,650,360),0,&network,&ac,false)&&view.update_notes_full&&!view.update_notes_current);
    ui_update_full_limit(&view);assert(!strcmp(update_notes_cache.raw,"Exact tagged notes 2"));
    assert(update_input(UI_BACK,0,&network,&ac,false)&&!view.update_notes_full);
    doc.notes[0]=0; /* Absence is a selected release's own empty-notes state. */
    assert(update_input(update_page_touch(&view,650,360),0,&network,&ac,false)&&view.update_notes_full&&!view.update_notes_current);
    assert(update_input(UI_BACK,0,&network,&ac,false)&&!view.update_notes_full);
    assert(update_input(tap(update_primary_button),0,&network,&ac,false)&&view.update_confirm&&view.settings_selected==0);
    assert(tap(update_version_prev)==UI_NONE&&tap(update_version_next)==UI_NONE);
    assert(update_input(UI_NONE,VPAD_BUTTON_A,&network,&ac,false)&&!view.update_confirm&&!older_installs);
    assert(update_input(tap(update_primary_button),0,&network,&ac,false)&&view.update_confirm);
    assert(update_input(tap(update_confirm_ok),0,&network,&ac,false)&&older_installs==1&&installs==1);
    doc.release_count=0;doc.downgrade=false;
    doc.phase=UPDATE_VERIFYING;
    assert(tap(update_back)==UI_NONE && tap(update_primary_button)==UI_NONE);
    assert(update_input(UI_NONE,VPAD_BUTTON_B,&network,&ac,false) && cancels==1);
    doc.phase=UPDATE_INSTALLING;
    assert(tap(update_primary_button)==UI_NONE);
    doc.phase=UPDATE_ERROR;
    assert(tap(update_primary_button)==UI_UPDATE_CHECK);
    doc.phase=UPDATE_READY;
    assert(tap(update_primary_button)==UI_NONE && tap(update_ready_return)==UI_UPDATE_EXIT);
    view.update_confirm=view.update_notes_full=true;
    assert(tap(update_notes_open)==UI_NONE && tap(update_reader_back)==UI_NONE && tap(update_back)==UI_NONE);
    assert(ui_update_primary(&view)==UI_UPDATE_EXIT);
    for(int y=0;y<480;y+=7)for(int x=0;x<854;x+=7)
        assert(update_page_touch(&view,x,y)==(contains(update_ready_return,x,y)?UI_UPDATE_EXIT:contains(update_ready_later,x,y)?UI_UPDATE_LATER:UI_NONE));
    restart_supported=true;
    assert(tap(update_ready_menu_choice)==UI_UPDATE_EXIT && tap(update_ready_restart)==UI_UPDATE_RESTART);
    assert(!update_input(UI_UPDATE_INSTALL,0,&network,&ac,false) && !update_exit_requested && installs==1);
    assert(update_input(tap(update_ready_menu_choice),0,&network,&ac,true) && !system_exit && !update_exit_requested);
    assert(update_input(UI_NONE,VPAD_BUTTON_B,&network,&ac,false) && parked && view.settings_page==0);
    parked=false;view.settings_page=UI_UPDATE_PAGE;
    assert(update_input(UI_NONE,VPAD_BUTTON_X,&network,&ac,false) && !view.update_notes_full &&
           system_exit && update_exit_requested && update_restart_requested);
    system_exit=update_exit_requested=update_restart_requested=false;
    assert(!update_input(UI_BACK,VPAD_BUTTON_A,&network,&ac,false) && !system_exit);
    assert(update_input(UI_NONE,VPAD_BUTTON_A,&network,&ac,false) && system_exit && update_exit_requested);
    assert(!update_input(UI_UPDATE_EXIT,0,&network,&ac,false));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    folder=Path(d)
    (folder/"check.c").write_text(spanish_c(source),encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else [
        "cc","-std=c11","-I",str(root),"check.c","-o",exe]
    subprocess.run(cmd,cwd=folder,check=True)
    subprocess.run([str(folder/exe)],cwd=folder,check=True)
print("Actualizaciones Wii U: notes scroll, geometry, explicit/default-cancel consent, phase actions and busy-exit guard passed.")

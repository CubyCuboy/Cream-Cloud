"""Host tests for native notch ownership and paired gallery input/render geometry."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
ui = (root / "ui.c").read_text(encoding="utf-8")
media = (root / "media.c").read_text(encoding="utf-8")
main = (root / "main.c").read_text(encoding="utf-8")
header = (root / "media.h").read_text(encoding="utf-8")
ui_header=(root / "ui.h").read_text(encoding="utf-8")
saves=(root / "saves.c").read_text(encoding="utf-8")

def line(src, prefix):
    return next(s for s in src.splitlines() if s.startswith(prefix))

def function(src, prefix):
    start = src.index(prefix)
    end = src.index("\n}", start)
    return src[start:end + 2] + "\n"

source = """
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "search_suggestions.h"
typedef struct { int x, y, w, h; } Rect;
enum { WIDTH = 854, HEIGHT=480, DOCK_TOP=49 };
static unsigned solid_style;
#include "experimental_display.h"
static CcExperimentalPrefs experimental_prefs;
enum { DOCK_LINKS, DOCK_TRANSFERS, DOCK_DOWNLOADS, DOCK_ALERTS };
typedef struct { bool downloading, transfer, linked, detail, pending, slot_source, restoring, upload_prompt; unsigned page; size_t count; char transfer_result[32]; } DriveView;
enum { DRIVE_CLOUD=1, DRIVE_RECEIVED=2 };
typedef enum { QUEUED, PACKING, UPLOADING, SENT, OFFERED, SEND_REJECTED, SEND_FAILED, SEND_CANCELLED, RECONNECTING } SendState;
static size_t lan_receive_count(void){return 1;}
typedef struct { SendState state;bool from_previous_session; } SendRow;
typedef struct { size_t count; SendRow rows[8]; } QueueView;
typedef struct { bool sent_open, queue_open, lan_incoming, offer_pending, notch_demo; int lan_receive_progress; int dock_tab; unsigned activity_tab; const QueueView *queue; } UiView;
static bool compact_drawer;
static DriveView drive;
static size_t drive_activity_session_count(void){return drive.count;}
static const DriveView *drive_view(void) { return &drive; }
static size_t selected;
typedef struct {
    uint64_t last_shift;
    char query[41], rename[241], lan_ip[41];CcSearchSuggestions search_suggestions;
    unsigned upload_prompt_step, shift_mode;
    bool lan_ip_open, drive_rename_open, numeric_keys, save_search;
    size_t key_selected;
    bool settings_open;unsigned settings_page;struct {bool keyboard;char draft[64];} help;
} SearchView;
enum {UI_HELP_PAGE=24,UI_HELP_SETTINGS_TILE=13};
static uint64_t OSGetSystemTime(void) { return 1000; }
#define OSMillisecondsToTicks(ms) (ms)
""" + "\n".join([
    line(header,'enum { MEDIA_GRID_PAGE'),
    function(ui,'static Rect dock_live_tab('),
    function(ui,'static Rect dock_shoulder('),
    line(ui,'static const Rect notch_bell'),
    line(ui,'static const Rect dock_details_large'),
    ui_header[ui_header.index('enum { DOCK_PEER_TEST'):ui_header.index('};',ui_header.index('enum { DOCK_PEER_TEST'))+2],
    function(ui,'static Rect dock_link_button('),
    line(ui,'static Rect dock_peer_card'),
    line(ui,'static const Rect notch_toggle'),
    function(ui,'static Rect notch_surface('),
    line(ui,'enum { NOTCH_MOTION_MS'),
    function(ui,'static int notch_height_at('),
    line(ui,'static Rect photo_card'),
    line(ui,'static Rect cloud_library_row'),
    line(ui,'enum { PROTO_SAVE_SLOTS'),
    line(ui,'static Rect proto_save_card'),
    line(ui,'static const Rect proto_save_search'),
    line(ui,'static const Rect proto_save_accounts'),
    line(ui_header,'enum { UI_KEY_LAYER'),
    function(ui,'static bool search_keyboard_context(').replace('UiView','SearchView'),
    function(ui,'static bool key_visible(').replace('UiView','SearchView'),
    line(ui,'static const Rect saved_button'),
    function(ui,'static Rect key_rect_for(').replace('UiView','SearchView'),
    function(ui,'size_t ui_move_key(').replace('UiView','SearchView'),
    '#include "gallery_focus.h"',
    function(ui,'static char key_char(').replace('UiView','SearchView'),
    function(ui,'bool ui_edit_query(').replace('UiView','SearchView'),

    line(ui,'static Rect proto_media_cell'),
    '#include "gallery_ui_helpers.h"',
    line(ui,'static Rect proto_media_filter'),
    line(ui,'static Rect sd_proto_row'),
    '#include "settings_spacing.h"',
    line(ui,'enum { SETTINGS_DOC_TOP='),
    function(ui,'static Rect settings_root_viewport('),
    function(ui,'static Rect proto_settings_tile('),
    '#include "appearance_theme.h"',
    '#include "input_preferences.h"',
    line(ui_header,'enum { UI_INPUT_SETTINGS_PAGE'),
    line(ui_header,'enum { UI_LANGUAGE_PAGE'), 'enum {UI_DEBUG_SETTINGS_TILE=11};', '#include "setup_wizard.h"', '#include "setup_layout.h"', line(ui_header,'enum { UI_UPDATE_PAGE'),
    line(ui_header,'enum { UI_NOTCH_PREVIEW_PAGE'),line(ui_header,'enum { UI_EXPERIMENTAL_PAGE'),line(ui_header,'enum { UI_DIAGNOSTICS_PAGE'),
    line(ui,'enum { CONNECTION_OPTIONS'),
    line(ui,'static const unsigned proto_settings_order'),
    line(ui,'static Rect controller_tile'),
    line(ui,'static Rect touch_pref_card'),
    line(ui,'static Rect input_effect_card'),
    ui[ui.index('enum { CONTROL_POWER_HEADING='):ui.index('static Rect controller_option_rect(')],
    function(ui,'static Rect controller_option_rect'),
    function(ui,'static size_t controls_move'),
    '#include "appearance_document.h"',
    line(ui,'static const Rect appearance_resolution'),
    line(ui,'static const Rect appearance_light'),
    line(ui,'static const Rect appearance_save_grid'),
    line(ui,'static const Rect appearance_package_scroll'),
    line(ui,'static const Rect appearance_clock'),
    line(ui,'static const Rect sound_viewport'),
    ui[ui.index('static const Rect player_controls[]'):ui.index('static Rect theme_card(')],

    function(ui,'static bool asym_appearance_focusable('),function(ui,'size_t ui_settings_move('),
    line(ui,'static Rect proto_nav_row'),
    line(ui,'static const Rect proto_nav_toggle'),
    ui[ui.index('enum { NOTCH_DOC_TOP='):ui.index('static const Rect demo_prev')],
    line(ui,'static const Rect cloud_library_buttons'),
    line(ui,'static const Rect sd_proto_back'),
    line(ui,'static const Rect sd_proto_scan'),
    line(ui,'static const Rect sd_proto_gallery'),
    line(ui,'static const Rect sd_proto_cache'),
    function(ui,'static Rect gallery_film('),
    line(ui,'static const Rect gallery_back'),
    line(ui,'static const Rect gallery_upload'),
    function(ui,'static Rect gallery_full_film('),
    line(ui,'static const Rect save_panel_prev'),
    line(ui,'static const Rect proto_save_modal'),
    line(ui,'static const Rect proto_save_feature'),
    line(ui,'static Rect proto_action_row'),
    line(ui_header,'enum { SAVE_CONTEXT_LAYERS'),
    line(ui_header,'enum { UI_ROCKOLA_ROWS'),
    ui_header[ui_header.index('enum { UI_LOCAL'):ui_header.index('};',ui_header.index('enum { UI_LOCAL'))+2],
    line(saves,'typedef struct { uint64_t id; unsigned visits'),
    function(saves,'static bool parse_game_preference('),
    function(ui,'unsigned ui_save_actions('),
    function(ui,'static size_t proto_save_first('),
    line(ui_header,'enum { HISTORY_RECEIVED'),
    function(ui,'static bool history_has_send('),
    function(ui,'static size_t history_local_pending('),
    function(ui,'static size_t history_tab_count('),
    function(ui,'size_t ui_history_count('),
    function(ui,'size_t ui_history_send_index('),
    line(ui,'static const Rect cloud_library_details'),
    line(ui,'static const Rect cloud_library_files'),
    function(ui,'static bool cloud_library_layout('),
    function(ui,'static Rect gallery_fit('),
    line(media,'size_t media_first_visible('),
    function(ui,'static const DriveView *notch_drive('),
    function(ui,'size_t ui_queue_live_rows('),
]) + (
    function(ui,'static PadButton pad_button(') + function(ui,'static size_t shortcut_buttons(')
) + r"""
static bool disjoint(Rect a, Rect b) {
    return a.x+a.w<=b.x || b.x+b.w<=a.x || a.y+a.h<=b.y || b.y+b.h<=a.y;
}
int main(void) {
    assert(disjoint(notch_bell,notch_toggle));
    PadButton keys[2]; const char *caption; char join;
    assert(shortcut_buttons("Y Analizar SD",keys,&caption,&join)==1 && keys[0]==PAD_Y && !strcmp(caption,"Analizar SD"));
    assert(shortcut_buttons("R  Archivos",keys,&caption,&join)==1 && keys[0]==PAD_R && !strcmp(caption,"Archivos"));
    assert(shortcut_buttons("L",keys,&caption,&join)==1 && keys[0]==PAD_L && !*caption);
    assert(shortcut_buttons("B  Cerrar",keys,&caption,&join)==1 && keys[0]==PAD_B && !strcmp(caption,"Cerrar"));
    assert(shortcut_buttons("L / R  Cambiar",keys,&caption,&join)==2 && keys[0]==PAD_L && keys[1]==PAD_R && join=='/');
assert(input_remote_shortcut(keys,2,join)==0 && !strcmp(caption,"Cambiar"));
assert(shortcut_buttons("L/R  Guardados",keys,&caption,&join)==2 && keys[0]==PAD_L && keys[1]==PAD_R && join=='/');
assert(input_remote_shortcut(keys,2,join)==0 && !strcmp(caption,"Guardados"));
assert(shortcut_buttons("ZL + +  Restaurar",keys,&caption,&join)==2 && join=='+');
assert(input_remote_shortcut(keys,2,join)==0 && !strcmp(caption,"Restaurar"));
assert(shortcut_buttons("A / R  Elegir",keys,&caption,&join)==2);
assert(input_remote_shortcut(keys,2,join)==1 && keys[0]==PAD_A && !strcmp(caption,"Elegir"));
assert(input_remote_has_button(PAD_LEFT) && input_remote_has_button(PAD_Y) && !input_remote_has_button(PAD_ZR));

    assert(shortcut_buttons("Abrir galeria",keys,&caption,&join)==0);
    assert(disjoint(proto_save_search,proto_save_favs) && disjoint(proto_save_favs,proto_save_accounts));
    assert(proto_save_search.y==proto_save_favs.y && proto_save_favs.y==proto_save_accounts.y);
    assert(proto_save_search.w>=140 && proto_save_accounts.x+proto_save_accounts.w<=WIDTH);
    SearchView search={.save_search=true};
    assert(ui_edit_query(&search,0) && !strcmp(search.query,"q"));
    assert(ui_edit_query(&search,UI_KEY_SHIFT) && search.shift_mode==1);
    assert(ui_edit_query(&search,0) && search.shift_mode==0 && !strcmp(search.query,"qQ"));
    assert(ui_edit_query(&search,UI_KEY_SHIFT));
    assert(ui_edit_query(&search,UI_KEY_SHIFT) && search.shift_mode==2);
    assert(ui_edit_query(&search,UI_KEY_SHIFT) && !search.shift_mode);
    assert(ui_edit_query(&search,UI_KEY_SPACE) && !strcmp(search.query,"qQ "));
    assert(ui_edit_query(&search,UI_KEY_ERASE) && !strcmp(search.query,"qQ"));
    memcpy(search.query, "q\xC3\xB1", 4);
    assert(ui_edit_query(&search,UI_KEY_ERASE) && !strcmp(search.query,"q"));
    ui_edit_query(&search,UI_KEY_SUBMIT);
    assert(!search.save_search);
    /* Traverse each logical keyboard by the same D-pad transitions used
       in native input. No visible action is inaccessible on IR-less pads. */
    for(unsigned ip=0;ip<2;++ip){
        SearchView keyboard={0};keyboard.lan_ip_open=ip;
        bool found[UI_KEY_COUNT]={true};
        for(unsigned i=0;i<UI_KEY_COUNT;++i)
            for(unsigned k=0;k<UI_KEY_COUNT;++k)if(found[k]){
                keyboard.key_selected=k;
                found[ui_move_key(&keyboard,-1,0)]=true;found[ui_move_key(&keyboard,1,0)]=true;
                found[ui_move_key(&keyboard,0,-1)]=true;found[ui_move_key(&keyboard,0,1)]=true;
            }
        for(unsigned k=0;k<UI_KEY_COUNT;++k)assert(found[k]==key_visible(&keyboard,k));
    }
    const unsigned grid=gallery_focus_mask(false,false,false,true,false,true);
    assert(grid==(GF_BIT(GF_SEND)|GF_BIT(GF_TRASH)));
    assert(gallery_focus_step(GF_NONE,1,grid)==GF_SEND);
    assert(gallery_focus_step(GF_SEND,1,grid)==GF_TRASH&&gallery_focus_step(GF_TRASH,1,grid)==GF_SEND);
    const unsigned all=gallery_focus_mask(true,true,true,true,true,true);
    unsigned current=GF_NONE,visited=0;
    for(unsigned i=1;i<GF_COUNT;++i){current=gallery_focus_step(current,1,all);visited|=GF_BIT(current);}
    assert(visited==all&&gallery_focus_step(current,1,all)==GF_INFO);
    const unsigned readonly=gallery_focus_mask(true,false,false,false,true,false);
    assert(readonly==GF_BIT(GF_INFO)&&gallery_focus_step(GF_INFO,1,readonly)==GF_INFO);
    const unsigned folder=gallery_focus_mask(true,true,false,true,true,false);
    assert(!(folder&GF_BIT(GF_TRASH))&&(folder&GF_BIT(GF_UPLOAD)));

    for(unsigned i=DOCK_SESSION_CLOSE;i<=DOCK_SESSION_STOP;++i){
        Rect action=dock_link_button(i);
        assert(action.h>=32 && action.w>=165 && disjoint(dock_details_large,action));
        for(unsigned j=0;j<i;++j)assert(disjoint(action,dock_link_button(j)));
    }
    assert(dock_peer_card(0,1).h>dock_peer_card(0,2).h);
    for(unsigned count=1;count<=5;++count)for(unsigned i=0;i<count&&i<2;++i){
        Rect peer=dock_peer_card(i,count);
        for(unsigned j=0;j<6;++j)assert(disjoint(peer,dock_link_button(j)));
        if(i)assert(disjoint(peer,dock_peer_card(i-1,count)));
    }
    const Rect collapsed = notch_surface(false,0), expanded = notch_surface(false,120), detailed = notch_surface(true,416);
    assert(collapsed.x>expanded.x && collapsed.w<expanded.w && collapsed.h==DOCK_TOP);
    assert(expanded.y==0 && expanded.h==DOCK_TOP+120);
    assert(detailed.y==0 && detailed.h<=HEIGHT && detailed.w>=expanded.w);
    assert(notch_toggle.y+notch_toggle.h<DOCK_TOP);
    assert(ui_settings_move(2,0,0,1)==3 && ui_settings_move(2,2,0,1)==3);
    assert(ui_settings_move(2,3,0,-1)==1 && ui_settings_move(2,5,0,1)==5);
    assert(ui_settings_move(2,6,1,0)==7 && ui_settings_move(2,7,0,-1)==12);
    /* All deeper rows are reachable in their actual document ordering. */
    const int sound_order[]={3,12,6,11,4,9,10,5};
    for(int i=0;i<7;++i)assert(ui_settings_move(2,sound_order[i],0,1)==sound_order[i+1]);
    for(int i=7;i>0;--i)assert(ui_settings_move(2,sound_order[i],0,-1)==(i==3?7:sound_order[i-1]));
    assert(ui_settings_move(2,3,1,0)==3);
    assert(ui_settings_move(2,2,1,0)==8 && ui_settings_move(2,8,1,0)==0);
    assert(ui_settings_move(2,8,-1,0)==2 && ui_settings_move(2,8,0,1)==3);
    assert(ui_settings_move(11,UI_NOTCH_PREVIEW_OPTION,0,-1)==6 && ui_settings_move(11,6,0,1)==UI_NOTCH_PREVIEW_OPTION);
    assert(ui_settings_move(11,UI_NOTCH_PREVIEW_OPTION,0,1)==UI_NOTCH_POPUPS_OPTION && ui_settings_move(11,UI_NOTCH_POPUPS_OPTION,0,-1)==UI_NOTCH_PREVIEW_OPTION);
    assert(ui_settings_move(11,UI_NOTCH_POPUPS_OPTION,0,1)==UI_NOTCH_MUSIC_OPTION && ui_settings_move(11,UI_NOTCH_MUSIC_OPTION,0,-1)==UI_NOTCH_POPUPS_OPTION);
    for (int i=0;i<(int)(sizeof(player_controls)/sizeof(player_controls[0]));++i) {
        assert(disjoint(player_controls[i],player_art));
        /* Deep sound document controls may share screen Y with Back in
           document coordinates, but clip to the scroll viewport on screen. */
        bool fits=false;
        for(int pos=0;pos<=SOUND_DOC_RANGE;++pos){
            Rect r=sound_display(player_controls[i],pos);
            if(r.y>=sound_viewport.y&&r.y+r.h<=sound_viewport.y+sound_viewport.h){
                assert(disjoint(r,sound_back));fits=true;
            }
        }
        assert(fits);
        if(i<3 || i==8)assert(player_controls[i].x>=player_card.x && player_controls[i].y>=player_card.y &&
            player_controls[i].x+player_controls[i].w<=player_card.x+player_card.w &&
            player_controls[i].y+player_controls[i].h<=player_card.y+player_card.h);
        else assert(disjoint(player_controls[i],player_card));
        for(int j=0;j<i;++j)assert(disjoint(player_controls[i],player_controls[j]));
    }
    assert(disjoint(proto_nav_toggle,proto_nav_row(7)));
    assert(proto_nav_toggle.y+proto_nav_toggle.h<=HEIGHT);
    assert(UI_NAV_TOGGLE<UI_NAV0-7);
    assert(notch_height_at(0,160,0)==0 && notch_height_at(0,160,NOTCH_MOTION_MS)==160);
    assert(notch_height_at(416,0,0)==416 && notch_height_at(416,0,NOTCH_MOTION_MS)==0);
    for(unsigned ms=1;ms<=NOTCH_MOTION_MS;++ms) {
        assert(notch_height_at(0,160,ms)>=notch_height_at(0,160,ms-1));
        assert(notch_height_at(416,0,ms)<=notch_height_at(416,0,ms-1));
    }
    assert(disjoint(sd_proto_scan,sd_proto_back));
    assert(disjoint(sd_proto_scan,sd_proto_gallery));
    assert(disjoint(sd_proto_cache,sd_proto_gallery)&&disjoint(sd_proto_cache,sd_proto_scan));
    for(unsigned i=0;i<3;++i) {
        assert(gallery_full_film(i).y>=410 && gallery_full_film(i).y+gallery_full_film(i).h<=HEIGHT);
        assert(gallery_film(i).y>=355 && gallery_film(i).y+gallery_film(i).h<gallery_back.y);
        assert(disjoint(gallery_film(i),gallery_send) && disjoint(gallery_film(i),gallery_upload));
        if(i)assert(disjoint(gallery_film(i-1),gallery_film(i)));
    }
    assert(gallery_film(1).w>gallery_film(0).w && gallery_film(1).h>gallery_film(0).h);
    assert(gallery_film(1).x+gallery_film(1).w/2==WIDTH/2);
    assert(gallery_back.y>=440 && gallery_back.y+gallery_back.h<=480);
    assert(gallery_back.y==gallery_send.y && gallery_send.y==gallery_upload.y);
    assert(disjoint(gallery_back,gallery_send) && disjoint(gallery_send,gallery_upload));
    assert(sd_proto_scan.y>=440 && sd_proto_scan.y+sd_proto_scan.h<=480);
    assert(disjoint(cloud_library_details,cloud_library_files));
    for(unsigned i=0;i<3;++i) {
        assert(disjoint(cloud_library_buttons[i],cloud_library_files));
        assert(disjoint(cloud_library_buttons[i],cloud_library_details));
        for(unsigned j=i+1;j<3;++j)assert(disjoint(proto_media_filter(i),proto_media_filter(j)));
    }
    for(unsigned i=0;i<MEDIA_GRID_PAGE;++i) {
        Rect w=proto_media_cell(i);
        assert(w.x>=167 && w.x+w.w<=840 && w.y>=164 && w.y+w.h<=398);
        for(unsigned j=i+1;j<MEDIA_GRID_PAGE;++j)assert(disjoint(w,proto_media_cell(j)));
    }
    for(unsigned i=0;i<7;++i) {
        assert(disjoint(sd_proto_meter,sd_proto_row(i)));
        assert(disjoint(sd_proto_back,sd_proto_row(i)));
        for(unsigned j=i+1;j<7;++j) {
            assert(disjoint(sd_proto_row(i),sd_proto_row(j)));
            assert(disjoint(proto_settings_tile(i),proto_settings_tile(j)));
        }
    }
    for(unsigned i=0;i<10;++i)for(unsigned j=i+1;j<10;++j)assert(disjoint(notch_setting_row(i),notch_setting_row(j)));
    for(unsigned i=0;i<8;++i)for(unsigned j=i+1;j<8;++j)assert(disjoint(proto_settings_tile(i),proto_settings_tile(j)));
    assert(disjoint(save_panel_prev,proto_save_back));
    assert(disjoint(save_panel_prev,proto_save_modal));
    assert(disjoint(proto_save_feature,proto_action_row(0)));
    assert(proto_save_feature.x>=proto_save_modal.x && proto_save_feature.y>=proto_save_modal.y);
    assert(proto_action_row(3).y+proto_action_row(3).h<=proto_save_modal.y+proto_save_modal.h);
    assert(proto_save_feature.w>220 && proto_save_feature.h>220);
    for(unsigned i=0;i<8;++i){
        assert(proto_nav_row(i).x+proto_nav_row(i).w<proto_save_card(0).x);
        assert(proto_nav_row(i).y>=49 && proto_nav_row(i).y+proto_nav_row(i).h<=480);
        if(i)assert(disjoint(proto_nav_row(i),proto_nav_row(i-1)));
    }
    /* Every directional transition follows the actual grouped 2-column document. */
    const size_t root_order[]={0,6,2,UI_INPUT_SETTINGS_TILE,3,1,4,UI_UPDATE_SETTINGS_TILE,UI_LANGUAGE_SETTINGS_TILE,5,UI_DEBUG_SETTINGS_TILE,UI_SETUP_SETTINGS_TILE,UI_EXPERIMENTAL_TILE,UI_DIAGNOSTICS_SETTINGS_TILE};
    for(size_t slot=0;slot<sizeof(root_order)/sizeof(root_order[0]);slot++){
        size_t id=root_order[slot],left=slot%2?root_order[slot-1]:id,right=slot%2?id:root_order[slot+1];
        size_t up=slot>=2?root_order[slot-2]:UI_HELP_SETTINGS_TILE,down=slot+2<sizeof(root_order)/sizeof(root_order[0])?root_order[slot+2]:id;
        assert(ui_settings_move(0,id,-1,0)==left&&ui_settings_move(0,id,1,0)==right);
        assert(ui_settings_move(0,id,0,-1)==up&&ui_settings_move(0,id,0,1)==down);
    }
    assert(ui_settings_move(0,UI_HELP_SETTINGS_TILE,0,1)==root_order[0]);
    assert(ui_settings_move(0,UI_HELP_SETTINGS_TILE,0,-1)==UI_HELP_SETTINGS_TILE);
    assert(ui_settings_move(5,0,1,0)==0 && ui_settings_move(5,2,-1,0)==2);
    assert(ui_settings_move(5,1,0,1)==2 && ui_settings_move(5,4,1,0)==4);
    assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_WIIU,1,0)==CONTROL_XBOX);
    assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_PS4,0,1)==CONTROL_TOUCH_OPTION);
    assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_TOUCH_OPTION,0,-1)==CONTROL_XBOX);
    assert(disjoint(controller_tile(0),controller_tile(1)) && disjoint(controller_tile(1),controller_tile(2)));
    assert(disjoint(controller_tile(2),touch_pref_card()));
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_TOUCH_OPTION,0,1)==CONTROL_REDUCE_MOTION);
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_REDUCE_MOTION,0,1)==CONTROL_TOUCH_TRAIL);
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_REDUCE_MOTION,0,-1)==CONTROL_TOUCH_OPTION);
assert(touch_pref_card().w==input_effect_card(CONTROL_REDUCE_MOTION).w);
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_POINTER_TRAIL,-1,0)==CONTROL_POINTER_SIZE);
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_POINTER_SIZE,0,1)==CONTROL_POINTER_LIGHT);
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_POINTER_TRAIL,0,-1)==CONTROL_TOUCH_VIBRATION);
for(unsigned i=CONTROL_POINTER_SIZE;i<CONTROL_OPTION_COUNT;++i){
    Rect effect=input_effect_card(i);
    assert(effect.x>=168 && effect.x+effect.w<=854 && effect.y+effect.h<=145+CONTROL_DOC_END);
    assert(disjoint(effect,touch_pref_card()));
    for(unsigned j=i+1;j<CONTROL_OPTION_COUNT;++j)assert(disjoint(effect,input_effect_card(j)));
}
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_HOVER,0,1)==CONTROL_POWER_SETTINGS);
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_POWER_SETTINGS,0,1)==CONTROL_SENSOR_BAR);
assert(ui_settings_move(UI_INPUT_SETTINGS_PAGE,CONTROL_SENSOR_BAR,0,-1)==CONTROL_POWER_SETTINGS);
assert(disjoint(controller_option_rect(CONTROL_POWER_SETTINGS),controller_option_rect(CONTROL_SENSOR_BAR)));

    assert(ui_settings_move(1,2,0,1)==5 && ui_settings_move(1,5,0,-1)==2);
    assert(ui_settings_move(1,5,0,1)==APPEARANCE_SOLID && ui_settings_move(1,APPEARANCE_AERO,1,0)==APPEARANCE_SOLID);
    assert(ui_settings_move(1,APPEARANCE_SOLID,0,1)==APPEARANCE_GRAFITO);
    assert(ui_settings_move(1,APPEARANCE_GRAFITO,0,1)==APPEARANCE_MUSICA);
    assert(ui_settings_move(1,APPEARANCE_SERIGRAFIA,0,-1)==APPEARANCE_ENAMEL);
    assert(ui_settings_move(1,APPEARANCE_GRAFITO,0,-1)==APPEARANCE_SOLID);
    assert(ui_settings_move(1,APPEARANCE_SOLID,1,0)==APPEARANCE_SOLID);
    assert(ui_settings_move(1,APPEARANCE_ENAMEL,1,0)==APPEARANCE_GRAFITO);
    assert(ui_settings_move(1,APPEARANCE_GRAFITO,-1,0)==APPEARANCE_ENAMEL);
    assert(ui_settings_move(1,APPEARANCE_DARK,0,-1)==APPEARANCE_LIQUID_GLASS);
    assert(ui_settings_move(1,APPEARANCE_MUSICA,-1,0)==APPEARANCE_SERIGRAFIA&&ui_settings_move(1,APPEARANCE_MUSICA,0,-1)==APPEARANCE_GRAFITO);
    solid_style=MATERIAL_MUSICA;
    assert(ui_settings_move(1,APPEARANCE_SERIGRAFIA,0,1)==APPEARANCE_LIQUID_GLASS&&ui_settings_move(1,APPEARANCE_MUSICA,0,1)==APPEARANCE_MUSIC_CUSTOM);
    assert(ui_settings_move(1,APPEARANCE_MUSIC_CUSTOM,0,1)==APPEARANCE_DARK&&ui_settings_move(1,APPEARANCE_DARK,0,-1)==APPEARANCE_MUSIC_CUSTOM);
    assert(ui_settings_move(1,APPEARANCE_PACKAGE_SCROLL,0,1)==APPEARANCE_WALLPAPER_INTENSITY&&ui_settings_move(1,APPEARANCE_PACKAGE_SCROLL,0,-1)==APPEARANCE_DRAWER);
    assert(ui_settings_move(1,APPEARANCE_DARK,-1,0)==APPEARANCE_DARK&&ui_settings_move(1,APPEARANCE_DRAWER,0,1)==APPEARANCE_PACKAGE_SCROLL);
    solid_style=MATERIAL_AERO;
    assert(disjoint(appearance_style,appearance_enamel)&&disjoint(appearance_aero,appearance_enamel));
    assert(ui_settings_move(1,APPEARANCE_AERO,0,1)==APPEARANCE_ENAMEL);
    assert(ui_settings_move(1,APPEARANCE_ENAMEL,0,1)==APPEARANCE_SERIGRAFIA);
    assert(ui_settings_move(1,APPEARANCE_SERIGRAFIA,0,1)==APPEARANCE_LIQUID_GLASS);
    assert(ui_settings_move(1,APPEARANCE_PACKAGE_SCROLL,0,1)==APPEARANCE_WALLPAPER_INTENSITY);
    assert(ui_settings_move(1,APPEARANCE_PACKAGE_SCROLL,0,-1)==APPEARANCE_DRAWER);
    assert(ui_settings_move(1,APPEARANCE_DARK,-1,0)==APPEARANCE_LIGHT);
    assert(ui_settings_move(1,APPEARANCE_LIGHT,0,-1)==APPEARANCE_LIQUID_GLASS);
    assert(ui_settings_move(1,APPEARANCE_DARK,0,1)==APPEARANCE_SAVE_GRID);
    assert(ui_settings_move(1,0,1,0)==APPEARANCE_SAVE_GRID && ui_settings_move(1,APPEARANCE_SAVE_GRID,0,-1)==APPEARANCE_DARK);
    assert(ui_settings_move(1,APPEARANCE_LIGHT,0,1)==0 && ui_settings_move(1,0,0,-1)==APPEARANCE_LIGHT);
    assert(disjoint(appearance_resolution,appearance_save_grid) && disjoint(appearance_dark,appearance_save_grid));
    assert(disjoint(appearance_light,appearance_dark));
    assert(disjoint(appearance_light,appearance_aero) && disjoint(appearance_light,appearance_resolution));
    assert(ui_settings_move(1,APPEARANCE_SAVE_GRID,1,0)==APPEARANCE_CLOCK);
    assert(ui_settings_move(1,APPEARANCE_CLOCK,-1,0)==APPEARANCE_SAVE_GRID);
    assert(ui_settings_move(1,APPEARANCE_CLOCK,0,-1)==APPEARANCE_DARK);
    assert(disjoint(appearance_clock,appearance_save_grid) && disjoint(appearance_clock,appearance_dark));
    assert(ui_settings_move(11,4,1,0)==5 && ui_settings_move(11,5,0,-1)==3);
    /* Every visible settings choice must be reachable from the page entry,
       not just isolated pairs. Use the shipped move function. */
    const unsigned pages[]={0,1,2,5,11,UI_INPUT_SETTINGS_PAGE};
    const unsigned counts[]={sizeof(proto_settings_order)/sizeof(proto_settings_order[0]),
        APPEARANCE_END,SOUND_OPTION_COUNT,CONNECTION_OPTIONS,UI_NOTCH_MUSIC_OPTION+1,CONTROL_SETTINGS_COUNT};
    for(unsigned p=0;p<sizeof(pages)/sizeof(pages[0]);++p){
        bool seen[128]={true};assert(counts[p]<128);
        for(unsigned pass=0;pass<counts[p];++pass)
            for(unsigned k=0;k<(pages[p]==0?UI_DIAGNOSTICS_SETTINGS_TILE+1:counts[p]);++k)if(seen[k]){
                size_t dest[]={ui_settings_move(pages[p],k,-1,0),ui_settings_move(pages[p],k,1,0),
                    ui_settings_move(pages[p],k,0,-1),ui_settings_move(pages[p],k,0,1)};
                for(unsigned d=0;d<4;++d){assert(dest[d]<128);seen[dest[d]]=true;}
            }
        if(pages[p]==0)assert(seen[UI_HELP_SETTINGS_TILE]);
        for(unsigned k=0;k<counts[p];++k){
            if(pages[p]==0){assert(seen[proto_settings_order[k]]);continue;}
            if(pages[p]==1&&!appearance_choice_focusable(solid_style,k)){assert(!seen[k]);continue;}
            assert(seen[k]);
        }
    }
    for(unsigned m=MATERIAL_SERIGRAFIA;m<=MATERIAL_MUSICA;m++){
        solid_style=m;bool seen[128]={true};
        for(unsigned pass=0;pass<APPEARANCE_END;pass++)for(unsigned k=0;k<APPEARANCE_END;k++)if(seen[k]){
            const size_t dest[]={ui_settings_move(1,k,-1,0),ui_settings_move(1,k,1,0),ui_settings_move(1,k,0,-1),ui_settings_move(1,k,0,1)};
            for(unsigned j=0;j<4;j++){assert(dest[j]<APPEARANCE_END);seen[dest[j]]=true;}
        }
        for(unsigned k=0;k<APPEARANCE_END;k++)assert(seen[k]==appearance_choice_focusable(m,k));
        assert(ui_settings_move(1,APPEARANCE_PATTERN_FIRST-1,0,1)==APPEARANCE_PATTERN_INTENSITY);
        size_t last=APPEARANCE_PATTERN_FIRST+PANEL_PATTERN_COUNT-1;
        assert(seen[last]&&!appearance_choice_enabled(m,last));
        assert(ui_settings_move(1,last,0,-1)==last-3);
    }
    solid_style=MATERIAL_AERO;
    for(unsigned n=0;n<PROTO_SAVE_SLOTS;++n) {
        Rect card=proto_save_card(n);
        assert(card.x>=167 && card.x+card.w<=840 && card.y>=139 && card.y+card.h<=402);
        for(unsigned j=n+1;j<PROTO_SAVE_SLOTS;++j)assert(disjoint(card,proto_save_card(j)));
    }
    for(size_t count=1;count<50;++count)for(size_t index=0;index<count;++index) {
        size_t first=proto_save_first(index,count);
        assert(first<=index && index<first+PROTO_SAVE_SLOTS);
    }
    GamePreference pin;
    assert(parse_game_preference("01000005 3 7 1",&pin) && pin.favorite && !pin.pinned && pin.visits==3);
    assert(parse_game_preference("01000005 3 7 0 1",&pin) && !pin.favorite && pin.pinned);
    assert(!parse_game_preference("01000005 3",&pin));
    assert(!parse_game_preference("0 3 7 0 1",&pin));
    const int *actions;
    /* Independently routed SD / LAN / Cloud / local-account copy and balanced organization. */
    assert(SAVE_CONTEXT_LAYERS==2);
    assert(ui_save_actions(0,&actions)==4 && actions[0]==UI_COPY && actions[1]==UI_SEND_LAN && actions[2]==UI_DRIVE_UPLOAD && actions[3]==UI_SAVE_COPY_ACCOUNT);
    assert(ui_save_actions(1,&actions)==4 && actions[0]==UI_SAVE_REVIEW && actions[1]==UI_SAVE_VERSION_HISTORY && actions[2]==UI_SAVE_FAVORITE && actions[3]==UI_MARK);
    assert(ui_save_actions(SAVE_CONTEXT_LAYERS,&actions)==4 && actions[0]==UI_COPY);

    for(int i=0;i<4;++i){
        Rect row=cloud_library_row(i);
        assert(row.x>=cloud_library_files.x && row.x+row.w<=cloud_library_files.x+cloud_library_files.w);
        assert(row.y>=cloud_library_files.y && row.y+row.h<=cloud_library_files.y+cloud_library_files.h);
        for(int j=i+1;j<4;++j)assert(disjoint(row,cloud_library_row(j)));
    }
    DriveView cloud={.page=DRIVE_CLOUD,.linked=true};
    assert(cloud_library_layout(&cloud));
    cloud.detail=true;assert(!cloud_library_layout(&cloud));cloud.detail=false;
    cloud.slot_source=true;assert(!cloud_library_layout(&cloud));cloud.slot_source=false;
    cloud.linked=false;assert(!cloud_library_layout(&cloud));cloud.linked=true;
    const Rect box={0,28,854,452};
    const Rect wide=gallery_fit(box,1920,1080), portrait=gallery_fit(box,1080,1920);
    const Rect square=gallery_fit(box,512,512);
    assert(wide.w==803 && wide.h==452 && wide.y==28);
    assert(portrait.w==254 && portrait.h==452 && portrait.x==300);
    assert(square.w==452 && square.h==452 && square.x==201);
    assert(gallery_fit(box,0,0).w==0);
    for(unsigned count=1;count<=3;++count) {
        assert(disjoint(dock_shoulder(count,false),dock_live_tab(0,count)));
        assert(disjoint(dock_shoulder(count,true),dock_live_tab(count-1,count)));
        for(unsigned i=0;i<count;++i)for(unsigned j=i+1;j<count;++j)
            assert(disjoint(dock_live_tab(i,count),dock_live_tab(j,count)));
        Rect first=dock_live_tab(0,count),last=dock_live_tab(count-1,count);
        assert(first.x+last.x+last.w==WIDTH);
    }
    for(size_t i=0;i<MEDIA_GRID_PAGE;++i) {
        Rect a=photo_card(i);
        assert(a.x>=0 && a.x+a.w<=WIDTH && a.y>=153 && a.y+a.h<=385);
        for(size_t j=i+1;j<MEDIA_GRID_PAGE;++j) assert(disjoint(a,photo_card(j)));
    }
    for(selected=0;selected<36;++selected) {
        size_t first=media_first_visible();
        assert(first<=selected && selected<first+MEDIA_GRID_PAGE);
        assert(first%MEDIA_GRID_PAGE==0);
    }
    UiView v={.queue_open=true,.dock_tab=DOCK_TRANSFERS,.lan_incoming=true};
    assert(ui_queue_live_rows(&v)==0);
    drive.transfer=true; drive.downloading=true;
    assert(ui_queue_live_rows(&v)==0);
    v.dock_tab=DOCK_DOWNLOADS;
    assert(ui_queue_live_rows(&v)==2);
    drive.downloading=false; v.dock_tab=DOCK_TRANSFERS;
    assert(ui_queue_live_rows(&v)==1);
    QueueView queue={.count=4,.rows={{SENT},{QUEUED},{SEND_FAILED},{UPLOADING}}};
    v.queue=&queue;v.activity_tab=HISTORY_SENT;
    assert(ui_history_count(&v)==2 && ui_history_send_index(&v,0)==0 && ui_history_send_index(&v,1)==2);
    v.activity_tab=HISTORY_PENDING;
    assert(ui_history_count(&v)==4 && ui_history_send_index(&v,0)==queue.count);
    assert(ui_history_send_index(&v,2)==1 && ui_history_send_index(&v,3)==3);
    assert(ui_history_send_index(&v,4)==queue.count);
    drive.page=DRIVE_RECEIVED;drive.count=3;v.activity_tab=HISTORY_RECEIVED;
    assert(ui_history_count(&v)==3);
    v.activity_tab=HISTORY_PENDING;v.offer_pending=true;
    assert(ui_history_count(&v)==5 && ui_history_send_index(&v,3)==1);
    return 0;
}
"""
assert main.index("view.alerts_modal=!view.alerts_modal") < main.index("bool inbox =")
assert "%SAVE_CONTEXT_LAYERS" in main
assert "UI_SAVE_FAVORITES || (buttons & VPAD_BUTTON_Y)" in main
assert "removing?SOUND_FAVORITE_REMOVE:SOUND_FAVORITE_ADD" in main
assert "saves_game_count()?SOUND_RESULTS:SOUND_NO_RESULTS" in main
assert main.index("size_t next = view.game_selected;") < main.index("save_parent_capture(&origin,action,SAVE_PARENT_TRANSFER)&&saves_export_info(view.game_selected,&game)")
assert "view->dock_tab == DOCK_ALERTS && contains(dock_offer" in ui
screen_base=function(ui,"static void draw_screen_base(const UiView *view)")
screen=function(ui,"static void draw_screen(const UiView *view){")
assert "if(view->online_exporting)" in screen_base and "sc_close();draw_online_export(view);return;" in screen_base
assert screen_base.index("if(view->online_exporting)")<screen_base.index("if(view->setup.active)")
assert "draw_screen_base(view)" in screen and "draw_concentration(view)" in screen and "np_draw_modal(view)" in screen

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    (path / "check.c").write_text(source,encoding="utf-8")
    name = "check.exe" if os.name=="nt" else "check"
    args = ["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I",str(root),"check.c","-o",name]
    subprocess.run(args,cwd=tmp,check=True)
    subprocess.run([str(path / name)],cwd=tmp,check=True)
assert "view.gallery_filter_cursor==MEDIA_FILTER_COUNT?UI_MEDIA_RECEIVED" in main
assert "view.gallery_filter_cursor==MEDIA_FILTER_COUNT+1?UI_MEDIA_CAPTURES" in main
assert "hit=actions[view.gallery_action_focus]" in main
assert "render_wiimote?PAD_X:PAD_L" in ui and "render_wiimote?PAD_Y:PAD_R" in ui
print("Notch, gallery geometry, Guardados layers and compatible preferences, and Activity filters passed.")

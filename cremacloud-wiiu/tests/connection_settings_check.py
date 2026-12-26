"""Wii U connection settings, speed and saved LAN permissions: native hit testing."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
ui, header, main=((root/f).read_text(encoding="utf-8") for f in ("ui.c","ui.h","main.c"))

def cut(text,a,b):
    at=text.index(a)
    return text[at:text.index(b,at)]

def line(text,prefix):
    return next(s for s in text.splitlines() if s.startswith(prefix))

def function(text,prefix):
    at=text.index(prefix)
    return text[at:text.index("\n}",at)+3]

layout=cut(ui,"static const Rect internet_run","enum { SETTINGS_DOC_TOP=")
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "appearance_theme.h"
#include "input_preferences.h"
#include "speedtest.h"
typedef struct { int x,y,w,h; } Rect;
#include "workspace_width.h"
typedef struct { int settings_page; size_t settings_selected,lan_rule_group; bool lan_private_ips,lan_rule_addresses; } UiView;
enum { UI_BACK=-8,UI_NONE=-4,ROWS_SHOWN=4,UI_LAN_PERMISSIONS_IP=-213,UI_LAN_SHOW_IP=-113 };
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static size_t permits;
static bool connected;
static unsigned solid_style=MATERIAL_AERO;
#include "experimental_display.h"
static CcExperimentalPrefs experimental_prefs;
static size_t controls_move(size_t current,int dx,int dy){assert(!"unexpected controller settings branch");return current;}
static SpeedView speed;
size_t lan_permission_groups(void){return permits;}
size_t lan_permission_group_size(size_t group){return group?0:2;}
bool speed_has_network(void){return connected;}
const SpeedView *speed_view(void){return &speed;}
static bool disjoint(Rect a,Rect b){return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;}
static void view_area(Rect a){assert(a.x>=166&&a.y>=136&&a.x+a.w<=854&&a.y+a.h<=480);}
""" + "\n".join(
    [line(header,"enum { UI_INPUT_SETTINGS_PAGE"),line(header,"enum { UI_LANGUAGE_PAGE"),line(header,"enum { UI_SUPPORT_PAGE"), "enum {UI_DEBUG_SETTINGS_TILE=11,UI_SETUP_SETTINGS_TILE=12};",line(header,"enum { UI_UPDATE_PAGE"),line(header,"enum { UI_NOTCH_PREVIEW_PAGE"),line(header,"enum { UI_EXPERIMENTAL_PAGE"),line(header,"enum { UI_DIAGNOSTICS_PAGE"),
     line(ui,"static const Rect proto_settings_back"),line(ui,"static const unsigned proto_settings_order"),
     cut(ui,"enum { CACHE_DOC_H=", "static const Rect cache_detail_action"),layout,function(ui,"static size_t visible_start"),function(ui,"static size_t privacy_first"),
     function(ui,"static size_t privacy_count"),function(ui,"static int connection_settings_touch"),function(ui,"static bool asym_appearance_focusable"),function(ui,"size_t ui_settings_move")]
) + r"""
static int tap(UiView *view,Rect r){return connection_settings_touch(view,r.x+r.w/2,r.y+r.h/2);}
int main(void){
    UiView view={.settings_page=5};
    view_area(connection_status);
    for(unsigned i=0;i<CONNECTION_OPTIONS;++i){
        connection_doc_pos=settings_document_reveal(connection_doc_pos,connection_options[i],CONNECTION_DOC_TOP,CONNECTION_DOC_H,CONNECTION_DOC_RANGE);
        Rect visible=settings_document_row(connection_options[i],connection_doc_pos);
        view_area(visible);assert(visible.y>=CONNECTION_DOC_TOP&&visible.y+visible.h<=CONNECTION_DOC_TOP+CONNECTION_DOC_H);
        assert(tap(&view,visible)==(int)i);
        Rect wide=pane_rect(true,visible);
        assert(connection_settings_touch(&view,pane_unx(true,wide.x+wide.w/2),wide.y+wide.h/2)==(int)i);
        assert(disjoint(visible,connection_status) && disjoint(visible,proto_settings_back));
        for(unsigned prev=0;prev<i;++prev)assert(disjoint(connection_options[i],connection_options[prev]));
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
            assert(ui_settings_move(5,i,dx,dy)<CONNECTION_OPTIONS);
    }
    /* Section headings and their separators have no invisible controls,
       even when the scroll owner has moved the document. */
    for(connection_doc_pos=0;connection_doc_pos<=CONNECTION_DOC_RANGE;++connection_doc_pos)
        for(unsigned h=0;h<sizeof(connection_headings)/sizeof(*connection_headings);++h){
            int y=connection_headings[h]+7-connection_doc_pos;
            if(y>=CONNECTION_DOC_TOP && y<CONNECTION_DOC_TOP+CONNECTION_DOC_H)
                assert(connection_settings_touch(&view,240,y)==UI_NONE);
        }
    assert(ui_settings_move(5,0,1,0)==0 && ui_settings_move(5,2,-1,0)==2);
    assert(ui_settings_move(5,1,1,0)==1 && ui_settings_move(5,3,-1,0)==3);
    assert(ui_settings_move(5,0,0,1)==1 && ui_settings_move(5,1,0,1)==2 && ui_settings_move(5,4,0,-1)==3);
    assert(ui_settings_move(5,2,0,1)==3 && ui_settings_move(5,3,0,-1)==2);
    assert(tap(&view,proto_settings_back)==UI_BACK && tap(&view,connection_status)==UI_NONE);
    assert(tap(&view,connection_ip)==UI_LAN_SHOW_IP);
    view.lan_private_ips=true;assert(tap(&view,connection_ip)==UI_NONE);view.lan_private_ips=false;

    view.settings_page=12;
    view_area(internet_run);view_area(internet_ip);
    for(unsigned i=0;i<3;++i){
        Rect a=internet_metric(i);view_area(a);
        assert(disjoint(a,internet_run) && disjoint(a,internet_ip));
        for(unsigned prev=0;prev<i;++prev)assert(disjoint(a,internet_metric(prev)));
    }
    assert(tap(&view,proto_settings_back)==UI_BACK && tap(&view,internet_run)==0);
    assert(tap(&view,internet_ip)==UI_NONE);
    connected=true;
    assert(tap(&view,internet_ip)==UI_LAN_SHOW_IP);
    view.lan_private_ips=true;assert(tap(&view,internet_ip)==UI_NONE);view.lan_private_ips=false;
    for(int phase=SPEED_LATENCY;phase<=SPEED_UPLOAD;++phase){
        speed.stage=(SpeedStage)phase;
        assert(connection_speed_testing() && tap(&view,internet_run)==0);
        assert(tap(&view,internet_ip)==UI_LAN_SHOW_IP);
    }
    speed.stage=SPEED_ERROR;assert(!connection_speed_testing() && tap(&view,internet_ip)==UI_LAN_SHOW_IP);

    view.settings_page=13;
    view_area(privacy_policy);assert(tap(&view,privacy_row(0))==UI_NONE);
    view_area(privacy_ip);assert(disjoint(privacy_ip,proto_settings_back));
    assert(tap(&view,privacy_ip)==UI_NONE);
    for(unsigned i=0;i<PRIVACY_ROWS;++i) {
        Rect row=privacy_row(i);view_area(row);assert(disjoint(row,privacy_policy));
        for(unsigned prev=0;prev<i;++prev)assert(disjoint(row,privacy_row(prev)));
    }
    permits=2;
    assert(tap(&view,privacy_row(0))==0 && tap(&view,privacy_row(1))==1 && tap(&view,privacy_row(2))==UI_NONE);
    permits=16;view.settings_selected=11;
    assert(privacy_first(view.settings_selected,permits)==8);
    assert(tap(&view,privacy_row(0))==8 && tap(&view,privacy_row(3))==11);
    view.settings_selected=99;
    assert(tap(&view,privacy_row(0))==12 && tap(&view,privacy_row(3))==15);
    assert(tap(&view,privacy_ip)==UI_LAN_PERMISSIONS_IP);
    view.lan_private_ips=true;assert(tap(&view,privacy_ip)==UI_NONE);
    view.lan_rule_addresses=true;view.settings_selected=0;
    assert(privacy_count(&view)==2 && tap(&view,privacy_row(0))==0 &&
        tap(&view,privacy_row(1))==1 && tap(&view,privacy_row(2))==UI_NONE);
    assert(tap(&view,proto_settings_back)==UI_BACK);
    return 0;
}
"""
assert "view->link_count" in cut(ui,"static void draw_connections_settings","static void draw_privacy_settings")
assert "!view->lan_private_ips && view->lan_show_ip" in cut(ui,"static void draw_connections_settings","static void draw_speed_settings")
assert "if(previous==12)speed_cancel();" in main
connections_ui=function(ui,"static void draw_connections_settings")
assert connections_ui.count("card(")==1 and "settings_panel_heading(" in connections_ui
assert "settings_panel_tile(" in connections_ui and "shared_setting_tile(" not in connections_ui
assert connections_ui.count("sc_open(SC_CONNECTION_SETTINGS")==1
speed_ui=function(ui,"static void draw_speed_settings")
assert speed_ui.count("card(")==1 and "settings_panel_heading(" in speed_ui and "settings_panel_row(" in speed_ui
assert "speed_history_sample()" in speed_ui and "speed_history_position()" not in speed_ui
assert "internet_prev" not in ui and "internet_next" not in ui and "speed_move_history(" not in main
assert "previous==12 || previous==13 ? 5 : 0" in main
assert "if (elements && !connection_back" in main
with tempfile.TemporaryDirectory() as d:
    folder=Path(d)
    sc_fn=next(l for l in (root/'scroll_viewport.inc').read_text(encoding='utf8').splitlines() if l.startswith('static size_t sc_index('))
    src=source.replace('#include <stddef.h>','#include <stddef.h>\nstatic int sc_hit; static size_t sc_hit_first;\n'+sc_fn)
    (folder/"check.c").write_text(src,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else [
        "cc","-std=c11","-I",str(root),"check.c","-o",exe]
    subprocess.run(cmd,cwd=folder,check=True)
    subprocess.run([str(folder/exe)],cwd=folder,check=True)
print("Wii U connection settings: 480p geometry, all five touch/arrow targets, speed states/IP privacy and 0–16 device permissions passed.")

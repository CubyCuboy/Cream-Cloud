"""Drive real Settings preview handlers: choose, navigate, back, apply and restore."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
ui, header, main = ((root / f).read_text(encoding="utf-8") for f in ("ui.c", "ui.h", "main.c"))

def between(text, a, b):
    start = text.index(a)
    return text[start:text.index(b, start)]

declarations = "\n".join(
    s for s in header.splitlines()
    if s.startswith(("enum { SAVE_GRID_COLUMNS", "enum { UI_SAVE_LAYOUT_PAGE", "enum { UI_SAVE_LAYOUT_CAROUSEL"))
)
settings_entry = between(main,
    "                } else if(view.settings_page==1 && index==APPEARANCE_SAVE_GRID) {",
    "                } else if (view.settings_page==1 && ui_appearance_locked_hint(index)) {").split("{", 1)[1]
settings_events = between(main,
    "        if(view.settings_open && view.settings_page==UI_SAVE_LAYOUT_PAGE && !view.cache_page &&",
    "        if(view.settings_open && view.settings_page==UI_UPDATE_PAGE && !view.queue_open &&")
assert "return saved_layout_hit(view->saved_preview_grid,view->saved_preview_cursor,x,y);" in ui
assert "if(page==UI_SAVE_LAYOUT_PAGE){draw_saved_layout(view);return;}" in ui
transition=next(line for line in ui.splitlines() if "unsigned kind=" in line and "saved_preview_change?7:" in line)
assert "saved_preview_change?7:" in transition
assert "transition_local==7){Rect r=saved_display(saved_layout_frame)" in ui
assert "view.settings_open && view.settings_page==UI_SAVE_LAYOUT_PAGE && !view.queue_open &&" in main
preview_render = between(ui, "static void draw_saved_layout(", "enum { UPDATE_NOTES_WIDTH")
assert "draw_saved_shelf_card(sc_box(saved_layout_card(i,grid))" in preview_render and "draw_saved_shelf_heading(view,true)" in preview_render
assert "if(applied) action_icon" in preview_render
assert "sc_open(SC_SAVE_PREVIEW" in preview_render and "sc_close();" in preview_render
assert "draw_saved_shelf_filters(view,true)" not in preview_render
assert "if(preview)return;" in ui
assert tx("12 juegos · 2 filas de 6") in preview_render and "draw_pad_button" in preview_render
assert all(api not in preview_render for api in ("saves_game(", "audio_picker", "stat(", "fopen("))

source = r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "appearance_theme.h"
typedef struct { int x,y,w,h; } Rect;
#include "workspace_width.h"
typedef struct {
    bool settings_open, queue_open, saved_preview_grid;
    unsigned settings_page, cache_page;
    size_t settings_selected, saved_preview_cursor;
    char settings_notice[120];
} UiView;
enum { UI_NONE=-1, UI_BACK=-2, UI_PREVIOUS=-3, UI_NEXT=-4, UI_QUEUE=-5 };
enum { VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_L=4,VPAD_BUTTON_R=8,
       VPAD_BUTTON_UP=16,VPAD_BUTTON_DOWN=32,VPAD_BUTTON_LEFT=64,VPAD_BUTTON_RIGHT=128,VPAD_BUTTON_ZR=256 };
enum { SOUND_OPEN,SOUND_BACK,SOUND_ACCEPT,SOUND_KEY,SOUND_MOVE };
static void audio_play(int sound) {(void)sound;}
static unsigned writes, appearance_rev;
static bool save_grid_mode,compact_drawer;
static bool write_appearance(const char *mount) {
    if(!mount)return false;
    ++writes;
    FILE *f=tmpfile();assert(f);
    assert(appearance_write(f,(AppearancePrefs){.theme=2,.solid=true,.dark=true,.save_grid=save_grid_mode}));
    rewind(f);const AppearancePrefs prefs=appearance_read(f);fclose(f);
    assert(prefs.save_grid==save_grid_mode && prefs.theme==2 && prefs.solid && prefs.dark);
    return true;
}
static const char *WHBGetSdCardMountPath(void){return "<test>";}
static size_t sc_index(size_t nominal){return nominal;}
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
""" + declarations + "\n" + "\n".join(
    s for s in ui.splitlines() if s.startswith(("static const Rect saved_layout_", "static const Rect proto_settings_back="))
) + "\n" + between(ui, "enum { PROTO_SAVE_SLOTS=", "static bool proto_saves_layout(") + between(
    ui, "bool ui_saved_grid_preference(void)", "bool ui_toggle_notch_setting("
) + """
static UiView model={.settings_open=true,.settings_page=1,.settings_selected=APPEARANCE_SAVE_GRID};
static void open_from_appearance(void) {
    UiView view=model;
    if(view.settings_open && view.settings_page==1 && view.settings_selected==APPEARANCE_SAVE_GRID) {
""" + settings_entry + """}
    model=view;
}
static bool event(int hit,unsigned buttons,bool sd) {
    UiView view=model;bool dirty=false;
""" + settings_events + """
    model=view;return dirty;
}
""" + r"""
static int tap(Rect r){
    return saved_layout_hit(model.saved_preview_grid,model.saved_preview_cursor,r.x+r.w/2,r.y+r.h/2);
}
static bool disjoint(Rect a,Rect b){return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;}
static void geometry(bool grid,unsigned count){
    assert(saved_layout_slots(grid)==count);
    for(unsigned i=0;i<count;++i) {
        const Rect r=saved_layout_card(i,grid);
        Rect real=saved_library_card(i,grid);assert(r.x==real.x && r.y==real.y && r.w==real.w && r.h==real.h);
        assert(r.x>=(compact_drawer?48:168) && r.x+r.w<=844 && r.y>=140 && r.y+r.h<=391);
        for(unsigned j=0;j<i;++j)assert(disjoint(r,saved_layout_card(j,grid)));
    }
}
int main(void) {
    assert(saved_layout_carousel.w>=200&&saved_layout_grid.w>=200&&saved_layout_carousel.h>=48&&saved_layout_grid.h>=48);
    assert(disjoint(saved_layout_carousel,saved_layout_grid));
    geometry(false,4);geometry(true,12);compact_drawer=true;geometry(false,4);geometry(true,12);compact_drawer=false;
    open_from_appearance();assert(model.settings_page==UI_SAVE_LAYOUT_PAGE && model.saved_preview_cursor==0);
    assert(!model.saved_preview_grid && !writes && tap(saved_layout_prev)==UI_NONE);
    assert(event(UI_NONE,VPAD_BUTTON_RIGHT,true) && model.saved_preview_cursor==1);
    assert(event(tap(saved_layout_next),0,true) && model.saved_preview_cursor==2);
    assert(tap(saved_layout_card(0,false))==1 && tap(saved_layout_card(3,false))==4);
    assert(event(tap(saved_layout_grid),0,true) && model.saved_preview_grid && !save_grid_mode);
    assert(event(UI_NONE,VPAD_BUTTON_DOWN,true) && model.saved_preview_cursor==3);
    assert(event(UI_NONE,VPAD_BUTTON_UP,true) && model.saved_preview_cursor==2);
    assert(event(tap(saved_layout_next),0,true) && model.saved_preview_cursor==14);
    assert(tap(saved_layout_card(5,true))==11 && tap(saved_layout_card(11,true))==17);
    assert(tap(saved_layout_next)==UI_NONE);
    assert(event(tap(saved_layout_card(11,true)),0,true) && model.saved_preview_cursor==17);
    assert(!writes && !appearance_rev);
    assert(event(tap(proto_settings_back),0,true) && model.settings_page==1 && !save_grid_mode);
    open_from_appearance();assert(model.saved_preview_cursor==0 && !model.saved_preview_grid);
    assert(event(UI_NONE,VPAD_BUTTON_R,true) && model.saved_preview_grid && !save_grid_mode);
    model.queue_open=true;assert(!event(UI_NONE,VPAD_BUTTON_A,true));model.queue_open=false;
    assert(event(tap(saved_layout_apply),0,true) && save_grid_mode && writes==1 && appearance_rev==1);
    assert(event(UI_NONE,VPAD_BUTTON_B,true) && model.settings_page==1);
    open_from_appearance();assert(model.saved_preview_grid && model.saved_preview_cursor==0);
    assert(event(UI_NONE,VPAD_BUTTON_L,true) && !model.saved_preview_grid && save_grid_mode);
    assert(event(UI_NONE,VPAD_BUTTON_A,false) && !save_grid_mode && writes==1 && appearance_rev==2);
    assert(strstr(model.settings_notice,"solo por esta"));
    return 0;
}
"""

with tempfile.TemporaryDirectory() as d:
    path = Path(d)
    (path / "check.c").write_text(spanish_c(source), encoding="utf-8")
    exe = "check.exe" if os.name == "nt" else "check"
    if shutil.which("cl"):
        cmd = ["cl", "/nologo", "/std:c11", "/utf-8", "/I" + str(root), "check.c"]
    else:
        cmd = ["cc", "-std=c11", "-I", str(root), "check.c", "-o", exe]
    subprocess.run(cmd, cwd=path, check=True)
    subprocess.run([str(path / exe)], cwd=path, check=True)
print("Apariencia > Vista de Guardados: both demos, D-pad/L/R/taps, paging, cancel and persistence passed.")

"""Guardados Wii U: both layout modes, pagination, touch geometry and restart preference."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
header=(root/"ui.h").read_text(encoding="utf-8")

def cut(text,start,end):
    i=text.index(start)
    return text[i:text.index(end,i)]

def function(text,start):
    i=text.index(start)
    end=text.index("\n}",i)+2
    return text[i:end]+"\n"

# Run the same viewport registration used by the real draw pass in all four modes.
register=cut(ui[ui.index("static void draw_proto_saves(const UiView *view)\n{"):],
             "first=sc_open(SC_SAVES,", ";").split("first=",1)[1]
assert "previous%SAVE_GRID_ROWS==0" in main and "sw.dy,6u*sw.steps" not in main
assert "save_grid_mode=appearance.save_grid" in ui
assert ".save_grid=save_grid_mode" in ui
assert "if(contains(appearance_save_grid,x,y))return APPEARANCE_SAVE_GRID" in ui
assert "if(proto_saves_layout(view))return saved_library_hit(view,saves_game_count(),x,y)" in ui
assert "view.game_selected=ui_save_grid_move(previous,count,dx,dy);" in main
assert "const size_t next=ui_save_grid_page(*cursor,entries,hit==UI_PREVIOUS?-1:1)" in main
assert "draw_saved_shelf_card(box,grid,game,focused,game&&saves_game_favorite(index)" in cut(ui,"static void draw_proto_saves(","static void draw_saves(")
assert "if(favorite)draw_favorite_star" in cut(ui,"static void draw_saved_shelf_card(Rect box","static void draw_proto_saves(")
assert "else if (!view.save_detail && entries && (hit >= 0 || (buttons & VPAD_BUTTON_A)))" in main

decl=r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "appearance_theme.h"
typedef struct { int x,y,w,h; } Rect;
typedef struct { size_t game_selected; bool grid; char query[41]; } UiView;
enum {WIDTH=854,HEIGHT=480};
static void audio_scroll_step(bool horizontal,int direction){(void)horizontal;(void)direction;}
#include "scroll_viewport.inc"
#include "workspace_width.h"
static int sc_scope(const UiView *v){(void)v;return SC_SAVES;}
static int sc_context(const UiView *v){return v->grid?1:0;}
enum { UI_NONE=-1,UI_FIND_GAME=-2,UI_SAVE_FAVORITES=-3,UI_PREVIOUS=-4,UI_NEXT=-5,UI_SAVE_ACCOUNTS_TAB=-6,UI_SAVE_LOCATION_FILTER=-7,UI_SAVE_DATE_FILTER=-8,UI_BACK=-9 };
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static bool compact_drawer;
static bool ui_saved_grid_active(const UiView *view){return view->grid;}
"""
grid_enum = next(s for s in header.splitlines() if s.startswith("enum { SAVE_GRID_COLUMNS="))
helpers = cut(ui,"enum { PROTO_SAVE_SLOTS=", "size_t ui_saved_preview_move(") + cut(ui,"static bool saved_grid_has_page(", "static void draw_proto_shell(")
helpers+="\nstatic size_t register_shelf(const UiView *view,size_t count){bool grid=view->grid;return "+register+";}\n"
test=r"""
static AppearancePrefs read(const char *text) {
    FILE *io=tmpfile();
    assert(io&&fputs(text,io)>=0);rewind(io);
    AppearancePrefs prefs=appearance_read(io);fclose(io);
    return prefs;
}
static bool clear(Rect a,Rect b){return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;}
static int tap(const UiView *view,size_t count,Rect r){return saved_library_hit(view,count,r.x+r.w/2,r.y+r.h/2);}
int main(void) {
    const AppearancePrefs older=read("3 1 77 1\n");
    assert(older.theme==3 && older.notch==77 && older.dark && older.solid && !older.save_grid);
    assert(!read("2 0 1 0 2\n").save_grid);
    assert(!read("7 0 5 1 invalid\n").save_grid);
    for(unsigned mode=0;mode<2;++mode){
        FILE *io=tmpfile();const AppearancePrefs desired={.theme=2,.notch=14,.solid=true,.dark=true,.save_grid=mode!=0};
        assert(io && appearance_write(io,desired));rewind(io);
        const AppearancePrefs actual=appearance_read(io);fclose(io);
        assert(actual.save_grid==desired.save_grid && actual.solid && actual.dark && actual.theme==2 && actual.notch==14);
    }
    assert(SAVE_GRID_SLOTS==12 && SAVE_GRID_COLUMNS==6 && SAVE_GRID_ROWS==2);
    for(unsigned layout=0;layout<2;++layout){
        compact_drawer=layout!=0;UiView filtered={.query="zelda"};
        Rect clear_filter=saved_display(proto_search_clear_back);assert(tap(&filtered,29,clear_filter)==UI_BACK);
        filtered.query[0]=0;assert(tap(&filtered,29,clear_filter)!=UI_BACK);
    }
    for(unsigned layout=0;layout<2;++layout){
        compact_drawer=layout!=0;
        Rect count=saved_count_box(),loc=saved_display(proto_save_location),next=saved_display(proto_save_next);
        assert(count.x-loc.x-loc.w>=18&&next.x-count.x-count.w>=18);
        assert(count.y>=399+10);
        for(unsigned i=0;i<SAVE_GRID_SLOTS;++i)assert(clear(count,saved_library_card(i,true)));
    }
    compact_drawer=false;
    for(unsigned i=0;i<SAVE_GRID_SLOTS;++i){
        Rect card=save_grid_card(i);
        assert(card.x>=169 && card.x+card.w<=839 && card.y>=140 && card.y+card.h<402);
        for(unsigned j=0;j<i;++j)assert(clear(card,save_grid_card(j)));
        assert(clear(card,proto_save_search) && clear(card,proto_save_favs) &&
               clear(card,proto_save_accounts) && clear(card,proto_save_prev) && clear(card,proto_save_next));
    }
    for(size_t count=0;count<144;++count)
        for(size_t i=0;i<count+3;++i) {
            const size_t first=save_grid_first(i,count);
            assert(!count || first<count);
            assert(first%12==0);
            if(i<count)assert(i>=first && i<first+12);
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
                assert(!count || ui_save_grid_move(i,count,dx,dy)<count);
            assert(!count || ui_save_grid_page(i,count,1)<count);
            assert(!count || ui_save_grid_page(i,count,-1)<count);
        }
    assert(ui_save_grid_move(4,30,0,1)==5 && ui_save_grid_move(5,30,0,-1)==4);
    assert(ui_save_grid_move(5,30,0,1)==5 && ui_save_grid_move(4,30,0,-1)==4);
    assert(ui_save_grid_move(11,30,1,0)==13 && ui_save_grid_move(13,30,-1,0)==11);
    assert(ui_save_grid_move(10,30,1,0)==12 && ui_save_grid_move(12,30,-1,0)==10);
    assert(ui_save_grid_move(11,13,1,0)==12); /* no second card in final column */
    assert(ui_save_grid_move(12,13,0,1)==12 && ui_save_grid_move(12,13,1,0)==12);
    for(unsigned i=0;i<12;++i) {
        Rect b=save_grid_card(i);
        assert(b.x==169+112*(int)(i/2)&&b.y==140+126*(int)(i%2));
    }
    assert(ui_save_grid_page(3,29,1)==15 && ui_save_grid_page(15,29,-1)==3);
    assert(ui_save_grid_page(10,17,1)==16 && ui_save_grid_page(5,12,1)==5);
    UiView v={.game_selected=13,.grid=true};
    for(unsigned i=0;i<12;++i)assert(tap(&v,34,save_grid_card(i))==12+i);
    assert(tap(&v,15,save_grid_card(10))==14&&tap(&v,15,save_grid_card(11))==UI_NONE);
    assert(tap(&v,24,proto_save_prev)==UI_PREVIOUS&&tap(&v,24,proto_save_next)==UI_NONE);
    assert(tap(&v,0,save_grid_card(0))==UI_NONE && tap(&v,0,proto_save_favs)==UI_SAVE_FAVORITES);
    v.game_selected=4;v.grid=false;
    assert(tap(&v,12,proto_save_card(0))==3&&tap(&v,12,proto_save_card(3))==6);
    assert(tap(&v,12,proto_save_prev)==UI_PREVIOUS&&tap(&v,12,proto_save_next)==UI_NEXT);
    v=(UiView){.grid=true,.game_selected=1}; Rect shelf={169,140,669,251};
    for(int device=1;device<=2;++device) {
        sc_reset();sc_open(SC_SAVES,shelf,112,2,6,1,29,0);sc_close();
        assert(ui_scroll_begin(&v,device,380,180,0));assert(!ui_scroll_drag(device,380,144,30)); /* vertical */
        assert(sc_pos()==0);assert(!ui_scroll_release(device,100,false));
        assert(ui_scroll_begin(&v,device,380,180,110));assert(ui_scroll_drag(device,242,182,220));
        assert(ui_scroll_release(device,230,true));assert(sc_pos()==138);
        const size_t f=sc_open(SC_SAVES,shelf,112,2,6,1,29,0);
        assert(f==2 && sc_extra==2 && sc_clip.x==169);
        Rect upper=sc_box(save_grid_card(0)),lower=sc_box(save_grid_card(1));
        assert(upper.x==169-26 && lower.x==upper.x && lower.y==266 && upper.y==140);
        assert(!sc_point(168,150) && !sc_point(838,150));sc_close();sc_output_px=sc_pos();
        for(int row=0;row<2;++row) {
            int x=171,y=179+126*row;
            assert(sc_map(&v,&x,&y));assert(saved_library_hit(&v,29,x,y)==2+row);sc_hit=0;
            x=827;y=182+126*row; /* partially visible 7th column */
            assert(sc_map(&v,&x,&y));assert(saved_library_hit(&v,29,x,y)==14+row);sc_hit=0;
        }
        size_t selected=1;
        assert(ui_scroll_saved_page(&selected,29,1) && selected%2==1 && sc_pos()==810);
        assert(ui_scroll_saved_page(&selected,29,1) && sc_pos()==1008 && selected<29);
        assert(!saved_grid_has_page(selected,29,1) && saved_grid_has_page(selected,29,-1));
        sc_output_px=sc_pos();int x=169+5*112+4,y=270;assert(sc_map(&v,&x,&y));assert(saved_library_hit(&v,29,x,y)==UI_NONE);sc_hit=0;
        assert(ui_scroll_saved_page(&selected,29,-1) && sc_pos()==336);
    }
    sc_reset();sc_open(SC_SAVES,shelf,112,2,6,1,13,save_grid_view_first(12,13));sc_close();
    assert(ui_scroll_begin(&v,1,370,170,1000) && sc_pos()==112); /* no jumping on partial last page */
    for(int drawer=0;drawer<=1;++drawer)for(int grid=0;grid<=1;++grid){
        sc_reset();compact_drawer=drawer;v=(UiView){.grid=grid};register_shelf(&v,29);sc_close();
        const ScZone z=sc_z[SC_SAVES];const int slots=grid?12:4, pitch=grid?(drawer?132:112):(drawer?199:169);
        const int x=drawer?48:169,w=drawer?796:669;
        assert(z.r.x==x && z.r.y==140 && z.r.w==w && z.r.h==251 && z.pitch==pitch && z.horiz);
        assert(z.per==(grid?2:1) && z.visible==(grid?6:4));
        for(int i=0;i<slots;++i){
            Rect r=saved_library_card(i,grid);
            assert(r.x==x+(i/z.per)*pitch && r.y==140+(grid?126*(i%2):0));
            assert(r.w==(drawer?pitch-7:(grid?104:162)) && r.h==(grid?118:251));
            assert(r.x+r.w<=x+w && tap(&v,29,r)==i);
            for(int j=0;j<i;++j)assert(clear(r,saved_library_card(j,grid)));
        }
        if(grid){
            assert(ui_scroll_begin(&v,1,x+54,180,100));ui_scroll_release(1,130,true);
            size_t selected=0;assert(ui_scroll_saved_page(&selected,29,1) && sc_pos()==pitch*6);
            register_shelf(&v,29);assert(sc_clip.x==x && sc_clip.w==w);sc_close();
            assert(ui_scroll_saved_page(&selected,29,-1) && sc_pos()==0);
        }
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    path=Path(d);(path/"check.c").write_text(decl+grid_enum+"\n"+helpers+test,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I",str(root),"check.c","-o",exe]
    subprocess.run(cmd,cwd=path,check=True)
    subprocess.run([str(path/exe)],cwd=path,check=True)
print("Guardados: 12 non-overlapping cards, touch pagination, clamped D-pad and compatible grid preference passed.")

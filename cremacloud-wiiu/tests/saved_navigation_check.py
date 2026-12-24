"""Guardados/Cuentas navigation matches physical directional hints and touch hitboxes."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
def function(prefix):
    start=ui.index(prefix)
    return ui[start:ui.index('\n}',start)+2]
accounts=ui[ui.index('static void draw_save_accounts('):ui.index('static void draw_save_game_title(')]
saves=ui[ui.index('static void draw_proto_saves('):ui.index('static void draw_saves(')]
account_hit=ui[ui.index('        if (view->save_accounts) {',ui.index('int ui_touch(')):
               ui.index('        if (view->account_games) {',ui.index('int ui_touch('))]
assert 'proto_account_cloud' not in ui
assert '"Nube"' not in accounts and 'return UI_CLOUD' not in account_hit
assert 'direction_button(proto_save_prev,false)' in accounts
assert 'direction_button(proto_save_next,true)' in accounts
assert 'direction_button(saved_display(proto_save_prev),false)' in saves
assert 'direction_button(saved_display(proto_save_next),true)' in saves
assert 'contains(saved_display(proto_save_prev),x,y)' in ui
assert 'contains(saved_display(proto_save_next),x,y)' in ui
assert 'contains(proto_save_prev,x,y)' in account_hit and 'contains(proto_save_next,x,y)' in account_hit
assert 'contains(proto_save_accounts,x,y))return UI_SAVE_GAMES_TAB' in account_hit
assert 'UI_PREVIOUS || (buttons & VPAD_BUTTON_LEFT)' in main
assert 'UI_NEXT || (buttons & VPAD_BUTTON_RIGHT)' in main
assert 'direction_button(pane_rect(compact_drawer,save_layer_previous),false)' in ui and 'direction_button(pane_rect(compact_drawer,save_layer_button),true)' in ui
assert 'save_game_shoulder(pane_rect(compact_drawer,save_panel_prev),false' in ui and 'save_game_shoulder(pane_rect(compact_drawer,save_panel_next),true' in ui
assert 'if ((hit == UI_PREVIOUS || (buttons & VPAD_BUTTON_L)) && next) --next;' in main
assert 'if ((hit == UI_NEXT || (buttons & VPAD_BUTTON_R)) && next + 1 < games) ++next;' in main
assert 'UI_ACCOUNT_ONLINE' in main and 'UI_DRIVE_UPLOAD' in main
def slice_ui(a,b):
    start=ui.index(a);return ui[start:ui.index(b,start)]
assert 'sc_open(SC_ROCKOLA,' in ui and 'Rect track={742,149,8,' not in ui
shelf=slice_ui('static Rect profile_shelf(', 'static size_t first_save_card(')
oldrects='\n'.join(l for l in ui.splitlines() if l.startswith(('static const Rect previous_button =','static const Rect next_button =','static const Rect transfer_button =')))
rockola_geometry=next(l for l in ui.splitlines() if l.startswith('static const Rect rockola_viewport='))
extras=r'''
#include "workspace_width.h"
#include "drawer_motion.h"
enum {UI_ROCKOLA_ROWS=5,CAROUSEL_Y=169,CAROUSEL_H=179,WIDTH=854,HEIGHT=480};
typedef struct{int list;}UiView;
static void audio_scroll_step(bool horizontal,int direction){(void)horizontal;(void)direction;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return v->list;}
static int sc_context(const UiView *v){return v->list;}
'''+rockola_geometry+r'''
static bool thumb(size_t count,size_t first){
    sc_open(SC_ROCKOLA,rockola_viewport,49,1,UI_ROCKOLA_ROWS,0,count,first);
    sc_close();if(!sc_scrollable(SC_ROCKOLA))return false;
    last=sc_rail_thumb(SC_ROCKOLA,false);return true;
}
'''+oldrects+function('static Rect save_card(size_t slot)')+shelf
source=r"""
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <stdio.h>
#include "input_preferences.h"
typedef struct{int x,y,w,h;} Rect;
#include "appearance_theme.h"
#include "material_clip.h"
static CcContentClip content_clip;static unsigned solid_style;
typedef struct{uint32_t surface,outline,legend;} PadColors;
static Rect last;
static int dx,dy,chevron_calls,button_calls;
static PadButton last_key;
static bool remote,chevron_forward;
static uint32_t border=2,beige=3,cream=4,ink=5,muted=6,accent=7;
static int pad_width(PadButton b){return b==PAD_L||b==PAD_R?28:22;}
static PadColors pad_colors(bool focused){(void)focused;return (PadColors){1,2,3};}
static bool visible_pad_button(PadButton b){return !remote||input_remote_has_button(b);}
static void glossy_button_state(Rect r,bool focused){(void)focused;last=r;}
static void card(Rect r,uint32_t edge,uint32_t fill){(void)edge;(void)fill;last=r;}
static void draw_pad_button(int x,int y,PadButton key,PadColors c){
    (void)c;dx=x;dy=y;last_key=key;++button_calls;
    assert(content_clip.count>0);
    int lo=x,hi=x+pad_width(key);
    assert(cc_content_span(&content_clip,y+11,&lo,&hi)&&lo==x&&hi==x+pad_width(key));
}
static void draw_touch_chevron(int x,int y,bool forward,uint32_t c){
    (void)c;dx=x;dy=y;chevron_forward=forward;++chevron_calls;
    assert(content_clip.count>0);
    int lo=x-1,hi=x+2;assert(cc_content_span(&content_clip,y,&lo,&hi)&&lo==x-1&&hi==x+2);
}
"""+function('static int material_radius(Rect r,unsigned material,bool control)\n{')+"\n"+function('static unsigned material_content_begin(')+"\n"+next(l for l in ui.splitlines() if l.startswith('static void material_content_end('))+"\n"+function('static void direction_button(')+"\n"+function('static void save_game_shoulder(')+extras+r"""
int main(void){
    assert(!thumb(0,0)&&!thumb(5,0)); /* no phantom rail when everything fits */
    assert(thumb(10,0)&&last.h==rockola_viewport.h/2&&last.y==rockola_viewport.y&&last.x==rockola_viewport.x+rockola_viewport.w+20);
    assert(thumb(10,5)&&last.y+last.h==rockola_viewport.y+rockola_viewport.h);
    assert(thumb(10,0));
    UiView v={SC_ROCKOLA};
    assert(ui_scroll_begin(&v,1,300,300,1));
    assert(ui_scroll_drag(1,300,180,35));
    assert(thumb(10,0)&&last.y==rockola_viewport.y+58);
    assert(ui_scroll_release(1,40,true));sc_reset();
    for(int mode=0;mode<2;mode++){
        Rect first=profile_shelf(mode,0),end=profile_shelf(mode,2);
        assert(first.x==(mode?48:94)&&end.x+end.w<=840);
        if(mode){
            /* Two physical pixels separate the wider grip from the first card.
             * Test the shared vertical band so the grip cannot steal a card tap. */
            DrawerMotion grip={0}; int y=first.y+first.h/2;
            assert(first.x==pane_x(true,168)&&first.x==DRAWER_GRIP_W+2);
            assert(drawer_down(&grip,1,DRAWER_GRIP_W-1,y,1)); grip.owner=0;
            assert(!drawer_down(&grip,1,DRAWER_GRIP_W,y,2));
            assert(!drawer_down(&grip,1,first.x,y,3));
        }
        assert(profile_shelf(mode,1).x>first.x+first.w);
        Rect l=profile_prev(mode),r=profile_next(mode);
        assert(l.x+l.w<r.x&&(!mode||l.y>first.y+first.h));
        assert(!mode||r.x+r.w<profile_actions(mode).x);
    }
    Rect r={169,402,43,31};
    direction_button(r,false);
    assert(last.x==169 && last.y==402 && last.w==43 && last.h==31);
    assert(last_key==PAD_LEFT && dx==179 && dy==406 && button_calls==1 && !chevron_calls);
    direction_button(r,true);
    assert(last_key==PAD_RIGHT && dx==179 && dy==406);
    remote=true;
    direction_button((Rect){513,139,38,34},false);
    assert(last_key==PAD_LEFT && dx==521 && dy==145 && !chevron_calls);
    save_game_shoulder((Rect){173,227,40,34},false,true);
    assert(chevron_calls==1 && !chevron_forward && dx==193 && dy==244);
    remote=false;
    save_game_shoulder((Rect){795,227,40,34},true,true);
    assert(last_key==PAD_R && dx==801 && dy==233);
    for(solid_style=0;solid_style<MATERIAL_COUNT;++solid_style){
        direction_button(r,true);assert(content_clip.count==0);
        save_game_shoulder((Rect){795,227,40,34},true,true);assert(content_clip.count==0);
        remote=true;save_game_shoulder((Rect){173,227,40,34},false,true);
        assert(content_clip.count==0&&dx==193&&dy==244);remote=false;
    }
    puts("Guardados and Cuentas: centered D-pad hints, unchanged touch zones, matching game-context shoulder mapping and no cloud shortcut hit.");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(source,encoding='utf-8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c','/Fe:'+exe] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

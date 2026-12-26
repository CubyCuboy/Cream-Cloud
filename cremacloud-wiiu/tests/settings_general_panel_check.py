"""Real root settings geometry + diagnostics selection, without touching real update data."""
from pathlib import Path
import os, shutil, tempfile, subprocess
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
header=(root/'ui.h').read_text('utf8')
scroll=(root/'scroll_viewport.inc').read_text('utf8')
def block(a,b):
    i=ui.index(a);return ui[i:ui.index(b,i+1)]
def line(s,key):return next(l for l in s.splitlines() if l.startswith(key))
root_draw=block('            const Rect panel=settings_root_viewport();','        } else if(page==1)')
assert root_draw.count('card(panel,border,cream)')==1
assert 'settings_panel_heading(' in root_draw and 'settings_panel_tile(' in root_draw
assert 'sc_open(SC_SETTINGS,panel,1,1,SETTINGS_DOC_H,0,SETTINGS_DOC_END' in root_draw
assert 'settings_scroll_axis' not in ui and '||k==SC_SETTINGS||k==SC_APPEARANCE' in scroll
assert 'case SC_SETTINGS:settings_visible_focus(v,(unsigned)sc_pos());break;' in ui
diag=block('static void draw_up_layer(', 'static void draw_restore_feedback(')
assert diag.count('card((Rect){24,20,806,439},accent,cream)')==1
assert diag.count('settings_panel_heading(')==3
assert 'settings_panel_row(r,theme,false,true)' in diag and 'setting_switch_keyed(' in diag
assert 'settings_panel_choice(r,theme,focus,false,true)' in diag
assert 'cloud_wrap(50,117,754,2,ink,cc_text(CC_TX_RECOVERY_DETAILS),5)' in diag
# Without a local verified backup, slot four now offers read-only remote history.
# It opens the previous-version chooser, not an immediate restore.
startup=(root/'update_startup_input.inc').read_text('utf8')
assert 'recover?CC_TX_RECOVERY_ACTION:legacy[0]?CC_TX_UP_ENABLE_BACKUP:CC_TX_RECOVERY_REMOTE' in diag
assert 'if(update_recovery_available()){view.update_layer=UPDATE_LAYER_RECOVERY;view.update_choice=2;}' in startup
assert 'else if(update_legacy_backup_name()[0]){ok=update_enable_legacy_backup();view.update_choice=0;}' in startup
assert 'else{view.update_previous_request=true;view.update_notice_started=false;view.update_layer=0;view.settings_notice[0]=0;ok=true;}' in startup
stub=r"""
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <assert.h>
#include "update.h"
#include "settings_spacing.h"
typedef struct{int x,y,w,h;} Rect;
typedef struct{unsigned settings_top;size_t settings_selected;}UiView;
static bool compact_drawer=false;
enum{UI_NONE=-1,UI_UP_ACTION0=-3101,UPDATE_LAYER_OFFER=1,UPDATE_LAYER_DIAGNOSTICS=2,UPDATE_LAYER_RECOVERY=3,UPDATE_LAYER_READY=4};
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static UpdateView u;static bool recover,legacy;
const UpdateView *update_view(void){return &u;}
const char *update_legacy_backup_name(void){return legacy?"Cream_Cloud.old":"";}
bool update_recovery_available(void){return recover;}
"""
helpers='\n'.join([line(header,'enum { UI_INPUT_SETTINGS_PAGE'),line(header,'enum { UI_LANGUAGE_PAGE'),line(header,'enum { UI_SUPPORT_PAGE'),'enum {UI_DEBUG_SETTINGS_TILE=11,UI_SETUP_SETTINGS_TILE=12};',line(header,'enum { UI_UPDATE_PAGE'),line(header,'enum { UI_DIAGNOSTICS_PAGE'),line(header,'enum { UI_EXPERIMENTAL_PAGE'),
    line(ui,'static const Rect settings_help'),line(ui,'static Rect settings_document_row'),block('enum { SETTINGS_DOC_TOP=','int ui_update_primary('),
    block('static const unsigned proto_settings_order','static Rect controller_tile'),
    block('static Rect up_action_rect(', 'static const Rect drop_no_box=')])
test=r"""
static bool overlap(Rect a,Rect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
int main(void){
 const unsigned expected[]={0,6,2,UI_INPUT_SETTINGS_TILE,3,1,4,UI_UPDATE_SETTINGS_TILE,UI_LANGUAGE_SETTINGS_TILE,5,UI_DEBUG_SETTINGS_TILE,UI_SETUP_SETTINGS_TILE,UI_EXPERIMENTAL_TILE,UI_DIAGNOSTICS_SETTINGS_TILE};
 for(unsigned mode=0;mode<2;mode++){
    compact_drawer=mode;
    Rect p=settings_root_viewport();
    unsigned found=0;
    for(unsigned i=0;i<sizeof(expected)/sizeof(*expected);i++){
        Rect r=proto_settings_tile(i);
        assert(proto_settings_order[i]==expected[i]&&r.x>=p.x+12&&r.x+r.w<=p.x+p.w-12&&r.h>=48);
        assert(r.y>=SETTINGS_DOC_TOP&&r.y+r.h<=SETTINGS_DOC_TOP+SETTINGS_DOC_END);
        found|=1u<<expected[i];
        for(unsigned j=0;j<i;j++)assert(!overlap(r,proto_settings_tile(j)));
        for(unsigned h=0;h<4;h++){
            Rect title={p.x+12,SETTINGS_DOC_TOP+SETTINGS_PAD+(int)h*SETTINGS_GROUP_H,p.w-24,SETTINGS_GROUP_HEAD};
            assert(!overlap(r,title));
        }
        UiView v={.settings_selected=expected[i],.settings_top=0};
        unsigned pos=settings_top(&v);
        assert(pos<=SETTINGS_DOC_RANGE&&settings_tile_visible(i,pos));
        assert(settings_root_hit(r.x+r.w/2,r.y-(int)pos+r.h/2,pos)==(int)expected[i]);
        /* A hidden part cannot trigger even if an unscrolled row would land there. */
        assert(settings_root_hit(r.x+r.w/2,p.y+p.h,pos)==UI_NONE);
    }
    assert(found==(((1u<<13)-1u)-(1u<<10)|(1u<<UI_EXPERIMENTAL_TILE)|(1u<<UI_DIAGNOSTICS_SETTINGS_TILE))); /* movements not a root tile */
    for(unsigned action=0;action<13;++action)assert(ui_settings_root_action(action)==(action!=10));
    assert(ui_settings_root_action(UI_HELP_SETTINGS_TILE)&&ui_settings_root_action(UI_EXPERIMENTAL_TILE)&&ui_settings_root_action(UI_DIAGNOSTICS_SETTINGS_TILE)&&ui_settings_root_action(UI_SETUP_SETTINGS_TILE));
    assert(!overlap(settings_help,p)&&settings_help.x>=p.x&&settings_help.x+settings_help.w<=p.x+p.w);
    UiView faq={.settings_selected=UI_HELP_SETTINGS_TILE,.settings_top=23};
    assert(settings_top(&faq)==23);settings_visible_focus(&faq,90);
    assert(faq.settings_selected==UI_HELP_SETTINGS_TILE&&faq.settings_top==90);
    for(unsigned scroll=0;scroll<=SETTINGS_DOC_RANGE;scroll++)
        assert(settings_root_hit(settings_help.x+5,settings_help.y+5,scroll)==UI_HELP_SETTINGS_TILE);
    /* ID 12 must be accepted even with exactly 12 root tiles, rather than
       keeping the previously focused Debug action (ID 11). */
    UiView entry={.settings_selected=UI_DEBUG_SETTINGS_TILE};
    const unsigned slot=settings_slot(UI_SETUP_SETTINGS_TILE);
    Rect tile=proto_settings_tile(slot);unsigned pos=settings_top(&(UiView){.settings_selected=UI_SETUP_SETTINGS_TILE});
    int hit=settings_root_hit(tile.x+5,tile.y-(int)pos+5,pos);
    if(hit>=0&&ui_settings_root_action((size_t)hit))entry.settings_selected=(size_t)hit;
    assert(entry.settings_selected==UI_SETUP_SETTINGS_TILE);
    for(unsigned pos=0;pos<=SETTINGS_DOC_RANGE;pos++){
        for(unsigned i=0;i<sizeof(expected)/sizeof(*expected);i++){
            UiView v={.settings_selected=expected[i],.settings_top=pos};
            settings_visible_focus(&v,pos);
            unsigned after=settings_slot(v.settings_selected);
            assert(v.settings_top==pos&&settings_tile_visible(after,pos));
            Rect r=settings_document_row(proto_settings_tile(after),(int)pos);
            assert(settings_root_hit(r.x+r.w/2,r.y+r.h/2,pos)==(int)v.settings_selected);
        }
        for(unsigned h=0;h<4;h++){
            int y=SETTINGS_DOC_TOP+SETTINGS_PAD+(int)h*SETTINGS_GROUP_H-(int)pos+SETTINGS_GROUP_HEAD/2;
            if(y>=p.y&&y<p.y+p.h)assert(settings_root_hit(p.x+50,y,pos)==UI_NONE);
        }
    }
    assert(settings_root_hit(843,200,0)==UI_NONE); /* only shared rail owns its gutter */
 }
 for(int r=0;r<2;r++)for(int l=0;l<2;l++){
    recover=r;legacy=l;
    for(unsigned i=0;i<4;i++){
        Rect b=up_action_rect(UPDATE_LAYER_DIAGNOSTICS,i);
        assert(b.y>=366&&b.y+b.h<=451&&b.w>=300&&b.h>=40);
        assert(up_layer_hit(UPDATE_LAYER_DIAGNOSTICS,b.x+b.w/2,b.y+b.h/2)==UI_UP_ACTION0-(int)i);
        for(unsigned j=0;j<i;j++)assert(!overlap(b,up_action_rect(UPDATE_LAYER_DIAGNOSTICS,j)));
    }
    for(unsigned i=0;i<2;i++){Rect r=up_action_rect(UPDATE_LAYER_READY,i);assert(up_layer_hit(UPDATE_LAYER_READY,r.x+r.w/2,r.y+r.h/2)==UI_UP_ACTION0-(int)i);}
    assert(up_layer_hit(UPDATE_LAYER_DIAGNOSTICS,150,145)==UI_NONE);
    assert(up_layer_hit(UPDATE_LAYER_DIAGNOSTICS,150,274)==UI_NONE);
    for(unsigned i=0;i<4;i++){
        Rect b=up_action_rect(UPDATE_LAYER_RECOVERY,i);
        assert(b.y==332+(int)(i/2)*48);
        assert(up_layer_hit(UPDATE_LAYER_RECOVERY,b.x+8,b.y+8)==(i>=2?UI_UP_ACTION0-(int)i:UI_NONE));
    }
 }
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(stub+helpers+test,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('General settings: scroll actions plus the fixed FAQ entry, 4 sections, every pixel scroll position and focus/hit target in both navigation widths; diagnostics and sealed recovery confirmation passed.')
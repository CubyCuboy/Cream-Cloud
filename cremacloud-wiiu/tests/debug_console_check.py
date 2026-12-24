"""Test actual Debug hit geometry, navigation in both panes and private preview controls."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1];u=(r/'debug_ui.inc').read_text('utf8');m=(r/'debug_input.inc').read_text('utf8');rootui=(r/'ui.c').read_text('utf8')
assert u.count('sc_open(SC_DEBUG,')==1 and 'sc_box(debug_event_row(i))' in u
assert 'd->window.next' in u and 'd->window.next' in m
assert 'cc_debug_manual_offset(&v->debug' in rootui
assert 'cc_debug_freeze(d)' in m and 'cc_debug_export(i==DBG_UI_SD?1:i==DBG_UI_LAN?2:3)' in m
assert 'd->selected_event=i-DBG_UI_ROW<d->window.count?d->window.rows[i-DBG_UI_ROW]:d->window.next' in m
assert 'cc_dbg_parse' not in u and 'fopen(' not in u
pieces=u[u.index('static Rect debug_control('):u.index('static unsigned debug_label')]
src=r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
typedef struct{int x,y,w,h;}Rect;
#include "workspace_width.h"
#include "debug_view.h"
enum{UI_NONE=-4,UI_BACK=-5,SC_DEBUG=31};
static int sc_owner,px;
static int sc_pos(void){return px;}
static const Rect proto_settings_back={168,442,101,32};
typedef struct{CcDebugView debug;}UiView;
static bool contains(Rect q,int x,int y){return x>=q.x&&x<q.x+q.w&&y>=q.y&&y<q.y+q.h;}
static bool disjoint(Rect a,Rect b){return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;}
""" + pieces + r"""
int main(void){
    UiView v={.debug={.follow=true,.window={.count=CC_DBG_ROWS,.total=32,.has_next=true}}};
    assert(CC_DBG_ROWS==4&&debug_viewport.h==CC_DBG_ROWS*DEBUG_ROW_PITCH);
    for(int wide=0;wide<2;++wide){
        for(int preview=0;preview<2;++preview){
            v.debug.preview=preview;v.debug.previous=false;v.debug.state=0;
            for(unsigned i=DBG_UI_CURRENT;i<=DBG_UI_DRIVE;++i){
                Rect a=debug_control(&v.debug,i),p=pane_rect(wide,a);
                if(!cc_debug_control_enabled(&v.debug,i)){
                    /* Inactive alternative footer slots may overlap active
                       controls in the other mode, but never hit themselves. */
                    assert(debug_hit(&v,pane_unx(wide,p.x+p.w/2),p.y+p.h/2)!=(int)i);
                    continue;
                }
                assert(p.x>=(wide?48:168)&&p.x+p.w<=840&&p.y>=105&&p.y+p.h<=477);
                assert(debug_hit(&v,pane_unx(wide,p.x+p.w/2),p.y+p.h/2)==(int)i);
                assert(disjoint(a,debug_console)&&disjoint(a,proto_settings_back));
                for(unsigned j=i+1;j<=DBG_UI_DRIVE;++j)
                    if(cc_debug_control_enabled(&v.debug,j))assert(disjoint(a,debug_control(&v.debug,j)));
            }
            Rect panel=pane_rect(wide,debug_console),viewport=pane_rect(wide,debug_viewport);
            assert(viewport.x>panel.x&&viewport.x+viewport.w+12<panel.x+panel.w);
            assert(viewport.y>panel.y&&viewport.y+viewport.h<panel.y+panel.h);
            for(unsigned i=0;i<CC_DBG_ROWS;++i){
                Rect p=pane_rect(wide,debug_event_row(i));
                assert(debug_hit(&v,pane_unx(wide,p.x+p.w/2),p.y+p.h/2)==DBG_UI_ROW+(int)i);
            }
            /* Fractional direct grab exposes a fifth partial row. Pointer must
               resolve the actual visible item, not the former static row. */
            sc_owner=SC_DEBUG;px=DEBUG_ROW_PITCH/2;
            int x=pane_unx(wide,viewport.x+20);
            assert(debug_hit(&v,x,viewport.y+viewport.h-2)==DBG_UI_ROW+CC_DBG_ROWS);
            assert(debug_hit(&v,x,viewport.y+DEBUG_ROW_PITCH/2+2)==DBG_UI_ROW+1);
            v.debug.window.has_next=false;assert(debug_hit(&v,x,viewport.y+viewport.h-2)==UI_NONE);
            v.debug.window.has_next=true;sc_owner=0;px=0;
        }
        v.debug.preview=false;v.debug.previous=true;
        Rect f=pane_rect(wide,debug_control(&v.debug,DBG_UI_FOLLOW));
        assert(debug_hit(&v,pane_unx(wide,f.x+f.w/2),f.y+f.h/2)==UI_NONE);
        v.debug.state=1;
        assert(debug_hit(&v,pane_unx(wide,f.x+f.w/2),f.y+f.h/2)==UI_NONE);
        v.debug.state=0;
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(src,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(r),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Debug console: one scroll viewport, four wrapped event rows, real fifth-row pixel hit, explicit session / filter controls, disabled follow in history, isolated export preview, adaptive GamePad / TV geometry.")

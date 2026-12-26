"""Use actual touch routes, drawer scope and native document geometry on host."""
from pathlib import Path
import subprocess,shutil,tempfile
r=Path(__file__).resolve().parents[1]
u=(r/"ui.c").read_text("utf8");m=(r/"main.c").read_text("utf8")
def cut(a,b):
 a=u.index(a);return u[a:u.index(b,a+1)]
geom=cut('static Rect theme_card(', 'static const Rect proto_settings_back=')
app=cut('            if(y<APP_DOC_TOP||y>=APP_DOC_TOP+APP_DOC_HEIGHT)return UI_NONE;', '\n        }')
hit=cut('    /* The handle owns its screen-space target', '    sc_map(view,&x,&y);')
code=r"""
#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
typedef struct {int x,y,w,h;}Rect;
#include "appearance_theme.h"
#include "appearance_document.h"
#include "experimental_display.h"
enum {UI_ASYM_CHOICE=1000};
static CcExperimentalPrefs experimental_prefs;
#include "workspace_width.h"
#include "drawer_motion.h"
enum {WIDTH=854,HEIGHT=480,UI_NONE=-4,UI_DOCK_DETAILS=-22,UI_NOTCH_PREVIEW_PAGE=20,DOCK_ALERTS=4};
typedef struct {bool alerts_modal,offer_open,dock_close_confirm,issue_actions,queue_open,queue_detail,dock_details,settings_open;unsigned dock_tab,settings_page,notch_preview_level;}UiView;
static void audio_scroll_step(bool horizontal,int direction){(void)horizontal;(void)direction;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return SC_APPEARANCE;}
static int sc_context(const UiView *v){return 1;}
static unsigned current_theme=4,solid_style;
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static UiView mock;static bool expand=true,has_content=true;
static unsigned ui_dock_tabs(const UiView*v,unsigned tabs[3]){(void)v;(void)tabs;return has_content?1:0;}
static const UiView *notch_preview_view(const UiView*v){return &mock;}
static bool ui_dock_allows_expansion(void){return expand;}
static int dock_summary_height(const UiView*v){return 150;}
static int notch_visible_extent(void){return -1;}
"""+cut("enum { DOCK_TOP =",";")+";"+geom+cut('static Rect dock_summary_footer(', 'static int dock_detail_extent(')+r"""
static Rect dock_detail_footer(const UiView *v){return dock_details_large;}
static int notch_hit(const UiView*view,int x,int y){
"""+hit+r"""
return UI_NONE;
}
static int app_hit(int x,int y){
"""+app+r"""
}
int main(void){
 UiView v={0}; int px=0;
 for(int wide=0;wide<2;wide++)for(int axis=0;axis<2;axis++)for(int z=0;z<APPEARANCE_END;z++){
   int id=axis?APPEARANCE_END-1-z:z;
   Rect real=app_choice(id);px=app_reveal(px,real);assert(px>=0&&px<=APP_DOC_RANGE);
   Rect vis=app_display(real,px);assert(vis.y>=APP_DOC_TOP&&vis.y+vis.h<=APP_DOC_TOP+APP_DOC_HEIGHT);
   Rect disp=pane_rect(wide,vis);
   assert(disp.x>=DRAWER_GRIP_W && disp.x+disp.w<=844);
   appearance_pos=px;
   assert(app_hit(pane_unx(wide,disp.x+disp.w/2),disp.y+disp.h/2)==(appearance_choice_enabled(solid_style,id)?id:UI_NONE));
   assert(app_hit(real.x,APP_DOC_TOP-1)==UI_NONE);assert(app_hit(real.x,APP_DOC_TOP+APP_DOC_HEIGHT)==UI_NONE);
 }
 /* All retained wallpaper/pattern cards remain visible but disabled in packages.
    The custom button only exists for Music. */
 for(unsigned m=MATERIAL_SERIGRAFIA;m<=MATERIAL_MUSICA;m++){
   solid_style=m;
   for(unsigned id=0;id<APPEARANCE_END;id++){
     Rect real=app_choice(id);appearance_pos=app_reveal_material(0,real,m);Rect shown=app_display(real,appearance_pos);
     assert(app_hit(shown.x+shown.w/2,shown.y+shown.h/2)==(appearance_choice_enabled(m,id)?(int)id:UI_NONE));
   }
 }
 /* The asymmetric row is absent from both touch and document range
    until opt-in. Check actual reveal/hit geometry across all materials. */
 for(unsigned mat=0;mat<MATERIAL_COUNT;mat++)for(unsigned wide=0;wide<2;wide++){
   solid_style=mat;experimental_prefs=cc_experimental_defaults();
   assert(asym_document_end()==app_document_end(mat));
   Rect asym=asym_appearance_row(),profiles=app_profiles_card(mat);
   assert(asym.y==profiles.y+profiles.h+SETTINGS_PAD);
   appearance_pos=app_document_range(mat);Rect hidden=app_display(asym,appearance_pos);
   assert(app_hit(hidden.x+hidden.w/2,hidden.y+hidden.h/2)==UI_NONE);
   cc_experimental_toggle(&experimental_prefs);
   assert(asym_document_end()==app_document_end(mat)+asym.h+SETTINGS_PAD);
   appearance_pos=asym_appearance_reveal(0,asym);
   Rect shown=app_display(asym,appearance_pos),physical=pane_rect(wide,shown);
   assert(shown.y>=APP_DOC_TOP&&shown.y+shown.h<=APP_DOC_TOP+APP_DOC_HEIGHT);
   assert(app_hit(pane_unx(wide,physical.x+physical.w/2),physical.y+physical.h/2)==UI_ASYM_CHOICE);
   assert(asym_appearance_focusable(UI_ASYM_CHOICE));
   cc_experimental_toggle(&experimental_prefs);
   assert(!asym_appearance_focusable(UI_ASYM_CHOICE)&&asym_document_end()==app_document_end(mat));
 }
 solid_style=MATERIAL_AERO;
 /* Last two cells are a live, inert preview, not an eighth palette.
    Every visible color, clock, layout and TV setting keeps its own hit target. */
 for(int wide=0;wide<2;wide++){
   Rect sample=app_palette_sample();appearance_pos=app_reveal(0,sample);
   Rect seen=pane_rect(wide,app_display(sample,appearance_pos));
   assert(seen.w>400 && seen.y>=APP_DOC_TOP && seen.y+seen.h<=APP_DOC_TOP+APP_DOC_HEIGHT);
   assert(app_hit(pane_unx(wide,seen.x+seen.w/2),seen.y+seen.h/2)==UI_NONE);
   Rect choices[]={appearance_resolution,appearance_save_grid,appearance_clock};
   for(int i=0;i<3;i++){
     Rect a=pane_rect(wide,choices[i]);assert(a.w>=210 && a.h>=76);
     if(i){Rect prev=pane_rect(wide,choices[i-1]);assert(prev.x+prev.w+3<=a.x);}
   }
 }
 assert(ui_appearance_open()==5&&appearance_pos==0);
 for(int id=1;id<=2;id++){
   sc_reset();Rect zone=pane_rect(id==2,(Rect){168,APP_DOC_TOP,672,APP_DOC_HEIGHT});
   sc_open(SC_APPEARANCE,zone,1,1,APP_DOC_HEIGHT,0,APP_DOC_HEIGHT+APP_DOC_RANGE,0);sc_close();
   assert(ui_scroll_begin(&v,id,zone.x+80,375,100));
   ui_scroll_drag(id,zone.x+81,343,116);ui_scroll_drag(id,zone.x+80,269,132);
   assert(sc_pos()>60);assert(ui_scroll_release(id,143,false));ks_tick(&sc_pan,159);
   int x=zone.x+80,y=242;assert(!sc_map(&v,&x,&y)&&y==242); /* real UI maps continuous document instead of first row */
 }
 for(int mock_mode=0;mock_mode<2;mock_mode++)for(int level=1;level<3;level++){
   v=(UiView){.settings_open=mock_mode,.settings_page=UI_NOTCH_PREVIEW_PAGE,.notch_preview_level=level,.queue_open=!mock_mode,.dock_details=level==2};
   Rect more=level==2?dock_detail_footer(&v):dock_summary_footer(150);
   assert(notch_hit(&v,more.x+1,more.y+1)==UI_DOCK_DETAILS); /* first tap works immediately on live content */
   assert(notch_hit(&v,more.x+more.w-1,more.y+more.h-1)==UI_DOCK_DETAILS);
   assert(notch_hit(&v,more.x+more.w,more.y)==UI_NONE);
   v.dock_close_confirm=1;assert(notch_hit(&v,more.x+1,more.y+1)==UI_NONE);v.dock_close_confirm=0;
   expand=false;assert(notch_hit(&v,more.x+1,more.y+1)==UI_NONE);expand=true;
   has_content=false;assert(notch_hit(&v,more.x+1,more.y+1)==UI_NONE);has_content=true;
 }
 return 0;
}
"""
for anchor in ['if(compact_drawer && !view->queue_open)draw_closed_tab(view);','(view->queue_open&&(!compact_drawer||view->queue_detail||view->dock_close_confirm||view->dock_stop_confirm))','if(compact_drawer){\n        centered_notch_label(slide+81,slide+12,slide+150,454,1,printed?rail_ink:muted,CREAM_UPDATE_VERSION);\n        draw_rail_ticket(view,rail_tab(),true);','empty_panel(history_control((Rect){168,182,671,194})','return history_control((Rect){225+','case 1:return SC_APPEARANCE;']:
 assert anchor in u,anchor
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.c').write_text(code,'utf8');cl=shutil.which('cl')
 cmd=['cl','/nologo','/std:c11','/I'+str(r),'test.c'] if cl else ['cc','-std=c11','-I'+str(r),'test.c','-lm','-o','test']
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/('test.exe' if cl else 'test'))],cwd=p,check=True)
print('Actual appearance controls: every choice visible and touch-selectable in both widths; kinetic touch and Wiimote; isolated first-tap ZR in real/demo compact/expanded with content; no phantom ZR when empty.')

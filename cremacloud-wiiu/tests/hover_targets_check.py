"""Exercise the contour and notification input policies, including unused hit slots."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1];ui=(root/"ui.c").read_text("utf8")
a=ui.index("    if(view->alerts_modal && !view->offer_open){",ui.index("static int ui_touch_at(int x,int y,const UiView *view)\n{"))
b=ui.index("    if(view->settings_open && view->settings_page==UI_NOTCH_PREVIEW_PAGE",a)
c=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "notice_center.h"
typedef struct{int x,y,w,h;}Rect;
#include "hover_contour.h"
enum{UI_NONE=-1,UI_DOCK_ALERTS=-20,UI_BACK=-21,UI_MODAL_ROW0=-520,ALERT_VIEWS=3,ALERT_PITCH=96};
typedef struct{bool alerts_modal,offer_open;unsigned alerts_cursor;NoticeNav inbox;}UiView;
static const Rect notch_bell={690,8,32,32};
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static size_t sc_index(size_t n){return n;}
static size_t alerts_first(unsigned at){return at<3?0:at-2;}
static unsigned test_count=2;static unsigned ui_alert_item_count(const UiView *v){return test_count;}
static unsigned painted_row_buttons[65],painted_foot_buttons,painted_option_buttons;
static bool painted_alerts_empty;
static Rect notice_option(unsigned i){return (Rect){177,184+36*(int)i,500,32};}
"""+ ui[ui.index('static Rect alerts_row('):ui.index('static const Rect notice_popup=')]+ "\nstatic int action(const UiView *view,int x,int y){\n"+ui[a:b]+" return UI_NONE;\n}\n"+r"""
int main(void){
 HcPaint shapes={.generation=1};Rect key={100,101,48,40},circle={168,80,40,40},box={35,144,410,65};
 hc_record(&shapes,key,13);hc_record(&shapes,circle,20);hc_record(&shapes,box,12);
 assert(hc_radius(&shapes,key,-1)==13&&hc_radius(&shapes,circle,-1)==20&&hc_radius(&shapes,box,-1)==12);
 for(int inset=0;inset<10;inset++){
  HcPoint p[HC_POINTS];int n=hc_contour(key,13,inset,p);assert(n>=5&&n<=HC_POINTS);
  assert(p[0].x==p[n-1].x&&p[0].y==p[n-1].y);
  for(int i=0;i<n;i++){
   assert(p[i].x>=key.x+inset&&p[i].x<key.x+key.w-inset&&p[i].y>=key.y+inset&&p[i].y<key.y+key.h-inset);
   assert(!(p[i].x==key.x+inset&&p[i].y==key.y+inset)); /* no octagonal/rectangular false corners */
  }
 }
 assert(hc_phase(100,100,0)==1&&hc_phase(100,855,0)>1&&hc_phase(100,885,0)==0&&hc_phase(100,310,1)==0);
 UiView v={.alerts_modal=true};NoticeRow info={.id=9,.kind=NC_INFO},request={.id=(UINT64_C(1)<<32)|5,.kind=NC_IN};
 unsigned caps=(1u<<NA_ACCEPT)|(1u<<NA_DENY);
 painted_row_buttons[0]=nc_row_buttons(info,0);painted_row_buttons[1]=nc_row_buttons(request,caps);painted_foot_buttons=nc_footer_buttons(2,0,0);
 assert(action(&v,580,142)==UI_NONE); /* includes the open area of an undrawn menu */
 assert(action(&v,580,100)==NB_ROW-NC_READ&&action(&v,752,100)==NB_ROW-NC_DELETE);
 assert(action(&v,580,236)==NB_ROW-4-NC_MENU&&action(&v,752,206)==UI_NONE);
 assert(action(&v,600,408)==UI_NONE && action(&v,200,402)==NB_FOOT-NC_ALL);
 v.inbox.popup=NP_ACTIONS;painted_option_buttons=nc_option_buttons(NC_IN,caps);
 assert(action(&v,200,188)==NB_ACTION && action(&v,200,225)==NB_ACTION-1 && action(&v,200,262)==UI_NONE);
 painted_option_buttons=nc_option_buttons(NC_LINK,1u<<NA_TEST);
 assert(action(&v,200,188)==UI_NONE && action(&v,200,225)==NB_ACTION-1 && action(&v,200,262)==UI_NONE);
 assert(action(&v,200,318)==UI_BACK);
 /* Last item disappears between paints: old dismissal stays valid, but
    row and bulk hit areas must not become ghost actions. */
 v.inbox.popup=NP_NONE;test_count=0;
 assert(action(&v,580,100)==UI_NONE&&action(&v,200,402)==UI_NONE);
 assert(action(&v,85,405)==NB_FOOT-NC_BACK&&action(&v,425,405)==UI_NONE);
 painted_alerts_empty=true;painted_foot_buttons=nc_footer_buttons(0,0,0);
 assert(action(&v,427,405)==NB_FOOT-NC_BACK);
 assert(action(&v,85,405)==UI_NONE&&action(&v,200,402)==UI_NONE);
 assert(action(&v,427,216)==UI_NONE&&action(&v,700,20)==UI_DOCK_ALERTS);
 v.inbox.popup=NP_ACTIONS;assert(action(&v,200,188)==UI_NONE&&action(&v,427,405)==NB_FOOT-NC_BACK);
 v.inbox.popup=NP_NONE;
 /* New notice before redraw still cannot turn the old placeholder into a row. */
 test_count=2;
 assert(action(&v,580,100)==UI_NONE&&action(&v,427,405)==NB_FOOT-NC_BACK);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/"check.c").write_text(c,encoding="utf8")
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Native hover: actual radius, closed rounded waves, reduced motion, no ghost hit boxes, valid row and popup actions passed.")

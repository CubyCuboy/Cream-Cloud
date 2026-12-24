"""Exercise actual Online Files page + progress/result renderer with synthetic states."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
page=(root/'online_export_settings.inc').read_text('utf8')
modal=(root/'online_export_modal.inc').read_text('utf8')
assert 'if(page==6){draw_online_settings(view);return;}' in ui
assert 'sc_close();draw_online_export(view);return;' in ui
assert 'if(!capture){motion_count=0;lan_motion.kind=LAN_MOTION_NONE;}' in ui
assert ui.count('if(present_online_modal(view,redraw))return;')==2 # GPU and software
assert 'if(view->online_exporting)\n        return online_visual_due(' in ui
assert 'activity_line(' not in modal and 'add_motion(' not in modal
present=ui[ui.index('static bool present_online_modal('):ui.index('static void draw_frame(')]
assert 'draw_motions(' not in present and 'draw_clock_layer(' not in present and 'draw_lan_motion(' not in present
assert present.index('if(renderer)update_scene();')<present.index('online_visual_begin(')
assert 'online_visual_presented(' in present
assert present.count('draw_online_motion(')==3 # both GPU outputs and software
scope_start=ui.index('static int sc_scope(const UiView *v){')
scope_guard=ui[scope_start:ui.index('\n}',scope_start)]
assert 'if(update_view()->phase==UPDATE_READY||v->online_exporting||' in scope_guard
assert 'if(v->now_playing||v->online_plan_stage||v->rest_controller_menu||v->rest_sleep_prompt)return SC_NONE;' in scope_guard
screen_start=ui.index('static void draw_screen_base(const UiView *view)')
base=ui[screen_start:ui.index('\n}',screen_start)]
assert base.index('if(view->online_exporting)')<base.index('if(view->setup.active)')
assert 'sc_close();draw_online_export(view);return;' in base
assert 'if(ui_update_sheet(view)||view->online_exporting||view->online_plan_stage||view->rest_controller_menu)return -1;' in ui
assert page.count('sc_open(')==1 and 'sc_open(SC_SETTINGS_OTHER,online_settings_viewport' in page and 'sc_open(' not in modal
settings_page=page[page.index('static void draw_online_settings'):];assert settings_page.count('card(')==1 and 'card(online_settings_panel,border,cream)' in settings_page
assert settings_page.count('settings_panel_heading(')==2 and settings_page.count('settings_panel_row(')==1 and 'for(unsigned i=0;i<3;i++)' in settings_page
assert 'online_show_until' not in main # terminal result displayed at actual completion
assert 'online_exporting=false;dirty=true;' in main and 'online_exporting=false;view.online_export_phase=0;' not in main
worker=main[main.index('static bool prepare_online_export('):main.index('static void *online_export_run(')]
assert worker.index('online_verify_tree(source,part,0)')<worker.index('rename(part,final)==0')<worker.index('candidate.valid=true;*receipt=candidate;')
assert 'if(ok&&!atomic_load(&online_stop))' in worker
assert worker.index('rename(part,final)==0')<worker.index('candidate.verified_bytes=atomic_load(&online_bytes)')
active=main[main.index('static bool prepare_active_account_export('):main.index('static bool prepare_online_export(')]
assert 'online_stat(file,&completed)==0' in active and 'ftell(out)' not in active
assert 'online_result_phase(online_job.ok&&online_job.receipt.valid' in main
assert 'online_export_action(phase,online_job.active' in main
# Use the exact hit tests of the production pointer dispatcher, not a
# duplicated layout computation. Header and destination cards are read-only.
a=ui.index('    if(view->online_plan_stage){',ui.index('int ui_touch(int x, int y'))
touch=ui[a:ui.index('    if(view->setup.active)',a)]
a=ui.index('        if(!view->cache_page && view->settings_page==6){')
settings=ui[a:ui.index('        if (!view->cache_page && (!view->settings_page',a)]
geometry=ui[ui.index("static int settings_document_reveal("):ui.index("static const Rect cache_detail_action=")]
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "online_export_state.h"
enum { WIDTH=854,HEIGHT=480,UI_NONE=-1,UI_BACK=-2,UI_ONLINE_DUMP=-2480,UI_ONLINE_ACTIVE=-2481,UI_ONLINE_TARGET=-2482,UI_ONLINE_CONFIRM=-2483,UI_ONLINE_PLAN_BACK=-2484 };
typedef struct {int x,y,w,h;} Rect;
static const Rect proto_settings_back={168,442,101,32};
#include "online_export_layout.h"
""" + geometry + r"""
enum CCIds {
#define CC_ITEM(id, num, es, en) id=num,
#include "localization_catalog.inc"
#undef CC_ITEM
};
typedef int CcTextId;
static const char *cc_text(CcTextId id){
 switch(id){
#define CC_ITEM(id,num,es,en) case id:return #id;
#include "localization_catalog.inc"
#undef CC_ITEM
 default:return "?";
 }
}
enum {ICON_SAVE,ICON_INFO,ICON_TRASH,ICON_PLAY,ICON_CHECK,ICON_STOP,ICON_FOLDER,ICON_MII};
typedef struct {uint32_t primary,outline,text,surface,panel;} Palette;
static const Palette palette={5,2,7,3,4};
static unsigned current_theme,solid_style;static bool dark_mode,pane_wide;
static const Palette *appearance_material_palette(unsigned t,bool d,unsigned s){return &palette;}
static int pane_x(bool wide,int x){return x;}
static Rect pane_rect(bool wide,Rect r){return r;}
static uint32_t background=1,border=2,cream=3,beige=4,accent=5,green=6,ink=7,muted=8;
static uint32_t theme_error(void){return 9;}
static uint32_t icon_mix(uint32_t a,uint32_t b,int m){return b;}
typedef struct {
 unsigned online_export_phase,online_export_bytes,settings_selected,settings_page,cache_page;
 bool online_exporting,online_export_cancel_requested,workspace_nav,online_sharing;
 unsigned online_plan_stage,online_plan_cursor;OnlineExportPlan online_plan;char online_plan_profile[64];
 OnlineExportReceipt online_export_receipt;
 char online_export_message[256],settings_notice[120];
} UiView;
static char texts[96][256];static unsigned text_n,buttons,last_button,outer_cards;
static Rect last_box;static uint64_t formatted_bytes;
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static void record(const char *s){assert(text_n<96);snprintf(texts[text_n++],256,"%s",s);}
static bool shown(const char *s){for(unsigned i=0;i<text_n;i++)if(!strcmp(texts[i],s))return true;return false;}
static void new_frame(void){text_n=buttons=last_button=outer_cards=0;last_box=(Rect){0};}
static void horizontal(int x,int y,int w,uint32_t c){}
static void dim_zone(Rect r,uint32_t c,int alpha){}
static void setting_switch(Rect r,const Palette *p,bool value,bool enabled){}
static void bounded(Rect r){assert(r.x>=0&&r.y>=0&&r.x+r.w<=WIDTH&&r.y+r.h<=HEIGHT);}
static void card(Rect r,uint32_t tone,uint32_t bg){bounded(r);++outer_cards;}
static void pill(Rect r,int radius,uint32_t c){bounded(r);}
static void action_icon(int x,int y,int n,int i,uint32_t c){assert(x>=0&&x<WIDTH&&y>=0&&y<HEIGHT);}
static void fit_label(int x,int y,int w,int n,uint32_t c,const char *s){assert(x>=0&&x+w<=WIDTH&&y>=0&&y<HEIGHT);record(s);}
static void label(int x,int y,int w,int n,uint32_t c,const char *s){fit_label(x,y,w,n,c,s);}
static int cloud_wrap(int x,int y,int w,int n,uint32_t c,const char *s,int max){fit_label(x,y,w,n,c,s);return 16;}
static void shortcut_id(Rect r,CcTextId id){bounded(r);last_box=r;last_button=id;++buttons;}
static void settings_panel_heading(int x,int y,int w,const Palette *p,const char *title){fit_label(x,y,w,3,p->text,title);}
static void settings_panel_row(Rect r,const Palette *p,bool focus,bool divider){bounded(r);}
enum {SC_SETTINGS_OTHER=1,SETTINGS_SECTION_H=36};
static bool sc_partial_rows,sc_paint;
static Rect sc_clip;
static size_t sc_open(int scope,Rect r,int pitch,int columns,int h,int gap,size_t count,size_t pos){
    assert(scope==SC_SETTINGS_OTHER&&pitch==1&&columns==1&&h==ONLINE_DOC_H&&count==ONLINE_DOC_H+ONLINE_DOC_RANGE);
    assert(r.x==online_settings_viewport.x&&r.y==ONLINE_DOC_TOP&&r.w==online_settings_viewport.w);return pos;
}
static void sc_close(void){}
static unsigned material_content_begin(Rect r,unsigned style,bool a,bool b,unsigned c){bounded(r);return 0;}
static void material_content_end(unsigned scope){}
static void focus_line(Rect r){}
static void activity_line(int x,int y,int w){}
static void draw_proto_shell(const UiView *v,unsigned page){}
static void draw_notch(const UiView *v){}
static void file_browser_size(char *s,size_t n,uint64_t bytes){formatted_bytes=bytes;snprintf(s,n,"%llu bytes",(unsigned long long)bytes);}
#include "online_export_settings.inc"
#include "online_export_modal.inc"
static int touch(int x,int y,const UiView *view){
""" + touch + settings + r"""
 return UI_NONE;
}
static void check_action(const UiView *v,unsigned button){
 assert(buttons==1&&last_button==button);
 assert(memcmp(&last_box,&online_export_action_box,sizeof(Rect))==0);
 assert(touch(online_export_action_box.x+1,online_export_action_box.y+1,v)==UI_BACK);
 assert(touch(online_export_action_box.x-1,online_export_action_box.y+1,v)==UI_NONE);
 assert(touch(100,180,v)==UI_NONE);
}
int main(void){
 UiView v={.online_exporting=true,.settings_page=6,.online_export_phase=ONLINE_PREPARE};
 assert(online_receipt_prepare(&v.online_export_receipt,0xabc,true));
 assert(!v.online_export_receipt.valid&&!v.online_export_receipt.active_account);
 assert(!strcmp(v.online_export_receipt.name,"Online-abc"));
 assert(!strcmp(ONLINE_DESTINATION_DIR,"SD:/wiiu/apps/Cream_Cloud/confi/Online/"));
 for(unsigned phase=ONLINE_PREPARE;phase<=ONLINE_PUBLISH;++phase){
  v.online_export_phase=phase;v.online_export_bytes=12;
  new_frame();draw_online_export(&v);
  assert(!shown("CC_TX_ONLINE_RESULT_READY")&&!shown(ONLINE_DESTINATION_DIR));
  if(phase<ONLINE_PUBLISH)check_action(&v,CC_TX_B_CANCEL_0202);
  else assert(!buttons&&touch(online_export_action_box.x+2,online_export_action_box.y+2,&v)==UI_NONE);
  assert(online_export_action(phase,true,false,false,false,true,false)==ONLINE_ACTION_NONE);
  assert(online_export_action(phase,true,false,false,false,false,true)==(phase<ONLINE_PUBLISH?ONLINE_ACTION_CANCEL:ONLINE_ACTION_NONE));
  assert(online_export_action(phase,true,true,false,true,false,false)==ONLINE_ACTION_NONE);
 }
 v.online_export_phase=ONLINE_COPY;v.online_export_cancel_requested=true;
 new_frame();draw_online_export(&v);
 assert(shown("CC_TX_ONLINE_CANCELING")&&!buttons&&touch(online_export_action_box.x+2,online_export_action_box.y+2,&v)==UI_NONE);
 assert(online_export_action(ONLINE_COPY,true,false,true,true,false,true)==ONLINE_ACTION_NONE);
 v.online_export_cancel_requested=false;
 for(unsigned phase=ONLINE_OK;phase<=ONLINE_CANCELED;++phase){
  v.online_export_phase=phase;v.online_export_receipt.valid=phase==ONLINE_OK;v.online_export_receipt.verified_bytes=12345678;
  snprintf(v.online_export_message,sizeof(v.online_export_message),"Synthetic error detail");
  new_frame();draw_online_export(&v);check_action(&v,CC_TX_ONLINE_DONE_ACTION);
  assert(shown("CC_TX_ONLINE_RESULT_READY")==(phase==ONLINE_OK));
  assert(shown(ONLINE_DESTINATION_DIR)==(phase==ONLINE_OK));
  assert(shown("CC_TX_ONLINE_VERIFIED_BYTES")== (phase==ONLINE_OK));
  if(phase==ONLINE_OK)assert(formatted_bytes==12345678);
  assert(shown("CC_TX_ONLINE_RESULT_FAILED")==(phase==ONLINE_FAILED));
  assert(shown("CC_TX_ONLINE_RESULT_CANCELED")==(phase==ONLINE_CANCELED));
  assert(online_export_action(phase,false,true,false,false,true,false)==ONLINE_ACTION_DISMISS);
  assert(online_export_action(phase,false,true,false,false,false,true)==ONLINE_ACTION_DISMISS);
  v.online_exporting=false;online_doc_pos=0;online_doc_last=v.settings_selected;new_frame();draw_online_settings(&v);
  assert(outer_cards==1&&shown("CC_TX_ONLINE_SECTION_ACTIONS")&&!shown("CC_TX_ONLINE_SECTION_RESULT"));
  for(unsigned i=0;i<3;++i){
    Rect raw=online_setting_row(i);online_doc_pos=settings_document_reveal(online_doc_pos,raw,ONLINE_DOC_TOP,ONLINE_DOC_H,ONLINE_DOC_RANGE);
    Rect row=settings_document_row(raw,online_doc_pos);
    assert(touch(row.x+2,row.y+2,&v)==(int)i);
    assert(touch(online_settings_viewport.x+online_settings_viewport.w-1,row.y+2,&v)==UI_NONE);
  }
  online_doc_pos=ONLINE_DOC_RANGE;new_frame();draw_online_settings(&v);assert(outer_cards==1&&shown("CC_TX_ONLINE_SECTION_RESULT"));
  assert(shown("CC_TX_ONLINE_LAST_READY")==(phase==ONLINE_OK));
  assert(shown("CC_TX_ONLINE_LAST_FAILED")==(phase==ONLINE_FAILED));
  assert(shown("CC_TX_ONLINE_LAST_CANCELED")==(phase==ONLINE_CANCELED));
  assert(touch(online_settings_status.x+2,online_settings_status.y+2-online_doc_pos,&v)==UI_NONE&&touch(180,450,&v)==UI_BACK);
  v.online_exporting=true;
 }
 v.online_exporting=false;v.online_plan_stage=1;
 new_frame();draw_online_settings(&v);
 assert(shown("CC_TX_ONLINE_SCOPE_TITLE")&&shown("CC_TX_ONLINE_TARGET_SD"));
 assert(touch(online_plan_dump.x+1,online_plan_dump.y+1,&v)==UI_ONLINE_DUMP);
 assert(touch(online_plan_active.x+1,online_plan_active.y+1,&v)==UI_ONLINE_ACTIVE);
 assert(touch(online_plan_target.x+1,online_plan_target.y+1,&v)==UI_NONE);
 assert(touch(online_plan_confirm.x+1,online_plan_confirm.y+1,&v)==UI_NONE);
 v.online_sharing=true;v.online_plan.manual=true;new_frame();draw_online_settings(&v);
 assert(shown("CC_TX_ONLINE_TARGET_MANUAL")&&touch(online_plan_target.x+1,online_plan_target.y+1,&v)==UI_ONLINE_TARGET);
 v.online_plan_stage=2;v.online_plan.scope=ONLINE_SCOPE_ACTIVE;v.online_plan.profile=0x80000001;
 snprintf(v.online_plan_profile,sizeof(v.online_plan_profile),"Synthetic profile");new_frame();draw_online_settings(&v);
 assert(shown("CC_TX_ONLINE_CONFIRM_PRIVATE")&&shown("CC_TX_ONLINE_SENSITIVE_WARNING")&&shown("Synthetic profile (80000001)"));
 assert(touch(online_plan_confirm.x+1,online_plan_confirm.y+1,&v)==UI_ONLINE_CONFIRM);
 assert(touch(online_plan_back.x+1,online_plan_back.y+1,&v)==UI_ONLINE_PLAN_BACK);
 assert(touch(online_settings_export.x+1,online_settings_export.y+1,&v)==UI_NONE);
 v.online_plan_stage=0;v.online_exporting=true;
 /* Account ZIP is labeled different from full Dumpling, and exact name is
    known before publish but may only be displayed when receipt is valid. */
 assert(online_receipt_prepare(&v.online_export_receipt,0xffffffffffffffffull,false));
 assert(!v.online_export_receipt.valid&&v.online_export_receipt.active_account);
 assert(!strcmp(v.online_export_receipt.name,"Online-ffffffffffffffff/Active-account.zip"));
 v.online_export_phase=ONLINE_OK;new_frame();draw_online_export(&v);assert(!shown("CC_TX_ONLINE_RESULT_READY"));
 v.online_export_receipt.valid=true;new_frame();draw_online_export(&v);
 assert(shown(v.online_export_receipt.name)&&shown("CC_TX_ONLINE_SOURCE_ACTIVE"));
 assert(online_result_phase(true,true)==ONLINE_OK); /* late cancel can't undo saved copy */
 assert(online_result_phase(false,true)==ONLINE_CANCELED);
 assert(online_result_phase(false,false)==ONLINE_FAILED);
 /* Modal is larger, with explicit non-overlapping regions for title, hero, detail and footer. */
 assert(online_export_window.w>758&&online_export_window.h>394);
 assert(online_export_window.x+online_export_window.w<WIDTH&&online_export_window.y+online_export_window.h<HEIGHT);
 assert(online_export_hero.y+online_export_hero.h<online_export_detail.y);
 assert(online_export_detail.y+online_export_detail.h<online_export_action_box.y);
 /* Actual visual state is reset on terminal transitions; no busy segment or
    unbounded terminal pulse can persist. Reduced-motion is static. */
 OnlineExportVisual visual={0};
 online_visual_begin(&visual,ONLINE_COPY,1000);
 assert(online_visual_due(&visual,ONLINE_COPY,false)&&!online_visual_due(&visual,ONLINE_COPY,true));
 assert(online_visual_busy_offset(&visual,1000,false,600)==0);
 assert(online_visual_busy_offset(&visual,1800,false,600)==600);
 for(unsigned state=ONLINE_OK;state<=ONLINE_CANCELED;++state){
   online_visual_begin(&visual,state,2000);
   assert(online_visual_due(&visual,state,false));
   assert(online_visual_result_span(&visual,2000,false,74)==0);
   assert(online_visual_result_span(&visual,2100,false,74)>0);
   assert(online_visual_result_span(&visual,2260,false,74)==74);
   assert(online_visual_result_span(&visual,2000,true,74)==74);
   online_visual_presented(&visual,2100,false);
   assert(!visual.settled);
   online_visual_presented(&visual,2260,false);
   assert(visual.settled&&!online_visual_due(&visual,state,false));
   online_visual_begin(&visual,state,9000);
   assert(visual.settled&&!online_visual_due(&visual,state,false));
 }
 online_visual_begin(&visual,ONLINE_PREPARE,9000);
 assert(!visual.settled&&online_visual_due(&visual,ONLINE_PREPARE,false));
 puts("Online settings and rendered export states: exact receipt, real progress, success/failure/cancel, no ghost action and deliberate dismissal.");
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(fixture,'utf8')
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o','check']
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)

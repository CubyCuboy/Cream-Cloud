"""Exercise actual Online Files page + progress/result renderer with synthetic states."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
page=(root/'online_export_settings.inc').read_text('utf8')
modal=(root/'online_export_modal.inc').read_text('utf8')
assert 'if(page==6){draw_online_settings(view);return;}' in ui
assert 'if(view->online_exporting){sc_close();draw_online_export(view);return;}' in ui
scope_guard=ui[ui.index('static int sc_scope(const UiView *v){'):].split('return SC_NONE;',1)[0]
assert 'v->online_exporting' in scope_guard and 'update_view()->phase==UPDATE_READY' in scope_guard and '||' in scope_guard
assert 'if(ui_update_sheet(view)||view->online_exporting)return -1;' in ui
assert 'sc_open(' not in page and 'sc_open(' not in modal
assert page.count('card(')==1 and 'card(online_settings_panel,border,cream)' in page
assert page.count('settings_panel_heading(')==2 and page.count('settings_panel_row(')==2
assert 'online_show_until' not in main # terminal result displayed at actual completion
assert 'online_exporting=false;dirty=true;' in main and 'online_exporting=false;view.online_export_phase=0;' not in main
worker=main[main.index('static bool prepare_online_export('):main.index('static void *online_export_run(')]
assert worker.index('online_verify_tree(source,part,0)')<worker.index('rename(part,final)==0')<worker.index('candidate.valid=true;*receipt=candidate;')
assert 'if(ok&&!atomic_load(&online_stop))' in worker
assert 'online_result_phase(online_job.ok&&online_job.receipt.valid' in main
assert 'online_export_action(phase,online_job.active' in main
# Use the exact hit tests of the production pointer dispatcher, not a
# duplicated layout computation. Header and destination cards are read-only.
a=ui.index('    if(view->online_exporting)return (')
touch=ui[a:ui.index('    if(view->setup.active)',a)]
a=ui.index('        if(!view->cache_page && view->settings_page==6){')
settings=ui[a:ui.index('        if (!view->cache_page && (!view->settings_page',a)]
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "online_export_state.h"
enum { WIDTH=854,HEIGHT=480,UI_NONE=-1,UI_BACK=-2 };
typedef struct {int x,y,w,h;} Rect;
static const Rect proto_settings_back={168,442,101,32};
#include "online_export_layout.h"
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
enum {ICON_SAVE,ICON_INFO,ICON_TRASH,ICON_PLAY,ICON_CHECK,ICON_STOP,ICON_FOLDER};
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
 bool online_exporting,online_export_cancel_requested,workspace_nav;
 OnlineExportReceipt online_export_receipt;
 char online_export_message[256],settings_notice[120];
} UiView;
static char texts[96][256];static unsigned text_n,buttons,last_button,outer_cards;
static Rect last_box;
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static void record(const char *s){assert(text_n<96);snprintf(texts[text_n++],256,"%s",s);}
static bool shown(const char *s){for(unsigned i=0;i<text_n;i++)if(!strcmp(texts[i],s))return true;return false;}
static void new_frame(void){text_n=buttons=last_button=outer_cards=0;last_box=(Rect){0};}
static void horizontal(int x,int y,int w,uint32_t c){}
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
static void focus_line(Rect r){}
static void activity_line(int x,int y,int w){}
static void draw_proto_shell(const UiView *v,unsigned page){}
static void draw_notch(const UiView *v){}
static void file_browser_size(char *s,size_t n,unsigned bytes){snprintf(s,n,"%u bytes",bytes);}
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
  else assert(!buttons&&touch(520,395,&v)==UI_NONE);
  assert(online_export_action(phase,true,false,false,false,true,false)==ONLINE_ACTION_NONE);
  assert(online_export_action(phase,true,false,false,false,false,true)==(phase<ONLINE_PUBLISH?ONLINE_ACTION_CANCEL:ONLINE_ACTION_NONE));
  assert(online_export_action(phase,true,true,false,true,false,false)==ONLINE_ACTION_NONE);
 }
 v.online_export_phase=ONLINE_COPY;v.online_export_cancel_requested=true;
 new_frame();draw_online_export(&v);
 assert(shown("CC_TX_ONLINE_CANCELING")&&!buttons&&touch(520,395,&v)==UI_NONE);
 assert(online_export_action(ONLINE_COPY,true,false,true,true,false,true)==ONLINE_ACTION_NONE);
 v.online_export_cancel_requested=false;
 for(unsigned phase=ONLINE_OK;phase<=ONLINE_CANCELED;++phase){
  v.online_export_phase=phase;v.online_export_receipt.valid=phase==ONLINE_OK;
  snprintf(v.online_export_message,sizeof(v.online_export_message),"Synthetic error detail");
  new_frame();draw_online_export(&v);check_action(&v,CC_TX_ONLINE_DONE_ACTION);
  assert(shown("CC_TX_ONLINE_RESULT_READY")==(phase==ONLINE_OK));
  assert(shown(ONLINE_DESTINATION_DIR)==(phase==ONLINE_OK));
  assert(shown("CC_TX_ONLINE_RESULT_FAILED")==(phase==ONLINE_FAILED));
  assert(shown("CC_TX_ONLINE_RESULT_CANCELED")==(phase==ONLINE_CANCELED));
  assert(online_export_action(phase,false,true,false,false,true,false)==ONLINE_ACTION_DISMISS);
  assert(online_export_action(phase,false,true,false,false,false,true)==ONLINE_ACTION_DISMISS);
  v.online_exporting=false;new_frame();draw_online_settings(&v);
  assert(outer_cards==1&&shown("CC_TX_ONLINE_SECTION_ACTIONS")&&shown("CC_TX_ONLINE_SECTION_RESULT"));
  assert(shown("CC_TX_ONLINE_LAST_READY")==(phase==ONLINE_OK));
  assert(shown("CC_TX_ONLINE_LAST_FAILED")==(phase==ONLINE_FAILED));
  assert(shown("CC_TX_ONLINE_LAST_CANCELED")==(phase==ONLINE_CANCELED));
  assert(touch(online_settings_export.x+2,online_settings_export.y+2,&v)==0&&touch(online_settings_cache.x+2,online_settings_cache.y+2,&v)==1);
  assert(touch(online_settings_status.x+2,online_settings_status.y+2,&v)==UI_NONE&&touch(online_settings_info.x+2,online_settings_info.y+2,&v)==UI_NONE&&touch(180,450,&v)==UI_BACK);
  v.online_exporting=true;
 }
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
 puts("Online settings and rendered export states: exact receipt, real progress, success/failure/cancel, no ghost action and deliberate dismissal.");
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(fixture,'utf8')
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o','check']
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)

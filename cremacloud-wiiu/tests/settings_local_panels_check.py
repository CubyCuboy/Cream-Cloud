"""Native single-panel local settings: actual cache hit/reveal and shared section geometry."""
from pathlib import Path
import os,re,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
page=(root/'online_export_settings.inc').read_text('utf8')
def cut(s,a,b):
 i=s.index(a);return s[i:s.index(b,i+len(a))]
cache=cut(ui,'static void draw_cache_settings(','size_t ui_settings_count(')
privacy=cut(ui,'static void draw_privacy_settings(','static void draw_speed_settings(')
assert len(re.findall(r'\bcard\(',cache))==3 # Busy, overview, detail/confirm, exactly one per branch.
assert cache.count('settings_panel_heading(')==3 and 'settings_panel_tile(' in cache
assert 'settings_panel_choice(' in cache and 'shared_setting_tile(' not in cache
assert privacy.count('card(')==1 and 'settings_panel_heading(' in privacy and 'settings_panel_row(' in privacy
assert 'if(count>PRIVACY_ROWS)' not in privacy and 'pill(track' not in privacy
assert 'sc_open(SC_PRIVACY' in privacy and 'sc_open(SC_CACHE_SETTINGS' in cache
base=page[page.index('static void draw_online_settings('):]
assert base.count('card(')==1 and base.count('settings_panel_heading(')==2 and base.count('settings_panel_row(')==1 and 'for(unsigned i=0;i<3;i++)' in base
assert 'CC_TX_ONLINE_SECTION_RESULT' in base and 'if(view->online_plan_stage)draw_online_plan(view);' in base
assert page.count('sc_open(')==1 and 'sc_open(SC_SETTINGS_OTHER,online_settings_viewport' in page
layout=cut(ui,'enum { CACHE_DOC_H=','/* Full-screen update wizard;')
a=ui.index('        if(view->cache_page){',ui.index('if (view->settings_open && !view->queue_open) {',ui.index('static int ui_touch_at(int x,int y,const UiView *view)')))
# Capture the complete cache branch; the following Music page is independently
# covered by music_customization_check.py and has a separate selection model.
hit=ui[a:ui.index('        if(!view->cache_page && view->settings_page==UI_MUSIC_CUSTOM_PAGE)',a)]
section_h=int(re.search(r'SETTINGS_SECTION_H=(\d+)',(root/'setup_wizard.h').read_text('utf8'))[1])
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
typedef struct {int x,y,w,h;} Rect;
static const Rect proto_settings_back={168,442,101,32};
enum {UI_NONE=-1,UI_BACK=-2};
typedef struct {unsigned cache_page;} UiView;
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static bool disjoint(Rect a,Rect b){return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;}
#include "online_export_layout.h"
""" + f"enum {{ SECTION_H={section_h} }};\n"+layout+r"""
static int touch(UiView *view,int x,int y){
""" + hit + r"""
 return UI_NONE;
}
int main(void){
 UiView v={1};
 assert(CACHE_DOC_TOP>=132+SECTION_H&&CACHE_DOC_TOP+CACHE_DOC_H<=400);
 for(unsigned i=0;i<5;++i){
  cache_doc_pos=settings_document_reveal(cache_doc_pos,cache_list_card(i),CACHE_DOC_TOP,CACHE_DOC_H,CACHE_DOC_RANGE);
  Rect raw=cache_list_card(i),r=settings_document_row(raw,cache_doc_pos);
  assert(settings_document_fully_visible(raw,CACHE_DOC_TOP,CACHE_DOC_H,cache_doc_pos));
  assert(r.x>=168&&r.x+r.w+7+5<838);
  assert(touch(&v,r.x+2,r.y+2)==(int)i);
  assert(touch(&v,r.x+r.w+7,r.y+2)==UI_NONE); /* canonical rail gutter, not a row */
  assert(touch(&v,r.x+2,CACHE_DOC_TOP-1)==UI_NONE);
  assert(disjoint(r,proto_settings_back));
  for(unsigned prev=0;prev<i;++prev)assert(disjoint(raw,cache_list_card(prev)));
 }
 v.cache_page=2;
 assert(touch(&v,cache_detail_action.x+1,cache_detail_action.y+1)==0);
 v.cache_page=3;
 assert(touch(&v,cache_cancel.x+1,cache_cancel.y+1)==0&&touch(&v,cache_confirm.x+1,cache_confirm.y+1)==1);
 assert(disjoint(cache_cancel,cache_confirm)&&disjoint(cache_confirm,proto_settings_back));
 assert(touch(&v,proto_settings_back.x+1,proto_settings_back.y+1)==UI_BACK);
 v.cache_page=4;assert(touch(&v,cache_confirm.x+1,cache_confirm.y+1)==UI_NONE);
 assert(online_settings_info.y>=140+SECTION_H+4);
 assert(online_settings_status.y>=online_settings_cache.y+online_settings_cache.h+16);
 Rect online[]={online_settings_info,online_settings_export,online_settings_share,online_settings_cache,online_settings_status};
 for(unsigned i=0;i<sizeof online/sizeof online[0];++i){
  const int pos=settings_document_reveal(0,online[i],ONLINE_DOC_TOP,ONLINE_DOC_H,ONLINE_DOC_RANGE);
  Rect shown=settings_document_row(online[i],pos);
  assert(contains(online_settings_viewport,shown.x,shown.y));
  assert(contains(online_settings_viewport,shown.x+shown.w-1,shown.y+shown.h-1));
  for(unsigned prev=0;prev<i;++prev)assert(disjoint(online[i],online[prev]));
 }
 assert(disjoint(online_settings_panel,proto_settings_back));
 puts("Local settings: one parent each, section spacing, all five cache options revealed/tappable, isolated confirm controls and shared rail gutter.");
}
"""
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.c').write_text(fixture,'utf8')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)

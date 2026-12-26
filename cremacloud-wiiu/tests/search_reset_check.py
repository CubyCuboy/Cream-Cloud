"""Exercise native search clearing, not a mocked replacement input algorithm."""
from pathlib import Path
import os, re, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
hdr=(root/'ui.h').read_text('utf8')
def cut(src,a,b):
    i=src.index(a);return src[i:src.index(b,i+len(a))]
def block(src,begin):
    i=src.index(begin); start=src.index('{',i)
    level=0
    for j in range(start,len(src)):
        if src[j]=='{':level+=1
        elif src[j]=='}':
            level-=1
            if not level:return src[i:j+1]
    raise AssertionError(begin)
keys=re.search(r'enum \{ UI_KEY_LAYER.*?\};',hdr).group()
saved_input=block(main,'if ((view.saved && view.save_search) || (view.cloud && view.drive_rename_open))')
clear_back=block(main,'if (view.saved && !view.save_search && !view.save_panel && !view.save_detail &&\n')
assert 'search_changed?SEARCH_RESULTS_TRANSITION' in ui
assert 'SEARCH_RESULTS_MS,redraw,&search_entry_pending' in ui
assert 'if(search_inflight&&(!search_retain||visual_elapsed>=SEARCH_RESULTS_MS))' in ui
assert 'if(kind==SEARCH_RESULTS_TRANSITION)' in ui
assert 'view->query[0]&&contains(saved_display(proto_search_clear_back)' in ui
assert 'saved_display(proto_search_clear_back),CC_TX_SEARCH_CLEAR_BACK' in ui
assert 'shortcut_state_id(rect,CC_TX_SEARCH_CLEAR_ALL,selected)' in ui
code=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "search_edit_policy.h"
#include "search_suggestions.h"
typedef struct{int x,y,w,h;}Rect;
enum{WIDTH=854,HEIGHT=480,UI_HELP_PAGE=24,UI_NONE=-4,UI_BACK=-8,TRANSFER_NONE=0};
static const Rect saved_button={36,408,177,44};
enum {VPAD_BUTTON_UP=1,VPAD_BUTTON_DOWN=2,VPAD_BUTTON_LEFT=4,VPAD_BUTTON_RIGHT=8,VPAD_BUTTON_A=16,
VPAD_BUTTON_B=32,VPAD_BUTTON_X=64,VPAD_BUTTON_Y=128,VPAD_BUTTON_PLUS=256,VPAD_BUTTON_STICK_R=512};
typedef enum {SOUND_OPEN,SOUND_BACK,SOUND_SEARCH,SOUND_KEY,SOUND_SHIFT_ON,SOUND_SHIFT_OFF,SOUND_ERASE,SOUND_SPACE,SOUND_ACCEPT} SoundCue;
typedef struct {
 bool saved,cloud,save_panel,save_accounts,save_detail,multi,account_games,account_panel,queue_open;
 bool lan_ip_open,drive_rename_open,numeric_keys,save_search,settings_open;
 unsigned settings_page,upload_prompt_step,shift_mode,search_revision,save_control;
 uint64_t last_shift,key_pulse_at;size_t key_selected,key_pulse_key,game_selected;
 CcSearchSuggestions search_suggestions;
 char query[CC_SEARCH_TITLE_CAP],rename[241],lan_ip[24];
 struct {bool keyboard;char draft[64];}help;
 struct {unsigned page;}transfer;
} UiView;
static UiView view;
static uint64_t clock_ms=1000;
static uint64_t OSGetSystemTime(void){return ++clock_ms;}
#define OSMillisecondsToTicks(x) (x)
static unsigned filter_calls;
static char filter[CC_SEARCH_TITLE_CAP];
static SoundCue heard;
static void saves_set_filter(const char *s){++filter_calls;snprintf(filter,sizeof filter,"%s",s);}
static void audio_play(SoundCue cue){heard=cue;}
static void submit_drive_keyboard(void){view.drive_rename_open=false;}
static void drive_cancel_upload_prompt(void){}
static bool saves_search_suggestions(const char *draft,CcSearchSuggestions *out){
 CcSearchSuggestions items={0};
 const char *game="The Legend of Zelda: Breath of the Wild – edición de prueba";
 cc_suggest_offer(&items,game,cc_suggest_match(draft,game),sizeof(view.query));
 return cc_suggest_publish(out,&items);
}
#define cc_help_suggestions(s,out) false
'''+keys+cut(ui,'static bool search_keyboard_context(','static Rect queue_row')+cut(main,'static char saved_search_previous','static void switch_saved_favorites')+cut(main,'static bool keyboard_edit','static OSTime animation_start')+r'''
static bool dispatch(uint32_t *out_buttons,int hit){
    bool dirty=false;uint32_t buttons=*out_buttons;
'''+saved_input+'\n'+clear_back+r'''
    if(ui_search_suggestions_tick(&view))dirty=true;
    *out_buttons=buttons;return dirty;
}
static bool button(unsigned input){return dispatch(&input,UI_NONE);}
static bool click(size_t key){unsigned input=0;
    Rect r=key_rect_for(&view,key);int x=r.x+r.w/2,y=r.y+r.h/2;
    for(size_t i=0;i<UI_KEY_COUNT;++i)if(key_visible(&view,i)){
        Rect a=key_rect_for(&view,i);
        if(x>=a.x&&x<a.x+a.w&&y>=a.y&&y<a.y+a.h)return dispatch(&input,(int)i);
    }
    return false;
}
static void initialise(const char *query){
    view=(UiView){.saved=true,.game_selected=7,.save_control=2};
    snprintf(view.query,sizeof view.query,"%s",query);snprintf(filter,sizeof filter,"%s",query);
    filter_calls=0;saved_search_feedback_after=0;saved_search_previous[0]=0;
}
static void layout(void){
 for(unsigned context=0;context<4;context++){
    view=(UiView){0};
    if(context==0)view.save_search=true;
    else if(context==1)view.settings_open=true,view.settings_page=UI_HELP_PAGE,view.help.keyboard=true;
    else if(context==2)view.lan_ip_open=true;
    else view.drive_rename_open=true;
    assert(key_visible(&view,UI_KEY_CLEAR)==(context<2));
    if(context<2){
        for(size_t i=0;i<UI_KEY_COUNT;++i)if(key_visible(&view,i)){
            Rect a=key_rect_for(&view,i);assert(a.x>=0&&a.y>=0&&a.x+a.w<=WIDTH&&a.y+a.h<=HEIGHT);
            for(size_t j=0;j<i;++j)if(key_visible(&view,j)){
                Rect b=key_rect_for(&view,j);assert(a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y);
            }
        }
        view.key_selected=UI_KEY_CLOSE;assert(ui_move_key(&view,1,0)==UI_KEY_CLEAR);
        view.key_selected=UI_KEY_CLEAR;assert(ui_move_key(&view,-1,0)==UI_KEY_CLOSE);
    }else{
        strcpy(view.rename,"do not erase");strcpy(view.lan_ip,"10.0.0.1");
        assert(!ui_edit_query(&view,UI_KEY_CLEAR)&&!strcmp(view.rename,"do not erase")&&!strcmp(view.lan_ip,"10.0.0.1"));
    }
 }
 /* All chip counts use the same logical draw/touch rectangles and
    each control can receive focus without overlap or wrap ambiguity. */
 for(unsigned count=1;count<=CC_SUGGEST_COUNT;++count){
    view=(UiView){.save_search=true};view.search_suggestions.count=count;
    for(size_t i=0;i<UI_KEY_COUNT;++i)if(key_visible(&view,i)){
       Rect a=key_rect_for(&view,i);assert(a.x>=0&&a.y>=0&&a.x+a.w<=WIDTH&&a.y+a.h<=HEIGHT);
       for(size_t j=0;j<i;++j)if(key_visible(&view,j)){
          Rect b=key_rect_for(&view,j);assert(a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y);
       }
    }
    view.key_selected=4;assert(ui_move_key(&view,0,-1)>=UI_KEY_SUGGEST0);
    view.key_selected=UI_KEY_SUGGEST0;
    assert(ui_move_key(&view,0,1)<UI_KEY_LAYER);
    if(count>1)assert(ui_move_key(&view,1,0)==UI_KEY_SUGGEST0+1);
 }
 view=(UiView){.save_search=true,.drive_rename_open=true};
 assert(!key_visible(&view,UI_KEY_CLEAR));
 view=(UiView){.save_search=true,.upload_prompt_step=1};
 assert(!key_visible(&view,UI_KEY_CLEAR));
 /* Increasing search capacity must not enlarge slot-name or IP inputs. */
 view=(UiView){.drive_rename_open=true};memset(view.rename,'n',40);
 assert(!ui_edit_query(&view,0)&&strlen(view.rename)==40);
 view.upload_prompt_step=2;memset(view.rename,'n',240);
 assert(!ui_edit_query(&view,0)&&strlen(view.rename)==240);
 for(unsigned i=0;i<CC_SUGGEST_COUNT;++i)assert(!key_visible(&view,UI_KEY_SUGGEST0+i));
 view=(UiView){.save_search=true};memset(view.query,'a',254);
 assert(ui_edit_query(&view,0)&&strlen(view.query)==255&&!ui_edit_query(&view,0));
}
int main(void){
 layout();
 initialise("zelda");open_saved_search();
 assert(ui_search_suggestions_tick(&view));assert(!button(0)); /* idle keyboard does not trigger a full repaint */
 for(unsigned i=0;i<5;i++)assert(button(VPAD_BUTTON_B));
 assert(view.save_search&&!view.query[0]&&filter_calls==0&&!strcmp(filter,"zelda"));
 assert(click(UI_KEY_CLOSE)&&!view.query[0]&&!view.save_search);
 assert(filter_calls==1&&!filter[0]&&view.game_selected==0&&view.save_control==0&&heard==SOUND_BACK);
 assert(!saved_search_feedback_after&&view.search_revision==1);
 /* One click clears whole input, including multi-byte text; closing without
    submission takes the same reset path. */
 initialise("Pok\xc3\xa9mon");open_saved_search();
 assert(click(UI_KEY_CLEAR)&&!view.query[0]&&view.key_pulse_key==UI_KEY_CLEAR&&heard==SOUND_ERASE);
 assert(view.save_search&&!filter_calls);
 assert(click(UI_KEY_CLOSE)&&!view.save_search&&!filter[0]&&filter_calls==1);
 /* Clearing with controller focus then cancelling a new nonempty draft
    still restores the last applied search. */
 initialise("old");open_saved_search();
 view.key_selected=UI_KEY_CLOSE;assert(button(VPAD_BUTTON_RIGHT));assert(view.key_selected==UI_KEY_CLEAR);
 assert(button(VPAD_BUTTON_A)&&!view.query[0]);assert(click(0)&&!strcmp(view.query,"q"));
 assert(click(UI_KEY_CLOSE)&&!strcmp(view.query,"old")&&filter_calls==0&&view.search_revision==0);
 /* B clears a closed result catalogue and remains on it. Next B is free
    for the pre-existing Back navigation, and modal B never resets a query. */
 initialise("nintendo");unsigned b=VPAD_BUTTON_B;assert(dispatch(&b,UI_NONE)&&!b);
 assert(view.saved&&!view.query[0]&&filter_calls==1&&!filter[0]&&view.search_revision==1);
 b=VPAD_BUTTON_B;assert(!dispatch(&b,UI_NONE)&&b==VPAD_BUTTON_B);
 initialise("filter");view.save_panel=true;b=VPAD_BUTTON_B;assert(!dispatch(&b,UI_NONE)&&b==VPAD_BUTTON_B);
 initialise("filter");assert(dispatch(&(unsigned){0},UI_BACK)&&!filter[0]);
 /* Submit typed input to preserve normal filter and cue, then blank/plus
    clears without queueing fake search-feedback. */
 initialise("");open_saved_search();assert(click(0));assert(button(VPAD_BUTTON_PLUS));
 assert(!view.save_search&&!strcmp(filter,"q")&&filter_calls==1&&heard==SOUND_SEARCH&&saved_search_feedback_after);
 open_saved_search();assert(click(UI_KEY_CLEAR));assert(button(VPAD_BUTTON_PLUS));
 assert(!view.save_search&&!filter[0]&&filter_calls==2&&heard==SOUND_BACK&&!saved_search_feedback_after);
 initialise("");open_saved_search();assert(click(UI_KEY_SPACE));assert(click(UI_KEY_CLOSE));
 assert(!filter_calls&&!view.query[0]&&!view.save_search&&heard==SOUND_BACK);
 /* Real native keyboard route: suggestions activate full (long) titles,
    using the ordinary filter commit, not merely inserting display text. */
 initialise("zel");open_saved_search();assert(ui_search_suggestions_tick(&view));
 assert(view.search_suggestions.count==1&&key_visible(&view,UI_KEY_SUGGEST0));
 char title[CC_SEARCH_TITLE_CAP];strcpy(title,view.search_suggestions.text[0]);assert(strlen(title)>40);
 view.key_selected=4;assert(button(VPAD_BUTTON_UP)&&view.key_selected==UI_KEY_SUGGEST0);
 assert(button(VPAD_BUTTON_A)&&!view.save_search&&!strcmp(filter,title)&&filter_calls==1&&heard==SOUND_SEARCH);
 initialise("zel");open_saved_search();assert(ui_search_suggestions_tick(&view));
 assert(click(UI_KEY_SUGGEST0)&&!view.save_search&&!strcmp(filter,title)&&view.search_revision==1);
 initialise("zel");open_saved_search();assert(ui_search_suggestions_tick(&view));
 assert(click(UI_KEY_CLEAR)&&!view.search_suggestions.count&&!key_visible(&view,UI_KEY_SUGGEST0));
 assert(click(UI_KEY_CLOSE)&&!view.query[0]&&filter_calls==1);
 initialise("zel");open_saved_search();assert(ui_search_suggestions_tick(&view));
 assert(click(UI_KEY_CLOSE)&&!strcmp(view.query,"zel")&&!filter_calls);
 assert(cc_search_resolve("old","   ",false)==CC_SEARCH_CLEAR);
 puts("Saved search: native B, keyboard erase/clear/close, touch/IR geometry, cancellation, commit, result reload and mode isolation passed.");
}
'''
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'check.c').write_text(code,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)

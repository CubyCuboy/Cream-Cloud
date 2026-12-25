"""Real FAQ text, QR payload, native keyboard, search, pagination and touch/D-pad dispatch."""
from pathlib import Path
import json,os,re,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8'); main=(root/'main.c').read_text('utf8'); doc=(root/'help_ui.inc').read_text('utf8')
input_code=(root/'help_input.inc').read_text('utf8')
assert '#include "help_ui.inc"' in u and '#include "help_input.inc"' in main
assert 'draw_source_qr(548,163,229,CC_HELP_URL)' in doc
assert 'fit_label(235,445,566,2,ink,CC_HELP_URL)' in doc
assert 'brand_cup_cpu(cup,' in doc and 'CC_TX_HELP_SUPPORT_FREE' in doc
assert 'if(!page)help_button(settings_help,CC_TX_HELP_TITLE' in u and 'if(contains(settings_help,x,y))return UI_HELP_SETTINGS_TILE;' in u
assert 'about_help' not in u and 'UI_HELP_OPEN' not in input_code
assert 'if(page==0&&current==UI_HELP_SETTINGS_TILE)' in u
assert 'UI_SUPPORT_PAGE||view->settings_page==UI_HELP_PAGE))return -1;' in u
assert 'if(!view->cache_page&&(view->settings_page==UI_SUPPORT_PAGE||view->settings_page==UI_HELP_PAGE))return help_touch' in u
assert 'view.settings_page!=UI_HELP_PAGE && view.settings_page!=UI_SUPPORT_PAGE' in main
assert '(view.settings_page==UI_HELP_PAGE&&view.help.keyboard)' in main
assert 'draw_help(view);return;' in u
assert 'if(s->keyboard){draw_search(v);return;}' in doc
assert 'faq?view->help.draft:' in u and 'faq ? sizeof(view->help.draft)' in u
# All 147 instructions stay readable. Conservatively model 11 pixels per
# character at 16 pt and break long URLs at the same width as cloud_line.
entries={}
for line in (root/'localization_catalog.inc').read_text('utf8').splitlines()[1:]:
    m=re.fullmatch(r'CC_ITEM\((\w+), (\d+), (.*)\)',line)
    entries[m.group(1)]=json.loads('['+m.group(3)+']')
steps={i:len([k for k in entries if k.startswith(f'CC_TX_HELP_A{i}_STEP')]) for i in range(20)}
assert sum(steps.values())==147 and min(steps.values())>=7 and max(steps.values())==10
for i,n in steps.items():
    for j in range(n):
        for s in entries[f'CC_TX_HELP_A{i}_STEP{j}']:
            assert 24<=len(s)<=300 and '%' not in s
            # Split on word boundaries, breaking an unusually long URL if needed.
            lines=1;width=0
            for word in s.split():
                n=len(word)*11
                if width+n+(11 if width else 0)>690:lines+=1;width=0
                while n>690:lines+=1;n-=690
                width+=n+(11 if width else 0)
            assert lines<=5,(i,j,lines,s)
# Docs match actual local parser/device authorization, not a desktop/Web flow.
drive=(root/'drive.c').read_text('utf8'); paths=(root/'cream_paths.h').read_text('utf8'); readme=(root/'README.md').read_text('utf8')
assert '"/creamcloud-wiiu-oauth.json"' in drive and 'CREAM_CONFIG_DIR' in drive
assert '#define CREAM_APP_DIR "/wiiu/apps/Cream_Cloud"' in paths and '#define CREAM_CONFIG_DIR CREAM_APP_DIR "/confi"' in paths
assert '"installed"' in drive and '"client_id"' in drive and '"client_secret"' in drive
assert 'https://oauth2.googleapis.com/device/code' in drive and 'googleapis.com%%2Fauth%%2Fdrive.file' in drive
assert 'SD:/wiiu/apps/Cream_Cloud/confi/creamcloud-wiiu-oauth.json' in readme and 'limited-input-device' in readme
assert 'TVs and Limited Input devices' in readme and 'myaccount.google.com/connections' in readme


def cut(s,a,b):
    i=s.index(a);return s[i:s.index(b,i+len(a))]
# Use the actual keyboard rect/edit/navigation code and native touch geometry.
source=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "help_qr.h"
#include "third_party/qrcodegen.h"
static const char * const esp[CC_TX_COUNT]={
#define CC_ITEM(id,n,es,en) [id]=es,
#include "localization_catalog.inc"
#undef CC_ITEM
};
static const char * const eng[CC_TX_COUNT]={
#define CC_ITEM(id,n,es,en) [id]=en,
#include "localization_catalog.inc"
#undef CC_ITEM
};
const char *cc_text_in(CcTextId id,CcLanguageMode mode){return mode==CC_LANG_ENGLISH?eng[id]:esp[id];}
static bool english;bool cc_language_english(void){return english;}
typedef struct{int x,y,w,h;}Rect;
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
enum{WIDTH=854,HEIGHT=480};
static const Rect saved_button={36,408,177,44};
enum{UI_KEY_LAYER=26,UI_KEY_SHIFT,UI_KEY_ERASE,UI_KEY_SPACE,UI_KEY_SUBMIT,UI_KEY_CLOSE,UI_KEY_CLEAR,UI_KEY_SUGGEST0,UI_KEY_COUNT=UI_KEY_SUGGEST0+CC_SUGGEST_COUNT};
enum{UI_SUPPORT_PAGE=23,UI_HELP_PAGE=24,UI_HELP_SETTINGS_TILE=13,UI_NONE=-4,UI_BACK=-8,UI_SUPPORT_OPEN=-580,UI_HELP_OPEN=-581,
 UI_HELP_SEARCH=-582,UI_HELP_CAT_PREV=-583,UI_HELP_CAT_NEXT=-584,UI_HELP_PREV=-585,UI_HELP_NEXT=-586,UI_HELP_QR=-587,UI_HELP_SCOPE=-588,UI_HELP_ROW0=-590};
enum{VPAD_BUTTON_UP=1,VPAD_BUTTON_DOWN=2,VPAD_BUTTON_LEFT=4,VPAD_BUTTON_RIGHT=8,VPAD_BUTTON_A=16,
 VPAD_BUTTON_B=32,VPAD_BUTTON_X=64,VPAD_BUTTON_Y=128,VPAD_BUTTON_PLUS=256,VPAD_BUTTON_STICK_R=512};
enum{SOUND_OPEN,SOUND_BACK,SOUND_KEY,SOUND_SEARCH,SOUND_ERASE,SOUND_SPACE};
typedef struct { bool active; } Setup;
typedef struct {
 bool settings_open,queue_open,offer_open,delete_dialog,alerts_modal,workspace_nav,lan_ip_open,drive_rename_open,save_search,numeric_keys;
 unsigned cache_page,settings_page,settings_selected,shift_mode,upload_prompt_step,search_revision;
 size_t key_selected;uint64_t key_pulse_at,last_shift;
 CcSearchSuggestions search_suggestions;
 char settings_notice[120],lan_ip[64],rename[241],query[CC_SEARCH_TITLE_CAP];
 Setup setup;CcHelpState help;
}UiView;
static uint64_t OSGetSystemTime(void){return 1000;}
static uint64_t OSMillisecondsToTicks(unsigned ms){return ms;}
static unsigned sounds;static void audio_play(unsigned cue){(void)cue;++sounds;}
static bool saves_search_suggestions(const char *draft,CcSearchSuggestions *out){(void)draft;(void)out;return false;}
static bool help_moving;static bool ui_help_transition_active(void){return help_moving;}
'''+cut(u,'static bool search_keyboard_context(','static Rect queue_row(')+r'''
static bool keyboard_edit(UiView *v,size_t key){return ui_edit_query(v,key);}
static unsigned keyboard_cue(size_t key){(void)key;return SOUND_KEY;}
'''+cut(doc,'static const Rect help_back','static void help_button(')+r'''
static UiView view;
static bool dispatch(unsigned buttons,int hit){bool dirty=false;
'''+input_code+r'''
 if(ui_search_suggestions_tick(&view))dirty=true;
 return dirty;
}
static bool click(Rect r){return dispatch(0,help_touch(&view,r.x+r.w/2,r.y+r.h/2));}
static bool found(const CcHelpState *s,unsigned article){unsigned v[CC_HELP_ARTICLES],n=cc_help_results(s,v);for(unsigned i=0;i<n;i++)if(v[i]==article)return true;return false;}
int main(void){
 assert(!strcmp(CC_HELP_URL,"https://ko-fi.com/cuby_cuboy_dev"));
 uint8_t data[qrcodegen_BUFFER_LEN_MAX],scratch[qrcodegen_BUFFER_LEN_MAX];
 assert(qrcodegen_encodeText(CC_HELP_URL,scratch,data,qrcodegen_Ecc_MEDIUM,qrcodegen_VERSION_MIN,qrcodegen_VERSION_MAX,qrcodegen_Mask_AUTO,true));
 int size=qrcodegen_getSize(data),scale=229/(size+8),width=(size+8)*scale;
 assert(scale>=4&&548+width<=802&&163+width<397&&width<=229);
 CcHelpState s={0};unsigned ids[CC_HELP_ARTICLES];assert(cc_help_results(&s,ids)==CC_HELP_ARTICLES);
 CcSearchSuggestions suggestions={0};
 strcpy(s.draft,"json");assert(cc_help_suggestions(&s,&suggestions)&&suggestions.count);
 assert(!cc_help_suggestions(&s,&suggestions)); /* unchanged draft: no repaint */
 strcpy(s.draft,"invalid_cl");assert(cc_help_suggestions(&s,&suggestions)&&suggestions.count);
 bool keyword=false;for(unsigned i=0;i<suggestions.count;i++)keyword|=!strcmp(suggestions.text[i],"invalid_client");
 assert(keyword);
 s.title_only=true;assert(cc_help_suggestions(&s,&suggestions)&&!suggestions.count);
 s.title_only=false;strcpy(s.draft,"google");assert(cc_help_suggestions(&s,&suggestions)&&suggestions.count);
 english=true;assert(cc_help_suggestions(&s,&suggestions)&&suggestions.count);
 english=false;strcpy(s.draft,"totally-unrelated-private-query");assert(cc_help_suggestions(&s,&suggestions)&&!suggestions.count);
 strcpy(s.draft,"   ");assert(!cc_help_suggestions(&s,&suggestions)&&!suggestions.count);
 s.draft[0]=0;
 for(unsigned i=0;i<CC_HELP_ARTICLES;i++)assert(ids[i]==cc_help_order[i]);
 unsigned cached[CC_HELP_ARTICLES];assert(cc_help_results(&s,cached)==CC_HELP_ARTICLES&&!memcmp(cached,ids,sizeof(ids)));
 assert(ids[0]==15&&ids[1]==16&&ids[2]==0);
 strcpy(s.query,"conexion LAN");assert(found(&s,6));
 strcpy(s.query,"papelera 403");assert(found(&s,1)&&!found(&s,0));
 strcpy(s.query,"PERFIL RESTAURACION");assert(found(&s,4));
 strcpy(s.query,"vinculár google");assert(found(&s,0));
 strcpy(s.query,"rollback");assert(found(&s,12));
 strcpy(s.query,"google auth test users");assert(found(&s,15));
 strcpy(s.query,"json confi sd");assert(found(&s,16));
 strcpy(s.query,"invalid grant 403");assert(found(&s,17));
 strcpy(s.query,"revocar acceso");assert(found(&s,18));
 strcpy(s.query,"copiar entre cuentas");assert(found(&s,19));
 CcHelpTerms terms=cc_help_terms("árbol ARBOL");assert(terms.count==1);
 CcHelpWords words=cc_help_words("Árbol, árboles y arbolito; árbol.",&terms);
 assert(words.occurrences==4&&cc_help_bits(words.exact)==1&&cc_help_bits(words.found)==1);
 terms=cc_help_terms("403");words=cc_help_words("403 4031 403.",&terms);assert(words.occurrences==2);
 s=(CcHelpState){.title_only=true};strcpy(s.query,"json JSON");
 const CcHelpResultCache *r=cc_help_lookup(&s);assert(r->count&&r->rows[0].article==16&&r->rows[0].quality==CC_HELP_EXACT&&r->rows[0].occurrences==1&&r->rows[0].total==1);
 s.title_only=false;r=cc_help_lookup(&s);assert(r->count);unsigned json_count=0;
 for(unsigned i=0;i<r->count;i++)if(r->rows[i].article==16)json_count=r->rows[i].occurrences;
 assert(json_count>1);
 strcpy(s.query,"client_secret");s.title_only=true;assert(!found(&s,16));s.title_only=false;assert(found(&s,16));
 strcpy(s.query,"papelera 403");r=cc_help_lookup(&s);assert(r->count&&r->rows[0].article==1&&r->rows[0].quality==CC_HELP_EXACT);
 strcpy(s.query,"credentials");r=cc_help_lookup(&s);assert(r->count&&r->rows[0].english);
 strcpy(s.query,"configur");r=cc_help_lookup(&s);assert(r->count);bool close=false;for(unsigned i=0;i<r->count;i++)close|=r->rows[i].quality==CC_HELP_CLOSE;assert(close);
 strcpy(s.query,"rollback");r=cc_help_lookup(&s);assert(r->count);for(unsigned i=0;i<r->count;i++)if(r->rows[i].article==12)assert(r->rows[i].quality==CC_HELP_RELATED&&r->rows[i].occurrences==0);
 strcpy(s.query,"json noexistxyz");r=cc_help_lookup(&s);assert(r->count&&r->rows[0].quality==CC_HELP_PARTIAL);
 s=(CcHelpState){.title_only=true};strcpy(s.query,"Google");assert(cc_help_lookup(&s)->english==false);
 english=true;assert(cc_help_lookup(&s)->english==true);english=false;
 s=(CcHelpState){0};
 for(unsigned i=1;i<=CC_HELP_ARTICLES;i++){
    s.article=i;s.step_page=0;
    unsigned n=cc_help_step_count(i);assert(n>=7&&n<=CC_HELP_MAX_STEPS);
    const unsigned pages=cc_help_step_pages(i);assert(pages==(n+1)/2);
    for(unsigned j=1;j<pages;j++)assert(cc_help_turn(&s,0,1)&&s.step_page==j);
    assert(!cc_help_turn(&s,0,1));while(s.step_page)assert(cc_help_turn(&s,0,-1));
    assert(!cc_help_turn(&s,0,-1));
 }
 s.article=0;
 strcpy(s.query,"xyzzy-qqqq-987654321");assert(!cc_help_results(&s,ids));
 s=(CcHelpState){.category=6};assert(cc_help_results(&s,ids)==1&&ids[0]==10);
 strcpy(s.query,"google");assert(!cc_help_results(&s,ids));
 cc_help_query_begin(&s);strcpy(s.draft,"launch");cc_help_query_end(&s,false);assert(!strcmp(s.query,"google")&&s.category==6);
 cc_help_query_begin(&s);strcpy(s.draft,"QR");cc_help_query_end(&s,true);assert(!strcmp(s.query,"QR")&&s.category==0&&found(&s,0));
 /* Navigate production input from About. Open Support and return; QR never acts. */
 view.settings_open=true;view.settings_page=7;
 assert(dispatch(0,UI_SUPPORT_OPEN)&&view.settings_page==UI_SUPPORT_PAGE);
 assert(help_touch(&view,610,200)==UI_NONE);assert(help_touch(&view,450,389)==UI_NONE);
 assert(click(help_back)&&view.settings_page==7&&view.settings_selected==0);
 assert(!dispatch(0,UI_HELP_OPEN)); /* no FAQ in About */
 view.settings_page=0;view.settings_selected=UI_HELP_SETTINGS_TILE;
 assert(dispatch(VPAD_BUTTON_A,UI_NONE)&&view.settings_page==UI_HELP_PAGE);
 assert(view.help.focus==0&&view.help.page==0);
 assert(dispatch(VPAD_BUTTON_DOWN,UI_NONE)&&view.help.focus==1);
 assert(dispatch(VPAD_BUTTON_A,UI_NONE)&&view.help.title_only);
 assert(click(help_scope)&&!view.help.title_only&&view.help.focus==1);
 assert(dispatch(VPAD_BUTTON_DOWN,UI_NONE)&&view.help.focus==2);
 assert(dispatch(VPAD_BUTTON_RIGHT,UI_NONE)&&view.help.category==1);
 assert(dispatch(VPAD_BUTTON_DOWN,UI_NONE)&&view.help.focus==3);
 assert(dispatch(VPAD_BUTTON_A,UI_NONE)&&view.help.article==16);
 assert(help_touch(&view,help_page_prev.x+10,help_page_prev.y+10)==UI_NONE);
 assert(click(help_page_next)&&view.help.step_page==1);
 assert(click(help_qr_open)&&view.help.qr&&view.help.step_page==1);
 assert(help_touch(&view,550,120)==UI_NONE&&help_touch(&view,help_page_next.x+10,help_page_next.y+10)==UI_NONE);
 help_moving=true;assert(!dispatch(VPAD_BUTTON_B,UI_NONE)&&view.help.qr);help_moving=false;
 assert(dispatch(VPAD_BUTTON_B,UI_NONE)&&!view.help.qr&&view.help.article==16&&view.help.step_page==1);
 assert(click(help_page_next)&&view.help.step_page==2);
 assert(click(help_page_next)&&view.help.step_page==3);
 assert(help_touch(&view,help_page_next.x+10,help_page_next.y+10)==UI_NONE);
 assert(dispatch(VPAD_BUTTON_B,UI_NONE)&&!view.help.article&&view.help.focus==3&&view.help.category==1);
 assert(click(help_search)&&view.help.keyboard);
 strcpy(view.query,"game-search-untouched");strcpy(view.rename,"rename-untouched");
 /* Type q, r through actual native keyboard hit rectangles. */
 assert(click(key_rect_for(&view,0)));assert(click(key_rect_for(&view,3)));
 assert(!strcmp(view.help.draft,"qr")&&!strcmp(view.query,"game-search-untouched")&&!strcmp(view.rename,"rename-untouched"));
 assert(click(key_rect_for(&view,UI_KEY_SUBMIT))&&!view.help.keyboard&&!strcmp(view.help.query,"qr")&&view.help.category==0);
 assert(click(help_search)&&view.help.keyboard);assert(dispatch(VPAD_BUTTON_B,UI_NONE));
 assert(click(key_rect_for(&view,UI_KEY_CLOSE))&&!view.help.keyboard&&!strcmp(view.help.query,"qr"));
 /* Delete all text and close without sending an empty search. */
 unsigned before=view.search_revision;
 assert(click(help_search));assert(dispatch(VPAD_BUTTON_B,UI_NONE));assert(dispatch(VPAD_BUTTON_B,UI_NONE));
 assert(click(key_rect_for(&view,UI_KEY_CLOSE))&&!view.help.query[0]&&!view.help.keyboard);
 assert(view.search_revision==before+1&&cc_help_results(&view.help,ids)==CC_HELP_ARTICLES);
 assert(click(help_search)&&view.help.keyboard);
 assert(click(key_rect_for(&view,0)));assert(click(key_rect_for(&view,3)));
 assert(click(key_rect_for(&view,UI_KEY_SUBMIT))&&!strcmp(view.help.query,"qr"));
 assert(click(help_scope)&&view.help.title_only);
 assert(click(help_search)&&click(key_rect_for(&view,UI_KEY_CLEAR))&&!view.help.draft[0]);
 assert(click(key_rect_for(&view,UI_KEY_CLOSE))&&!view.help.query[0]&&!view.help.title_only);
 assert(click(help_search)&&click(key_rect_for(&view,0)));
 assert(click(key_rect_for(&view,UI_KEY_SUBMIT))&&view.help.query[0]);
 assert(click(help_scope)&&view.help.title_only);
 assert(dispatch(VPAD_BUTTON_B,UI_NONE)&&!view.help.query[0]&&!view.help.title_only&&view.settings_page==UI_HELP_PAGE);
 assert(cc_help_results(&view.help,ids)==CC_HELP_ARTICLES);
 assert(click(help_page_next)&&view.help.page==1);assert(click(help_page_next)&&view.help.page==2);assert(click(help_page_next)&&view.help.page==3);assert(click(help_page_next)&&view.help.page==4);
 assert(help_touch(&view,help_page_next.x+10,help_page_next.y+10)==UI_NONE);
 assert(click(help_row(3))&&view.help.article==15);assert(dispatch(VPAD_BUTTON_B,UI_NONE)&&view.help.page==4);
 /* Select an actual Tutoriales chip, not a direct article bypass. */
 assert(click(help_search));strcpy(view.help.draft,"json");assert(ui_search_suggestions_tick(&view));
 assert(view.search_suggestions.count&&key_visible(&view,UI_KEY_SUGGEST0));
 char picked[CC_HELP_QUERY];strcpy(picked,view.search_suggestions.text[0]);
 assert(click(key_rect_for(&view,UI_KEY_SUGGEST0))&&!view.help.keyboard&&!strcmp(view.help.query,picked));
 assert(cc_help_results(&view.help,ids)>0);
 assert(dispatch(VPAD_BUTTON_B,UI_NONE)&&!view.help.query[0]);
 assert(click(help_search));strcpy(view.help.draft,"tok");assert(ui_search_suggestions_tick(&view));
 assert(view.search_suggestions.count);view.key_selected=4;
 assert(dispatch(VPAD_BUTTON_UP,UI_NONE)&&view.key_selected>=UI_KEY_SUGGEST0);
 strcpy(picked,view.search_suggestions.text[view.key_selected-UI_KEY_SUGGEST0]);
 assert(dispatch(VPAD_BUTTON_A,UI_NONE)&&!view.help.keyboard&&!strcmp(view.help.query,picked));
 assert(dispatch(VPAD_BUTTON_B,UI_NONE)&&!view.help.query[0]);
 /* Category Cloud has five guides, so last page has only one actual hit. */
 view.help.category=1;view.help.page=0;view.help.focus=2;assert(click(help_page_next));
 assert(help_touch(&view,help_row(1).x+10,help_row(1).y+10)==UI_NONE);
 assert(dispatch(VPAD_BUTTON_B,UI_NONE)&&view.settings_page==0&&view.settings_selected==UI_HELP_SETTINGS_TILE);
 assert(dispatch(0,UI_HELP_SETTINGS_TILE)&&view.settings_page==UI_HELP_PAGE);
 help_moving=true;assert(!dispatch(VPAD_BUTTON_DOWN,UI_NONE)&&view.help.focus==0);help_moving=false;
 puts("Help: 20 bilingual guides, ranked actual mentions, title/content scope, variable paging, independent keyboard, QR/Back and transition input ownership.");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(source,'utf8')
 qr=root/'third_party/qrcodegen.c'
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c',str(qr)] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c',str(qr),'-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

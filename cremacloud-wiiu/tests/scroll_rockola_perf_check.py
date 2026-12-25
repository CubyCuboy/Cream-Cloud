"""Actual Rockola row painter: static chrome skipped, exposed-strip work culled."""
from pathlib import Path
import shutil,subprocess,tempfile,os
r=Path(__file__).resolve().parents[1];ui=(r/'ui.c').read_text('utf8')
def cut(a,b):
    i=ui.index(a);return ui[i:ui.index(b,i+len(a))]
geom=cut('static const Rect rockola_frame=','static int rockola_action_width')
painter=cut('static struct {\n    bool valid,remote,paused,has_parent;','static void draw_rest_order(')
assert 'case SC_ROCKOLA:draw_rockola(v);break;' in ui
assert '(v->resting&&k!=SC_ROCKOLA)' in ui
assert 'const bool retain_rockola=renderer&&!sc_frame_only&&sc_nav.active&&sc_nav.kind==SC_ROCKOLA' in ui
assert 'scroll_tile_capture(SC_ROCKOLA,rockola_viewport,count,sc_context(view));' in painter
assert 'if(!sc_row_visible(row))continue;' in painter
assert 'sc_card_copy(row,index,edge,fill)' in painter
assert 'sc_card_store(row,index);' in painter
assert 'Rect position={feature.x+(feature.w-118)/2,proto_save_modal.y+5,118,20};' in ui
assert 'context_game_zone={cp.x+6,cp.y+8,cp.w-12,200}' in ui
assert 'ICON_NETWORK,ICON_INFO,ICON_NOTCH,ICON_CONTROLLER,ICON_UPDATE' in ui
src=r"""
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include "now_playing_state.h"
typedef struct {int x,y,w,h;} Rect;
typedef struct {unsigned kind;} FocusTarget;
typedef struct {
 bool resting,rest_rockola,rest_controller_menu,rest_order_phase,rest_volume_open,rest_seek_open,rest_sleep_prompt,
      queue_open,alerts_modal,offer_open,drop_plan,now_playing,update_layer,wiimote_control;
 struct{FocusTarget target;} concentration;
 NowPlayingState now_music;
 uint64_t rest_started;size_t rest_rockola_cursor;char rest_music_notice[160];
} UiView;
enum{WIDTH=854,HEIGHT=480,UI_ROCKOLA_ROWS=5,ICON_SPEAKER,ICON_FOLDER,ICON_CHECK,ICON_STOP,
 CC_TX_JUKEBOX_0907,CC_TX_SD_UNAVAILABLE_0913,CC_TX_FOLDER_0274,CC_TX_ROCKOLA_FAVORITE,CC_TX_ROCKOLA_MARK,
 CC_TX_INCLUDE_0509,CC_TX_EXCLUDE_0455,CC_TX_NO_COMPATIBLE_TRACKS_0638,CC_TX_READING_SD_FOLDER_0568,
 CC_TX_X_FAVORITE_Y_EXCLUDE_INCLUDE_A_PLAY_1110,CC_TX_PREPARING_TRACK_0782,CC_TX_B_CANCEL_0207,CC_TX_B_BACK_0208,
 CC_TX_L_PARENT_FOLDER_0529,CC_TX_ZR_RETURN_TO_LIBRARY_1160};
typedef enum {MUSIC_PICK_TRACK,MUSIC_PICK_FOLDER} MusicPickerKind;
enum{AUDIO_ROCKOLA_FAVORITE=1,AUDIO_ROCKOLA_EXCLUDED=2};
static unsigned appearance_rev,order,lang,rows,headers,footers,captures,copies,stores,music_revision,clears,album_draws;
static size_t tracks=80;static bool busy,paused,parent,sc_partial_rows,capture;
static void *renderer=(void*)1;
static uint32_t border=1,accent=2,cream=3,beige=4,ink=5,muted=6,background=7;
static char path[64]="/songs";
static size_t audio_rockola_count(void){return tracks;}
static const char*audio_picker_folder(void){return path;}
static bool audio_picker_busy(void){return busy;}
static bool audio_picker_scanning(void){return busy;}
static bool audio_picker_has_parent(void){return parent;}
static bool audio_paused_music(void){return paused;}
static unsigned audio_music_order(void){return order;}
static unsigned audio_music_revision(void){return music_revision;}
static const uint32_t local_art[]={0x123456ff};
static const uint32_t *audio_music_art(bool rest,unsigned *w,unsigned *h){assert(rest);*w=*h=1;return local_art;}
static void album_blit(Rect r,const uint32_t *art,unsigned w,unsigned h){assert(r.w==47&&r.h==35&&art==local_art&&w==1&&h==1);++album_draws;}
static void sc_card_clear(bool release){assert(!release);++clears;}
static unsigned cc_language_mode(void){return lang;}
static const char*music_order_caption(void){return "order";}
static const char*cc_text(unsigned k){(void)k;return "text";}
static MusicPickerKind audio_rockola_kind(size_t i){return i==0?MUSIC_PICK_FOLDER:MUSIC_PICK_TRACK;}
static bool audio_rockola_is_builtin(size_t i){return i==1;}
static unsigned audio_rockola_flags(size_t i){return i==3?1:0;}
static bool audio_rockola_current(size_t i){return i==2;}
static const char*audio_rockola_name(size_t i){(void)i;++rows;return "song";}
static unsigned icon_mix(unsigned a,unsigned b,unsigned x){return a+b+x;}
static void card(Rect r,unsigned a,unsigned b){if(r.y==71)++headers;}
static void pill(Rect r,int a,unsigned b){}
static void action_icon(int x,int y,int n,int k,unsigned tone){}
static void fit_label(int x,int y,int w,int z,unsigned t,const char*text){}
static void music_order_glyph(int x,int y,unsigned t){}
static void rockola_cup_icon(Rect r){}
static void rockola_star(int x,int y,bool selected){}
static void rockola_meter_cpu(Rect r){}
static void progress_bar(Rect r,int x,unsigned t){}
static void shortcut_id(Rect r,int k){++footers;}
static bool sc_card_copy(Rect r,size_t index,unsigned a,unsigned b){++copies;return false;}
static void sc_card_store(Rect r,size_t i){++stores;}
static void audio_scroll_step(bool h,int d){}
static Rect exposed;static bool stripe;
#define CC_SCROLL_PLANES
static Rect sc_cached_begin(int k,Rect r,int h,int px,size_t count){return stripe?exposed:r;}
static void sc_cached_end(void){}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return SC_ROCKOLA;}
static int sc_context(const UiView *v){return 7;}
static void scroll_tile_capture(int k,Rect r,size_t n,int ctx){assert(k==SC_ROCKOLA&&n==tracks&&ctx==7);++captures;}
"""+geom+r"""
static size_t ui_rockola_first(size_t c,size_t n){size_t f=c>=5?c-4:0;return n>5&&f>n-5?n-5:f;}
static Rect rockola_exclude(Rect r){return(Rect){r.x+r.w-94,r.y+5,86,r.h-10};}
static Rect rockola_favorite(Rect r){return(Rect){r.x+r.w-190,r.y+5,88,r.h-10};}
"""+painter+r"""
int main(void){
 UiView v={.resting=true,.rest_rockola=true,.rest_started=100};
 draw_rockola(&v);
 assert(headers==1&&footers==2&&rows==5&&captures==1&&copies==5&&stores==5);
 assert(rockola_chrome_matches(&v));
 v.rest_rockola_cursor=1;assert(rockola_chrome_matches(&v));
 busy=true;assert(!rockola_chrome_matches(&v));busy=false;
 order++;assert(!rockola_chrome_matches(&v));order--;
 strcpy(path,"/changed");assert(!rockola_chrome_matches(&v));strcpy(path,"/songs");
 strcpy(v.rest_music_notice,"new");assert(!rockola_chrome_matches(&v));v.rest_music_notice[0]=0;
 v.rest_order_phase=true;assert(!rockola_chrome_matches(&v));v.rest_order_phase=false;
 /* The new real track-art and playback revision fences invalidate cached
    row artwork; ordinary scroll remains retained. */
 assert(album_draws==1);
 ++v.now_music.art_revision;assert(!rockola_chrome_matches(&v));--v.now_music.art_revision;
 ++music_revision;assert(!rockola_chrome_matches(&v));--music_revision;
 assert(rockola_chrome_matches(&v));
 ++v.now_music.art_revision;++music_revision;
 headers=footers=rows=captures=copies=stores=album_draws=0;
 draw_rockola(&v);
 assert(clears==1&&album_draws==1&&rockola_chrome_matches(&v));
 assert(headers==1&&footers==2&&rows==5&&captures==1&&copies==5&&stores==5);
 /* Simulated scroll-only exposed stripe: actual painter invokes no
    header/footer/whole-screen work and measures only nearby row text. */
 sc_partial_rows=true;sc_owner=SC_ROCKOLA;sc_key=7;sc_pan.p=8;
 stripe=true;exposed=(Rect){52,rockola_viewport.y+rockola_viewport.h-8,720,8};
 rows=copies=stores=0;draw_rockola(&v);
 assert(headers==1&&footers==2&&captures==1&&rows>0&&rows<=2&&copies<=2&&stores<=2);
 stripe=false;rows=0;draw_rockola(&v);assert(rows==6&&headers==1&&footers==2);
 puts("Rockola production painter: exact row-only route and <=2 exposed-stripe labels vs 6 full; chrome-change fences.");
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(src,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

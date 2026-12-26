"""Compile actual focus catalog and dispatch with isolated model fixtures."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8');start=ui.index('unsigned ui_save_actions(');actions=ui[start:ui.index('static Rect save_panel_button(',start)]
fixture=r'''
#include <assert.h>
#include <stdio.h>
#include "ui.h"
#include "localization.h"
#include "drive.h"
#include "audio.h"
#include "saves.h"
#include "file_browser.h"
#include "update.h"
static UpdateView up;static DriveView d;static BrowserView f;static BrowserEntry file;static MediaItem media;static SaveItem profile;
static char cloud_id[64]="id_1";static size_t selected_media,selected_cloud;static unsigned chosen_bank,previews;static bool rename_ok=true,trash_ok=true,game_favorite=false,game_loading=false,game_filter_busy=false;
uint64_t OSGetSystemTime(void){return 12345;}
const UpdateView *update_view(void){return &up;}
static bool up_parked=false;
bool update_ready_fence(void){return up.phase==UPDATE_READY&&!up_parked;}
const DriveView *drive_view(void){return &d;}
const BrowserView *file_browser_view(void){return &f;}
bool file_browser_entry_openable(const BrowserEntry *e){return e->folder||e->size>0;}
bool lan_transfer_active(void){return false;}
bool media_folder_view(void){return false;}
bool media_loading(void){return false;}
size_t media_count(void){return 1;}
size_t media_selected(void){return selected_media;}
void media_select(size_t i){selected_media=i;}
const MediaItem *media_item(size_t i){return i==0?&media:NULL;}
bool drive_cloud_loading(void){return false;}
bool drive_cloud_media(void){return false;}
const char *drive_cloud_item_id(size_t i){return i==0?cloud_id:NULL;}
bool drive_cloud_item_can_rename(size_t i){return i==0&&rename_ok;}
bool drive_cloud_item_can_trash(size_t i){return i==0&&trash_ok;}
void drive_choose(size_t i){selected_cloud=i;}
bool saves_loading(void){return game_loading;}
bool saves_filter_busy(void){return game_filter_busy;}
size_t saves_accounts(uint32_t ids[12],char names[12][64]){ids[0]=0x80000001;strcpy(names[0],"fixture");return 1;}
uint32_t saves_favorite_account(void){return 0;}
size_t saves_profile_count(void){return 1;}
bool saves_export_profile(size_t i,uint32_t *id,const char **name){*id=0x80000001;*name="fixture";return i==0;}
const SaveItem *saves_profile(size_t i){return i==0?&profile:NULL;}
bool saves_export_info(size_t i,SaveExport *s){s->title_id=0x5000012345678ull;s->usb=false;strcpy(s->game,"fixture");return i==0;}
size_t saves_game_count(void){return 1;}
bool saves_game_favorite(size_t i){(void)i;return game_favorite;}
unsigned ui_update_sheet(const UiView *v){(void)v;return 0;}
bool ui_cloud_entrance_active(const UiView *v){(void)v;return false;}
bool ui_concentration_rect(const UiView *v,int row,int x,int y,CcFocusRect *r){(void)v;(void)row;(void)x;(void)y;*r=(CcFocusRect){10,130,200,50};return true;}
void ui_scroll_abort(int i){(void)i;}
void audio_play(SoundCue c){(void)c;}
const char *cc_text(CcTextId id){(void)id;return "synthetic";}
bool audio_has_tracks(void){return true;}
bool audio_music_output_available(void){return true;}
static MusicOrder order=MUSIC_ORDER_SEQUENTIAL;
MusicOrder audio_music_order(void){return order;}
bool audio_set_music_order(MusicOrder value){order=value;return true;}
unsigned audio_effect_bank(void){return chosen_bank;}
unsigned audio_effect_choice(SoundCue c){(void)c;return chosen_bank;}
bool audio_choose_effect_bank(SoundCue c,unsigned b){assert(c==SOUND_KEY);chosen_bank=b;return true;}
bool audio_choose_global_effect_bank(unsigned b){chosen_bank=b;return true;}
void audio_preview_cue(SoundCue c){assert(c==SOUND_KEY||c==SOUND_MOVE);previews++;}
int ui_touch(int x,int y,const UiView *v){(void)x;(void)y;(void)v;return UI_NONE;}
'''+actions+r'''
#include "concentration_input.inc"
static UiView v;
static int find(CcFocusTarget t,int command){for(unsigned i=0;i<t.count;i++)if(t.actions[i].command==command)return i;return -1;}
static CcFocusTarget open_target(unsigned kind){CcFocusTarget t=concentration_target(&v,0,false);assert(t.kind==kind);assert(concentration_open(&v,t,90,140,123));return t;}
int main(void){
 int hit=UI_NONE;strcpy(media.path,"sd:/fixture/photo.png");strcpy(media.name,"photo.png");d.linked=true;
 strcpy(f.path,"sd:/fixtures");f.entries=&file;f.count=1;file.removable=true;file.folder=true;strcpy(file.name,"test-folder");
 v.files_open=true;up.phase=UPDATE_READY;assert(concentration_target(&v,0,false).kind==0);up_parked=true;assert(concentration_target(&v,0,false).kind==CC_FOCUS_FILE);up.phase=UPDATE_IDLE;up_parked=false;CcFocusTarget t=open_target(CC_FOCUS_FILE);assert(find(t,UI_FILES_DELETE)>=0);
 file.removable=false;assert(!concentration_execute(&v,find(t,UI_FILES_DELETE),&hit)&&hit==UI_NONE);
 file.removable=true;assert(concentration_execute(&v,find(t,UI_FILES_DELETE),&hit)&&hit==UI_FILES_DELETE&&!v.concentration.target.kind);
 v=(UiView){.gallery=true};t=open_target(CC_FOCUS_MEDIA);assert(concentration_execute(&v,find(t,UI_MEDIA_INFO),&hit)&&hit==UI_MEDIA_INFO&&selected_media==0);
 v=(UiView){.cloud=true,.cloud_workspace=true};d.page=DRIVE_CLOUD;d.count=1;d.kinds[0]=DRIVE_ZIP;t=open_target(CC_FOCUS_CLOUD);
 strcpy(cloud_id,"replacement");hit=UI_NONE;assert(!concentration_execute(&v,find(t,UI_DRIVE_TRASH),&hit)&&hit==UI_NONE);
 strcpy(cloud_id,"id_1");trash_ok=false;assert(!concentration_execute(&v,find(t,UI_DRIVE_TRASH),&hit));
 trash_ok=true;assert(concentration_execute(&v,find(t,UI_DRIVE_TRASH),&hit)&&hit==UI_DRIVE_TRASH&&selected_cloud==0);
 v=(UiView){.saved=true};t=open_target(CC_FOCUS_GAME);assert(t.count==8&&find(t,UI_SEND_LAN)>=0&&find(t,UI_SAVE_COPY_ACCOUNT)>=0&&find(t,UI_SAVE_MANAGE)<0&&find(t,UI_SAVE_PANEL_PROFILES)<0);
 /* Actual canonical menu and actual concentration entrypoint agree for all
    eight commands, labels, availability, favorite/busy model changes. */
 unsigned n=0;bool glyphs[10]={0};
 for(unsigned layer=0;layer<SAVE_CONTEXT_LAYERS;layer++){
   const int *cmds;unsigned c=ui_save_actions(layer,&cmds);
   for(unsigned j=0;j<c;j++,n++){
     UiSaveAction a=ui_save_action(0,cmds[j],false);
     assert(a.command==t.actions[n].command&&a.label==(unsigned)t.actions[n].label&&a.enabled==t.actions[n].enabled);
     assert(a.glyph<10&&!glyphs[a.glyph]);glyphs[a.glyph]=true;
   }
 }
 assert(n==8&&ui_save_action(0,UI_SAVE_REVIEW,false).glyph==SAVE_GLYPH_RESTORE&&
        ui_save_action(0,UI_SAVE_VERSION_HISTORY,false).glyph==SAVE_GLYPH_HISTORY&&
        ui_save_action(0,UI_SAVE_FAVORITE,false).glyph==SAVE_GLYPH_STAR&&
        ui_save_action(0,UI_SAVE_COPY_ACCOUNT,false).glyph==SAVE_GLYPH_COPY_SEND);
 d.busy=true;assert(!ui_save_action(0,UI_SAVE_VERSION_HISTORY,false).enabled&&!ui_save_action(0,UI_SAVE_COPY_ACCOUNT,false).enabled);
 hit=UI_NONE;assert(!concentration_execute(&v,find(t,UI_SAVE_VERSION_HISTORY),&hit)&&hit==UI_NONE);
 d.busy=false;d.restore.pending=true;assert(!ui_save_action(0,UI_SAVE_COPY_ACCOUNT,false).enabled);d.restore.pending=false;game_favorite=true;t=concentration_target(&v,0,false);
 assert((unsigned)t.actions[find(t,UI_SAVE_FAVORITE)].label==ui_save_action(0,UI_SAVE_FAVORITE,false).label);
 game_favorite=false;
 assert(!ui_save_action(0,UI_MARK,true).enabled);
 UiView filtered={.saved=true,.account_games=true};
 CcFocusTarget account_games=concentration_target(&filtered,0,false);
 assert(account_games.kind==CC_FOCUS_GAME&&account_games.count==8&&!account_games.actions[find(account_games,UI_MARK)].enabled);
 assert(concentration_execute(&v,find(t,UI_SEND_LAN),&hit)&&hit==UI_SEND_LAN&&v.save_panel&&v.save_panel_layer==0&&v.save_panel_choice==1);
 v=(UiView){.saved=true};t=open_target(CC_FOCUS_GAME);
 assert(concentration_execute(&v,find(t,UI_SAVE_COPY_ACCOUNT),&hit)&&hit==UI_SAVE_COPY_ACCOUNT&&v.save_panel_layer==0&&v.save_panel_choice==3);
 v=(UiView){.saved=true};t=open_target(CC_FOCUS_GAME);
 assert(concentration_execute(&v,find(t,UI_SAVE_VERSION_HISTORY),&hit)&&hit==UI_SAVE_VERSION_HISTORY&&v.save_panel&&v.save_panel_layer==1&&v.save_panel_choice==1);
 v=(UiView){.saved=true};t=open_target(CC_FOCUS_GAME);
 assert(concentration_execute(&v,find(t,UI_MARK),&hit)&&hit==UI_MARK&&v.save_panel&&v.save_panel_layer==1&&v.save_panel_choice==3);
 v=(UiView){.saved=true,.save_detail=true};t=open_target(CC_FOCUS_PROFILE);assert(concentration_execute(&v,find(t,UI_MARK),&hit)&&hit==UI_MARK);
 v=(UiView){.saved=true,.save_accounts=true};t=open_target(CC_FOCUS_ACCOUNT);assert(concentration_execute(&v,find(t,UI_ACCOUNT_FAVORITE),&hit)&&hit==UI_ACCOUNT_FAVORITE);
 v=(UiView){.connections_open=true,.connection_count=1};strcpy(v.connections[0].device.host,"127.0.0.1");v.connections[0].device.port=8765;t=open_target(CC_FOCUS_PEER);
 v.lan_private_ips=true;assert(!concentration_execute(&v,find(t,UI_LAN_PEER_IP0),&hit));
 assert(concentration_execute(&v,find(t,UI_DROP_LINK),&hit)&&hit==UI_DROP_LINK);
 v=(UiView){.settings_open=true,.settings_page=UI_EFFECTS_PAGE,.settings_selected=2};t=concentration_target(&v,0,true);
 assert(t.kind==CC_FOCUS_EFFECT&&t.count==AUDIO_EFFECT_CHOICE_COUNT&&concentration_open(&v,t,-1,-1,125));
 hit=UI_NONE;assert(concentration_execute(&v,2,&hit)&&chosen_bank==2&&previews==1&&v.concentration.target.kind==CC_FOCUS_EFFECT&&hit==UI_NONE);
 assert(concentration_execute(&v,4,&hit)&&chosen_bank==4&&previews==2&&v.concentration.target.kind==CC_FOCUS_EFFECT&&hit==UI_NONE);
 v=(UiView){.resting=true};
 t=concentration_target(&v,UI_REST_ORDER_OPEN,false);
 assert(t.kind==CC_FOCUS_ORDER&&t.short_hit==UI_REST_ORDER_OPEN&&t.count==3);
 bool dirty=false;CcFocusHold touch={0};
 assert(concentration_poll(&v,&touch,t,true,true,false,50,145,100,&dirty)==CC_FOCUS_DEFER);
 assert(concentration_poll(&v,&touch,(CcFocusTarget){0},false,true,false,52,146,580,&dirty)==CC_FOCUS_LONG);
 assert(v.concentration.target.kind==CC_FOCUS_ORDER&&v.concentration.source.x==10&&dirty);
 assert(concentration_poll(&v,&touch,(CcFocusTarget){0},false,false,false,52,146,588,&dirty)==CC_FOCUS_SWALLOW);
 hit=UI_NONE;assert(concentration_execute(&v,2,&hit)&&order==MUSIC_ORDER_MANUAL&&hit==UI_NONE);
 v=(UiView){.settings_open=true,.settings_page=2,.settings_selected=12};
 t=concentration_target(&v,12,false);assert(t.kind==CC_FOCUS_ORDER);
 assert(concentration_poll(&v,&concentration_ir,t,true,true,false,50,145,1000,&dirty)==CC_FOCUS_DEFER);
 assert(concentration_poll(&v,&concentration_ir,(CcFocusTarget){0},false,true,false,70,146,1480,&dirty)==CC_FOCUS_LONG);
 assert(v.concentration.target.kind==CC_FOCUS_ORDER);
 assert(concentration_poll(&v,&concentration_ir,(CcFocusTarget){0},false,false,false,70,146,1490,&dirty)==CC_FOCUS_SWALLOW);
 assert(concentration_execute(&v,1,&hit)&&order==MUSIC_ORDER_SHUFFLE);
 puts("Concentration catalog: 9 actual contexts, command-only dispatch, stale Drive ID/private IP guards, file delete availability and repeated bank previews.");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.c').write_text(fixture,'utf8')
 cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(root),'check.c','/link','/STACK:16777216'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)

#include "restore_feedback.h"
#include "cream_paths.h"
#include "cloud_entrance.h"
#include "cloud_size.h"
#include "update_motion.h"
#include "workspace_slide.h"
#include "gallery_slide.h"
#include "gallery_focus.h"
#include "appearance_theme.h"
#include "wallpaper_render.h"
#include "status_hud.h"
#include "input_preferences.h"
#include "control_dpad.h"
#include "rest_steam.h"
#include "brand_cup_art.h"
#include <errno.h>
#include "file_browser.h"
#include "ui.h"
#include "activity_peer.h"
#include "movement_archive.h"
#include "cover_residency.h"
#include "localization.h"
#include "credits_catalog.h"
#include "drive.h"
#include "media.h"
#include "video.h"
#include "video_clock.h"
#include "speedtest.h"
#include "update.h"
#include <time.h>
#include "third_party/qrcodegen.h"
#include "perf.h"
#include "runtime_health.h"
#include "saves.h"
#include "audio.h"
#include "album_raster.h"

#include <SDL.h>
#include <SDL_ttf.h>
#include <png.h>
#include <coreinit/memory.h>
#include <limits.h>
#include <math.h>

#include <coreinit/cache.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/screen.h>
#include <coreinit/time.h>
#include <coreinit/thread.h>
#include <stdint.h>
#include <proc_ui/procui.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <whb/log.h>

enum { WIDTH = 854, HEIGHT = 480, ROWS_SHOWN = 4, ROW_STEP = 46 };
typedef struct { int x, y, w, h; } Rect;
#include "material_clip.h"
static CcContentClip content_clip;
#define CC_SC_CONTENT_CLIP 1
#include "switch_motion.h"
static CcSwitchMotion switch_motion[CC_SWITCH_COUNT];
static unsigned switch_context;
static bool switch_reduced;

#include "capture_layout.h"
#include "gallery_ui_helpers.h"
#include "scroll_plane.h"
#define CC_SCROLL_PLANES
static Rect sc_cached_begin(int,Rect,int,int,size_t);
static void sc_cached_end(void);
static int np_touch(const UiView *,int,int);
#include "scroll_viewport.inc"
static bool compact_drawer; /* classic rail is the default for legacy installs */
#include "drawer_motion.h"
#include "appearance_document.h"
#include "rest_controller_power.h"
#include "workspace_width.h"
#define CC_NATIVE_PANE
static bool pane_wide;
static DrawerMotion rail_motion;
static const Rect drawer_grip={0,DRAWER_GRIP_Y,DRAWER_GRIP_W,DRAWER_GRIP_H};
bool ui_drawer_enabled(void){return compact_drawer;}
static Rect rail_tab(void){Rect r=drawer_grip;r.x=rail_motion.px;return r;}
#include "home_layout.h"
static Rect home_tile(unsigned i){return home_tile_box(compact_drawer,i);}
static Rect proto_nav_row(unsigned index){return (Rect){8,79+(int)index*46,146,39};}
static const Rect proto_nav_toggle = {8,445,146,29};
static void player_pause_glyph(int x,int y,uint32_t color);
static void player_skip_glyph(int x,int y,bool forward,uint32_t color);
static void player_repeat_glyph(int x,int y,uint32_t color);
static const Rect rest_lcd_button={801,54,48,35};
static const Rect rest_battery_badge={520,54,275,35};
static const Rect corner_clock={786,4,64,44};
static void draw_rest_controllers(const UiView *view);
enum { HUD_EDGE=8, HUD_TOP=4, HUD_SIDE=44 };
/* One hit target for the coffee and + capsule. Both fit above the notch sheet. */
static const Rect rest_hold_button={10,3,52,56};
enum { REST_CUP_SHOWN_W=40, REST_CUP_SHOWN_H=34 };
static Rect rest_plus_rect(Rect cup){return (Rect){cup.x+(cup.w-30)/2,cup.y+42,30,14};}
enum { EFFECT_SETTINGS_COUNT=SOUND_REST_POUR+2 };
static const Rect rest_player={30,355,794,116};
static const Rect rest_music_prev={43,414,79,40},rest_music_play={128,414,79,40},
                  rest_music_next={213,414,79,40},rest_music_mute={298,414,122,40},
                  rest_music_loop={426,414,87,40},rest_music_order={519,414,138,40},rest_music_rockola={663,414,148,40};
static const Rect rest_seek_summary={554,383,248,26},rest_seek_panel={169,274,516,70},rest_seek_track={217,309,420,8};
static const Rect rest_volume_track={265,310,324,6};
static const Rect rest_order_panel={460,232,344,174},rest_controller_panel={177,100,500,327};
static Rect rest_order_row(unsigned i,int dy){return (Rect){473,268+(int)i*43+dy,318,36};}
static Rect rest_controller_row(unsigned i){return (Rect){190,149+(int)i*44,474,40};}
static const Rect rest_controller_back={190,381,122,35},
                  rest_disconnect_yes={460,324,168,40},rest_disconnect_no={226,324,168,40};
static int rest_order_offset(const UiView *view,uint64_t now,bool reduce)
{
    if(reduce || !view->rest_order_phase)return 0;
    unsigned age=(unsigned)(now>=view->rest_order_since?now-view->rest_order_since:0);
    if(age>160u)age=160u;
    unsigned q=view->rest_order_phase==1?160u-age:age;
    return (int)(16u*q*q/(160u*160u));
}
static const Rect rest_volume_panel={179,277,496,67},rest_volume_down={193,295,54,35},rest_volume_up={607,295,54,35};
static const Rect rockola_frame={38,71,778,400},rockola_back={52,422,126,35},
                  rockola_parent={188,422,226,35},rockola_library={426,422,376,35};
/* The last 28 px belong to the shared scrollbar, not to action buttons. */
static Rect rockola_row(size_t i){return (Rect){52,147+(int)i*49,720,43};}
static Rect rockola_favorite(Rect row){return (Rect){row.x+row.w-249,row.y+5,128,row.h-10};}
static Rect rockola_exclude(Rect row){return (Rect){row.x+row.w-115,row.y+5,109,row.h-10};}

#include "rest_pour_frames.inc"
#include "rest_skin_masks.inc"
typedef struct {SDL_Texture *texture;unsigned key;uint32_t a,b,c;} RestGlyph;
static RestGlyph rest_glyphs[2][2];
static SDL_Texture *rest_steam_layers[2],*rest_brand_steam_layers[2];
static uint8_t *rest_brand_steam_masks;
static RestGlyph rest_brand_cups[2];
static unsigned rest_gpu_progress=101,rest_gpu_lid=256,rest_gpu_arc=2401;
static bool hud_touch_visible,hud_warning_visible;
static int hud_x,hud_y;
static struct {SDL_Texture *surface;uint32_t fore,back,mark;} stylus_notice[2];
static struct {SDL_Texture *surface;unsigned key,material;uint32_t foreground,background,outline;} clock_cache[2];
static struct {SDL_Texture *surface;uint32_t face,edge,legend;unsigned style;} rest_plus[4];
#include "prototype_art.inc"
static const Rect offer_review = {540, 132, 260, 38};
static const Rect context_saves = {36, 84, 245, 37}, context_gallery = {293, 84, 245, 37};
static const Rect context_home = {550, 84, 268, 37};
static const Rect received_tabs[]={{92,84,210,37},{322,84,210,37},{552,84,210,37}};
static const Rect received_previous={36,84,46,37}, received_next={772,84,46,37};

int ui_received_tab(const UiView *view)
{
    const DriveView *drive=drive_view();
    if (view->settings_open || view->queue_open || view->offer_open || view->delete_dialog ||
        view->transfer.page!=TRANSFER_NONE) return -1;
    if (view->issues_open) return 2;
    if (view->sent_open && !view->queue_detail) return 1;
    if (!view->cloud || view->cloud_workspace || view->drive_rename_open || drive->detail) return -1;
    return drive->page==DRIVE_RECEIVED ? 0 : drive->page==DRIVE_INCIDENTS ? 2 : -1;
}
static Rect history_control(Rect r){return pane_rect(compact_drawer,r);}
static Rect history_tab_rect(unsigned tab){return history_control((Rect){225+(int)tab*189,134,182,34});}
enum { HISTORY_VISIBLE=3,HISTORY_PITCH=85 };
static size_t history_first(size_t cursor){return cursor>=HISTORY_VISIBLE?cursor-HISTORY_VISIBLE+1:0;}
static Rect history_card_rect(unsigned row){return (Rect){compact_drawer?48:168,177+(int)row*HISTORY_PITCH,compact_drawer?792:672,78};}
static Rect history_ip_rect(Rect row){return (Rect){row.x+row.w-162,row.y+35,151,34};}
static uint64_t history_peer(const UiView *v,size_t ordinal,char name[100],char host[16]);
static void history_elapsed(char out[32],uint64_t ms);
#define history_back history_control(((Rect){168,442,102,31}))
#define history_l history_control(((Rect){168,134,49,34}))
#define history_r history_control(((Rect){793,134,47,34}))
#define history_archive history_control(((Rect){277,442,176,31}))
#define history_device_filter history_control(((Rect){448,93,194,35}))
#define history_state_filter history_control(((Rect){649,93,191,35}))
#define history_pause history_control(((Rect){459,442,115,31}))
#define history_priority history_control(((Rect){580,442,123,31}))
#define history_cancel history_control(((Rect){709,442,131,31}))

static CcTextId activity_state_title(unsigned state);
static bool history_has_send(const SendRow *row,unsigned tab)
{
    const bool terminal=row->state==SENT || row->state==SEND_REJECTED || row->state==SEND_FAILED || row->state==SEND_CANCELLED;
    return tab==HISTORY_SENT?terminal&&!row->from_previous_session:tab==HISTORY_PENDING?!terminal:false;
}
static size_t history_local_pending(const UiView *view)
{
    return (view->offer_pending?1u:0u)+(view->lan_incoming?lan_receive_count():0u)
        +(drive_view()->transfer?1u:0u);
}
static size_t history_tab_count(const UiView *view,unsigned tab)
{
    const DriveView *drive=drive_view();
    if(tab==HISTORY_RECEIVED)return drive->page==DRIVE_RECEIVED && !drive->detail?drive_activity_session_count():0;
    size_t count=tab==HISTORY_PENDING?history_local_pending(view):0;
    for(size_t i=0;i<view->queue->count;++i)if(history_has_send(&view->queue->rows[i],tab))++count;
    return count;
}
size_t ui_history_count(const UiView *view)
{
    return history_tab_count(view,view->activity_tab%HISTORY_TAB_COUNT);
}
size_t ui_history_send_index(const UiView *view,size_t ordinal)
{
    const unsigned tab=view->activity_tab%HISTORY_TAB_COUNT;
    if(tab==HISTORY_PENDING) {
        size_t fixed=history_local_pending(view);
        if(ordinal<fixed)return view->queue->count;
        ordinal-=fixed;
    }
    for(size_t i=0,n=0;i<view->queue->count;++i)
        if(history_has_send(&view->queue->rows[i],tab) && n++==ordinal)return i;
    return view->queue->count;
}
int ui_history_pending_kind(const UiView *view,size_t ordinal)
{
    if(view->activity_tab!=HISTORY_PENDING)return HISTORY_NONE;
    if(view->offer_pending){if(!ordinal)return HISTORY_OFFER;--ordinal;}
    if(view->lan_incoming){size_t n=lan_receive_count();if(ordinal<n)return HISTORY_INCOMING;ordinal-=n;}
    if(drive_view()->transfer){if(!ordinal)return HISTORY_CLOUD;--ordinal;}
    return ordinal<history_tab_count(view,HISTORY_PENDING)-history_local_pending(view)?HISTORY_SEND:HISTORY_NONE;
}
bool ui_history_paused(const UiView *view,size_t ordinal)
{
    int kind=ui_history_pending_kind(view,ordinal);
    if(kind==HISTORY_INCOMING){LanReceiveInfo r;return lan_receive_at(ordinal-(view->offer_pending?1u:0u),&r)&&r.paused;}
    if(kind==HISTORY_CLOUD)return drive_view()->transfer_paused||drive_view()->transfer_pause_requested;
    size_t i=ui_history_send_index(view,ordinal);
    return kind==HISTORY_SEND && i<view->queue->count && (view->queue->rows[i].paused||view->queue->rows[i].pause_requested);
}
bool ui_history_control_available(const UiView *view,size_t ordinal,TransferControl action)
{
    int kind=ui_history_pending_kind(view,ordinal);
    if(kind==HISTORY_INCOMING){LanReceiveInfo r;if(!lan_receive_at(ordinal-(view->offer_pending?1u:0u),&r))return false;
        return action==TRANSFER_CANCEL||(action==TRANSFER_PRIORITIZE?r.can_priority:r.can_pause&&(action==TRANSFER_PAUSE?!r.paused:r.paused));}
    if(kind==HISTORY_CLOUD) {
        const DriveView *d=drive_view();
        if(action==TRANSFER_CANCEL)return d->transfer;
        if(action==TRANSFER_PAUSE)return d->transfer_can_pause&&!ui_history_paused(view,ordinal);
        if(action==TRANSFER_RESUME)return ui_history_paused(view,ordinal);
        return false;
    }
    const size_t i=ui_history_send_index(view,ordinal);
    if(kind!=HISTORY_SEND||i>=view->queue->count)return false;
    const SendRow *row=&view->queue->rows[i];
    if(!row->batch||row->state==OFFERED)return false;
    if(action==TRANSFER_CANCEL)return true;
    if(action==TRANSFER_PAUSE)return row->can_pause&&!ui_history_paused(view,ordinal);
    if(action==TRANSFER_RESUME)return ui_history_paused(view,ordinal);
    return action==TRANSFER_PRIORITIZE&&row->state==QUEUED&&(!row->priority||row->paused);
}
enum { LAN_MAP_CARDS = 6 };
static size_t lan_map_first(size_t selected) { return selected / LAN_MAP_CARDS * LAN_MAP_CARDS; }
static Rect lan_map_card(size_t slot) { return (Rect){slot%2?609:175,145+(int)(slot/2)*96,222,89}; }
static Rect lan_map_peer_ip(Rect r){return (Rect){r.x+7,r.y+r.h-31,103,26};}
static Rect lan_map_peer_action(Rect r){return (Rect){r.x+114,r.y+r.h-31,r.w-121,26};}
static Rect lan_detail_back(void){return pane_rect(compact_drawer,(Rect){168,442,102,31});}
static Rect lan_detail_test(void){return pane_rect(compact_drawer,(Rect){406,442,202,31});}
static Rect lan_detail_drop(void){return pane_rect(compact_drawer,(Rect){615,442,225,31});}
static Rect lan_detail_prev(void){return pane_rect(compact_drawer,(Rect){702,390,50,26});}
static Rect lan_detail_next(void){return pane_rect(compact_drawer,(Rect){765,390,59,26});}
static bool lan_detail_same(const LanServer *a,const LanServer *b){
    return a->port==b->port&&a->client_only==b->client_only&&!strcmp(a->host,b->host)&&!strcmp(a->name,b->name)&&!strcmp(a->type,b->type);
}
static const UiConnection *lan_detail_connection(const UiView *view){
    for(size_t i=0;i<view->connection_count;++i)if(lan_detail_same(&view->connections[i].device,&view->lan_detail_peer))return &view->connections[i];
    return NULL;
}
bool ui_lan_detail_peer(const UiView *view,LanServer *peer){
    const UiConnection *link=lan_detail_connection(view);
    if(!link||!peer)return false;
    *peer=link->device;return true;
}
static Rect lan_map_action_for(Rect r,bool private_ip){
    return private_ip?(Rect){r.x+7,r.y+r.h-31,r.w-14,26}:lan_map_peer_action(r);
}
static const Rect proto_lan_host={168,102,220,32},proto_lan_find={396,102,242,32};
static const Rect proto_lan_ip={646,102,193,32};
static const Rect proto_lan_map={167,139,673,295},proto_lan_console={426,177,155,218};
static const Rect proto_lan_show_ip={718,66,121,29};
typedef struct { Rect bounds; unsigned opacity; int radius; unsigned fraction; } LanSearchWave;
/* Two soft signal waves expand around the local console in the free gutter. */
static LanSearchWave lan_search_wave(Rect own, unsigned elapsed_ms, unsigned wave)
{
    const unsigned phase=(elapsed_ms%1440u+(wave%2u)*720u)%1440u;
    /* Keep subpixel progress for the GPU: the old search travelled only five
       whole pixels in 1.44 s, making a 60 Hz scene look like a slideshow. */
    const unsigned travel=phase*(20u*256u)/1440u;
    const int expand=3+(int)(travel>>8);
    const unsigned fade=phase<120u?phase*210u/120u:(1440u-phase)*210u/1320u;
    return (LanSearchWave){{own.x-expand,own.y-expand,own.w+2*expand,own.h+2*expand},
                           fade,12+expand,travel&255u};
}
static LanSearchWave lan_server_wave(Rect own,unsigned elapsed_ms)
{
    unsigned phase=elapsed_ms%2450u,travel=phase*(13u*256u)/2450u;
    int expand=3+(int)(travel>>8);
    unsigned alpha=phase<380?phase*210u/380u:(2450u-phase)*210u/2070u;
    return (LanSearchWave){{own.x-expand,own.y-expand,own.w+2*expand,own.h+2*expand},alpha,12+expand,travel&255u};
}
static const Rect proto_lan_drop={414,442,236,30},proto_lan_back={167,442,85,30};
static const Rect proto_lan_probe_all={658,442,181,30};
static const Rect drive_entry = {687, 86, 131, 37};
static const Rect save_find = {36, 367, 151, 31};
static const Rect save_games_tab = {352, 86, 150, 36};
static const Rect save_accounts_tab = {514, 86, 150, 36};
static const Rect save_order = {228, 408, 188, 44}, save_favorites = {428, 408, 179, 44};
static const Rect save_favorite = {619, 408, 199, 44};
static const Rect search_button = { 641, 408, 177, 44 };
static const Rect queue_notch = {0, 0, WIDTH, 28};
static const Rect settings_button = {535, 34, 92, 35};
static const Rect sd_details_button = {416,149,380,31};
static const Rect sd_proto_gallery={669,86,168,34},sd_proto_files={630,442,209,32};
static const Rect sd_proto_cache={418,86,242,34};
static const Rect sd_proto_back={168,442,104,32},sd_proto_meter={167,133,673,103};
static const Rect sd_proto_scan={397,442,219,32};
static Rect sd_proto_row(unsigned row){return (Rect){(compact_drawer?48:167)+(int)(row%2)*(compact_drawer?398:340),247+(int)(row/2)*37,compact_drawer?392:333,32};}
static const Rect saved_button = { 36, 408, 177, 44 };
static const Rect host_button = { 228, 408, 225, 44 };
static const Rect stop_button = { 228, 408, 225, 44 };
static const Rect drive_extra = { 465, 408, 163, 44 };
static const Rect drive_primary = {228,408,225,44};
enum { DRIVE_LIST_TOP = 210, DRIVE_LIST_STEP = 45, DRIVE_LIST_HEIGHT = 42 };
static const Rect cloud_library_buttons[]={{174,197,98,38},{174,285,98,38},{174,241,98,38},{174,329,98,38}};
static const Rect cloud_library_files={285,154,305,280};
static const Rect cloud_library_details={596,154,244,280};
static const Rect cloud_inspect={606,395,224,31},cloud_inspect_back={168,442,70,32},cloud_inspect_action={622,442,218,32};
static const Rect cloud_inspect_download={447,442,169,32};
static const Rect cloud_rename={524,442,101,31},cloud_delete={630,442,88,31};
static const Rect cloud_back={168,442,70,31},cloud_primary={244,442,164,31};
static const Rect cloud_refresh={724,442,116,31};
static Rect lan_visible_card(size_t i){
    Rect r=lan_map_card(i);if(compact_drawer){r.x=i%2?560:57;r.w=268;}return r;
}
static Rect cloud_library_row(size_t row) { return (Rect){compact_drawer?187:292,198+(int)row*56,compact_drawer?396:291,48}; }
static Rect cloud_location_tab(unsigned i){Rect r=cloud_library_buttons[i];if(compact_drawer){r.x=52;r.w=118;}return r;}
static const Rect cloud_link={404,214,199,39};
static Rect cloud_profile_rect(void){return (Rect){482,80,357,47};}
static Rect cloud_profile_back(void){return pane_rect(compact_drawer,(Rect){168,442,100,31});}
static const Rect cloud_profile_change={560,442,279,31};
static bool contains(Rect rect,int x,int y);
static Rect cloud_zone_rect(unsigned i,int y)
{
    int left=compact_drawer?68:190,w=compact_drawer?754:628,side=113,center=w-2*side-16;
    return i==0?(Rect){left,y,center,56}:(Rect){left+center+8+(int)(i-1)*(side+8),y,side,56};
}
static int cloud_zone_hit(int y,int x,int py)
{
    static const int actions[]={UI_CLOUD_TZ_CYCLE,UI_CLOUD_TZ_DEC,UI_CLOUD_TZ_INC};
    for(unsigned i=0;i<3;i++)if(contains(cloud_zone_rect(i,y),x,py))return actions[i];
    return UI_NONE;
}
static bool cloud_empty_layout(const DriveView *d)
{
    return d->page==DRIVE_CLOUD && !d->linked && !d->busy && !d->pending &&
        !d->auth_error && !d->detail && !d->upload_prompt;
}
static bool cloud_library_layout(const DriveView *d)
{
    return d->page == DRIVE_CLOUD && d->linked && !d->detail && !d->pending && !d->slot_source &&
        !d->restoring && !d->upload_prompt;
}
static bool cloud_current_workspace(const UiView *v,const DriveView *d)
{
    return cloud_workspace_scene(v->cloud&&v->cloud_workspace&&!v->cloud_progress&&!v->drive_rename_open,
        d->pending||d->slot_source||d->slot_review||d->restoring||d->restore_finished||d->upload_prompt,
        d->detail,drive_cloud_loading());
}
static bool cloud_waiting_workspace(const UiView *v,const DriveView *d)
{
    return cloud_workspace_wait(cloud_current_workspace(v,d),d->linked,d->page==DRIVE_CLOUD,drive_cloud_loading());
}
static const Rect lan_connections = { 465, 408, 163, 44 };
static const Rect drive_contents = {304, 133, 157, 38};
static const Rect drive_remove = { 645, 133, 159, 38 };
static const Rect drive_storage_button = { 470, 133, 166, 38 };
enum { NOTCH_HIDE=1u, NOTCH_COLLAPSED=2u, NOTCH_QUIET_BELL=4u, NOTCH_NO_DEVICES=8u,
    NOTCH_NO_COUNTS=16u, NOTCH_NO_PIN=32u, NOTCH_REDUCE_MOTION=64u };
static unsigned current_theme,notch_options,appearance_rev,clock_mode=CLOCK_24H,current_wallpaper=WALLPAPER_ORIGINAL,current_pattern=PANEL_PATTERN_NONE;
static unsigned solid_style;
static bool dark_mode,save_grid_mode,material_shadow_skip;
static InputPrefs control_prefs=INPUT_PREFS_DEFAULT;
static uint32_t background, ink, muted, accent, cream, beige, border, green;
enum { REST_ART_COLS=6,REST_ART_ROWS=3,REST_ART_SIDE=160,REST_ART_FRAME_MS=37,REST_HINT_MS=12000 };
static uint8_t *rest_art;
static unsigned rest_last_frame,rest_last_hint,rest_last_lid;
static bool rest_repaint;

#ifdef CREAM_REST_ATLAS
extern const uint8_t rest_atlas_begin[],rest_atlas_end[];
__asm__(".pushsection .rodata.rest_atlas,\"a\",@progbits\n"
        ".global rest_atlas_begin,rest_atlas_end\n"
        "rest_atlas_begin:\n"
        ".incbin \"" CREAM_REST_ATLAS "\"\n"
        "rest_atlas_end:\n"
        ".popsection\n");
#endif

static void load_rest_art(void)
{
#ifdef CREAM_REST_ATLAS
    png_image image={0};
    image.version=PNG_IMAGE_VERSION;
    if(png_image_begin_read_from_memory(&image,rest_atlas_begin,(size_t)(rest_atlas_end-rest_atlas_begin))) {
        if(image.width==REST_ART_SIDE*REST_ART_COLS && image.height==REST_ART_SIDE*REST_ART_ROWS) {
            image.format=PNG_FORMAT_RGBA;
            rest_art=malloc(PNG_IMAGE_SIZE(image));
            if(rest_art && !png_image_finish_read(&image,NULL,rest_art,0,NULL)) {
                free(rest_art);rest_art=NULL;
            }
        }
        png_image_free(&image);
    }
#endif
}

static void apply_palette_colors(const Palette *p)
{
    background=p->base; ink=p->text; muted=p->secondary; accent=p->primary;
    cream=p->surface; beige=p->panel; border=p->outline; green=p->success;
}
static void apply_theme(unsigned index)
{
    current_theme = index < THEME_COUNT ? index : 0;
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    ++appearance_rev;
    apply_palette_colors(p);
}

static bool preference_paths(const char *mount,const char *name,char path[320],char part[320],char previous[320])
{
    if(!mount || !*mount)return false;
    const int n=snprintf(path,320,"%s" CREAM_CONFIG_DIR "/%s",mount,name);
    if(n<=0 || n>=310)return false;
    snprintf(part,320,"%s.part",path);
    snprintf(previous,320,"%s.previous",path);
    return true;
}

static AppearancePrefs read_appearance(const char *mount)
{
    char path[320],part[320],previous[320];
    if(!preference_paths(mount,"theme.cfg",path,part,previous))return (AppearancePrefs){0};
    FILE *file=fopen(path,"r");
    if(!file)file=fopen(previous,"r");
    const AppearancePrefs prefs=appearance_read(file);
    if(file)fclose(file);
    return prefs;
}

static bool commit_preferences(FILE *file,const char *path,const char *part,const char *previous,bool ok)
{
    if(fflush(file)!=0 || ferror(file))ok=false;
    if(fclose(file)!=0)ok=false;
    if(ok && rename(part,path)==0)return true;
    /* FAT may reject rename over an existing file; keep it as a recovery copy. */
    if(ok && (file=fopen(path,"r"))) {
        fclose(file);
        if((remove(previous)==0 || errno==ENOENT) && rename(path,previous)==0) {
            if(rename(part,path)==0)return true;
            rename(previous,path);
        }
    }
    remove(part);
    return false;
}

static bool write_appearance(const char *mount)
{
    char path[320],part[320],previous[320];
    if(!preference_paths(mount,"theme.cfg",path,part,previous))return false;
    FILE *file=fopen(part,"w");
    if(!file)return false;
    const bool ok=appearance_write(file,(AppearancePrefs){.theme=current_theme,.notch=notch_options,
        .solid=solid_style,.dark=dark_mode,.save_grid=save_grid_mode,.clock=clock_mode,.drawer=compact_drawer,.wallpaper=current_wallpaper,.pattern=current_pattern});
    return commit_preferences(file,path,part,previous,ok);
}

static InputPrefs read_input_preferences(const char *mount)
{
    char path[320],part[320],previous[320];
    if(!preference_paths(mount,"controles.cfg",path,part,previous))return input_defaults();
    FILE *file=fopen(path,"r");
    if(!file)file=fopen(previous,"r");
    const InputPrefs prefs=input_read(file);
    if(file)fclose(file);
    return prefs;
}

bool ui_touch_enabled(void){return control_prefs.touch_enabled;}
unsigned ui_controller_style(void){return (unsigned)control_prefs.style;}
unsigned ui_touch_vibration(void){return input_vibration_strength(control_prefs.touch_vibration,audio_level(2));}

bool ui_select_input_option(const char *mount,unsigned option)
{
    if(option==CONTROL_REDUCE_MOTION) {
        notch_options^=NOTCH_REDUCE_MOTION;++appearance_rev;
        return write_appearance(mount);
    }
    if(!input_choose(&control_prefs,option))return false;
    ++appearance_rev;
    char path[320],part[320],previous[320];
    if(!preference_paths(mount,"controles.cfg",path,part,previous))return false;
    FILE *file=fopen(part,"w");
    if(!file)return false;
    const bool ok=input_write(file,control_prefs);
    return commit_preferences(file,path,part,previous,ok);
}

bool ui_select_theme(const char *mount,size_t index)
{
    if(index>=THEME_COUNT)return false;
    apply_theme((unsigned)index);
    return write_appearance(mount);
}

bool ui_select_style(const char *mount,unsigned material)
{
    if(material>=MATERIAL_COUNT)return false;
    solid_style=material;
    apply_theme(current_theme);
    return write_appearance(mount);
}

bool ui_select_appearance_choice(const char *mount,size_t choice)
{
    if(choice>=APPEARANCE_PATTERN_FIRST && choice<APPEARANCE_END){
        current_pattern=(unsigned)(choice-APPEARANCE_PATTERN_FIRST);++appearance_rev;
        return write_appearance(mount);
    }
    if(choice>=APPEARANCE_WALLPAPER_FIRST && choice<APPEARANCE_PATTERN_FIRST){
        current_wallpaper=(unsigned)(choice-APPEARANCE_WALLPAPER_FIRST);++appearance_rev;
        return write_appearance(mount);
    }
    if(choice==APPEARANCE_DRAWER){compact_drawer=!compact_drawer;++appearance_rev;return write_appearance(mount);}
    if(choice==APPEARANCE_CLOCK) {
        clock_mode=(clock_mode+1)%CLOCK_MODE_COUNT;
        ++appearance_rev;
        return write_appearance(mount);
    }
    if(choice>=1 && choice<=THEME_COUNT)return ui_select_theme(mount,choice-1);
    if(choice==APPEARANCE_SOLID || choice==APPEARANCE_AERO || choice==APPEARANCE_ENAMEL)
        return ui_select_style(mount,choice==APPEARANCE_ENAMEL?MATERIAL_ENAMEL:choice==APPEARANCE_SOLID?MATERIAL_SOLID:MATERIAL_AERO);
    if(choice==APPEARANCE_LIGHT || choice==APPEARANCE_DARK) {
        dark_mode=choice==APPEARANCE_DARK;
        apply_theme(current_theme);
        return write_appearance(mount);
    }
    return false;
}

static bool ui_set_tv_resolution(const char *mount,unsigned next);
SetupOptions ui_setup_current(bool privacy,bool live){
    return (SetupOptions){(unsigned)cc_language_mode(),current_theme,dark_mode,compact_drawer,solid_style,privacy,live,control_prefs.hover,(notch_options&NOTCH_REDUCE_MOTION)!=0,(unsigned)control_prefs.style,(notch_options&NOTCH_QUIET_BELL)!=0,control_prefs,true,save_grid_mode,clock_mode,ui_tv_height()<=480?0:ui_tv_height()<=720?1:2,true,current_wallpaper,current_pattern,drive_timezone()};
}
bool ui_setup_apply(const char *mount,SetupOptions o){
    if(!setup_valid(o))return false;
    dark_mode=o.dark!=0;compact_drawer=o.drawer!=0;solid_style=o.solid;current_wallpaper=o.wallpaper;current_pattern=o.pattern;
    if(o.reduce)notch_options|=NOTCH_REDUCE_MOTION;else notch_options&=~NOTCH_REDUCE_MOTION;
    if(o.quiet_notifications)notch_options|=NOTCH_QUIET_BELL;else notch_options&=~NOTCH_QUIET_BELL;
    if(o.display_staged){
        save_grid_mode=o.grid!=0;clock_mode=o.clock;
    }
    apply_theme(o.theme);bool ok=write_appearance(mount);
    ok=drive_timezone_set(o.cloud_zone)&&ok;
    if(o.display_staged){
        const unsigned heights[]={480,720,1080};unsigned next=heights[o.tv];
        if(ui_tv_height()!=next)ok=ui_set_tv_resolution(mount,next)&&ok;
    }
    if(o.input_staged)control_prefs=o.input;
    control_prefs.hover=o.hover;control_prefs.style=(ControllerStyle)o.button_style;char path[320],part[320],prev[320];
    if(!preference_paths(mount,"controles.cfg",path,part,prev))return false;
    FILE *f=fopen(part,"w");if(!f)return false;
    return commit_preferences(f,path,part,prev,input_write(f,control_prefs)) && ok;
}
bool ui_saved_grid_preference(void){return save_grid_mode;}

bool ui_apply_saved_grid(const char *mount,bool grid)
{
    if(save_grid_mode!=grid) {
        save_grid_mode=grid;
        ++appearance_rev;
    }
    return write_appearance(mount);
}

bool ui_toggle_notch_setting(const char *mount,unsigned setting)
{
    if(setting>=8)return false;
    if(setting==7)notch_options=0;
    else notch_options^=1u<<setting;
    return write_appearance(mount);
}

bool ui_notice_reduced_motion(void){return (notch_options&NOTCH_REDUCE_MOTION)!=0;}
bool ui_dock_allows_expansion(void){return !(notch_options&(NOTCH_HIDE|NOTCH_COLLAPSED));}
static void *frames[2];
static uint32_t frame_sizes[2];
static uint32_t *alerts_backdrop, *notch_backdrop;
static bool notch_backdrop_ready;
static bool alerts_backdrop_ready, alerts_composing;
static uint8_t *capture;
static uint32_t canvas[WIDTH * HEIGHT];
static uint32_t *previous_canvas, *base_canvas;
static uint32_t *dock_under, *dock_panel;
/* Only pure scroll redraws can reuse static chrome; model/input changes use
 * the ordinary full draw. Assets are cached lazily, not per screen or frame. */
static bool sc_frame_only,sc_under_ready,sc_rail_ready,sc_no_rail;
static unsigned sc_rail_tab;
enum {SC_RAIL_W=162,SC_RAIL_Y=70};
static uint32_t *sc_rail_pixels;
/* 30Hz gesture schedule lives with the scroll owner, never with the idle UI. */
/* A flat list panel can reuse the pixels moved from its previous position,
 * rasterizing only the newly exposed edge. Keep the wallpaper/full-paint
 * fallback for any nonuniform background. Dirty model/geometry updates
 * invalidate everything before reuse; periodically refresh timed text. */
static struct {
    uint32_t *ring; size_t capacity,count; int owner,ctx,pos,horiz; Rect box;
    bool active,flat,valid; CcStripe edge; unsigned stamp;
} sc_plane;
/* Retain the exact background below list rows, not the composed rows. The
 * rest of the committed scene stays on the GPU. Patterned backgrounds never
 * slide with the list. Model, layout, transition and timed refresh invalidate. */
static struct {uint32_t *bg;size_t cap,count,rejected;Rect r,back;int owner,ctx;unsigned birth;bool valid;} scroll_tile;
static bool sc_partial_rows;
static bool scroll_tile_kind(int k){return k==SC_SAVES||k==SC_SETTINGS||k==SC_GALLERY||
    k==SC_ACCOUNTS||k==SC_DOCK_PEER||k==SC_DOCK_TX||k==SC_INPUT_SETTINGS||
    k==SC_CONNECTION_SETTINGS||k==SC_CACHE_SETTINGS||k==SC_PRIVACY||(k==SC_SETTINGS_OTHER&&sc_z[k].pitch==1);}
static void scroll_tile_copy(Rect r,uint32_t *bg,bool store){
    for(int y=0;y<r.h;y++){
        uint32_t *row=canvas+(size_t)(r.y+y)*WIDTH+r.x,*cache=bg+(size_t)y*r.w;
        if(store)memcpy(cache,row,(size_t)r.w*4);else memcpy(row,cache,(size_t)r.w*4);
    }
}
static Rect sc_cached_begin(int kind,Rect r,int horiz,int px,size_t count){
    sc_plane.active=false;
    if(!sc_frame_only || capture || r.x<0 || r.y<0 || r.w<=0 || r.h<=0 ||
       r.x+r.w>WIDTH || r.y+r.h>HEIGHT || r.w*r.h>260000)return r;
    if(!sc_partial_rows && scroll_tile_kind(kind)){
        Rect back=r;
        if(kind==SC_SETTINGS || kind==SC_GALLERY || kind==SC_DOCK_PEER || kind==SC_DOCK_TX)
            back.w=WIDTH-r.x; /* restore AA rail/old thumb, not just moving cards */
        size_t area=(size_t)back.w*back.h;
        if(area>scroll_tile.cap && (!scroll_tile.rejected || area<scroll_tile.rejected)){
            uint32_t *next=realloc(scroll_tile.bg,area*4);
            if(next){scroll_tile.bg=next;scroll_tile.cap=area;}else scroll_tile.rejected=area;
        }
        if(area<=scroll_tile.cap){
            scroll_tile_copy(back,scroll_tile.bg,true);scroll_tile.r=r;scroll_tile.back=back;scroll_tile.owner=kind;
            scroll_tile.ctx=sc_key;scroll_tile.count=count;
            scroll_tile.birth=(unsigned)OSTicksToMilliseconds(OSGetSystemTime());scroll_tile.valid=true;
        }
    }
    /* Restrict strip reuse to pure row painters. Artwork on patterned
       backdrops and moving focused elements retain their independent paths. */
    switch(kind){
      case SC_DOCK_PEER:case SC_DOCK_TX:case SC_DOCK_SUM:case SC_ALERTS:
      case SC_CLOUD:case SC_MUSIC_LIB:case SC_MUSIC_PICK:case SC_ROCKOLA:
      case SC_FILES:case SC_HISTORY:case SC_PRIVACY:case SC_NOTES_FULL:break;
      default:return r;
    }
    const unsigned ms=(unsigned)OSTicksToMilliseconds(OSGetSystemTime());
    const bool same=sc_plane.valid && sc_plane.owner==kind && sc_plane.ctx==sc_key &&
        sc_plane.count==count && sc_plane.horiz==horiz && !memcmp(&sc_plane.box,&r,sizeof(r));
    uint32_t *top=canvas+r.y*WIDTH+r.x;size_t area=(size_t)r.w*r.h;
    if(!same){
        sc_plane.flat=true;
        uint32_t base=*top;
        for(int y=0;y<r.h && sc_plane.flat;++y)for(int x=0;x<r.w;++x)
            if(top[y*WIDTH+x]!=base){sc_plane.flat=false;break;}
    }
    sc_plane.edge=(CcStripe){0,0,r.w,r.h};
    if(sc_plane.flat){
        if(area>sc_plane.capacity){
            uint32_t *mem=realloc(sc_plane.ring,area*sizeof(*mem));
            if(mem){sc_plane.ring=mem;sc_plane.capacity=area;}
        }
        if(sc_plane.capacity>=area){
            sc_plane.active=true;
            if(same && ms-sc_plane.stamp<160){
                CcStripe kept=cc_scroll_kept(r.w,r.h,horiz,sc_plane.pos,px);
                cc_scroll_blit(sc_plane.ring,top,WIDTH,r.w,r.h,px,horiz,kept,false);
                sc_plane.edge=cc_scroll_exposed(r.w,r.h,horiz,sc_plane.pos,px);
            }else sc_plane.stamp=ms;
        }
    }
    sc_plane.box=r;sc_plane.ctx=sc_key;sc_plane.pos=px;sc_plane.owner=kind;sc_plane.count=count;
    sc_plane.horiz=horiz;sc_plane.valid=true;
    return (Rect){r.x+sc_plane.edge.x,r.y+sc_plane.edge.y,sc_plane.edge.w,sc_plane.edge.h};
}
static void sc_cached_end(void){
    if(!sc_plane.active)return;
    Rect r=sc_plane.box;
    cc_scroll_blit(sc_plane.ring,canvas+r.y*WIDTH+r.x,WIDTH,r.w,r.h,sc_plane.pos,
        sc_plane.horiz,sc_plane.edge,true);
    sc_plane.active=false;
}
/* Patterned library backdrops cannot be translated. Cache only opaque
 * card interiors after a fully visible render, leaving the AA outline to
 * the live background. Bounded to 14 x 42K RGBA pixels (~2.25 MiB max).
 * Async thumbnail changes, focus changes and full redraws change epoch. */
enum {SC_CARD_SLOTS=14,SC_CARD_MAX=42000};
static unsigned sc_card_epoch=1;
static struct {uint32_t *pixels;size_t capacity,idx;unsigned epoch;int kind,w,h;} sc_cards[SC_CARD_SLOTS];
static void sc_card_clear(bool release){
    if(++sc_card_epoch==0){for(unsigned i=0;i<SC_CARD_SLOTS;++i)sc_cards[i].epoch=0;sc_card_epoch=1;}
    if(release)for(unsigned i=0;i<SC_CARD_SLOTS;++i){
        free(sc_cards[i].pixels);sc_cards[i].pixels=NULL;sc_cards[i].capacity=0;
    }
}
static int sc_card_slot(Rect b,size_t idx){
    if(!sc_frame_only || capture || !sc_paint || b.w<=24 || b.h<=24 ||
       b.w>512 || b.h>400 || b.w*b.h>SC_CARD_MAX)return -1;
    return (int)(idx%SC_CARD_SLOTS);
}
static void card(Rect rect,uint32_t edge,uint32_t fill);
static void surface_shadow(Rect r,uint32_t fill);
static int material_radius(Rect r,unsigned material,bool control);
static unsigned material_content_begin(Rect r,unsigned material,bool control,bool focused,int pad){
    const int rim=(material==MATERIAL_AERO?2:material==MATERIAL_ENAMEL?3:1)+(focused?1:0);
    return cc_content_begin(&content_clip,cc_content_mask(r,material_radius(r,material,control),rim,pad,material==MATERIAL_ENAMEL));
}
static void material_content_end(unsigned saved){cc_content_end(&content_clip,saved);}
static int rounded_opaque_inset(int radius,int edge);
static int material_opaque_inset(int radius,int edge,unsigned material);
static bool sc_card_copy(Rect b,size_t idx,uint32_t outline,uint32_t fill){
    int i=sc_card_slot(b,idx);if(i<0 || sc_cards[i].epoch!=sc_card_epoch ||
        sc_cards[i].kind!=sc_paint || sc_cards[i].idx!=idx || sc_cards[i].w!=b.w || sc_cards[i].h!=b.h)return false;
    /* Cached opaque interiors include the outline and horizontal highlights.
       Only four antialiased corners depend on the wallpaper. Do not fill a
       whole large card twice and immediately overwrite both fills with memcpy. */
    surface_shadow(b,fill); /* the cached face never contains the external cast */
    const Rect old=sc_clip;
    const int radius=material_radius(b,solid_style,false);
    const bool old_skip=material_shadow_skip;material_shadow_skip=true;
    for(int row=0;row<2;++row)for(int col=0;col<2;++col){
        int x=b.x+(col?b.w-radius:0),y=b.y+(row?b.h-radius:0),rr=x+radius,bb=y+radius;
        if(x<old.x)x=old.x;if(y<old.y)y=old.y;
        if(rr>old.x+old.w)rr=old.x+old.w;if(bb>old.y+old.h)bb=old.y+old.h;
        if(rr>x && bb>y){sc_clip=(Rect){x,y,rr-x,bb-y};card(b,outline,fill);}
    }
    sc_clip=old;material_shadow_skip=old_skip;
    int y0=b.y>sc_clip.y?b.y:sc_clip.y,y1=b.y+b.h<sc_clip.y+sc_clip.h?b.y+b.h:sc_clip.y+sc_clip.h;
    /* The radius differs by material (glass, flat solid, molded Retro).
       Copy only fully opaque pixels; recompose the real AA corners above. */
    for(int y=y0;y<y1;++y){int yy=y-b.y,edge=yy<b.h-1-yy?yy:b.h-1-yy,inset=material_opaque_inset(radius,edge,solid_style);
        int a=b.x+inset,c=b.x+b.w-inset;
        if(a<sc_clip.x)a=sc_clip.x;if(c>sc_clip.x+sc_clip.w)c=sc_clip.x+sc_clip.w;
        if(c>a)memcpy(canvas+y*WIDTH+a,sc_cards[i].pixels+yy*b.w+(a-b.x),(size_t)(c-a)*4);
    }
    return true;
}
static void sc_card_store(Rect b,size_t idx){
    int i=sc_card_slot(b,idx);if(i<0 || b.x<sc_clip.x || b.y<sc_clip.y ||
      b.x+b.w>sc_clip.x+sc_clip.w || b.y+b.h>sc_clip.y+sc_clip.h)return;
    size_t n=(size_t)b.w*b.h;
    if(sc_cards[i].capacity<n){uint32_t *pix=realloc(sc_cards[i].pixels,n*4);
        if(!pix)return;sc_cards[i].pixels=pix;sc_cards[i].capacity=n;}
    for(int y=0;y<b.h;++y)memcpy(sc_cards[i].pixels+y*b.w,canvas+(y+b.y)*WIDTH+b.x,(size_t)b.w*4);
    sc_cards[i].idx=idx;sc_cards[i].epoch=sc_card_epoch;sc_cards[i].kind=sc_paint;
    sc_cards[i].w=b.w;sc_cards[i].h=b.h;
}
static bool dock_panel_valid;
static OSTime dock_started;
static bool dock_target, dock_under_valid;
static int dock_from, dock_to;
enum { DOCK_TOP = 49, DOCK_TRAVEL = HEIGHT - DOCK_TOP, DOCK_DURATION = 230 };

static OSTime transition_start, last_present, last_tv_present;
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture, *previous_texture;
enum { PHOTO_SURFACE_COUNT=3 };
static SDL_Texture *photo_output_texture[PHOTO_SURFACE_COUNT];
#ifndef CREAM_PERF_BASELINE
typedef struct {
    SDL_Texture *texture[2];
    unsigned front,revision,width,height;
} ClipGpuSurface;
static ClipGpuSurface clip_surface[2];
static Rect gpu_clip_picture;
static bool gpu_clip_build, gpu_clip_repaint, gpu_clip_failed;
static ClipPacer gpu_clip_pacer;
static OSTime gpu_clip_last_scene;
static bool gpu_clip_scene_pending;
static char gpu_clip_identity[600];
#endif
static SDL_Window *pad_window;
static SDL_Renderer *pad_renderer;
static SDL_Texture *pad_texture, *pad_previous;
static OSTime frame_deadline;
static bool renderer_vsync;
static unsigned tv_height = HEIGHT;
static int tv_output_width,tv_output_height;
static char renderer_name[64] = "OSScreen";
typedef enum { MOTION_BAR, MOTION_PACKET_OUT, MOTION_PACKET_BACK, MOTION_SKELETON, MOTION_FOCUS, MOTION_PULSE, MOTION_STORAGE, MOTION_UPDATE_ICON, MOTION_SIGNAL_SCAN, MOTION_VERTICAL_PAD, MOTION_HANDSHAKE, MOTION_CLOUD_UP, MOTION_CLOUD_DOWN, MOTION_RESTORE_ARC, MOTION_SD_DOWN } MotionKind;
#ifndef CREAM_PERF_BASELINE
typedef struct { Rect area; uint32_t color; MotionKind kind; } Motion;
static Motion motion[16];
/* Independent bounded batch: Cloud has exactly 16 skeleton shapes, so it
 * must never compete with the general 16-motion array and leave some behind. */
static Rect cloud_skeletons[CLOUD_SKELETON_LIMIT];
static unsigned cloud_skeleton_count;
static bool cloud_entry_pending, workspace_entry_pending;
static bool gallery_slide_pending,gallery_snapshot_valid,gallery_painted_safe,gallery_painted_ready;
static bool context_painted_ready,context_pending;static unsigned context_painted_layer;
static size_t context_painted_game;static WsRect context_painted_zone;
static WsRect gallery_transition_zone,gallery_painted_zone;
static unsigned gallery_presented_elapsed,gallery_painted_mode;
static WsRect workspace_painted_zone, workspace_transition_zone;
static bool workspace_painted_ready, workspace_snapshot_valid,workspace_painted_drawer,workspace_painted_compact;
static int workspace_painted_rail;
static unsigned workspace_presented_elapsed;
static uint32_t *workspace_previous;
static int workspace_painted_route=-1, workspace_painted_page=-1;
static OSTime focus_start, storage_reveal_start;
static uint64_t storage_values_revealed;
#endif
static SDL_Texture *cloud_stamp[2],*update_spinner[2],*vertical_pad_mask[2][CONTROL_STYLE_COUNT];
static bool settings_axis_software;
static unsigned settings_axis_painted;
static size_t motion_count;
static OnlineExportVisual online_visual;
static CloudTrashVisual cloud_trash_visual;
enum { CLOUD_TRASH_SCENE=58 };
static bool add_motion(Rect area, uint32_t color, MotionKind kind);
static bool tv_initialized[2];
static bool have_frame, transition_cards, transition_panel;
static unsigned last_file_content;
static int last_page, transition_direction;
static size_t last_focus;
enum { CAPTURE_STRIDE = (WIDTH * 3 + 3) & ~3 };

static bool needs_buffers = true;
enum { BODY_FONT_PT = 16, TITLE_FONT_PT = 24 };
enum { TEXT_CACHE_SIZE = 96 };
static struct { TTF_Font *font; SDL_Surface *surface; int width; char text[256]; } text_cache[TEXT_CACHE_SIZE];
static size_t text_cache_cursor;
/* Small shared, color-independent silhouettes for frequent HUD numerals.
   Measured ink bounds, not the font line box, are centered on each badge. */
enum { BADGE_MASK_SLOTS=24, BADGE_MASK_W=72,BADGE_MASK_H=24 };
typedef struct {TTF_Font *font;char text[16];uint8_t w,h,alpha[BADGE_MASK_W*BADGE_MASK_H];} BadgeMask;
static BadgeMask badge_masks[BADGE_MASK_SLOTS];static unsigned badge_mask_next;
static TTF_Font *body_font;
static TTF_Font *title_font;
static TTF_Font *heading_font_hd,*heading_caption_hd;
enum { CLOCK_RASTER_SCALE=3 };
static TTF_Font *clock_font,*clock_small_font;

static TTF_Font *open_font(const char *path, int points)
{
    TTF_Font *font = path ? TTF_OpenFont(path, points) : NULL;
    if (font) return font;

    void *data = NULL;
    uint32_t size = 0;
    if (!OSGetSharedData(OS_SHAREDDATATYPE_FONT_STANDARD, 0, &data, &size) ||
        !data || !size || size > INT_MAX) return NULL;
    SDL_RWops *source = SDL_RWFromConstMem(data, (int)size);
    return source ? TTF_OpenFontRW(source, 1, points) : NULL;
}

static void init_fonts(const char *sd_mount)
{
    if (TTF_Init() != 0) return;
    char path[256];
    const char *custom_font = NULL;
    if (sd_mount) {
        int length = snprintf(path, sizeof(path), "%s" CREAM_CONFIG_DIR "/ui.ttf", sd_mount);
        if (length > 0 && length < (int)sizeof(path)) custom_font = path;
    }
    memset(badge_masks,0,sizeof(badge_masks));badge_mask_next=0;
    body_font = open_font(custom_font, BODY_FONT_PT);
    title_font = open_font(custom_font, TITLE_FONT_PT);
    heading_font_hd=open_font(custom_font,TITLE_FONT_PT*2);
    heading_caption_hd=open_font(custom_font,BODY_FONT_PT*2);
    if(heading_font_hd)TTF_SetFontHinting(heading_font_hd,TTF_HINTING_LIGHT);
    if(heading_caption_hd)TTF_SetFontHinting(heading_caption_hd,TTF_HINTING_LIGHT);
    clock_font = open_font(custom_font,14*CLOCK_RASTER_SCALE);
    clock_small_font = open_font(custom_font,10*CLOCK_RASTER_SCALE);
}

static void activate_screens(void)
{
    for (int i = 0; i < 2; ++i) {
        if (!frames[i]) continue;
        OSScreenSetBufferEx((OSScreenID)i, frames[i]);
        OSScreenEnableEx((OSScreenID)i, TRUE);
    }
    needs_buffers = false;
    tv_initialized[0] = tv_initialized[1] = false;
}


unsigned ui_tv_height(void) { return tv_height; }

static bool video_path(char path[256], const char *mount)
{
    if (!mount) return false;
    int n = snprintf(path, 256, "%s" CREAM_CONFIG_DIR "/video.cfg", mount);
    return n > 0 && n < 256;
}

static bool ui_set_tv_resolution(const char *mount,unsigned next)
{
    char path[256];
    if (!video_path(path, mount)) return false;
    FILE *file = fopen(path, "w");
    if (!file) return false;
    bool ok = fputs(next == 1080 ? "FHD\n" : next == 720 ? "HD\n" : "SD\n", file) >= 0;
    if (fclose(file) != 0 || !ok) return false;
    tv_height = next;
    return true;
}
bool ui_toggle_tv_hd(const char *mount){return ui_set_tv_resolution(mount,tv_height==HEIGHT?720:tv_height==720?1080:HEIGHT);}

static void np_release(SDL_Renderer *out);
static void np_draw_overlay(SDL_Renderer *,const UiView *,OSTime);
static void release_output(SDL_Window **output, SDL_Renderer **gpu, SDL_Texture **scene)
{
    if (*gpu) {np_release(*gpu);SDL_DestroyRenderer(*gpu);}
    if (*output) SDL_DestroyWindow(*output);
    *scene = NULL;
    *gpu = NULL;
    *output = NULL;
}

static bool create_output(SDL_Window **output, SDL_Renderer **gpu, SDL_Texture **scene,
                          unsigned width, unsigned height, Uint32 flags)
{
    *output = SDL_CreateWindow("Cream Cloud", 0, 0, width, height, flags);
    if (*output) *gpu = SDL_CreateRenderer(*output, -1, SDL_RENDERER_ACCELERATED);
    if (*gpu && ((width == WIDTH && height == HEIGHT) ||
                 SDL_RenderSetLogicalSize(*gpu, WIDTH, HEIGHT) == 0)) {
        *scene = SDL_CreateTexture(*gpu, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
        if (*scene) {
            SDL_SetTextureBlendMode(*scene,SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(*scene,height == HEIGHT ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
            return true;
        }
    }
    release_output(output,gpu,scene);
    return false;
}

static bool start_renderer(unsigned height)
{
    unsigned width = height == 1080 ? 1920 : height == 720 ? 1280 : WIDTH;
    if (height == HEIGHT) return create_output(&window,&renderer,&texture,width,height,0);
    if (!create_output(&window,&renderer,&texture,width,height,
                       SDL_WINDOW_WIIU_TV_ONLY | SDL_WINDOW_WIIU_PREVENT_SWAP)) return false;
    /* The TV queues its scan buffer first. GamePad presentation swaps both outputs. */
    if (create_output(&pad_window,&pad_renderer,&pad_texture,WIDTH,HEIGHT,SDL_WINDOW_WIIU_GAMEPAD_ONLY))
        return true;
    release_output(&window,&renderer,&texture);
    return false;
}

/* Native art is composited into the scene, not separate SDL textures.
 * Keep exact mirrors of at most the two physical front/back texture pairs.
 * Alpha, notch, blur and transitions remain part of the same composition. */
static struct {SDL_Texture *tv,*pad;uint32_t *pixels;bool valid,allocation_failed;} shelf_scene[2];
static void shelf_reset(bool destroy)
{
    for(unsigned i=0;i<2;++i){
        shelf_scene[i].valid=false;shelf_scene[i].allocation_failed=false;shelf_scene[i].tv=shelf_scene[i].pad=NULL;
        if(destroy){free(shelf_scene[i].pixels);shelf_scene[i].pixels=NULL;}
    }
}
static bool upload_scene_part(const SDL_Rect *area,const uint32_t *start)
{
    const int pitch=WIDTH*(int)sizeof(uint32_t);
    bool ok=SDL_UpdateTexture(texture,area,start,pitch)==0;
    if(pad_texture && SDL_UpdateTexture(pad_texture,area,start,pitch)!=0)ok=false;
    return ok;
}
static void update_scene_saved(bool saved)
{
    int slot=-1;
    for(unsigned i=0;i<2;++i)if(shelf_scene[i].tv==texture && shelf_scene[i].pad==pad_texture){slot=(int)i;break;}
    if(!saved){
        if(slot>=0)shelf_scene[slot].valid=false;
        (void)upload_scene_part(NULL,canvas);return;
    }
    if(slot<0){
        slot=shelf_scene[0].tv==previous_texture && previous_texture?1:0;
        shelf_scene[slot].tv=texture;shelf_scene[slot].pad=pad_texture;shelf_scene[slot].valid=false;
    }
    if(!shelf_scene[slot].pixels && !shelf_scene[slot].allocation_failed){
        shelf_scene[slot].pixels=malloc(sizeof(canvas));
        shelf_scene[slot].allocation_failed=!shelf_scene[slot].pixels;
    }
    uint32_t *prev=shelf_scene[slot].pixels;
    if(!prev){(void)upload_scene_part(NULL,canvas);return;}
    bool ok=true;
    if(shelf_scene[slot].valid){
        CcShelfBand bands[CC_SHELF_BANDS];unsigned n=cc_shelf_dirty_bands(prev,canvas,WIDTH,HEIGHT,bands);
        if(!n)return;
        unsigned rows=0;for(unsigned i=0;i<n;++i)rows+=bands[i].count;
        /* Each partial SDL upload can wait for the current GX2 texture.
           For every other scroll scope, coalesce closely spaced row spans
           rather than locking the same TV and DRC textures per widget. */
        if(sc_frame_only && n>1){
            unsigned span=bands[n-1].first+bands[n-1].count-bands[0].first;
            if(span<=rows+24 && span<=HEIGHT*3/4){bands[0].count=span;rows=span;n=1;}
        }
        /* Keep large uploads on SDL's full-surface fast path. A backend which
         * declines a subrectangle falls back to a complete upload immediately. */
        if(n<=4 && rows<=HEIGHT*3/4){
            for(unsigned i=0;i<n && ok;++i){
                SDL_Rect r={0,(int)bands[i].first,WIDTH,(int)bands[i].count};
                const size_t offset=(size_t)r.y*WIDTH;
                ok=upload_scene_part(&r,canvas+offset);
                if(ok)memcpy(prev+offset,canvas+offset,(size_t)r.h*WIDTH*sizeof(uint32_t));
            }
            if(ok)return;
        }
    }
    ok=upload_scene_part(NULL,canvas);shelf_scene[slot].valid=ok;
    if(ok)memcpy(prev,canvas,sizeof(canvas));
}
static void update_scene(void){update_scene_saved(false);}

static void clear_output(SDL_Renderer *output)
{
    SDL_SetRenderDrawColor(output,0,0,0,255);
    SDL_RenderClear(output);
}

static unsigned rest_lid_coverage(const UiView *view,OSTime now)
{
    if(!view || !view->resting || view->offer_open || (notch_options&NOTCH_REDUCE_MOTION))return 0;
    return rest_display_coverage(&view->rest_display,(uint64_t)OSTicksToMilliseconds(now));
}

static unsigned draw_gamepad_eyelids(SDL_Renderer *output,const UiView *view,OSTime now)
{
    if(update_view()->phase==UPDATE_READY)return 0;
    const unsigned cover=rest_lid_coverage(view,now);
    if(!output || !cover)return 0;
    enum { LID_STRIPS=64 };
    const int depth=(int)(cover*HEIGHT/510u);
    const unsigned bend=cover*(255-cover)/650u;
    SDL_Rect lids[LID_STRIPS*2],edge[LID_STRIPS*2];
    for(int i=0;i<LID_STRIPS;++i) {
        const int x=i*WIDTH/LID_STRIPS,end=(i+1)*WIDTH/LID_STRIPS;
        const int side=2*i+1-LID_STRIPS;
        const int lift=(int)bend*(side*side)/(LID_STRIPS*LID_STRIPS);
        int d=depth+lift;
        if(d>HEIGHT/2)d=HEIGHT/2;
        lids[2*i]=(SDL_Rect){x,0,end-x,d};
        lids[2*i+1]=(SDL_Rect){x,HEIGHT-d,end-x,d};
        edge[2*i]=(SDL_Rect){x,d,end-x,d<HEIGHT/2?2:0};
        edge[2*i+1]=(SDL_Rect){x,HEIGHT-d-2,end-x,d<HEIGHT/2?2:0};
    }
    SDL_SetRenderDrawColor(output,16,13,23,255);
    SDL_RenderFillRects(output,lids,2*LID_STRIPS);
    if(depth<HEIGHT/2) {
        SDL_BlendMode blend;
        SDL_GetRenderDrawBlendMode(output,&blend);
        SDL_SetRenderDrawBlendMode(output,SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(output,16,13,23,100);
        SDL_RenderFillRects(output,edge,2*LID_STRIPS);
        SDL_SetRenderDrawBlendMode(output,blend);
        return 2;
    }
    return 1;
}

static void draw_sim_lock(const UiView *view);
static void dim_zone(Rect,uint32_t,unsigned);
static void draw_rest_controls_layer(SDL_Renderer *,const UiView *,OSTime);
static void draw_clock_layer(SDL_Renderer *,const UiView *,OSTime);
static unsigned draw_shared_scroll(SDL_Renderer *,const UiView *);
static unsigned pour_overlay(const UiView *,SDL_Renderer *,OSTime);

static WiiPointerCursor pointer_presented;

#include "wiimote_point.h"
#include "wiimote_grip.h"
#include "wiimote_fx.h"
#include "pointer_art.h"
static WiiPointerFx pointer_fx;
static uint8_t *private_hand_rgba,*private_grip_rgba;
static unsigned private_hand_width,private_grip_width;
static PointerArtBounds private_hand_bounds,private_grip_bounds;
static unsigned private_hand_kind; /* 1 = private SD PNG, 2 = private build reference. */
#ifdef CREAM_LOCAL_WII_POINTER
extern const uint8_t local_wii_pointer_begin[],local_wii_pointer_end[];
__asm__(".pushsection .rodata.local_pointer,\"a\",@progbits\n"
        ".global local_wii_pointer_begin,local_wii_pointer_end\n"
        "local_wii_pointer_begin:\n"
        ".incbin \"" CREAM_LOCAL_WII_POINTER "\"\n"
        "local_wii_pointer_end:\n"
        ".popsection\n");
#endif

static bool finish_private_hand(png_image *image,unsigned kind)
{
    bool ok=false;
    if(image->width<=192 && image->height<=192 && image->width>=8 && image->height>=8) {
        image->format=PNG_FORMAT_RGBA;
        uint8_t *rgba=malloc(PNG_IMAGE_SIZE(*image));
        PointerArtBounds bounds;
        if(rgba && png_image_finish_read(image,NULL,rgba,0,NULL) &&
           pointer_art_bounds(rgba,image->width,image->height,&bounds)) {
            if(kind==3){private_grip_rgba=rgba;private_grip_width=image->width;private_grip_bounds=bounds;}
            else {private_hand_rgba=rgba;private_hand_width=image->width;private_hand_bounds=bounds;private_hand_kind=kind;}
            ok=true;
        } else free(rgba);
    }
    png_image_free(image);
    return ok;
}
/* Only local opt-in files are consulted; neither private pose is distributed. */
static void load_private_grip(const char *mount){
    char path[320],part[320],previous[320];
    if(!preference_paths(mount,"wiimote-grab.png",path,part,previous))return;
    FILE *f=fopen(path,"rb");if(!f)return;
    if(!fseek(f,0,SEEK_END)){
        const long n=ftell(f);
        if(n>0 && n<=262144 && !fseek(f,0,SEEK_SET)){
            png_image image={0};image.version=PNG_IMAGE_VERSION;
            if(png_image_begin_read_from_stdio(&image,f))finish_private_hand(&image,3);
            else png_image_free(&image);
        }
    }
    fclose(f);
}
static void load_private_hand(const char *mount)
{
    load_private_grip(mount);
    char path[320],part[320],previous[320];
    if(preference_paths(mount,"wiimote-original.png",path,part,previous)) {
        FILE *f=fopen(path,"rb");if(f) {
            if(!fseek(f,0,SEEK_END)){
                const long bytes=ftell(f);
                if(bytes>0 && bytes<=262144 && !fseek(f,0,SEEK_SET)) {
                    png_image image={0};image.version=PNG_IMAGE_VERSION;
                    if(png_image_begin_read_from_stdio(&image,f) && finish_private_hand(&image,1)) {
                        fclose(f);return;
                    }
                    png_image_free(&image);
                }
            }
            fclose(f);
        }
    }
#ifdef CREAM_LOCAL_WII_POINTER
    png_image image={0};image.version=PNG_IMAGE_VERSION;
    if(png_image_begin_read_from_memory(&image,local_wii_pointer_begin,
        (size_t)(local_wii_pointer_end-local_wii_pointer_begin)))finish_private_hand(&image,2);
    else png_image_free(&image);
#endif
}

static bool pointer_fx_live_presented;
static Rect hover_box,hover_probe_box;
static int hover_id=UI_NONE,hover_x,hover_y;
static bool hover_probe,hover_dirty;
#include "hover_contour.h"
#define CC_HOVER_SHAPES
static HcPaint hover_surfaces;static int hover_radius;static bool hover_stepped;
static Rect hover_clip={0,0,WIDTH,HEIGHT};
static uint64_t hover_started;static unsigned hover_phase_painted;
static uint32_t icon_mix(uint32_t from,uint32_t to,unsigned amount);
static uint32_t hover_stroke_color(HcStroke stroke){
    /* A translucent white edge is the reflection in Aero glass, not a
       generic white halo. Dark mode mixes toward the current visible ink. */
    return stroke.highlight?icon_mix(accent,dark_mode?ink:0xFFFFFFFF,stroke.highlight):accent;
}
static void hover_gpu_shape(SDL_Renderer *out,Rect box,int radius,bool stepped,HcStroke stroke){
    uint32_t tone=hover_stroke_color(stroke);
    if(!stepped){
        HcAA v[HC_AA_POINTS*HC_AA_LANES];int indices[HC_AA_INDEXES];
        int count=hc_aa_mesh(box,radius,stroke.inset,v,indices);
        if(count>0){
            SDL_Vertex verts[HC_AA_POINTS*HC_AA_LANES];
            for(unsigned i=0;i<HC_AA_POINTS*HC_AA_LANES;i++){
                verts[i]=(SDL_Vertex){{v[i].x,v[i].y},
                    {(Uint8)(tone>>24),(Uint8)(tone>>16),(Uint8)(tone>>8),(Uint8)(stroke.opacity*v[i].coverage/255u)},
                    {0,0}};
            }
            if(SDL_RenderGeometry(out,NULL,verts,HC_AA_POINTS*HC_AA_LANES,indices,count)==0)return;
        }
    }
    HcPoint v[HC_POINTS];SDL_Point p[HC_POINTS];
    int n=hc_material_contour(box,radius,stroke.inset,stepped,v);
    for(int i=0;i<n;i++)p[i]=(SDL_Point){v[i].x,v[i].y};
    if(n>1){SDL_SetRenderDrawColor(out,tone>>24,tone>>16,tone>>8,stroke.opacity);SDL_RenderDrawLines(out,p,n);}
}
static void hover_gpu_line(SDL_Renderer *out,HcStroke stroke){
    hover_gpu_shape(out,hover_box,hover_radius,hover_stepped,stroke);
}
static void hover_gpu(SDL_Renderer *out){
    if(hover_id==UI_NONE || hover_box.w<5 || hover_box.h<5)return;
    const unsigned ph=hover_phase_painted;
    SDL_BlendMode old;SDL_GetRenderDrawBlendMode(out,&old);SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_BLEND);
    SDL_Rect previous;bool clipped=SDL_RenderIsClipEnabled(out);SDL_RenderGetClipRect(out,&previous);
    SDL_Rect c={hover_clip.x,hover_clip.y,hover_clip.w,hover_clip.h};
    if(clipped&&!SDL_IntersectRect(&previous,&c,&c)){SDL_SetRenderDrawBlendMode(out,old);return;}
    SDL_RenderSetClipRect(out,&c);
    HcStroke strokes[4];const int count=hc_hover_strokes(solid_style,control_prefs.hover,ph,strokes);
    for(int i=0;i<count;++i)hover_gpu_line(out,strokes[i]);
    SDL_RenderSetClipRect(out,clipped?&previous:NULL);SDL_SetRenderDrawBlendMode(out,old);
}
static SDL_Texture *pointer_texture[2],*grip_texture[2];
static uint32_t grip_colors[2][2];
static uint32_t pointer_theme_colors[2][2];
static SDL_Texture *pointer_fx_texture[2][3];
static uint32_t icon_mix(uint32_t from,uint32_t to,unsigned amount);

static void hud_ring(SDL_Renderer *,int,int,int,unsigned,uint32_t,unsigned);
static void hud_pixel(int,int,uint32_t,unsigned);
static void hud_line(SDL_Renderer *,int,int,int,int,uint32_t,unsigned);
static unsigned hud_round_stroke(SDL_Renderer *,int,int,int,int,uint32_t,unsigned,int);
static unsigned hud_spotlight(SDL_Renderer *,int,int,uint32_t,unsigned,int);

static uint32_t hand_fill(void)
{
    return icon_mix(0xfffcf6ff,accent,78);
}
static uint32_t hand_ink(void)
{
    return icon_mix(0x17141aff,accent,36);
}
static void pointer_metrics(int *width,int *height,int *tip_x,int *tip_y,int *palm_x,int *palm_y)
{
    if(!private_hand_rgba) {
        *width=CC_POINT_W*46/CC_POINT_H;*height=46;
        *tip_x=CC_POINT_TIP_X * (*width)/CC_POINT_W;*tip_y=CC_POINT_TIP_Y * (*height)/CC_POINT_H;
    } else {
        const PointerArtBounds *b=&private_hand_bounds;
        *height=46;*width=(int)(b->width*46/b->height);
        if(*width>60){*width=60;*height=(int)(b->height*60/b->width);}
        if(*width<1)*width=1;
        if(*height<1)*height=1;
        *tip_x=(int)(b->tip_x*(unsigned)*width/b->width);
        *tip_y=(int)(b->tip_y*(unsigned)*height/b->height);
    }
    *palm_x=*width*56/100;*palm_y=*height*69/100;
}
static unsigned pointer_scale(uint64_t now,bool reduce)
{
    return wii_fx_scale(&pointer_fx,now,reduce)*input_pointer_scale(control_prefs.pointer_size)/100;
}
static void pointer_palm_offset(unsigned scale,int *x,int *y)
{
    int w,h,tx,ty,px,py;pointer_metrics(&w,&h,&tx,&ty,&px,&py);
    *x=(px-tx)*(int)scale/100;*y=(py-ty)*(int)scale/100;
}
static unsigned pointer_texture_width(void){return private_hand_rgba?private_hand_bounds.width:CC_POINT_W;}
static unsigned pointer_texture_height(void){return private_hand_rgba?private_hand_bounds.height:CC_POINT_H;}
static uint32_t pointer_tex_pixel(unsigned x,unsigned y)
{
    if(private_hand_rgba) {
        const PointerArtBounds *b=&private_hand_bounds;
        return pointer_art_tint(private_hand_rgba+((size_t)(b->top+y)*private_hand_width+b->left+x)*4,accent);
    }
    return pointer_art_tint(cc_point_rgba+4*(y*CC_POINT_W+x),accent);
}
static unsigned grip_width(void){return private_grip_rgba?private_grip_bounds.width:CC_GRAB_W;}
static unsigned grip_height(void){return private_grip_rgba?private_grip_bounds.height:CC_GRAB_H;}
static uint32_t grip_pixel(unsigned x,unsigned y){
    const PointerArtBounds *b=&private_grip_bounds;
    const uint8_t *p=private_grip_rgba?
        private_grip_rgba+((size_t)(b->top+y)*private_grip_width+b->left+x)*4:
        cc_grab_rgba+4*(y*CC_GRAB_W+x);
    /* Match the open hand's neutral-preserving tint, NOT a luminance
       recolor: keep drmr's ink, dimensional shading and the real P1 mark. */
    return pointer_art_tint(p,accent);
}
static void grip_metrics(int *w,int *h,int *x,int *y){
    int ox,oy;pointer_palm_offset(100,&ox,&oy);
    *w=CC_GRAB_W;*h=CC_GRAB_H;
    /* drmr aligned the grip to the same IR hotspot as the pointing pose:
       source canvas (48,48), minus the transparent crop. Never offset it twice. */
    if(!private_grip_rgba){*x=CC_GRAB_PALM_X;*y=CC_GRAB_PALM_Y;return;}
    if(private_grip_rgba){
        const PointerArtBounds *b=&private_grip_bounds;
        *h=38;*w=(int)b->width*38/(int)b->height;
        if(*w>54){*w=54;*h=(int)b->height*54/(int)b->width;}
        if(*w<1)*w=1;if(*h<1)*h=1;
    }
    *x=(*w)/2-ox;*y=(*h)*55/100-oy; /* private PNG has no hotspot metadata */
}
/* Input and rings always use the IR hotspot. Palm-attached light and trail
   follow the visible glove instead. Preserve the sampled pose along the
   trail so it does not jump sideways when the fingers close or open. */
static void pose_palm_offset(bool grip,unsigned scale,int *x,int *y)
{
    if(!grip){pointer_palm_offset(scale,x,y);return;}
    int w,h,tx,ty;grip_metrics(&w,&h,&tx,&ty);
    *x=(w/2-tx)*(int)scale/100;*y=(h*55/100-ty)*(int)scale/100;
}
static void trail_palm_offset(const WiiFxPoint *p,unsigned size,int *x,int *y)
{
    pose_palm_offset(p->grip,(p->down?89u:100u)*size/100u,x,y);
}
static bool hold_over_cup(int x,int y)
{
    return x>=rest_hold_button.x && x<rest_hold_button.x+rest_hold_button.w &&
           y>=rest_hold_button.y && y<rest_hold_button.y+rest_hold_button.h;
}
static unsigned hold_progress_segments(uint64_t age,bool cup)
{
    const unsigned target=cup?3000:525;
    return age>=target?24:(unsigned)(age*24/target);
}
static unsigned pointer_hold_target_ms(const WiiPointerFx *fx)
{
    return hold_over_cup(fx->press_x,fx->press_y)?3000:525;
}
static bool pointer_pending_animation(const WiiPointerFx *fx,uint64_t now)
{
    return wii_fx_animating(fx,now) ||
        (fx->held && fx->have_press && now-fx->pressed_at<pointer_hold_target_ms(fx));
}
/* Wii U SDL's GX2 QueueGeometry accepts textured vertices. Submit the
 * whole rounded trail in two batches instead of three Copy/CopyEx calls
 * for each segment (plus per-segment atan2). Arrays are bounded on stack. */
static SDL_Texture *hud_fx_mask(SDL_Renderer *,unsigned);
static void hud_fx_color(SDL_Texture *,uint32_t,unsigned);
typedef struct { int ax,ay,bx,by; unsigned alpha; } PointerTrailSegment;
static void pointer_quad(SDL_Vertex *v,int *indices,unsigned *n,unsigned *ni,
                         float x0,float y0,float x1,float y1,float x2,float y2,float x3,float y3,
                         SDL_Color color)
{
    const unsigned j=*n,k=*ni;
    v[j]=(SDL_Vertex){{x0,y0},color,{0,0}};
    v[j+1]=(SDL_Vertex){{x1,y1},color,{1,0}};
    v[j+2]=(SDL_Vertex){{x2,y2},color,{1,1}};
    v[j+3]=(SDL_Vertex){{x3,y3},color,{0,1}};
    indices[k]=(int)j;indices[k+1]=(int)j+1;indices[k+2]=(int)j+2;
    indices[k+3]=(int)j;indices[k+4]=(int)j+2;indices[k+5]=(int)j+3;
    *n+=4;*ni+=6;
}
static unsigned pointer_trail_batch(SDL_Renderer *out,const PointerTrailSegment *segments,
                                    unsigned count,uint32_t color,int radius)
{
    if(!count || !out)return 0;
    if(count>WII_FX_TRAIL)count=WII_FX_TRAIL;
    if(radius>8)radius=8;
    SDL_Texture *strip=hud_fx_mask(out,2),*cap=hud_fx_mask(out,1);
    static bool geometry_failed[2];
    const unsigned slot=out==pad_renderer?1:0;
    if(strip && cap && !geometry_failed[slot]) {
        SDL_Vertex strips[WII_FX_TRAIL*4],caps[WII_FX_TRAIL*8];
        int si[WII_FX_TRAIL*6],ci[WII_FX_TRAIL*12];
        unsigned sn=0,cn=0,sni=0,cni=0;
        /* One ribbon, joined at shared cross sections. Do NOT draw circular
         * caps over every sample; overlapping alpha made a string of beads. */
        float nx[WII_FX_TRAIL],ny[WII_FX_TRAIL];
        bool valid[WII_FX_TRAIL];
        for(unsigned i=0;i<count;++i){
            const PointerTrailSegment *s=&segments[i];
            const float dx=s->bx-s->ax,dy=s->by-s->ay,len=sqrtf(dx*dx+dy*dy);
            valid[i]=s->alpha && len>=1.f;
            nx[i]=valid[i]?-dy/len:0;ny[i]=valid[i]?dx/len:0;
        }
        for(unsigned i=0;i<count;++i) {
            const PointerTrailSegment *s=&segments[i];
            if(!valid[i])continue;
            const bool prev=i>0&&valid[i-1]&&segments[i-1].bx==s->ax&&segments[i-1].by==s->ay;
            const bool next=i+1<count&&valid[i+1]&&segments[i+1].ax==s->bx&&segments[i+1].ay==s->by;
            const unsigned a=prev?segments[i-1].alpha:(s->alpha>4?s->alpha/4:1);
            const unsigned b=s->alpha;
            /* Taper at the fading end; interpolate capacity/opacity along the
               stroke, not per stamp. Bound the miter on sharp turns. */
            const float ra=radius*(0.20f+0.80f*sqrtf((float)a/255.f));
            const float rb=radius*(0.20f+0.80f*sqrtf((float)b/255.f));
            float ax=nx[i],ay=ny[i],bx=nx[i],by=ny[i];
            if(prev){
                const float d=1.f+nx[i-1]*nx[i]+ny[i-1]*ny[i];
                if(d>0.55f){ax=(nx[i-1]+nx[i])/d;ay=(ny[i-1]+ny[i])/d;}
                else {ax=0.45f*(nx[i-1]+nx[i]);ay=0.45f*(ny[i-1]+ny[i]);}
            }
            if(next){
                const float d=1.f+nx[i+1]*nx[i]+ny[i+1]*ny[i];
                if(d>0.55f){bx=(nx[i+1]+nx[i])/d;by=(ny[i+1]+ny[i])/d;}
                else {bx=0.45f*(nx[i+1]+nx[i]);by=0.45f*(ny[i+1]+ny[i]);}
            }
            const SDL_Color c={(Uint8)(color>>24),(Uint8)(color>>16),(Uint8)(color>>8),(Uint8)b};
            const unsigned v=sn;
            pointer_quad(strips,si,&sn,&sni,s->ax+ax*ra,s->ay+ay*ra,s->bx+bx*rb,s->by+by*rb,
                         s->bx-bx*rb,s->by-by*rb,s->ax-ax*ra,s->ay-ay*ra,c);
            strips[v].color.a=strips[v+3].color.a=(Uint8)a;
            /* Only two terminal caps per continuous run. */
            if(!prev){
                SDL_Color start=c;start.a=(Uint8)a;
                pointer_quad(caps,ci,&cn,&cni,s->ax-ra,s->ay-ra,s->ax+ra,s->ay-ra,
                             s->ax+ra,s->ay+ra,s->ax-ra,s->ay+ra,start);
            }
            if(!next)pointer_quad(caps,ci,&cn,&cni,s->bx-rb,s->by-rb,s->bx+rb,s->by-rb,
                                s->bx+rb,s->by+rb,s->bx-rb,s->by+rb,c);
        }
        hud_fx_color(strip,0xffffffffu,255);hud_fx_color(cap,0xffffffffu,255);
        if((!sn || SDL_RenderGeometry(out,strip,strips,(int)sn,si,(int)sni)==0) &&
           (!cn || SDL_RenderGeometry(out,cap,caps,(int)cn,ci,(int)cni)==0))
            return (sn!=0)+(cn!=0);
        /* One conservative fallback per renderer; no recurring failed calls. */
        geometry_failed[slot]=true;
    }
    unsigned calls=0;
    for(unsigned i=0;i<count;++i) {
        const PointerTrailSegment *s=&segments[i];
        calls+=hud_round_stroke(out,s->ax,s->ay,s->bx,s->by,color,s->alpha,radius);
    }
    return calls;
}
static unsigned pointer_motion(SDL_Renderer *out,WiiPointerCursor cursor,uint64_t now,bool reduce)
{
    if(!out || !cursor.visible || reduce)return 0;
    SDL_BlendMode old;
    SDL_GetRenderDrawBlendMode(out,&old);SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_BLEND);
    const uint32_t glow=icon_mix(cream,accent,168);
    const uint32_t edge=icon_mix(hand_ink(),accent,115);
    unsigned calls=0;
    const unsigned size=input_pointer_scale(control_prefs.pointer_size);

    if(control_prefs.pointer_trail && pointer_fx.count) {
        PointerTrailSegment segments[WII_FX_TRAIL];
        unsigned segment_count=0;
        const unsigned first=(pointer_fx.next+WII_FX_TRAIL-pointer_fx.count)%WII_FX_TRAIL;
        for(unsigned i=1;i<pointer_fx.count;++i) {
            const WiiFxPoint *a=&pointer_fx.points[(first+i-1)%WII_FX_TRAIL];
            const WiiFxPoint *b=&pointer_fx.points[(first+i)%WII_FX_TRAIL];
            const uint64_t age=now-b->at;
            if(age>=WII_FX_TRAIL_MS)continue;
            const unsigned life=WII_FX_TRAIL_MS-(unsigned)age;
            const unsigned opacity=input_effect_alpha(control_prefs.pointer_trail,
                life*life*210/(WII_FX_TRAIL_MS*WII_FX_TRAIL_MS));
            int ax,ay,bx,by;trail_palm_offset(a,size,&ax,&ay);trail_palm_offset(b,size,&bx,&by);
            if(segment_count<WII_FX_TRAIL)segments[segment_count++]=(PointerTrailSegment){
                a->x+ax,a->y+ay,b->x+bx,b->y+by,opacity};
        }
        const WiiFxPoint *tip=&pointer_fx.points[(pointer_fx.next+WII_FX_TRAIL-1)%WII_FX_TRAIL];
        int px,py;pose_palm_offset(cursor.grabbing,pointer_scale(now,reduce),&px,&py);

        int ox,oy;trail_palm_offset(tip,size,&ox,&oy);
        const unsigned distance=wii_fx_distance(tip->x+ox,tip->y+oy,cursor.x+px,cursor.y+py);
        if(now-tip->at<100 && distance>0 && distance<90 && segment_count<WII_FX_TRAIL)
            segments[segment_count++]=(PointerTrailSegment){tip->x+ox,tip->y+oy,cursor.x+px,cursor.y+py,
                input_effect_alpha(control_prefs.pointer_trail,190)};
        calls+=pointer_trail_batch(out,segments,segment_count,glow,3+(int)control_prefs.pointer_trail);
    }
    if(pointer_fx.have_press && now-pointer_fx.pressed_at<WII_FX_CLICK_MS) {
        const unsigned age=(unsigned)(now-pointer_fx.pressed_at);
        const unsigned life=WII_FX_CLICK_MS-age;
        const int radius=6+(int)(age*21/WII_FX_CLICK_MS);
        hud_ring(out,pointer_fx.press_x,pointer_fx.press_y,radius,24,edge,life*120/WII_FX_CLICK_MS);
        hud_ring(out,pointer_fx.press_x,pointer_fx.press_y,radius+1,24,glow,life*216/WII_FX_CLICK_MS);
        calls+=2;
    }
    if(dark_mode && control_prefs.pointer_light && pointer_fx.have_press) {
        const uint64_t age=now-pointer_fx.pressed_at;
        unsigned opacity=0;int radius=17;
        if(pointer_fx.held) {
            const unsigned grow=age>=700?700:(unsigned)age;
            opacity=100+grow*48/700;radius=17+(int)(grow*16/700);
        } else if(pointer_fx.have_release && now-pointer_fx.released_at<WII_FX_RELEASE_MS) {
            const unsigned left=WII_FX_RELEASE_MS-(unsigned)(now-pointer_fx.released_at);
            opacity=148*left/WII_FX_RELEASE_MS;radius=17+(int)(left*16/WII_FX_RELEASE_MS);
        } else if(age<WII_FX_CLICK_MS)opacity=(unsigned)((WII_FX_CLICK_MS-age)*100/WII_FX_CLICK_MS);
        int px,py;pose_palm_offset(cursor.grabbing,pointer_scale(now,reduce),&px,&py);
        calls+=hud_spotlight(out,cursor.x+px,cursor.y+py,icon_mix(0xffffffffu,accent,112),
            input_effect_alpha(control_prefs.pointer_light,opacity),radius);
    }
    if(pointer_fx.held && pointer_fx.have_press) {
        const uint64_t age=now-pointer_fx.pressed_at;
        if(age>=80) {
            const unsigned steps=hold_progress_segments(age,pointer_hold_target_ms(&pointer_fx)==3000);
            hud_ring(out,cursor.x,cursor.y,14,24,edge,122);
            hud_ring(out,cursor.x,cursor.y,14,steps,glow,245);
            hud_ring(out,cursor.x,cursor.y,15,steps,glow,145);
            calls+=3;
        }
    }
    if(pointer_fx.have_release && now-pointer_fx.released_at<WII_FX_RELEASE_MS) {
        const unsigned age=(unsigned)(now-pointer_fx.released_at);
        hud_ring(out,cursor.x,cursor.y,14+(int)(age*8/WII_FX_RELEASE_MS),24,glow,
                 (WII_FX_RELEASE_MS-age)*176/WII_FX_RELEASE_MS);
        ++calls;
    }
    SDL_SetRenderDrawBlendMode(out,old);return calls;
}

static unsigned draw_controller_pointer(SDL_Renderer *out,const UiView *view)
{
    const WiiPointerCursor cursor=view?view->controller_pointer:(WiiPointerCursor){0};
    const bool on_pad=pad_renderer && out==pad_renderer;
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)!=0;
    if(!on_pad) {
        hover_dirty=false;wii_fx_update(&pointer_fx,cursor,now);
        pointer_presented=cursor;
        pointer_fx_live_presented=!reduce && pointer_pending_animation(&pointer_fx,now);
    }
    hover_phase_painted=hc_effect_phase(solid_style,control_prefs.hover,hover_started,now,reduce);
    if(!out || !cursor.visible || (on_pad && view->rest_display.phase!=REST_DISPLAY_LIVE))return 0;
    const unsigned slot=on_pad?1:0;
    const uint32_t fill=hand_fill(),edge=accent;
    const unsigned tex_w=cursor.grabbing?grip_width():pointer_texture_width();
    const unsigned tex_h=cursor.grabbing?grip_height():pointer_texture_height();
    SDL_Texture **pose=cursor.grabbing?&grip_texture[slot]:&pointer_texture[slot];
    uint32_t *theme=cursor.grabbing?grip_colors[slot]:pointer_theme_colors[slot];
    if(!(*pose)) {
        (*pose)=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,
            SDL_TEXTUREACCESS_STREAMING,tex_w,tex_h);
        if(!(*pose))return 0;
        SDL_SetTextureBlendMode((*pose),SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode((*pose),SDL_ScaleModeLinear);
        theme[0]=0;
    }
    if(theme[0]!=edge || theme[1]!=fill) {
        static uint32_t pixels[192*192];
        for(unsigned y=0;y<tex_h;++y)for(unsigned x=0;x<tex_w;++x)
            pixels[y*tex_w+x]=cursor.grabbing?grip_pixel(x,y):pointer_tex_pixel(x,y);
        if(SDL_UpdateTexture((*pose),NULL,pixels,tex_w*4)!=0)return 0;
        theme[0]=edge;
        theme[1]=fill;
    }
    hover_gpu(out);
    const unsigned calls=pointer_motion(out,cursor,now,reduce);
    const unsigned scale=pointer_scale(now,reduce);
    int w,h,tx,ty,px,py;pointer_metrics(&w,&h,&tx,&ty,&px,&py);
    if(cursor.grabbing)grip_metrics(&w,&h,&tx,&ty);
    const SDL_Rect target={cursor.x-tx*(int)scale/100,cursor.y-ty*(int)scale/100,
                          w*(int)scale/100,h*(int)scale/100};
    SDL_RenderCopy(out,(*pose),NULL,&target);
    return calls+1;
}

static void present_flat(const UiView *view)
{
    clear_output(renderer);
    SDL_RenderCopy(renderer,texture,NULL,NULL);
    const OSTime now=OSGetSystemTime();
    if(!view->now_playing){
    draw_shared_scroll(renderer,view);
    draw_clock_layer(renderer,view,now);
    draw_rest_controls_layer(renderer,view,now);
    pour_overlay(view,renderer,now);
    }
    np_draw_overlay(renderer,view,now);
    draw_controller_pointer(renderer,view);
    SDL_RenderPresent(renderer);
    if (pad_renderer) {
        clear_output(pad_renderer);
        SDL_RenderCopy(pad_renderer,pad_texture,NULL,NULL);
        if(!view->now_playing){
        draw_shared_scroll(pad_renderer,view);
        draw_clock_layer(pad_renderer,view,now);
        draw_rest_controls_layer(pad_renderer,view,now);
        pour_overlay(view,pad_renderer,now);
        }
        draw_gamepad_eyelids(pad_renderer,view,now);
        np_draw_overlay(pad_renderer,view,now);
        draw_controller_pointer(pad_renderer,view);
        SDL_RenderPresent(pad_renderer);
    }
}

bool ui_init(const char *sd_mount)
{
    load_rest_art();
    control_prefs=read_input_preferences(sd_mount);
    load_private_hand(sd_mount);
    const AppearancePrefs appearance=read_appearance(sd_mount);
    solid_style=appearance.solid;
    dark_mode=appearance.dark;
    save_grid_mode=appearance.save_grid;
    clock_mode=appearance.clock;compact_drawer=appearance.drawer;
    notch_options=appearance.notch;current_wallpaper=appearance.wallpaper;current_pattern=appearance.pattern;
    apply_theme(appearance.theme);
    char path[256], choice[8];
    FILE *prefs = video_path(path, sd_mount) ? fopen(path, "r") : NULL;
    if (prefs) {
        if (fgets(choice, sizeof(choice), prefs)) {
            if (!strncmp(choice, "FHD", 3)) tv_height = 1080;
            else if (!strncmp(choice, "HD", 2)) tv_height = 720;
        }
        fclose(prefs);
    }
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) == 0) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, tv_height > HEIGHT ? "linear" : "nearest");
        if (!start_renderer(tv_height) && (tv_height != 1080 || !start_renderer(720)) && tv_height != HEIGHT)
            start_renderer(HEIGHT);
        if (texture) {
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
            SDL_RendererInfo info;
            if (SDL_GetRendererInfo(renderer, &info) == 0)
                snprintf(renderer_name, sizeof(renderer_name), "%s", info.name);
            if(SDL_GetRendererOutputSize(renderer,&tv_output_width,&tv_output_height)!=0)
                tv_output_width=tv_output_height=0;
#ifndef CREAM_PERF_BASELINE
            previous_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
            if (previous_texture) {
                SDL_SetTextureBlendMode(previous_texture, SDL_BLENDMODE_NONE);
                SDL_SetTextureScaleMode(previous_texture,pad_renderer?SDL_ScaleModeLinear:SDL_ScaleModeNearest);
            }
            if (pad_renderer) {
                pad_previous = SDL_CreateTexture(pad_renderer,SDL_PIXELFORMAT_RGBA8888,
                                                 SDL_TEXTUREACCESS_STREAMING,WIDTH,HEIGHT);
                if (pad_previous) {
                    SDL_SetTextureBlendMode(pad_previous,SDL_BLENDMODE_NONE);
                    SDL_SetTextureScaleMode(pad_previous,SDL_ScaleModeNearest);
                }
                if (!pad_previous && previous_texture) {
                    SDL_DestroyTexture(previous_texture);
                    previous_texture = NULL;
                }
            }
            renderer_vsync = SDL_RenderSetVSync(pad_renderer ? pad_renderer : renderer,1) == 0;
#endif
            WHBLogPrint(cc_text(CC_TX_VIDEO_GX2_RENDERING_THROUGH_SDL_1291));
            init_fonts(sd_mount);
            needs_buffers = false;
            return true;
        }
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        renderer = NULL;
        window = NULL;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    WHBLogPrint(cc_text(CC_TX_VIDEO_FALLBACK_OSSCREEN_RENDERING_1292));
    OSScreenInit();
    for (int i = 0; i < 2; ++i) {
        frame_sizes[i] = OSScreenGetBufferSizeEx((OSScreenID)i);
        if (frame_sizes[i]) frames[i] = MEMAllocFromDefaultHeapEx(frame_sizes[i], 256);
    }
    if (!frames[SCREEN_TV] && !frames[SCREEN_DRC]) {
        OSScreenShutdown();
        return false;
    }
    activate_screens();
    init_fonts(sd_mount);
    return true;
}

void ui_suspend(void)
{
    shelf_reset(false);sc_plane.valid=false;sc_card_clear(false);
    needs_buffers = true;
    frame_deadline = 0;
    perf_pause();
}

void ui_shutdown(void)
{
    shelf_reset(true);sc_card_clear(true);
    free(sc_plane.ring);sc_plane.ring=NULL;sc_plane.capacity=0;sc_plane.valid=false;
    for(unsigned i=0;i<2;++i) {
        if(pointer_texture[i])SDL_DestroyTexture(pointer_texture[i]);
        pointer_texture[i]=NULL;
        if(grip_texture[i])SDL_DestroyTexture(grip_texture[i]);
        grip_texture[i]=NULL;
        for(unsigned j=0;j<3;++j){
            if(pointer_fx_texture[i][j])SDL_DestroyTexture(pointer_fx_texture[i][j]);
            pointer_fx_texture[i][j]=NULL;
        }
    }
    free(alerts_backdrop);alerts_backdrop=NULL;alerts_backdrop_ready=false;
    free(notch_backdrop);notch_backdrop=NULL;notch_backdrop_ready=false;
    free(private_hand_rgba);private_hand_rgba=NULL;private_hand_kind=0;
    free(private_grip_rgba);private_grip_rgba=NULL;
    for(unsigned output=0;output<2;++output) {
        for(unsigned k=0;k<CONTROL_STYLE_COUNT;k++){
            if(vertical_pad_mask[output][k])SDL_DestroyTexture(vertical_pad_mask[output][k]);
            vertical_pad_mask[output][k]=NULL;
        }
        if(cloud_stamp[output])SDL_DestroyTexture(cloud_stamp[output]);cloud_stamp[output]=NULL;
        if(update_spinner[output])SDL_DestroyTexture(update_spinner[output]);update_spinner[output]=NULL;
        if(clock_cache[output].surface)SDL_DestroyTexture(clock_cache[output].surface);
        clock_cache[output].surface=NULL;
        if(stylus_notice[output].surface)SDL_DestroyTexture(stylus_notice[output].surface);
        stylus_notice[output].surface=NULL;
        if(rest_plus[output].surface)SDL_DestroyTexture(rest_plus[output].surface);
        rest_plus[output].surface=NULL;
        if(rest_plus[output+2].surface)SDL_DestroyTexture(rest_plus[output+2].surface);
        rest_plus[output+2].surface=NULL;
        if(rest_steam_layers[output])SDL_DestroyTexture(rest_steam_layers[output]);
        rest_steam_layers[output]=NULL;
        if(rest_brand_steam_layers[output])SDL_DestroyTexture(rest_brand_steam_layers[output]);
        rest_brand_steam_layers[output]=NULL;
        if(rest_brand_cups[output].texture)SDL_DestroyTexture(rest_brand_cups[output].texture);
        rest_brand_cups[output]=(RestGlyph){0};
    }
    for(unsigned output=0;output<2;++output)for(unsigned kind=0;kind<2;++kind) {
        if(rest_glyphs[output][kind].texture)SDL_DestroyTexture(rest_glyphs[output][kind].texture);
        rest_glyphs[output][kind]=(RestGlyph){0};
    }
    free(rest_brand_steam_masks);rest_brand_steam_masks=NULL;
    free(rest_art);rest_art=NULL;
#ifndef CREAM_PERF_BASELINE
    free(workspace_previous);workspace_previous=NULL;
#endif
    free(previous_canvas);
    free(base_canvas);
    free(scroll_tile.bg);memset(&scroll_tile,0,sizeof(scroll_tile));
    free(sc_rail_pixels);sc_rail_pixels=NULL;sc_no_rail=false;sc_rail_ready=sc_under_ready=false;
    free(dock_under);
    free(dock_panel);
    dock_under = dock_panel = NULL;
    for (size_t i = 0; i < TEXT_CACHE_SIZE; ++i)
        if (text_cache[i].surface) SDL_FreeSurface(text_cache[i].surface);
    if (body_font) TTF_CloseFont(body_font);
    if (title_font) TTF_CloseFont(title_font);
    if(heading_font_hd)TTF_CloseFont(heading_font_hd);
    if(heading_caption_hd)TTF_CloseFont(heading_caption_hd);
    if (clock_font) TTF_CloseFont(clock_font);
    if (clock_small_font) TTF_CloseFont(clock_small_font);
    clock_font=clock_small_font=NULL;
    if (TTF_WasInit()) TTF_Quit();
    for(unsigned i=0;i<PHOTO_SURFACE_COUNT;++i) {
        if(photo_output_texture[i])SDL_DestroyTexture(photo_output_texture[i]);
        photo_output_texture[i]=NULL;
    }
#ifndef CREAM_PERF_BASELINE
    for(unsigned i=0;i<2;++i)for(unsigned j=0;j<2;++j)
        if(clip_surface[i].texture[j])SDL_DestroyTexture(clip_surface[i].texture[j]);
#endif
    if (renderer) {
        release_output(&pad_window,&pad_renderer,&pad_texture);
        release_output(&window,&renderer,&texture);
        previous_texture = pad_previous = NULL;
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return;
    }
    if (ProcUIInForeground()) {
        for (int i = 0; i < 2; ++i)
            if (frames[i]) OSScreenEnableEx((OSScreenID)i, FALSE);
        OSScreenShutdown();
    }
    for (int i = 0; i < 2; ++i) {
        if (frames[i]) MEMFreeToDefaultHeap(frames[i]);
        frames[i] = NULL;
    }
}

static void horizontal(int x, int y, int width, uint32_t color)
{
    if (y < sc_clip.y || y >= sc_clip.y+sc_clip.h || width <= 0) return;
    int right = x + width;
    if (x < sc_clip.x) x = sc_clip.x;
    if (right > sc_clip.x+sc_clip.w) right = sc_clip.x+sc_clip.w;
    if (content_clip.count && !cc_content_span(&content_clip,y,&x,&right))return;
    if (x >= right) return;
    if (capture) {
        uint8_t *pixel = capture + (HEIGHT - 1 - y) * CAPTURE_STRIDE + x * 3;
        for (int col = x; col < right; ++col) {
            *pixel++ = (uint8_t)(color >> 8);
            *pixel++ = (uint8_t)(color >> 16);
            *pixel++ = (uint8_t)(color >> 24);
        }
        return;
    }
    uint32_t *pixel = canvas + y * WIDTH + x;
    for (int col = x; col < right; ++col) *pixel++ = color;
}

static uint32_t icon_mix(uint32_t from,uint32_t to,unsigned amount);
static unsigned pill_coverage(int radius,int x,int y)
{
    enum { MAX_CACHED_RADIUS=32 };
    static uint8_t cache[MAX_CACHED_RADIUS+1][MAX_CACHED_RADIUS][MAX_CACHED_RADIUS];
    uint8_t *slot=radius<=MAX_CACHED_RADIUS?&cache[radius][y][x]:NULL;
    if(slot && *slot)return *slot-1;
    int rr=radius*8,r2=rr*rr;
    unsigned cover=0;
    for(int sy=1;sy<8;sy+=2)for(int sx=1;sx<8;sx+=2) {
        int dx=rr-8*x-sx,dy=rr-8*y-sy;
        cover+=dx*dx+dy*dy<=r2;
    }
    if(slot)*slot=(uint8_t)(cover+1);
    return cover;
}

static void pill_span_except(int x,int y,int width,uint32_t color,int skip_lo,int skip_hi)
{
    if(skip_lo>=skip_hi){horizontal(x,y,width,color);return;}
    int end=x+width;
    if(x<skip_lo)horizontal(x,y,(end<skip_lo?end:skip_lo)-x,color);
    if(end>skip_hi){int first=x>skip_hi?x:skip_hi;horizontal(first,y,end-first,color);}
}
static void pill_shaded_mask(Rect rect,int radius,uint32_t top,uint32_t middle,uint32_t bottom,Rect skip,int inner)
{
    if(rect.w<=0 || rect.h<=0 || rect.x>=sc_clip.x+sc_clip.w || rect.x+rect.w<=sc_clip.x)return;
    const int lo=rect.y<sc_clip.y?sc_clip.y-rect.y:0;
    int hi=sc_clip.y+sc_clip.h-rect.y;if(hi>rect.h)hi=rect.h;
    if(lo>=hi)return;
    if(radius>rect.w/2)radius=rect.w/2;
    if(radius>rect.h/2)radius=rect.h/2;
#ifdef CC_HOVER_SHAPES
    if(!capture)hc_record(&hover_surfaces,rect,radius);
#endif
    const bool shaded=top!=middle || middle!=bottom;
    for (int row = lo; row < hi; ++row) {
        uint32_t color=middle;
        if(shaded && rect.h>1){
            unsigned t=(unsigned)row*510u/(unsigned)(rect.h-1);
            color=t<=255?icon_mix(top,middle,t):icon_mix(middle,bottom,t-255);
        }
        const int edge=row<radius?row:rect.h-1-row;
        const int y=rect.y+row;
        int skip_lo=0,skip_hi=0;
        if(skip.w>0 && y>=skip.y && y<skip.y+skip.h){
            int k=y-skip.y,inner_edge=k<skip.h-1-k?k:skip.h-1-k;
            int inset=rounded_opaque_inset(inner,inner_edge);
            skip_lo=skip.x+inset;skip_hi=skip.x+skip.w-inset;
        }
        if(edge>=radius) {pill_span_except(rect.x,y,rect.w,color,skip_lo,skip_hi);continue;}
        const int rr=radius*8,r2=rr*rr;
        int inset=0,cy=rr-8*edge-4;
        while(inset<radius && (rr-8*inset-4)*(rr-8*inset-4)+cy*cy>r2)++inset;
        int start=inset>2?inset-2:0;
        int end=inset+2<radius?inset+2:radius;
        pill_span_except(rect.x+end,y,rect.w-2*end,color,skip_lo,skip_hi);
        for(int p=start;p<end;++p) {
            unsigned cover=pill_coverage(radius,p,edge);
            if(!cover)continue;
            int xx[]={rect.x+p,rect.x+rect.w-1-p};
            for(unsigned i=0;i<2;++i)if(xx[i]>=0 && xx[i]<WIDTH && y>=0 && y<HEIGHT) {
                if(xx[i]>=skip_lo && xx[i]<skip_hi)continue;
                if(canvas && !capture && cover<16)
                    horizontal(xx[i],y,1,icon_mix(canvas[y*WIDTH+xx[i]],color,cover*255/16));
                else if(cover>=8) horizontal(xx[i],y,1,color);
            }
        }
    }
}

static void pill_shaded(Rect rect,int radius,uint32_t top,uint32_t middle,uint32_t bottom){
    pill_shaded_mask(rect,radius,top,middle,bottom,(Rect){0},0);
}
static void pill(Rect rect,int radius,uint32_t color){pill_shaded(rect,radius,color,color,color);}

static const uint8_t glyphs[95][7] = {
    ['>' - 32] = { 16, 8, 4, 2, 4, 8, 16 },
    ['(' - 32] = { 2, 4, 8, 8, 8, 4, 2 },
    [')' - 32] = { 8, 4, 2, 2, 2, 4, 8 },
    ['+' - 32] = { 0, 4, 4, 31, 4, 4, 0 },
    ['-' - 32] = { 0, 0, 0, 14, 0, 0, 0 },
    ['.' - 32] = { 0, 0, 0, 0, 0, 12, 12 },
    ['/' - 32] = { 1, 1, 2, 4, 8, 16, 16 },
    ['0' - 32] = { 14, 17, 19, 21, 25, 17, 14 },
    ['1' - 32] = { 4, 12, 4, 4, 4, 4, 14 },
    ['2' - 32] = { 14, 17, 1, 2, 4, 8, 31 },
    ['3' - 32] = { 30, 1, 1, 14, 1, 1, 30 },
    ['4' - 32] = { 2, 6, 10, 18, 31, 2, 2 },
    ['5' - 32] = { 31, 16, 16, 30, 1, 1, 30 },
    ['6' - 32] = { 14, 16, 16, 30, 17, 17, 14 },
    ['7' - 32] = { 31, 1, 2, 4, 8, 8, 8 },
    ['8' - 32] = { 14, 17, 17, 14, 17, 17, 14 },
    ['9' - 32] = { 14, 17, 17, 15, 1, 1, 14 },
    [':' - 32] = { 0, 12, 12, 0, 12, 12, 0 },
    ['?' - 32] = { 14, 17, 1, 2, 4, 0, 4 },
    ['A' - 32] = { 14, 17, 17, 31, 17, 17, 17 },
    ['B' - 32] = { 30, 17, 17, 30, 17, 17, 30 },
    ['C' - 32] = { 14, 17, 16, 16, 16, 17, 14 },
    ['D' - 32] = { 30, 17, 17, 17, 17, 17, 30 },
    ['E' - 32] = { 31, 16, 16, 30, 16, 16, 31 },
    ['F' - 32] = { 31, 16, 16, 30, 16, 16, 16 },
    ['G' - 32] = { 14, 17, 16, 23, 17, 17, 15 },
    ['H' - 32] = { 17, 17, 17, 31, 17, 17, 17 },
    ['I' - 32] = { 14, 4, 4, 4, 4, 4, 14 },
    ['J' - 32] = { 7, 2, 2, 2, 18, 18, 12 },
    ['K' - 32] = { 17, 18, 20, 24, 20, 18, 17 },
    ['L' - 32] = { 16, 16, 16, 16, 16, 16, 31 },
    ['M' - 32] = { 17, 27, 21, 21, 17, 17, 17 },
    ['N' - 32] = { 17, 25, 25, 21, 19, 19, 17 },
    ['O' - 32] = { 14, 17, 17, 17, 17, 17, 14 },
    ['P' - 32] = { 30, 17, 17, 30, 16, 16, 16 },
    ['Q' - 32] = { 14, 17, 17, 17, 21, 18, 13 },
    ['R' - 32] = { 30, 17, 17, 30, 20, 18, 17 },
    ['S' - 32] = { 15, 16, 16, 14, 1, 1, 30 },
    ['T' - 32] = { 31, 4, 4, 4, 4, 4, 4 },
    ['U' - 32] = { 17, 17, 17, 17, 17, 17, 14 },
    ['V' - 32] = { 17, 17, 17, 17, 17, 10, 4 },
    ['W' - 32] = { 17, 17, 17, 21, 21, 27, 17 },
    ['X' - 32] = { 17, 17, 10, 4, 10, 17, 17 },
    ['Y' - 32] = { 17, 17, 10, 4, 4, 4, 4 },
    ['Z' - 32] = { 31, 1, 2, 4, 8, 16, 31 },
    ['_' - 32] = { 0, 0, 0, 0, 0, 0, 31 },
    ['a' - 32] = { 0, 0, 14, 1, 15, 17, 15 },
    ['b' - 32] = { 16, 16, 22, 25, 17, 17, 30 },
    ['c' - 32] = { 0, 0, 14, 17, 16, 17, 14 },
    ['d' - 32] = { 1, 1, 13, 19, 17, 17, 15 },
    ['e' - 32] = { 0, 0, 14, 17, 31, 16, 14 },
    ['f' - 32] = { 6, 9, 8, 28, 8, 8, 8 },
    ['g' - 32] = { 0, 0, 15, 17, 15, 1, 14 },
    ['h' - 32] = { 16, 16, 22, 25, 17, 17, 17 },
    ['i' - 32] = { 4, 0, 12, 4, 4, 4, 14 },
    ['j' - 32] = { 2, 0, 6, 2, 2, 18, 12 },
    ['k' - 32] = { 16, 16, 18, 20, 24, 20, 18 },
    ['l' - 32] = { 12, 4, 4, 4, 4, 4, 14 },
    ['m' - 32] = { 0, 0, 26, 21, 21, 21, 21 },
    ['n' - 32] = { 0, 0, 22, 25, 17, 17, 17 },
    ['o' - 32] = { 0, 0, 14, 17, 17, 17, 14 },
    ['p' - 32] = { 0, 0, 30, 17, 30, 16, 16 },
    ['q' - 32] = { 0, 0, 15, 17, 15, 1, 1 },
    ['r' - 32] = { 0, 0, 22, 25, 16, 16, 16 },
    ['s' - 32] = { 0, 0, 15, 16, 14, 1, 30 },
    ['t' - 32] = { 8, 8, 28, 8, 8, 9, 6 },
    ['u' - 32] = { 0, 0, 17, 17, 17, 19, 13 },
    ['v' - 32] = { 0, 0, 17, 17, 17, 10, 4 },
    ['w' - 32] = { 0, 0, 17, 17, 21, 21, 10 },
    ['x' - 32] = { 0, 0, 17, 10, 4, 10, 17 },
    ['y' - 32] = { 0, 0, 17, 17, 15, 1, 14 },
    ['z' - 32] = { 0, 0, 31, 2, 4, 8, 31 },
};

static uint32_t over_text(uint32_t fill,uint32_t color,unsigned alpha)
{
    unsigned t=256-alpha;
    unsigned r=(((fill>>24)*t+(color>>24)*alpha)>>8);
    unsigned g=(((((fill>>16)&255)*t+((color>>16)&255)*alpha)>>8));
    unsigned b=(((((fill>>8)&255)*t+((color>>8)&255)*alpha)>>8));
    return (r<<24)|(g<<16)|(b<<8)|255;
}

static void font_display_text(TTF_Font *font,const char *value,int width,char result[256])
{
    size_t n=strlen(value);
    if(n>251)n=251;
    while(n && ((unsigned char)value[n]&0xC0)==0x80)--n;
    memcpy(result,value,n);result[n]=0;
    int w=0;
    if(TTF_SizeUTF8(font,result,&w,NULL)!=0 || (w<=width && n==strlen(value)))return;
    // Keep the original font size. Binary-search a UTF-8 boundary that leaves room for an ellipsis.
    size_t lo=0,hi=n;
    while(lo<hi) {
        size_t raw=(lo+hi+1)/2,cut=raw;
        while(cut && ((unsigned char)value[cut]&0xC0)==0x80)--cut;
        memcpy(result,value,cut);memcpy(result+cut,"...",4);
        if(TTF_SizeUTF8(font,result,&w,NULL)==0 && w<=width)lo=raw;
        else hi=raw-1;
    }
    while(lo && ((unsigned char)value[lo]&0xC0)==0x80)--lo;
    memcpy(result,value,lo);memcpy(result+lo,"...",4);
}

static bool draw_font_mode(TTF_Font *font, int x, int y, int width, int height,
                           uint32_t color, const char *value, bool fit,bool fit_whole_word)
{
    if(!font)return false;
    if(!*value||width<=0 || x>=sc_clip.x+sc_clip.w || x+width<=sc_clip.x)return true;
    /* Height can be smaller than the font, so cull with actual font bounds. */
    const int gh=TTF_FontHeight(font),gt=y+(height-gh)/2;
    if(gt+gh+2<=sc_clip.y || gt-2>=sc_clip.y+sc_clip.h)return true;
    // Cache by original text and width so repeated frames never remeasure text.
    bool cached=false;
    SDL_Surface *glyphs=NULL;
    const int key_width=fit?width:0;
    for(size_t i=0;i<TEXT_CACHE_SIZE;++i) {
        if(text_cache[i].surface && text_cache[i].font==font && text_cache[i].width==key_width &&
           !strcmp(text_cache[i].text,value)){glyphs=text_cache[i].surface;cached=true;break;}
    }
    if(!glyphs) {
        char text[256];
        if(fit)font_display_text(font,value,width,text);else snprintf(text,sizeof(text),"%s",value);
        const SDL_Color white={255,255,255,255};
        SDL_Surface *raw=TTF_RenderUTF8_Blended(font,text,white);
        if(!raw)return false;
        glyphs=SDL_ConvertSurfaceFormat(raw,SDL_PIXELFORMAT_RGBA8888,0);
        SDL_FreeSurface(raw);
        if(!glyphs)return false;
        if(strlen(value)<sizeof(text_cache[0].text)){
            size_t slot=text_cache_cursor++%TEXT_CACHE_SIZE;
            if(text_cache[slot].surface)SDL_FreeSurface(text_cache[slot].surface);
            text_cache[slot].font=font;text_cache[slot].width=key_width;text_cache[slot].surface=glyphs;
            snprintf(text_cache[slot].text,sizeof(text_cache[slot].text),"%s",value);
            cached=true;
        }
    }
    const int right=glyphs->w<width?glyphs->w:width;
    y+=(height-glyphs->h)/2;
    for(int row=0;row<glyphs->h;++row){
        if(y+row<sc_clip.y||y+row>=sc_clip.y+sc_clip.h)continue;
        const uint32_t *src=(const uint32_t *)((const uint8_t *)glyphs->pixels+row*glyphs->pitch);
        uint32_t *dst=canvas+(size_t)(y+row)*WIDTH;
        int lo=x>sc_clip.x?x:sc_clip.x,hi=x+right<sc_clip.x+sc_clip.w?x+right:sc_clip.x+sc_clip.w;
        if(content_clip.count&&!cc_content_span(&content_clip,y+row,&lo,&hi))continue;
        for(int col=lo-x;col<hi-x;++col){
            unsigned alpha;
            if(fit_whole_word && glyphs->w>right){
                /* Condense only an overlong fixed sidebar label, preserving all
                 * letters; interpolate the mask instead of dropping columns. */
                unsigned u=right<=1?0:(unsigned)((uint64_t)col*(glyphs->w-1)*256/(right-1));
                unsigned p=u>>8,f=u&255,q=p+1<(unsigned)glyphs->w?p+1:p;
                alpha=((src[p]&255)*(256-f)+(src[q]&255)*f+128)>>8;
            } else alpha=src[col]&255;
            if(alpha)dst[x+col]=alpha==255?color:over_text(dst[x+col],color,alpha);
        }
    }
    if(!cached)SDL_FreeSurface(glyphs);
    return true;
}

static bool draw_font(TTF_Font *font,int x,int y,int width,int height,uint32_t color,const char *value,bool fit)
{
    return draw_font_mode(font,x,y,width,height,color,value,fit,false);
}

static void label(int x, int y, int width, int size, uint32_t color, const char *value)
{
    if (draw_font(size == 3 ? title_font : body_font, x, y, width, 7 * size, color, value, false))
        return;
    const int right = x + width;
    for (; *value && x + 5 * size <= right; ++value) {
        unsigned char c = (unsigned char)*value;
        if ((c & 0xc0) == 0x80) continue;
        if (c < 32 || c > 126) c = '?';
        const uint8_t *glyph = glyphs[c - 32];
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (!(glyph[row] & (16 >> col))) continue;
                for (int dy = 0; dy < size; ++dy)
                    horizontal(x + col * size, y + row * size + dy, size, color);
            }
        }
        x += 6 * size;
    }
}

static void fit_label(int x,int y,int width,int size,uint32_t color,const char *value)
{
    if (!draw_font(size == 3 ? title_font : body_font,x,y,width,7*size,color,value,true))
        label(x,y,width,size,color,value);
}

/* Fixed headings are rasterized at twice the logical resolution. The
 * 2x2 coverage average gives stable strokes on TV and GamePad instead of
 * the block-shaped fallback or nearest-neighbor scaled title glyphs. */
static void crisp_settings_heading(Rect r,bool title,uint32_t color,const char *text)
{
    TTF_Font *font=title?heading_font_hd:heading_caption_hd;
    typedef struct{char text[128];TTF_Font *font;uint16_t w,h;uint8_t alpha[640*40];} HeadingMask;
    static HeadingMask cache[6];static unsigned next;
    HeadingMask *m=NULL;
    if(font&&strlen(text)<sizeof(cache[0].text)){
        for(unsigned i=0;i<6;i++)if(cache[i].font==font&&!strcmp(cache[i].text,text)){m=&cache[i];break;}
        if(!m){
            SDL_Surface *raw=TTF_RenderUTF8_Blended(font,text,(SDL_Color){255,255,255,255});
            if(raw){
                SDL_Surface *g=SDL_ConvertSurfaceFormat(raw,SDL_PIXELFORMAT_RGBA8888,0);SDL_FreeSurface(raw);
                if(g){
                    int w=(g->w+1)/2,h=(g->h+1)/2;
                    if(w>0&&h>0&&w<=640&&h<=40){
                        m=&cache[next++%6];m->font=font;m->w=w;m->h=h;snprintf(m->text,sizeof(m->text),"%s",text);
                        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                            unsigned a=0;
                            for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++)
                                if(2*y+dy<g->h&&2*x+dx<g->w){
                                    const uint32_t *row=(const uint32_t*)((const uint8_t*)g->pixels+(2*y+dy)*g->pitch);
                                    a+=row[2*x+dx]&255u;
                                }
                            m->alpha[y*w+x]=(uint8_t)((a+2)/4);
                        }
                    }SDL_FreeSurface(g);
                }
            }
        }
    }
    if(!m){fit_label(r.x,r.y+(r.h-(title?21:7))/2,r.w,title?3:1,color,text);return;}
    int y0=r.y+(r.h-m->h)/2;
    for(int y=0;y<m->h;y++){
        int sy=y0+y;if(sy<sc_clip.y||sy>=sc_clip.y+sc_clip.h||sy<0||sy>=HEIGHT)continue;
        int lo=r.x<sc_clip.x?sc_clip.x:r.x,hi=r.x+(m->w<r.w?m->w:r.w);
        if(hi>sc_clip.x+sc_clip.w)hi=sc_clip.x+sc_clip.w;
        if(content_clip.count&&!cc_content_span(&content_clip,sy,&lo,&hi))continue;
        for(int x=lo;x<hi;x++){
            unsigned a=m->alpha[y*m->w+x-r.x];if(!a)continue;
            if(capture){
                uint8_t *d=capture+(HEIGHT-1-sy)*CAPTURE_STRIDE+x*3;
                d[0]=(uint8_t)((d[0]*(255-a)+(color>>8&255)*a+127)/255);
                d[1]=(uint8_t)((d[1]*(255-a)+(color>>16&255)*a+127)/255);
                d[2]=(uint8_t)((d[2]*(255-a)+(color>>24)*a+127)/255);
            }else{
                uint32_t *d=&canvas[(size_t)sy*WIDTH+x];*d=a==255?color:over_text(*d,color,a);
            }
        }
    }
}

/* Center with the actual TTF glyph extent, not a guessed text cell. */
static void centered_notch_label(int center,int left,int right,int y,int size,uint32_t color,const char *text)
{
    int width=0;
    TTF_Font *font=size==3?title_font:body_font;
    if(!font || TTF_SizeUTF8(font,text,&width,NULL)!=0) {
        for(const unsigned char *p=(const unsigned char*)text;*p;++p)
            if((*p&0xc0)!=0x80)width+=6*size;
    }
    int x=center-width/2;
    if(x<left)x=left;
    if(x+width>right)x=right-width;
    if(x<left)x=left;
    label(x,y,right-x,size,color,text);
}

static bool contains(Rect rect, int x, int y)
{
    const bool inside=x>=rect.x && x<rect.x+rect.w && y>=rect.y && y<rect.y+rect.h;
    if(inside && hover_probe && (!hover_probe_box.w || rect.w*rect.h<=hover_probe_box.w*hover_probe_box.h)){
        /* sc_map translates hit tests into the first row. Undo that mapping for the overlay. */
        rect.x+=hover_x-x;rect.y+=hover_y-y;hover_probe_box=rect;
    }
    return inside;
}

/* Sound is a continuous, scrollable document in the same pane as Language.
   Keep actual button indices stable for audio.c/main.c and D-pad actions. */
static const Rect sound_viewport={168,145,654,280},player_card={180,201,630,120},player_art={192,214,82,94},sound_back={168,442,101,32};
static const Rect player_controls[] = {
    {282,267,126,44},{414,267,126,44},{546,267,126,44},
    {180,331,630,48},{180,665,630,48},{180,889,630,48},
    {180,443,311,50},{499,443,311,50},{678,267,131,44},
    {180,721,630,52},{180,829,630,52},{180,549,630,60},
    {180,387,630,48}
};
enum { SOUND_OPTION_COUNT=13, SOUND_DOC_END=947, SOUND_DOC_RANGE=SOUND_DOC_END-425 };
static const int sound_heading_tops[]={155,503,619,783};
static int sound_pos;
static size_t sound_last=(size_t)-1;
static const unsigned sound_order[]={0,1,2,8,3,12,6,7,11,4,9,10,5};
static Rect sound_display(Rect r,int pos){r.y-=pos;return r;}
static bool sound_control_enabled(size_t i);
static bool sound_visible(Rect r){return r.y+r.h>sound_viewport.y && r.y<sound_viewport.y+sound_viewport.h;}
enum { EFFECT_SETTINGS_ROWS=5 };
static const Rect effects_view={180,151,630,269};
static Rect effects_row(size_t i){return (Rect){180,151+(int)i*54,630,48};}
static Rect effects_preview(Rect row){return (Rect){row.x+row.w-63,row.y+6,54,row.h-12};}
static Rect volume_track(Rect row){return (Rect){row.x+330,row.y+20,194,8};}
static Rect volume_touch_box(Rect track){return (Rect){track.x-15,track.y-13,track.w+30,track.h+26};}
static size_t effects_first(size_t selected){return selected>=EFFECT_SETTINGS_ROWS?selected-EFFECT_SETTINGS_ROWS+1:0;}
static Rect theme_card(unsigned i)
{
    return app_palette_card(i);
}
static int appearance_pos;static size_t appearance_last=(size_t)-1;
static const Rect appearance_resolution={180,APP_DISPLAY_TOP,210,APP_DISPLAY_H},appearance_style={399,APP_MATERIAL_TOP,210,APP_MATERIAL_H},appearance_aero={180,APP_MATERIAL_TOP,210,APP_MATERIAL_H},appearance_enamel={618,APP_MATERIAL_TOP,210,APP_MATERIAL_H};
static const Rect appearance_save_grid={399,APP_DISPLAY_TOP,210,APP_DISPLAY_H};
static const Rect appearance_menu={180,APP_NAV_TOP,648,APP_NAV_H};
static const Rect appearance_clock={618,APP_DISPLAY_TOP,210,APP_DISPLAY_H};
/* Preview navigation is deliberately inert for search/favorites/accounts;
 * the two large mode selectors occupy their space, preserving the real shelf. */
static const Rect saved_layout_carousel={411,81,210,51},saved_layout_grid={628,81,211,51};
static const Rect saved_layout_frame={168,139,672,253};
static const Rect saved_layout_prev={169,402,43,31},saved_layout_next={796,402,43,31};
static const Rect saved_layout_apply={613,440,226,34};
static const Rect appearance_light={180,APP_MODE_TOP,320,APP_MODE_H},appearance_dark={508,APP_MODE_TOP,320,APP_MODE_H};
static Rect app_choice(size_t id){
    if(id>=1&&id<=THEME_COUNT)return theme_card((unsigned)id-1);
    if(id>=APPEARANCE_PATTERN_FIRST&&id<APPEARANCE_END)return app_pattern_card((unsigned)(id-APPEARANCE_PATTERN_FIRST));
    if(id>=APPEARANCE_WALLPAPER_FIRST&&id<APPEARANCE_PATTERN_FIRST)return app_wallpaper_card((unsigned)(id-APPEARANCE_WALLPAPER_FIRST));
    switch(id){case APPEARANCE_AERO:return appearance_aero;case APPEARANCE_SOLID:return appearance_style;case APPEARANCE_ENAMEL:return appearance_enamel;
    case APPEARANCE_LIGHT:return appearance_light;case APPEARANCE_DARK:return appearance_dark;
    case APPEARANCE_SAVE_GRID:return appearance_save_grid;case APPEARANCE_CLOCK:return appearance_clock;
    case APPEARANCE_DRAWER:return appearance_menu;default:return appearance_resolution;}
}
unsigned ui_appearance_open(void){appearance_last=(size_t)-1;appearance_pos=0;return current_theme+1;}
static const Rect proto_settings_back={168,442,101,32};
#include "online_export_layout.h"
static const Rect about_back={168,442,101,32},about_next={533,442,305,32};
static const Rect about_qr={683,187,143,143},about_link={182,370,486,40};
static const Rect credit_prev={182,342,156,38},credit_next={348,342,156,38},credit_qr={685,174,138,138};

#include "setup_layout.h"
enum { CACHE_DOC_H=204,CACHE_DOC_TOP=186,CACHE_ROW_H=60,CACHE_ROW_PITCH=68,
       CACHE_DOC_RANGE=4*CACHE_ROW_PITCH+CACHE_ROW_H-CACHE_DOC_H, CONNECTION_DOC_TOP=221,CONNECTION_DOC_H=200,CONNECTION_DOC_RANGE=646-CONNECTION_DOC_H };
static Rect cache_list_card(unsigned row){return (Rect){180,CACHE_DOC_TOP+(int)row*CACHE_ROW_PITCH,634,CACHE_ROW_H};}
static int input_doc_pos,cache_doc_pos,connection_doc_pos;
static size_t input_doc_last=(size_t)-1;
static size_t cache_doc_last=(size_t)-1,connection_doc_last=(size_t)-1;
static int settings_document_reveal(int pos,Rect r,int top,int height,int range){
    if(r.y<top+pos)pos=r.y-top;
    if(r.y+r.h>top+pos+height)pos=r.y+r.h-top-height;
    return pos<0?0:pos>range?range:pos;
}
static Rect settings_document_row(Rect r,int pos){r.y-=pos;return r;}
static bool settings_document_visible(Rect r,int top,int height){return r.y+r.h>top && r.y<top+height;}
static bool settings_document_fully_visible(Rect r,int top,int height,int pos){return r.y>=top+pos && r.y+r.h<=top+pos+height;}
static const Rect cache_detail_action={182,357,640,46};
static const Rect cache_cancel={182,357,302,46},cache_confirm={497,357,325,46};
/* Full-screen update wizard; physical coordinates, independent of menu width. */
static const Rect update_back={24,420,70,44},update_primary_button={428,420,402,44};
static const Rect update_version_prev={111,420,44,44},update_version_next={369,420,44,44};
static const Rect update_ready_return={174,290,506,46},update_ready_restart={440,290,240,46};
static const Rect update_ready_menu_choice={174,290,250,46};
static const Rect update_notes_open={24,326,UPDATE_NOTES_W,UPDATE_NOTES_H};
static UpdateNotesMotion up_notes_motion; /* painted geometry also owns touch */
static const Rect update_reader_installed={290,393,191,41},update_reader_new={491,393,230,41};
static const Rect update_reader={63,32,728,416},update_reader_up={721,111,43,41},update_reader_down={721,305,43,41};
static const Rect update_reader_body={92,116,597,230};
static const Rect update_reader_range={477,367,284,20};
static const Rect update_reader_back={89,393,183,41};
static const Rect update_card={24,155,806,161};
static const Rect update_confirm_panel={74,61,706,360};
static const Rect update_confirm_cancel={101,350,259,50},update_confirm_ok={374,350,379,50};
static const Rect update_diag_entry={586,20,244,44};
static const Rect internet_run={583,442,256,32};
static const Rect internet_ip={672,168,150,31};
enum { CONNECTION_OPTIONS=8, PRIVACY_ROWS=4 };
static const Rect connection_status={180,145,646,66},privacy_policy={168,137,671,60};
static const Rect connection_ip={794,184,32,24};
static const Rect privacy_ip={609,442,230,32};
/* IDs 0–4 are stable; timezone controls are appended. The section
 * headings are document content, never hit targets. */
static const int connection_headings[]={221,461,637};
static const Rect connection_options[CONNECTION_OPTIONS]={
    {180,267,642,56}, {180,331,642,56}, {180,395,642,56}, {180,507,642,56}, {180,571,642,56},
    {180,683,642,56}, {180,747,642,56}, {180,811,642,56}
};
static Rect privacy_row(unsigned slot){return (Rect){180,215+(int)slot*46,640,42};}
static Rect internet_metric(unsigned slot){return (Rect){180+(int)slot*218,267,210,85};}
static bool connection_speed_testing(void)
{
    const SpeedStage stage=speed_view()->stage;
    return stage>=SPEED_LATENCY && stage<=SPEED_UPLOAD;
}
enum { SETTINGS_DOC_TOP=142, SETTINGS_DOC_H=281, SETTINGS_GROUP_HEAD=36, SETTINGS_ROW_H=59, SETTINGS_GROUP_H=SETTINGS_GROUP_HEAD+2*SETTINGS_PAD+2*SETTINGS_ROW_H+SETTINGS_ROW_GAP, SETTINGS_DOC_END=SETTINGS_PAD+3*SETTINGS_GROUP_H, SETTINGS_DOC_RANGE=SETTINGS_DOC_END-SETTINGS_DOC_H };
static Rect settings_root_viewport(void){
    return (Rect){compact_drawer?48:167,SETTINGS_DOC_TOP,compact_drawer?792:673,SETTINGS_DOC_H};
}
static Rect proto_settings_tile(unsigned slot){
    Rect panel=settings_root_viewport();
    const int gap=8,w=(panel.w-24-gap)/2;
    const int y=SETTINGS_DOC_TOP+SETTINGS_PAD+(int)(slot/4)*SETTINGS_GROUP_H+SETTINGS_GROUP_HEAD+SETTINGS_PAD+(int)((slot%4)/2)*(SETTINGS_ROW_H+SETTINGS_ROW_GAP);
    return (Rect){panel.x+12+(int)(slot%2)*(w+gap),y,w,SETTINGS_ROW_H};
}
int ui_update_primary(const UiView *view)
{
    if(update_view()->phase==UPDATE_READY)return UI_UPDATE_EXIT;
    if(view->update_confirm)return view->settings_selected?UI_UPDATE_INSTALL:UI_UPDATE_CANCEL;
    switch(update_view()->phase) {
    case UPDATE_IDLE: case UPDATE_CURRENT: case UPDATE_ERROR:return UI_UPDATE_CHECK;
    case UPDATE_AVAILABLE:return UI_UPDATE_INSTALL;
    case UPDATE_CHECKING: case UPDATE_DOWNLOADING:return UI_UPDATE_CANCEL;
    case UPDATE_READY:return UI_UPDATE_EXIT;
    default:return UI_NONE;
    }
}

static bool update_ui_busy(UpdatePhase phase)
{
    return phase==UPDATE_CHECKING || phase==UPDATE_DOWNLOADING ||
           phase==UPDATE_VERIFYING || phase==UPDATE_INSTALLING;
}

static int update_page_touch(const UiView *view,int x,int y)
{
    if(update_view()->phase==UPDATE_READY){
        if(update_is_recovery()){
            if(contains(update_ready_menu_choice,x,y))return UI_UPDATE_CANCEL;
            if(contains(update_ready_restart,x,y))return UI_UPDATE_EXIT;
            return UI_NONE;
        }
        if(update_restart_supported()){
            if(contains(update_ready_menu_choice,x,y))return UI_UPDATE_EXIT;
            if(contains(update_ready_restart,x,y))return UI_UPDATE_RESTART;
            return UI_NONE;
        }
        return contains(update_ready_return,x,y)?UI_UPDATE_EXIT:UI_NONE;
    }
    if(view->update_notes_full){
        if(contains(update_reader_back,x,y))return UI_BACK;
        if(contains(update_reader_installed,x,y))return UI_UPDATE_NOTES_INSTALLED;
        if(update_has_selected_notes(update_view())&&contains(update_reader_new,x,y))return UI_UPDATE_NOTES_FULL;
        if(ui_update_full_limit(view)){
            if(contains(update_reader_up,x,y))return UI_UPDATE_NOTES_UP;
            if(contains(update_reader_down,x,y))return UI_UPDATE_NOTES_DOWN;
        }
        return UI_NONE;
    }
    if(view->update_confirm) {
        if(contains(update_confirm_cancel,x,y))return UI_UPDATE_CANCEL;
        if(contains(update_confirm_ok,x,y))return UI_UPDATE_INSTALL;
        return UI_NONE;
    }
    const UpdatePhase phase=update_view()->phase;
    if(phase!=UPDATE_VERIFYING && phase!=UPDATE_INSTALLING && contains(update_back,x,y))return UI_BACK;
    const bool selected=update_has_selected_notes(update_view());
    const unsigned split=up_notes_motion.initialized?up_notes_motion.painted:selected?1000u:0u;
    const UpdateNotesWidths widths=update_notes_widths(split);
    const Rect installed={update_notes_open.x,update_notes_open.y,(int)widths.left,update_notes_open.h};
    const Rect newer={update_notes_open.x+update_notes_open.w-(int)widths.right,update_notes_open.y,(int)widths.right,update_notes_open.h};
    if(contains(installed,x,y))return UI_UPDATE_NOTES_INSTALLED;
    if(selected&&newer.w>=44&&contains(newer,x,y))return UI_UPDATE_NOTES_FULL;
    if(!update_ui_busy(phase)&&contains(update_diag_entry,x,y))return UI_UP_DIAG;
    if(!update_ui_busy(phase)&&update_view()->release_count>1){
        if(update_view()->release_index+1<update_view()->release_count&&contains(update_version_prev,x,y))return UI_UPDATE_VERSION_PREV;
        if(update_view()->release_index&&contains(update_version_next,x,y))return UI_UPDATE_VERSION_NEXT;
    }
    if(contains(update_primary_button,x,y))return ui_update_primary(view);
    return UI_NONE;
}

unsigned ui_update_sheet(const UiView *v){
    return v->settings_open&&v->settings_page==UI_UPDATE_PAGE&&!v->cache_page?
        (v->update_notes_full?1u:v->update_confirm?2u:3u):0u;
}
enum { NOTCH_DOC_TOP=132,NOTCH_DOC_H=300,NOTCH_HEAD_A=NOTCH_DOC_TOP+SETTINGS_PAD,
       NOTCH_ROWS_A=NOTCH_HEAD_A+SETTINGS_SECTION_H+SETTINGS_PAD,NOTCH_ROW_H=44,NOTCH_ROW_STEP=NOTCH_ROW_H+SETTINGS_ROW_GAP,
       NOTCH_HEAD_B=NOTCH_ROWS_A+2*NOTCH_ROW_STEP+NOTCH_ROW_H+SETTINGS_PAD,NOTCH_ROWS_B=NOTCH_HEAD_B+SETTINGS_SECTION_H+SETTINGS_PAD,
       NOTCH_SIM_TOP=NOTCH_ROWS_B+NOTCH_ROW_STEP,NOTCH_DOC_END=NOTCH_SIM_TOP+NOTCH_ROW_H+SETTINGS_PAD,
       NOTCH_DOC_RANGE=NOTCH_DOC_END-NOTCH_DOC_TOP-NOTCH_DOC_H };
static const Rect notch_doc_viewport={168,NOTCH_DOC_TOP,654,NOTCH_DOC_H};
static int notch_doc_pos;static size_t notch_doc_last=(size_t)-1;
static Rect notch_setting_row(unsigned index){return index==UI_NOTCH_PREVIEW_OPTION?(Rect){180,NOTCH_SIM_TOP,630,NOTCH_ROW_H}:
    (Rect){180+(int)(index%2)*319,index<6?NOTCH_ROWS_A+(int)(index/2)*NOTCH_ROW_STEP:NOTCH_ROWS_B,311,NOTCH_ROW_H};}
static Rect demo_option(unsigned i){return (Rect){180+(int)(i%2)*325,208+(int)(i/2)*43,317,42};}
static const Rect demo_prev={168,385,104,39},demo_next={735,385,104,39};
static const Rect demo_play={280,385,447,39},demo_back={168,439,115,34};
static const Rect demo_tab_prev={292,439,145,34},demo_tab_next={444,439,145,34},demo_pin={597,439,242,34};
/* Grouped in reading order, action IDs remain identical to all previous releases.
 * Two columns in every section keep directional navigation predictable. */
static const unsigned proto_settings_order[]={0,6,2,UI_INPUT_SETTINGS_TILE,3,1,4,UI_UPDATE_SETTINGS_TILE,UI_LANGUAGE_SETTINGS_TILE,5,UI_DEBUG_SETTINGS_TILE,UI_SETUP_SETTINGS_TILE};
enum { SETTINGS_TILES=sizeof(proto_settings_order)/sizeof(*proto_settings_order) };
bool ui_settings_root_action(size_t id){
    for(unsigned i=0;i<SETTINGS_TILES;++i)if(proto_settings_order[i]==id)return true;
    return false;
}
static unsigned settings_slot(size_t id)
{
    for(unsigned n=0;n<SETTINGS_TILES;++n)
        if(proto_settings_order[n]==id)return n;
    return 0;
}
static unsigned settings_limit(unsigned pos){return pos>SETTINGS_DOC_RANGE?SETTINGS_DOC_RANGE:pos;}
static bool settings_tile_visible(unsigned slot,unsigned pos){
    Rect r=proto_settings_tile(slot);
    return r.y>=SETTINGS_DOC_TOP+(int)pos && r.y+r.h<=SETTINGS_DOC_TOP+(int)pos+SETTINGS_DOC_H;
}
static unsigned settings_top(const UiView *v)
{
    const Rect r=proto_settings_tile(settings_slot(v->settings_selected));
    unsigned pos=settings_limit(v->settings_top);
    if(r.y<SETTINGS_DOC_TOP+(int)pos)return settings_limit((unsigned)(r.y-SETTINGS_DOC_TOP));
    if(r.y+r.h>SETTINGS_DOC_TOP+(int)pos+SETTINGS_DOC_H)return settings_limit((unsigned)(r.y+r.h-SETTINGS_DOC_TOP-SETTINGS_DOC_H));
    return pos;
}
static void settings_visible_focus(UiView *v,unsigned pos)
{
    pos=settings_limit(pos);v->settings_top=pos;
    const unsigned slot=settings_slot(v->settings_selected);
    if(settings_tile_visible(slot,pos))return;
    unsigned best=SETTINGS_TILES;
    unsigned best_distance=UINT32_MAX;
    for(unsigned i=0;i<SETTINGS_TILES;++i){
        if(!settings_tile_visible(i,pos))continue;
        /* Keep the column if possible before choosing the nearest visible row. */
        const unsigned distance=(i>slot?i-slot:slot-i)+((i%2!=slot%2)?SETTINGS_TILES:0);
        if(distance<best_distance){best=i;best_distance=distance;}
    }
    if(best<SETTINGS_TILES)v->settings_selected=proto_settings_order[best];
}
/* Legacy swipe fallback shares the continuous document, not another scrollbar. */
void ui_settings_scroll(UiView *v,int direction)
{
    const unsigned old=settings_top(v);
    const unsigned next=direction<0?(old>SETTINGS_ROW_H?old-SETTINGS_ROW_H:0):settings_limit(old+SETTINGS_ROW_H);
    if(next!=old)settings_visible_focus(v,next);
}
void ui_settings_reveal(UiView *v){v->settings_top=settings_top(v);}
static int settings_root_hit(int x,int y,unsigned pos)
{
    if(!contains(settings_root_viewport(),x,y))return UI_NONE;
    for(unsigned i=0;i<SETTINGS_TILES;i++){
        Rect r=settings_document_row(proto_settings_tile(i),(int)pos);
        if(contains(r,x,y))return (int)proto_settings_order[i];
    }
    return UI_NONE;
}
static Rect controller_tile(unsigned style){return control_document_box(style,168,145,654);}
static int movement_touch(const UiView *view,int x,int y);
static Rect language_choice(unsigned row){return (Rect){180,216+(int)row*60,646,54};}
static int debug_hit(const UiView *v,int x,int y);
static int setup_hit(const UiView *v,int x,int y);
static int language_touch(int x,int y)
{
    if(contains(proto_settings_back,x,y))return UI_BACK;
    for(unsigned i=0;i<3;++i)if(contains(language_choice(i),x,y))return (int)i;
    return UI_NONE;
}
static Rect touch_pref_card(void){return control_document_box(CONTROL_TOUCH_OPTION,168,145,654);}
static Rect input_effect_card(unsigned option){return control_document_box(option,168,145,654);}
enum { CONTROL_POWER_HEADING=CONTROL_DOC_END, CONTROL_POWER_TOP=CONTROL_POWER_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,
       CONTROL_SETTINGS_DOC_RANGE=CONTROL_POWER_TOP+2*CONTROL_ROW_STEP+SETTINGS_PAD-CONTROL_DOC_H };
static Rect controller_option_rect(unsigned id){
    if(id>=CONTROL_OPTION_COUNT&&id<CONTROL_SETTINGS_COUNT)
        return (Rect){168+CONTROL_DOC_INSET,145+CONTROL_POWER_TOP+(int)(id-CONTROL_OPTION_COUNT)*CONTROL_ROW_STEP,654-2*CONTROL_DOC_INSET,CONTROL_OPTION_H};
    return id<CONTROL_STYLE_COUNT?controller_tile(id):id==CONTROL_TOUCH_OPTION?touch_pref_card():input_effect_card(id);
}
/* Move to the adjacent visual row/column, not enum order. */
static size_t controls_move(size_t current,int dx,int dy){
    if(current>=CONTROL_SETTINGS_COUNT)return CONTROL_WIIU;
    if(!dx&&!dy)return current;
    /* Enter a two-column group at its first reading-order item. */
    if(current==CONTROL_REDUCE_MOTION&&dy>0)return CONTROL_TOUCH_TRAIL;
    Rect a=controller_option_rect(current);int cx=a.x+a.w/2,cy=a.y+a.h/2;
    unsigned best=0xFFFFFFFFu;size_t next=current;
    for(unsigned i=0;i<CONTROL_SETTINGS_COUNT;++i){
        Rect b=controller_option_rect(i);int x=b.x+b.w/2-cx,y=b.y+b.h/2-cy;
        if(dy){if(y*dy<=0)continue;}else if(x*dx<=0||abs(y)>10)continue;
        unsigned distance=dy?(unsigned)(abs(y)*8+abs(x)):(unsigned)abs(x);
        if(distance<best){best=distance;next=i;}
    }
    return next;
}
size_t ui_settings_move(unsigned page,size_t current,int dx,int dy)
{
    if(page==0 || page==11) {
        const size_t count=page==0?sizeof(proto_settings_order)/sizeof(proto_settings_order[0]):8;
        size_t slot=0;
        if(page==0){
            while(slot+1<count && proto_settings_order[slot]!=current)++slot;
        }
        else {
            if(current==UI_NOTCH_PREVIEW_OPTION)return dy<0?6:current;
            if(dy>0 && current>=6 && current<8)return UI_NOTCH_PREVIEW_OPTION;
            slot=current<count?current:0;
        }
        int col=(int)(slot%2)+dx,row=(int)(slot/2)+dy;
        if(col<0||col>1||row<0||row>=(int)((count+1)/2))return current;
        size_t next=(size_t)(row*2+col);
        if(next>=count)next=count-1;
        return page==0?proto_settings_order[next]:next;
    }
    if(page==UI_INPUT_SETTINGS_PAGE)return controls_move(current,dx,dy);
    if(page==2) {
        const size_t rows[]={0,1,2,8,3,12,6,7,11,4,9,10,5};
        size_t at=0;while(at+1<sizeof(rows)/sizeof(rows[0]) && rows[at]!=current)++at;
        if(dy<0){if(at<4)return current;if(at==4)return 1;if(at==6||at==7)return 12;return rows[at-1];}
        if(dy>0){if(at<4)return 3;if(at==6||at==7)return 11;return at+1<sizeof(rows)/sizeof(rows[0])?rows[at+1]:current;}
        if(dx && at<4)return rows[(at+(dx<0?3:1))%4];
        if(dx && (current==6||current==7))return current==6?7:6;
        return current;
    }
    if(page==5) {
        if(current>=CONNECTION_OPTIONS)return 0;
        if(dy<0 && current)return current-1;
        if(dy>0 && current+1<CONNECTION_OPTIONS)return current+1;
        return current;
    }
    if(page!=1)return current;
    if(current>=1 && current<=THEME_COUNT) {
        if(dy<0&&current>3)return current-3;
        if(dy>0&&current+3<=THEME_COUNT)return current+3;
        if(dy>0)return (current-1)%3==2?APPEARANCE_ENAMEL:(current-1)%3==1?APPEARANCE_SOLID:APPEARANCE_AERO;
        if(dx<0 && current>1)return current-1;
        if(dx>0 && current<THEME_COUNT)return current+1;
    } else if(current==APPEARANCE_SOLID || current==APPEARANCE_AERO || current==APPEARANCE_ENAMEL) {
        if(dy<0)return current==APPEARANCE_AERO?THEME_COUNT:current==APPEARANCE_SOLID?5:6;
        if(dy>0)return current==APPEARANCE_AERO?APPEARANCE_LIGHT:APPEARANCE_DARK;
        if(dx<0)return current==APPEARANCE_ENAMEL?APPEARANCE_SOLID:APPEARANCE_AERO;
        if(dx>0)return current==APPEARANCE_AERO?APPEARANCE_SOLID:APPEARANCE_ENAMEL;
    } else if(current==APPEARANCE_LIGHT || current==APPEARANCE_DARK) {
        if(dy<0)return current==APPEARANCE_LIGHT?APPEARANCE_AERO:APPEARANCE_ENAMEL;
        if(dy>0)return current==APPEARANCE_LIGHT?0:APPEARANCE_SAVE_GRID;
        if(dx<0)return APPEARANCE_LIGHT;
        if(dx>0)return APPEARANCE_DARK;
    } else if(current==0 || current==APPEARANCE_SAVE_GRID || current==APPEARANCE_CLOCK) {
        if(dy>0)return APPEARANCE_DRAWER;
        if(dy<0)return current==0?APPEARANCE_LIGHT:APPEARANCE_DARK;
        if(dx<0)return current==APPEARANCE_CLOCK?APPEARANCE_SAVE_GRID:0;
        if(dx>0)return current==0?APPEARANCE_SAVE_GRID:APPEARANCE_CLOCK;
    }else if(current==APPEARANCE_DRAWER){
        if(dy<0)return APPEARANCE_CLOCK;
        if(dy>0)return APPEARANCE_WALLPAPER_FIRST;
    }else if(current>=APPEARANCE_WALLPAPER_FIRST && current<APPEARANCE_PATTERN_FIRST){
        unsigned i=(unsigned)(current-APPEARANCE_WALLPAPER_FIRST);
        if(dy<0)return i<3?APPEARANCE_DRAWER:current-3;
        if(dy>0){unsigned target=i+3;if(target<WALLPAPER_COUNT)return APPEARANCE_WALLPAPER_FIRST+target;
            if(i/3<(WALLPAPER_COUNT-1)/3)return APPEARANCE_PATTERN_FIRST-1;
            return APPEARANCE_PATTERN_FIRST+i%3;}
        if(dx<0 && i%3)return current-1;
        if(dx>0 && i%3!=2 && i+1<WALLPAPER_COUNT)return current+1;
    }else if(current>=APPEARANCE_PATTERN_FIRST && current<APPEARANCE_END){
        unsigned i=(unsigned)(current-APPEARANCE_PATTERN_FIRST);
        if(dy<0){if(i>=3)return current-3;
            unsigned wall=((WALLPAPER_COUNT-1)/3)*3+i;
            return APPEARANCE_WALLPAPER_FIRST+(wall<WALLPAPER_COUNT?wall:WALLPAPER_COUNT-1);}
        if(dy>0 && i+3<PANEL_PATTERN_COUNT)return current+3;
        if(dx<0 && i%3)return current-1;
        if(dx>0 && i%3!=2 && i+1<PANEL_PATTERN_COUNT)return current+1;
    }
    return current;
}


enum { MUSIC_PICK_ROWS=5 };
static const Rect music_pick_back={32,431,166,38},music_pick_up={215,431,189,38};
static const Rect library_back={36,432,88,34},library_restore={135,432,164,34},library_add={309,432,280,34},library_remove={608,432,210,34};
static const Rect library_confirm={158,143,539,198},library_cancel={182,289,193,34},library_accept={464,289,209,34};
static Rect library_row(size_t row){return (Rect){36,145+(int)row*54,782,48};}
static int music_library_touch(const UiView *view,int x,int y)
{
    if(view->music_remove) {
        if(contains(library_cancel,x,y))return UI_MUSIC_REMOVE_CANCEL;
        if(contains(library_accept,x,y))return UI_MUSIC_REMOVE_ACCEPT;
        return UI_NONE;
    }
    if(contains(library_back,x,y))return UI_BACK;
    if(audio_has_hidden_system_music() && contains(library_restore,x,y))return UI_MUSIC_RESTORE;
    if(contains(library_add,x,y))return UI_MUSIC_ADD;
    if(view->music_count && contains(library_remove,x,y))return UI_MUSIC_REMOVE;
    const size_t first=sc_index(view->settings_selected>=ROWS_SHOWN?view->settings_selected-ROWS_SHOWN+1:0);
    for(size_t row=0;row<ROWS_SHOWN && first+row<view->music_count;++row)
        if(contains(library_row(row),x,y))return (int)(first+row);
    return UI_NONE;
}
static Rect music_pick_row(size_t row){return (Rect){37,138+(int)row*51,780,45};}
static size_t music_pick_first(size_t index,size_t count)
{
    const size_t first=index>=MUSIC_PICK_ROWS?index-MUSIC_PICK_ROWS+1:0;
    return count>MUSIC_PICK_ROWS && first>count-MUSIC_PICK_ROWS?count-MUSIC_PICK_ROWS:first;
}
size_t ui_rockola_first(size_t cursor,size_t count)
{
    if(!count)return 0;
    if(cursor>=count)cursor=count-1;
    const size_t first=cursor>=UI_ROCKOLA_ROWS?cursor-UI_ROCKOLA_ROWS+1:0;
    return count>UI_ROCKOLA_ROWS && first>count-UI_ROCKOLA_ROWS?count-UI_ROCKOLA_ROWS:first;
}

static Rect device_row(size_t row)
{
    return (Rect){ 36, 188 + (int)row * ROW_STEP, 782, 42 };
}

static size_t visible_start(size_t selected)
{
    return selected < ROWS_SHOWN ? 0 : selected - ROWS_SHOWN + 1;
}

static size_t privacy_first(size_t current,size_t count)
{
    if(!count)return 0;
    if(current>=count)current=count-1;
    return visible_start(current);
}
static size_t privacy_count(const UiView *view)
{
    return view->lan_rule_addresses?lan_permission_group_size(view->lan_rule_group):lan_permission_groups();
}
static int connection_settings_touch(const UiView *view,int x,int y)
{
    if(contains(proto_settings_back,x,y))return UI_BACK;
    if(view->settings_page==5) {
        if(!view->lan_private_ips && contains(connection_ip,x,y))return UI_LAN_SHOW_IP;
        for(unsigned i=0;i<CONNECTION_OPTIONS;++i)
            if(y>=CONNECTION_DOC_TOP && y<CONNECTION_DOC_TOP+CONNECTION_DOC_H && contains(settings_document_row(connection_options[i],connection_doc_pos),x,y))return (int)i;
    } else if(view->settings_page==12) {
        if(!view->lan_private_ips && speed_has_network() && contains(internet_ip,x,y))return UI_LAN_SHOW_IP;
        if(contains(internet_run,x,y))return 0;
    } else if(view->settings_page==13) {
        const size_t count=privacy_count(view),first=sc_index(privacy_first(view->settings_selected,count));
        if(count && !view->lan_private_ips && contains(privacy_ip,x,y))return UI_LAN_PERMISSIONS_IP;
        for(unsigned i=0;i<PRIVACY_ROWS && first+i<count;++i)
            if(contains(privacy_row(i),x,y))return (int)(first+i);
    }
    return UI_NONE;
}

static bool active(const UiView *view)
{
    return view->hosting || view->peer || view->activity == UI_RECONNECTING;
}

enum { CARDS_SHOWN = 3, CAROUSEL_Y = 169, CAROUSEL_H = 179 };
static const Rect previous_button = {36, 218, 48, 72};
static const Rect next_button = {770, 218, 48, 72};
static const Rect game_find_button = {543, 119, 275, 38};
static const Rect choice_one = {36, 179, 374, 126}, choice_all = {433, 179, 385, 126};
static const Rect account_offline_card={36,180,382,174},account_online_card={432,180,386,174};
static const Rect scope_prev={56,319,52,39},scope_next={358,319,52,39};
static const Rect scope_confirm={470,342,348,48};
static const Rect cloud_progress_panel={168,144,672,284};
/* Keep the same lower edge; the trash receipt needs room for the diagnosed
 * request stage and sanitized reason even in the compact workspace. */
static const Rect cloud_trash_panel={168,107,672,325};
static const Rect cloud_progress_cancel={554,438,284,33};
static const Rect transfer_button = {469, 408, 204, 44};
static const Rect send_button = {641, 408, 177, 44};

static const Rect received_arrows[] = {{515,388,72,36},{723,388,72,36}};
static Rect received_button(unsigned option) { return (Rect){515,175+(int)option*47,280,40}; }
static Rect recipient_card(unsigned slot) { return (Rect){114+(int)slot*210,208,198,133}; }

static const Rect save_layer_previous={513,139,38,34},save_layer_button={728,139,38,34};
static const Rect save_panel_prev={173,227,40,34},save_panel_next={795,227,40,34};
static const Rect proto_save_modal={218,86,572,348},proto_save_back={242,388,83,31};
static const Rect proto_save_feature={242,112,247,249};
static Rect proto_action_row(unsigned row){return (Rect){513,184+(int)row*48,253,40};}
enum { PROTO_SAVE_SLOTS=4 };
static Rect proto_save_card(unsigned slot){return (Rect){169+(int)slot*169,140,162,251};}
static Rect save_grid_card(unsigned slot)
{
    return (Rect){169+(int)(slot/SAVE_GRID_ROWS)*112,140+(int)(slot%SAVE_GRID_ROWS)*126,104,118};
}
static size_t save_grid_first(size_t selected,size_t count)
{
    if(!count)return 0;
    if(selected>=count)selected=count-1;
    return selected-selected%SAVE_GRID_SLOTS;
}
size_t ui_save_grid_page(size_t selected,size_t count,int dir)
{
    if(!count)return 0;
    if(selected>=count)selected=count-1;
    if(dir<0)return selected>=SAVE_GRID_SLOTS?selected-SAVE_GRID_SLOTS:selected;
    if(dir>0 && save_grid_first(selected,count)+SAVE_GRID_SLOTS<count)
        return selected+SAVE_GRID_SLOTS<count?selected+SAVE_GRID_SLOTS:count-1;
    return selected;
}
size_t ui_save_grid_move(size_t selected,size_t count,int dx,int dy)
{
    if(!count)return 0;
    if(selected>=count)selected=count-1;
    const size_t row=selected%SAVE_GRID_ROWS;
    if(dy<0)return row?selected-1:selected;
    if(dy>0)return row+1<SAVE_GRID_ROWS && selected+1<count?selected+1:selected;
    if(dx<0)return selected>=SAVE_GRID_ROWS?selected-SAVE_GRID_ROWS:selected;
    if(dx>0 && (selected/SAVE_GRID_ROWS+1)*SAVE_GRID_ROWS<count) {
        size_t next=selected+SAVE_GRID_ROWS;
        return next<count?next:count-1; /* incomplete last column: nearest available row */
    }
    return selected;
}
/* On a partial last page, fill the viewport from its right edge. Touching the
 * shelf then starts at exactly the visible column, never a padded blank page. */
static size_t save_grid_view_first(size_t selected,size_t count)
{
    const size_t columns=(count+SAVE_GRID_ROWS-1)/SAVE_GRID_ROWS;
    const size_t last=columns>SAVE_GRID_COLUMNS?(columns-SAVE_GRID_COLUMNS)*SAVE_GRID_ROWS:0;
    const size_t page=save_grid_first(selected,count);
    return page<last?page:last;
}
static Rect saved_library_card(unsigned slot,bool grid)
{
    if(compact_drawer){
        unsigned col=grid?slot/SAVE_GRID_ROWS:slot;
        Rect r=grid?save_grid_card(slot):proto_save_card(slot);
        int pitch=grid?132:199;r.x=48+(int)col*pitch;r.w=pitch-7;return r;
    }
    return grid?save_grid_card(slot):proto_save_card(slot);
}
static Rect saved_display(Rect r){return pane_rect(compact_drawer,r);}
static const Rect proto_save_search={390,87,141,38},proto_save_favs={541,87,151,38};
static const Rect proto_save_prev={169,402,43,31},proto_save_next={796,402,43,31};
static const Rect proto_save_location={224,402,300,31};
/* Reserve 18 logical pixels between the counter and adjacent controls. Soft
 * control shadows reach six pixels sideways; this leaves twelve pixels of
 * clean padding even in the narrower classic layout. The shelf is untouched. */
static Rect saved_count_box(void){return saved_display((Rect){542,409,236,22});}
static const Rect proto_save_accounts={702,87,137,38};
static const Rect proto_account_net={310,442,212,31},proto_account_favorite={535,442,304,31};
static size_t proto_save_first(size_t cursor,size_t count)
{
    size_t first=cursor?cursor-1:0,max=count>PROTO_SAVE_SLOTS?count-PROTO_SAVE_SLOTS:0;
    return first<max?first:max;
}
size_t ui_saved_preview_move(bool grid,size_t cursor,int dx,int dy,int page)
{
    if(cursor>=UI_SAVE_LAYOUT_EXAMPLES)cursor=UI_SAVE_LAYOUT_EXAMPLES-1u;
    if(grid) {
        if(page)return ui_save_grid_page(cursor,UI_SAVE_LAYOUT_EXAMPLES,page);
        return ui_save_grid_move(cursor,UI_SAVE_LAYOUT_EXAMPLES,dx,dy);
    }
    if(dy && !page)return cursor;
    const int direction=page?page:dx;
    if(direction<0 && cursor)return cursor-1;
    if(direction>0 && cursor+1<UI_SAVE_LAYOUT_EXAMPLES)return cursor+1;
    return cursor;
}

static Rect saved_layout_card(unsigned slot,bool grid)
{
    return saved_library_card(slot,grid);
}
static unsigned saved_layout_slots(bool grid){return grid?SAVE_GRID_SLOTS:PROTO_SAVE_SLOTS;}
static size_t saved_layout_first(bool grid,size_t cursor)
{
    return grid?save_grid_view_first(cursor,UI_SAVE_LAYOUT_EXAMPLES):proto_save_first(cursor,UI_SAVE_LAYOUT_EXAMPLES);
}

static int saved_layout_hit(bool grid,size_t cursor,int x,int y)
{
    if(contains(saved_display(proto_settings_back),x,y))return UI_BACK;
    if(contains(saved_display(saved_layout_carousel),x,y))return UI_SAVE_LAYOUT_CAROUSEL;
    if(contains(saved_display(saved_layout_grid),x,y))return UI_SAVE_LAYOUT_GRID;
    if(contains(saved_display(saved_layout_apply),x,y))return UI_SAVE_LAYOUT_APPLY;
    if(contains(saved_display(saved_layout_prev),x,y) && ui_saved_preview_move(grid,cursor,0,0,-1)!=cursor)return UI_PREVIOUS;
    if(contains(saved_display(saved_layout_next),x,y) && ui_saved_preview_move(grid,cursor,0,0,1)!=cursor)return UI_NEXT;
    const size_t first=sc_index(saved_layout_first(grid,cursor));
    for(unsigned i=0;i<saved_layout_slots(grid) && first+i<UI_SAVE_LAYOUT_EXAMPLES;++i)
        if(contains(saved_layout_card(i,grid),x,y))return (int)(first+i);
    return UI_NONE;
}

static bool proto_saves_layout(const UiView *view)
{
    return view->saved && !view->save_detail && !view->save_accounts && !view->account_games &&
        !view->account_panel && !view->multi && !view->save_search && view->transfer.page==TRANSFER_NONE;
}
bool ui_saved_grid_active(const UiView *view)
{
    return save_grid_mode && proto_saves_layout(view);
}
static bool saved_grid_has_page(size_t selected,size_t count,int dir)
{
    if(sc_owner==SC_SAVES && sc_key==1 && sc_z[SC_SAVES].count==count)
        return dir<0?sc_pos()>0:sc_pos()<(int)sc_pan.limit;
    const size_t first=save_grid_view_first(selected,count);
    return dir<0?first>0:first+SAVE_GRID_SLOTS<count;
}
/* Footer arrows remain useful after panning: move from the visible shelf,
 * not from an offscreen selection left behind by a finger or the IR pointer. */
bool ui_scroll_saved_page(size_t *selected,size_t count,int dir)
{
    if(!count || sc_owner!=SC_SAVES || (sc_key&1)!=1 || !dir)return false;
    const int stride=sc_z[SC_SAVES].pitch*sc_z[SC_SAVES].visible;
    sc_pan.v=0;
    sc_pan.p=ks_clamp(sc_pan.p+dir*stride,sc_pan.limit);
    const size_t moved=ui_save_grid_page(*selected,count,dir);
    const size_t visible=sc_reveal_target(moved,&sc_z[SC_SAVES]);
    *selected=visible<count?visible:count-1;
    return true;
}
static int saved_library_hit(const UiView *view,size_t count,int x,int y)
{
    const bool grid=ui_saved_grid_active(view);
    const unsigned slots=grid?SAVE_GRID_SLOTS:PROTO_SAVE_SLOTS;
    const size_t first=sc_index(grid?save_grid_view_first(view->game_selected,count):proto_save_first(view->game_selected,count));
    if(contains(saved_display(proto_save_search),x,y))return UI_FIND_GAME;
    if(contains(saved_display(proto_save_favs),x,y))return UI_SAVE_FAVORITES;
    if(contains(saved_display(proto_save_location),x,y))return UI_SAVE_LOCATION_FILTER;
    if(contains(saved_display(proto_save_prev),x,y) && (grid?saved_grid_has_page(view->game_selected,count,-1):view->game_selected!=0))return UI_PREVIOUS;
    if(contains(saved_display(proto_save_next),x,y) && (grid?saved_grid_has_page(view->game_selected,count,1):view->game_selected+1<count))return UI_NEXT;
    if(contains(saved_display(proto_save_accounts),x,y))return UI_SAVE_ACCOUNTS_TAB;
    for(unsigned row=0;row<slots && first+row<count;++row)
        if(contains(saved_library_card(row,grid),x,y))return (int)(first+row);
    return UI_NONE;
}

static void draw_proto_shell(const UiView *view,unsigned active);
static void draw_notch(const UiView *view);
static size_t dock_count_for(const UiView *view,unsigned tab);

unsigned ui_save_actions(unsigned layer,const int **actions)
{
    static const int menu[SAVE_CONTEXT_LAYERS][4]={
        {UI_COPY,UI_SEND_LAN,UI_DRIVE_UPLOAD,UI_NONE},
        {UI_SAVE_MANAGE,UI_SAVE_PANEL_PROFILES,UI_NONE,UI_NONE},
        {UI_SAVE_REVIEW,UI_SAVE_VERSION_HISTORY,UI_SAVE_FAVORITE,UI_NONE}
    };
    layer%=SAVE_CONTEXT_LAYERS;
    *actions=menu[layer];
    return layer==1?2:3;
}

static Rect save_panel_button(unsigned choice)
{
    return (Rect){521,177 + (int)choice*50,270,43};
}

/* All panel drawing and hit-testing use these same logical rectangles. */
static Rect dock_summary_footer(unsigned height){return (Rect){(WIDTH-216)/2,49+(int)height-44,216,44};}
static const Rect dock_details_large = {(WIDTH-216)/2,420,216,44};
static int dock_detail_extent(const UiView *view){
    if((view->dock_tab==DOCK_TRANSFERS||view->dock_tab==DOCK_DOWNLOADS)&&dock_count_for(view,view->dock_tab)==1)return 249;
    return 416;
}
static Rect dock_detail_footer(const UiView *view){
    int extent=dock_detail_extent(view);
    return extent==416?dock_details_large:dock_summary_footer((unsigned)extent);
}
static Rect dock_link_button(unsigned action)
{
    return action==DOCK_SESSION_CLOSE?(Rect){552,425,230,35}:
           action==DOCK_SESSION_STOP?(Rect){249,378,179,34}:(Rect){0,0,0,0};
}
enum { DOCK_DETAIL_PEERS=2 };
static Rect dock_peer_card(unsigned row,size_t count){return (Rect){37,106+(int)row*132,775,count==1?183:125};}
static size_t dock_peer_first(size_t selected){return selected<DOCK_DETAIL_PEERS?0:selected-DOCK_DETAIL_PEERS+1;}
static Rect dock_live_tab(unsigned slot,unsigned count)
{
    int width=158,first=(WIDTH-(int)count*width)/2;
    return (Rect){first+(int)slot*width+2,60,width-4,38};
}
static Rect dock_shoulder(unsigned count,bool next){
    Rect t=dock_live_tab(next?count-1:0,count);
    return (Rect){next?t.x+t.w+4:t.x-57,60,53,38};
}
static Rect dock_card_action(Rect r,unsigned action){
    return action==DOCK_PEER_IP?(Rect){r.x+r.w-112,r.y+7,100,32}:
        action==DOCK_PEER_TEST?(Rect){r.x+r.w-396,r.y+r.h-43,185,34}:(Rect){r.x+r.w-201,r.y+r.h-43,189,34};
}
enum { DOCK_SUMMARY_ROWS=3 };
static Rect dock_summary_row(unsigned row){return (Rect){38,104+(int)row*52,772,47};}
static size_t dock_summary_first(size_t chosen){return chosen<DOCK_SUMMARY_ROWS?0:chosen-DOCK_SUMMARY_ROWS+1;}
static unsigned dock_summary_height(const UiView *view);
static int notch_visible_extent(void);
static const UiView *notch_preview_view(const UiView *view);
static const DriveView *notch_drive(const UiView *view)
{
    static const DriveView simulated={0};
    return view->notch_demo?&simulated:drive_view();
}
unsigned ui_dock_tabs(const UiView *view, unsigned tabs[3])
{
    const DriveView *drive=notch_drive(view);
    unsigned n=0;
    if(view->lan_incoming || (drive->downloading && drive->transfer))tabs[n++]=DOCK_DOWNLOADS;
    if(view->queue->pending || view->queue->active || (!drive->downloading && drive->transfer))tabs[n++]=DOCK_TRANSFERS;
    if(view->connection_count && !(notch_options&NOTCH_NO_DEVICES))tabs[n++]=DOCK_LINKS;
    return n;
}
bool ui_dock_has_content(const UiView *view){unsigned tabs[3];return ui_dock_tabs(view,tabs)!=0;}
unsigned ui_dock_step(const UiView *view,unsigned from,int direction)
{
    unsigned list[3],n=ui_dock_tabs(view,list);
    for(unsigned i=0;i<n;++i)
        if(list[i]==from)return list[(i+n+(direction<0?n-1:1))%n];
    return n?list[0]:DOCK_LINKS;
}
static const Rect delete_cancel = {151,280,237,44}, delete_accept = {465,280,237,44};
int ui_dock_link_action(const UiView *view,int focus)
{
    if(focus<0 || focus>=DOCK_LINK_ACTION_COUNT)return UI_NONE;
    /* Simulation shares the same close confirmation; actual host shutdown
       and host IP actions are never exposed by the sample. */
    if(view->notch_demo && focus==DOCK_SESSION_STOP)return UI_NONE;
    const int actions[]={UI_TEST_LINK,UI_DOCK_PEER_IP,UI_DROP_LINK,UI_LAN_SHOW_IP,UI_ALL,UI_STOP};
    const bool enabled=focus==DOCK_PEER_IP?view->connection_count&&!view->lan_private_ips:
        focus==DOCK_SESSION_IP?false:
        focus==DOCK_SESSION_STOP?view->hosting:view->connection_count!=0;
    return enabled?actions[focus]:UI_NONE;
}

int ui_dock_link_move(const UiView *view,int focus,int dx,int dy)
{
    if(focus<0 || focus>=DOCK_LINK_ACTION_COUNT) {
        for(int i=0;i<DOCK_LINK_ACTION_COUNT;++i)
            if(ui_dock_link_action(view,i)!=UI_NONE)return i;
        return -1;
    }
    const int first=focus-focus%3;
    if(first && dx) {
        if(focus==DOCK_SESSION_STOP && dx>0 && ui_dock_link_action(view,DOCK_SESSION_CLOSE)!=UI_NONE)return DOCK_SESSION_CLOSE;
        if(focus==DOCK_SESSION_CLOSE && dx<0 && ui_dock_link_action(view,DOCK_SESSION_STOP)!=UI_NONE)return DOCK_SESSION_STOP;
        return focus;
    }
    if(dx) {
        const int step=dx<0?-1:1;
        for(int i=focus+step;i>=first && i<first+3;i+=step)
            if(ui_dock_link_action(view,i)!=UI_NONE)return i;
    }
    if(!first && ((dx<0 && focus==DOCK_PEER_TEST)||dy<0))return -1;
    if((dy<0 && first) || (dy>0 && !first)) {
        const int target=first?0:3,column=focus%3;
        for(int gap=0;gap<3;++gap)
            for(int i=0;i<3;++i)
                if(abs(i-column)==gap && ui_dock_link_action(view,target+i)!=UI_NONE)return target+i;
    }
    return focus;
}
static const Rect dismiss_notice = {552,408,266,44};
static const Rect issue_action_button={465,408,163,44},issue_dock_action_button={270,408,265,44};
static const Rect issue_popup={150,141,554,214},issue_popup_close={170,304,150,37},issue_popup_exec={430,304,250,37};
static const Rect dock_offer = {572,83,233,31};
static const Rect notch_bell = {690,8,32,32};
/* Modal hit rectangles are independent of the dock layout. */
enum { ALERT_VIEWS=3, ALERT_PITCH=96 };
static const Rect alerts_panel={23,40,808,407},alerts_clip={41,81,761,ALERT_PITCH*ALERT_VIEWS};
static Rect alerts_row(unsigned i){return (Rect){41,81+(int)i*ALERT_PITCH,761,91};}
static Rect alert_btn(Rect r,unsigned col){
    switch(col){
    case NC_CHOOSE:return(Rect){r.x+6,r.y+6,38,r.h-12};
    case NC_READ:return(Rect){r.x+486,r.y+5,201,38};
    case NC_MENU:return(Rect){r.x+486,r.y+48,201,38};
    default:return(Rect){r.x+692,r.y+5,62,r.h-10};
    }
}
static Rect alert_foot(unsigned col){static const int xx[]={58,178,363,576},ww[]={110,175,203,213};return(Rect){xx[col],392,ww[col],36};}
/* Empty inbox has a single obvious, centered dismissal. Geometry must be
 * shared by draw/hover/touch, including when the last notification leaves. */
static Rect alert_foot_for(bool empty,unsigned col){
    return empty&&col==NC_BACK?(Rect){277,392,300,36}:alert_foot(col);
}
static const Rect notice_popup={159,126,536,228};
static Rect notice_option(unsigned i){return(Rect){177,184+(int)i*36,500,32};}
static uint64_t painted_notices[ISSUE_LIMIT+1];
static unsigned painted_row_buttons[ISSUE_LIMIT+1],painted_foot_buttons,painted_option_buttons;
static bool painted_alerts_empty;
uint64_t ui_inbox_painted(unsigned i){return i<=ISSUE_LIMIT?painted_notices[i]:0;}
static size_t alerts_first(size_t at){return at<ALERT_VIEWS?0:at-(ALERT_VIEWS-1);}
static const Rect restore_leave={68,392,174,44},restore_retry_button={516,392,270,44};
static const Rect notch_toggle = {728,8,45,32};
static const Rect notch_pin_header={646,9,33,30};
static Rect notch_row_pin(Rect row){return (Rect){row.x+row.w-39,row.y+3,33,26};}
typedef struct {uint64_t key;const char *name;int percent;unsigned tab;bool reconnecting,cloud,local_copy;
    const char *source,*destination,*type;uint64_t bytes,elapsed;
    unsigned batch;size_t target;bool paused,pause_requested,can_pause,can_cancel,priority,can_priority,waiting,packing;
} NotchTransfer;
enum { DOCK_TRANSFER_ROWS=2 };
static Rect dock_transfer_row(unsigned row){return (Rect){38,104+(int)row*153,774,141};}
static Rect dock_transfer_button(Rect r,unsigned action){return action==3?(Rect){r.x+r.w-49,r.y+38,38,28}:(Rect){r.x+11+(int)action*139,r.y+r.h-34,133,28};}
static bool dock_transfer_tab(unsigned tab){return tab==DOCK_DOWNLOADS||tab==DOCK_TRANSFERS;}
static size_t dock_transfer_first(size_t row){return row<DOCK_TRANSFER_ROWS?0:row-DOCK_TRANSFER_ROWS+1;}
static Rect dock_peer_ip_button(Rect r){return dock_card_action(r,DOCK_PEER_IP);}
static bool notch_transfer_at(const UiView *view,unsigned tab,size_t row,NotchTransfer *out);
static bool notch_header_transfer(const UiView *view,NotchTransfer *out);
bool ui_dock_peer_ip(UiView *view,size_t selected,bool toggle){
    if(view->lan_private_ips||selected>=view->connection_count)return false;
    const LanServer *peer=&view->connections[selected].device;
    size_t free_slot=CONNECTION_LIMIT;
    for(size_t i=0;i<CONNECTION_LIMIT;++i){
        if(!view->dock_peer_ips[i].host[0] && free_slot==CONNECTION_LIMIT)free_slot=i;
        if(view->dock_peer_ips[i].port==peer->port&&!strcmp(view->dock_peer_ips[i].host,peer->host)){
            if(toggle)view->dock_peer_ips[i].host[0]=0;
            return !toggle;
        }
    }
    if(toggle && free_slot<CONNECTION_LIMIT && peer->host[0]){
        snprintf(view->dock_peer_ips[free_slot].host,sizeof(view->dock_peer_ips[free_slot].host),"%s",peer->host);
        view->dock_peer_ips[free_slot].port=peer->port;
        return true;
    }
    return false;
}
static int dock_scroll_touch(const UiView *view,int x,int y){
    size_t count=dock_count_for(view,view->dock_tab),visible=view->dock_details?2:3;
    int top=104,h=view->dock_details?(view->dock_tab==DOCK_LINKS?257:300):151;
    if(count<=visible||x<811||x>829||y<top||y>=top+h)return UI_NONE;
    return (int)(((size_t)(y-top)*(count-1)+(size_t)(h-1)/2)/(size_t)(h-1));
}
static int dock_transfer_touch(const UiView *view,int x,int y){
    const bool detail=view->dock_details;
    size_t first=sc_index(detail?dock_transfer_first(view->dock_transfer):dock_summary_first(view->dock_transfer));
    for(unsigned i=0;i<(detail?DOCK_TRANSFER_ROWS:DOCK_SUMMARY_ROWS);++i){
        NotchTransfer item;
        if(!notch_transfer_at(view,view->dock_tab,first+i,&item))break;
        Rect r=detail?dock_transfer_row(i):dock_summary_row(i);
        if(!contains(r,x,y))continue;
        if(!(notch_options&NOTCH_NO_PIN)&&contains(detail?dock_transfer_button(r,3):notch_row_pin(r),x,y))return UI_DOCK_PIN_ROW0-(int)i;
        if(!detail)return (int)(first+i);
        /* Actions only apply to selected row; touch on others selects first. */
        if(first+i==view->dock_transfer){
            if(item.can_pause && contains(dock_transfer_button(r,0),x,y))return UI_DOCK_TRANSFER_PAUSE;
            if(item.can_cancel && contains(dock_transfer_button(r,1),x,y))return UI_DOCK_TRANSFER_CANCEL;
            if(item.can_priority && contains(dock_transfer_button(r,2),x,y))return UI_DOCK_TRANSFER_PRIORITY;
        }
        return (int)(first+i);
    }
    return UI_NONE;
}

static Rect save_card(size_t slot)
{
    return (Rect){94 + (int)slot * 224, CAROUSEL_Y, 216, CAROUSEL_H};
}

/* Ver perfiles: use the whole rail-safe width for the three profiles; page
 * arrows move into the footer, with the same targets on TV, DRC and pointer. */
static Rect profile_shelf(bool wide,size_t slot){
    return wide?(Rect){48+(int)slot*265,169,259,179}:save_card(slot);
}
static Rect profile_prev(bool wide){return wide?(Rect){230,408,50,44}:previous_button;}
static Rect profile_next(bool wide){return wide?(Rect){288,408,50,44}:next_button;}
static Rect profile_actions(bool wide){return wide?(Rect){580,408,260,44}:transfer_button;}
static size_t first_save_card(size_t selected, size_t count)
{
    if (count <= CARDS_SHOWN || selected == 0) return 0;
    size_t max = count - CARDS_SHOWN;
    return selected - 1 < max ? selected - 1 : max;
}

static bool key_visible(const UiView *view, size_t key)
{
    if(view->lan_ip_open)return key<=10 || key==UI_KEY_ERASE || key==UI_KEY_SPACE ||
        key==UI_KEY_SUBMIT || key==UI_KEY_CLOSE;
    return key < UI_KEY_COUNT;
}

static Rect key_rect_for(const UiView *view,size_t key)
{
    if(view->lan_ip_open){
        if(key<10)return (Rect){130+(int)(key%5)*119,187+(int)(key/5)*67,110,58};
        if(key==10)return (Rect){130,323,110,53};
        if(key==UI_KEY_ERASE)return (Rect){249,323,153,53};
        if(key==UI_KEY_SPACE)return (Rect){411,323,153,53};
        if(key==UI_KEY_SUBMIT)return (Rect){573,323,143,53};
        return (Rect){36,408,177,44};
    }
    static const Rect actions[] = {{36,350,105,45},{151,350,153,45},{314,350,130,45},
                                   {454,350,153,45},{617,350,201,45}};
    if (key == UI_KEY_CLOSE) return saved_button;
    if (key >= UI_KEY_LAYER) return actions[key-UI_KEY_LAYER];
    size_t start = key < 10 ? 0 : key < 19 ? 10 : 19;
    int x = start == 0 ? 36 : start == 10 ? 75 : 154;
    int y = start == 0 ? 174 : start == 10 ? 228 : 282;
    return (Rect){x+(int)(key-start)*79,y,71,46};
}

size_t ui_move_key(const UiView *view, int dx, int dy)
{
    size_t best = key_visible(view,view->key_selected)?view->key_selected:0;
    if (!dx && !dy) return best;
    Rect from = key_rect_for(view,best);
    int best_score = 1000000;
    for (size_t i = 0; i < UI_KEY_COUNT; ++i) {
        if (!key_visible(view,i) || i == view->key_selected) continue;
        Rect r = key_rect_for(view,i);
        int x = r.x+r.w/2-from.x-from.w/2;
        int y = r.y-from.y;
        if (dx && y) continue;
        int distance = dx ? x*dx : y*dy;
        if (!distance) continue;
        if (distance < 0) distance += dx ? WIDTH : HEIGHT;
        int score = distance*1000+(dx ? 0 : abs(x));
        if (score < best_score) { best_score = score; best = i; }
    }
    return best;
}

static char key_char(const UiView *view, size_t key)
{
    if(view->lan_ip_open)return key<10?"1234567890"[key]:key==10?'.':0;
    const char *chars = view->numeric_keys ? "1234567890!?@#$%&*()-_.,:+" : "QWERTYUIOPASDFGHJKLZXCVBNM";
    if (key >= strlen(chars)) return 0;
    char letter = chars[key];
    return !view->numeric_keys && !view->shift_mode ? (char)(letter + ('a' - 'A')) : letter;
}

bool ui_edit_query(UiView *view, size_t key)
{
    char *query = view->lan_ip_open ? view->lan_ip : view->drive_rename_open ? view->rename : view->query;
    if(view->lan_ip_open && (key==UI_KEY_LAYER || key==UI_KEY_SHIFT || !key_visible(view,key)))return false;
    if (key == UI_KEY_LAYER) { view->numeric_keys = !view->numeric_keys; view->key_selected = 0; return true; }
    if (key == UI_KEY_SHIFT) {
        uint64_t now = OSGetSystemTime();
        if (view->shift_mode == 2) view->shift_mode = 0;
        else if (view->shift_mode == 1 && now - view->last_shift <= OSMillisecondsToTicks(400)) view->shift_mode = 2;
        else view->shift_mode = view->shift_mode ? 0 : 1;
        view->last_shift = now;
        view->numeric_keys = false;
        return true;
    }
    size_t length = strlen(query);
    if (key == UI_KEY_SUBMIT) {
        view->save_search = false;
        return false;
    }
    if (key == UI_KEY_ERASE) {
        if (!length) return false;
        do { --length; } while (length && ((unsigned char)query[length] & 0xC0)==0x80);
        query[length] = 0;
        return true;
    }
    char c = key == UI_KEY_SPACE ? ' ' : key_char(view,key);
    size_t limit = view->lan_ip_open ? sizeof(view->lan_ip) : view->upload_prompt_step == 2 ? sizeof(view->rename) : sizeof(view->query);
    if(view->lan_ip_open && c!='.' && c!=' ' && (c<'0' || c>'9'))return false;
    if (!c || length + 1 >= limit) return false;
    query[length] = c;
    query[length + 1] = 0;
    if (view->shift_mode == 1 && c >= 'A' && c <= 'Z') view->shift_mode = 0;
    return true;
}

static Rect queue_row(size_t row) { return (Rect){36, 144 + (int)row * 52, 782, 48}; }

enum { TRANSFER_ROWS = 4 };
static Rect transfer_row(size_t row) { return (Rect){36, 150 + (int)row * 59, 764, 55}; }

size_t ui_queue_live_rows(const UiView *view)
{
    const DriveView *drive = notch_drive(view);
    if (view->sent_open && !view->queue_open) return !drive->downloading && (drive->transfer || drive->transfer_result[0]);
    if (view->queue_open && view->dock_tab == DOCK_TRANSFERS)
        return !drive->downloading && (drive->transfer || drive->transfer_result[0]);
    return (drive->transfer || drive->transfer_result[0]) + view->lan_incoming;
}

static size_t transfer_start(size_t selected, size_t count)
{
    if (!count || selected < TRANSFER_ROWS) return 0;
    if (selected >= count) selected = count - 1;
    return selected < TRANSFER_ROWS ? 0 : selected - (TRANSFER_ROWS - 1);
}

/* Keep primary actions in the same row and slots as the gallery grid. */
static const Rect gallery_back = {168,442,91,31}, gallery_send = {373,442,132,31};
static const Rect gallery_upload = {513,442,157,31},gallery_trash={680,442,85,31};
static const Rect gallery_max_button = {780,62,42,34}, gallery_min_button = {777,62,39,34};
static const Rect gallery_full_l = {45,230,44,40}, gallery_full_r = {765,230,44,40};
typedef struct { Rect picture,bar,back,toggle,forward; } VideoLayout;
static VideoLayout gallery_video_layout(bool full)
{
    const int y=full?371:328;
    return (VideoLayout){
        full?(Rect){95,99,664,269}:(Rect){95,139,664,186},
        {169,y,516,38},{181,y+4,98,30},{289,y+3,57,32},{356,y+4,98,30}
    };
}

static Rect gallery_video_progress_track(VideoLayout layout)
{
    const int x=layout.forward.x+layout.forward.w+16;
    return (Rect){x,layout.bar.y+27,layout.bar.x+layout.bar.w-x-15,4};
}

static bool gallery_video(void)
{
    const MediaItem *item=media_item(media_selected());
    return video_supported() && item && media_playable(item->name);
}
static bool gallery_is_capture(void)
{
    const MediaItem *item=media_item(media_selected());
    return item && !media_playable(item->name) && (item->capture || item->drc_path[0] || item->screen!=MEDIA_SCREEN_NONE);
}
static Rect gallery_arrow(Rect rect, bool detail) {
    if (!detail) { rect.y=216; return rect; }
    return (Rect){ rect.x<WIDTH/2?205:605,391,45,34 };
}
static Rect gallery_film(size_t slot) {
    return slot==1?(Rect){369,371,116,65}:(Rect){slot==0?267:500,380,87,56};
}
static Rect gallery_full_film(size_t slot) {
    Rect r=gallery_film(slot);
    r.y=slot==1?419:428;
    r.h=slot==1?60:51;
    return r;
}
static const Rect viewer_header={22,56,810,48};
static const Rect viewer_info={32,63,42,34},viewer_delete={548,442,44,31};
static const Rect viewer_send={229,442,145,31},viewer_upload={382,442,148,31};
static const Rect viewer_back={24,442,100,31},viewer_pair={640,442,188,31};
static const Rect viewer_picture={12,109,830,257},viewer_data={95,125,664,270};
static Rect gallery_back_rect(void){Rect r=gallery_back;r.x=compact_drawer?48:168;r.w=70;return r;}
static Rect gallery_received_back(void){Rect r=gallery_back_rect();if(!compact_drawer)r.x=94;return r;}
static Rect gallery_viewer_back(bool full){Rect r=viewer_back;r.x=full?24:compact_drawer?48:24;r.w=70;return r;}
static Rect gallery_viewer_header(void){Rect r=viewer_header;if(compact_drawer){r.w-=48-r.x;r.x=48;}return r;}
static Rect gallery_viewer_info(void){Rect r=viewer_info;if(compact_drawer)r.x=58;return r;}

static Rect gallery_capture_film(bool full,size_t slot)
{
    return full?gallery_full_film(slot):gallery_film(slot);
}
static Rect gallery_capture_arrow(Rect rect,bool full)
{
    return (Rect){rect.x<WIDTH/2?205:590,full?438:391,43,34};
}
static bool gallery_capture_chrome(const UiView *view)
{
    return capture || OSGetSystemTime()<view->gallery_controls_until;
}

bool ui_gallery_dual_outputs(void)
{
    return pad_renderer!=NULL;
}
static Rect gallery_photo_area(const UiView *view,bool paired)
{
    (void)paired;
    if(view->gallery_full)
        return gallery_capture_chrome(view)?(Rect){0,97,WIDTH,318}:
            (Rect){0,DOCK_TOP,WIDTH,HEIGHT-DOCK_TOP};
    Rect r=viewer_picture;
    if(compact_drawer){r.w-=48-r.x;r.x=48;}
    return r;
}
static bool gallery_pair_ready(void)
{
    const MediaItem *item=media_item(media_selected());
    return item && item->drc_path[0];
}
static unsigned gallery_capture_mode(const UiView *view)
{
    const unsigned mode=view->gallery_pair_mode;
    return mode==GALLERY_DUAL && (!ui_gallery_dual_outputs() || capture)?GALLERY_TOGETHER:mode;
}
static Rect photo_card(size_t slot) { return compact_drawer?(Rect){48+(int)(slot%3)*266,158+(int)(slot/3)*115,259,108}:(Rect){94 + (int)(slot % 3) * 224, 158 + (int)(slot / 3) * 115, 216, 108}; }
static Rect proto_media_cell(size_t slot){return compact_drawer?(Rect){48+(int)(slot%3)*266,164+(int)(slot/3)*120,259,114}:(Rect){167+(int)(slot%3)*226+(slot%3==2),164+(int)(slot/3)*120,220,114};}
static Rect proto_media_filter(unsigned filter){return gallery_filter_rect(compact_drawer,filter);}

static const Rect proto_media_prev={265,442,46,31},proto_media_next={318,442,46,31};
static bool proto_media_grid(const UiView *view){return view->gallery && !view->media_detail && !view->media_info && !view->received_images;}
int ui_workspace_section(const UiView *view)
{
    if(ui_update_sheet(view)||view->online_exporting||view->online_plan_stage||view->rest_controller_menu)return -1;
    if(view->resting || (view->queue_open&&(!compact_drawer||view->queue_detail||view->dock_close_confirm||view->dock_stop_confirm)) ||
       view->offer_open || view->delete_dialog || view->target ||
       view->lan_ip_open || view->drive_rename_open || view->upload_prompt_step ||
       view->transfer.page!=TRANSFER_NONE || view->cloud_progress)return -1;
    if(compact_drawer && view->settings_open && !view->cache_page && !view->update_confirm && !view->update_notes_full &&
       !view->music_remove && !view->setup.active && !view->update_layer && !view->notch_demo &&
       view->settings_page!=UI_NOTCH_PREVIEW_PAGE && !(view->settings_page==12&&connection_speed_testing()))return 7;
    if(view->settings_open && (view->cache_page==1 || view->cache_page==2))return 7;
    if(view->settings_open)return !view->cache_page && !view->update_confirm &&
        (!view->settings_page || view->settings_page==1 || view->settings_page==11 ||
         view->settings_page==UI_INPUT_SETTINGS_PAGE || view->settings_page==UI_DEBUG_PAGE || view->settings_page==UI_LANGUAGE_PAGE || view->settings_page==UI_SAVE_LAYOUT_PAGE ||
         view->settings_page==UI_UPDATE_PAGE || view->settings_page==5 || view->settings_page==6 || view->settings_page==13 ||
         (view->settings_page==12 && !connection_speed_testing()))?7:-1;
    if(view->home)return 0;
    /* Interior documents use the same left gutter as the eight landing pages.
       Irreversible dialogs, active operations, simulator and immersive player
       still own input exclusively. Do not leak navigation through a modal. */
    if(compact_drawer&&!view->settings_open&&!view->issue_actions&&!view->received_actions&&!view->file_delete&&
       !view->save_panel&&!view->account_panel&&!view->save_search&&!view->cloud_inspect&&!view->music_remove&&!view->gallery_full){
        if(view->connections_open)return 1;
        if(view->history||view->sent_open||view->issues_open)return 6;
        if(view->files_open)return 4;
        if(view->gallery)return 5;
        if(view->saved&&!view->multi)return 3;
        if(view->cloud){const DriveView *d=drive_view();if(!d->transfer&&!d->pending&&!d->restoring&&!d->upload_prompt&&!d->slot_source)return 2;}
    }
    if(view->connections_open)return 1;
    if(view->cloud) {
        const DriveView *d=drive_view();
        return cloud_current_workspace(view,d)||cloud_library_layout(d)||cloud_empty_layout(d)||
            (view->cloud_workspace && d->page!=DRIVE_CLOUD && !d->detail)?2:-1;
    }
    if(compact_drawer && view->saved && view->save_accounts && !view->account_panel && !view->account_games && !view->multi)return 3;
    if(view->saved)return !view->save_panel && !view->account_panel && !view->save_search &&
        !view->account_games && !view->multi && !view->save_detail?3:-1;
    if(view->files_open && view->file_storage && !view->file_delete)return 4;
    if(proto_media_grid(view) && !view->gallery_full)return 5;
    return view->history?6:-1;
}


static bool legacy_pane(const UiView *v){
    if(!compact_drawer || !v->settings_open || v->resting || v->setup.active || v->update_layer || v->alerts_modal ||
       v->drop_plan || v->offer_open || v->online_exporting)return false; /* backdrop keeps its existing workspace geometry */
    unsigned p=v->settings_page;
    return v->cache_page || p==1 || p==2 || p==5 || p==6 || p==11 || p==12 || p==13 || p==UI_LANGUAGE_PAGE ||
       p==UI_INPUT_SETTINGS_PAGE || p==UI_MOVEMENT_PAGE || p==UI_DEBUG_PAGE ||
       p==UI_NOTCH_PREVIEW_PAGE || p==UI_UPDATE_PAGE || (p>=7 && p<=10);
}
static bool drawer_available(const UiView *v){
    return compact_drawer && !v->online_plan_stage && !v->rest_controller_menu && !v->queue_open && !v->alerts_modal&&!v->drop_plan&&!v->setup.active&&!v->update_layer&&
        !v->update_notes_full&&!v->update_confirm&&update_view()->phase!=UPDATE_READY&&ui_workspace_section(v)>=0;
}
bool ui_drawer_at(const UiView *v,int x,int y){
    return drawer_available(v) && contains(rail_tab(),x,y);
}
bool ui_drawer_frame(UiView *v,uint64_t ms){
    static int painted_px;
    if(!drawer_available(v)){bool changed=rail_motion.px!=0;rail_motion=(DrawerMotion){0};painted_px=0;return changed;}
    if(!rail_motion.owner && rail_motion.goal!=(v->workspace_nav?DRAWER_TRAVEL:0))
        drawer_target(&rail_motion,v->workspace_nav,ms,ui_notice_reduced_motion());
    drawer_step(&rail_motion,ms);
    bool changed=painted_px!=rail_motion.px;painted_px=rail_motion.px;return changed;
}
bool ui_drawer_pointer(UiView *v,int owner,bool first,bool down,bool lost,int x,int y,uint64_t ms){
    if(rail_motion.owner!=owner){
        if(lost || !first || !down || !drawer_available(v) || !drawer_down(&rail_motion,owner,x,y,ms))return false;
    }
    if(down&&!lost)drawer_drag(&rail_motion,x,ms);
    else {
        bool prev=v->workspace_nav;v->workspace_nav=drawer_up(&rail_motion,prev,lost,ms,ui_notice_reduced_motion());
        if(!prev&&v->workspace_nav)v->workspace_cursor=(unsigned)ui_workspace_section(v);
    }
    return true;
}
static Rect action_card(size_t index)
{
    return (Rect){36, 165 + (int)index * 64, 782, 55};
}

static Rect offer_row(size_t row) { return (Rect){115, 203 + (int)row * 43, 624, 38}; }

static int video_touch(int x,int y,bool full)
{
    const VideoLayout layout=gallery_video_layout(full);
    const VideoStatus state=video_status();
    if(state!=VIDEO_PAUSED && state!=VIDEO_PLAYING && state!=VIDEO_END)return UI_NONE;
    if(media_resume_busy())return UI_NONE;
    if(media_resume_pending()) {
        Rect again={layout.bar.x+5,layout.bar.y+4,layout.bar.w/2-10,30};
        Rect resume={layout.bar.x+layout.bar.w/2+5,layout.bar.y+4,layout.bar.w/2-10,30};
        if(contains(again,x,y))return UI_VIDEO_RESTART;
        if(contains(resume,x,y))return UI_VIDEO_RESUME;
        return UI_NONE;
    }
    if(contains(layout.toggle,x,y))return UI_VIDEO_PLAY;
    if(contains(layout.back,x,y))return UI_VIDEO_BACK;
    if(contains(layout.forward,x,y))return UI_VIDEO_FORWARD;
    return UI_NONE;
}

static int cloud_library_touch(const UiView *view,const DriveView *drive,int x,int y)
{
    if(view->cloud_account_open){
        if(contains(cloud_profile_back(),x,y))return UI_BACK;
        if(!drive->busy&&!drive->transfer&&contains(cloud_profile_change,x,y))return UI_CLOUD_ACCOUNT_CHANGE;
        if(!view->cloud_account_confirm){int hit=cloud_zone_hit(244,x,y);if(hit!=UI_NONE)return hit;}
        return UI_NONE;
    }
    if(contains(cloud_profile_rect(),x,y))return UI_CLOUD_ACCOUNT;
    if(view->cloud_inspect) {
        if(contains(pane_rect(compact_drawer,cloud_inspect_back),x,y))return UI_BACK;
        if(!drive->list_error && !drive->auth_error && !drive->busy && drive->selected<drive->count) {
            if(drive->kinds[drive->selected]==DRIVE_SAVE_FOLDER && contains(pane_rect(compact_drawer,cloud_inspect_download),x,y))return UI_CLOUD_DOWNLOAD;
            if(drive->kinds[drive->selected]!=DRIVE_FILE && contains(pane_rect(compact_drawer,cloud_inspect_action),x,y))return UI_CLOUD_INSPECT_ACTION;
        }
        return UI_NONE;
    }
    const int tabs[] = {UI_CLOUD_SAVES, UI_CLOUD_GALLERY, UI_CLOUD_ACCOUNTS, UI_CLOUD_DEBUG};
    /* Switching location can be queued while a Drive job is running. */
    for (int i = 0; i < DRIVE_LIB_COUNT; ++i)
        if (contains(cloud_location_tab(i),x,y)) return tabs[i];
    if (contains(pane_rect(compact_drawer,cloud_back),x,y)) return UI_BACK;
    if (drive->busy || drive->transfer) return UI_NONE;
    if (contains(pane_rect(compact_drawer,cloud_refresh),x,y)) return UI_DRIVE_REFRESH;
    if (drive->count && drive->selected<drive->count && !drive_cloud_loading()) {
        if (contains(cloud_inspect,x,y)) return UI_CLOUD_INSPECT;
        if (!drive->list_error && !drive->auth_error) {
            unsigned kind=drive->kinds[drive->selected];
            if ((kind==DRIVE_FOLDER||kind==DRIVE_SAVE_FOLDER||kind==DRIVE_MEDIA||kind==DRIVE_ZIP) &&
                contains(pane_rect(compact_drawer,cloud_primary),x,y)) return UI_DRIVE;
            if (drive_trash_available() && contains(pane_rect(compact_drawer,cloud_delete),x,y)) return UI_DRIVE_TRASH;
            if (!drive_cloud_media() && drive_name_available() && contains(pane_rect(compact_drawer,cloud_rename),x,y)) return UI_DRIVE_RENAME;
        }
        size_t first = sc_index(visible_start(drive->selected));
        for (size_t row = 0; row < ROWS_SHOWN && row + first < drive->count; ++row)
            if (contains(cloud_library_row(row),x,y)) return (int)(first + row);
    }
    return UI_NONE;
}

/* Shared by touch, stylus and pointer in both the real and sample panels. */
static int dock_peer_card_touch(const UiView *view,Rect r,unsigned row,int x,int y){
    const int codes[]={UI_DOCK_CARD_TEST0,UI_DOCK_PEER_IP_ROW0,UI_DOCK_CARD_DROP0};
    for(int a=DOCK_PEER_TEST;a<=DOCK_PEER_DROP;++a)
        if(ui_dock_link_action(view,a)!=UI_NONE && contains(dock_card_action(r,(unsigned)a),x,y))return codes[a]-(int)row;
    return UI_NONE;
}
static int ui_touch_at(int x,int y,const UiView *view);
static bool workspace_body_hit_blocked(int x,int y);
static Rect up_action_rect(unsigned layer,unsigned i){
    if(layer==UPDATE_LAYER_OFFER)return i==4?(Rect){75,226,704,72}:(Rect){75+(int)(i%2)*357,350+(int)(i/2)*48,347,43};
    return (Rect){48+(int)(i%2)*384,layer==UPDATE_LAYER_DIAGNOSTICS?366+(int)(i/2)*45:332+(int)(i/2)*48,374,layer==UPDATE_LAYER_DIAGNOSTICS?40:43};
}
static int up_layer_hit(unsigned layer,int x,int y){
    unsigned count=layer==UPDATE_LAYER_OFFER?(update_has_selected_notes(update_view())?5:4):layer==UPDATE_LAYER_RECOVERY?4:(update_recovery_available()||update_legacy_backup_name()[0])?4:3;
    for(unsigned i=layer==UPDATE_LAYER_RECOVERY?2u:0u;i<count;i++)if(contains(up_action_rect(layer,i),x,y))return UI_UP_ACTION0-(int)i;
    return UI_NONE;
}
static const Rect drop_no_box={97,386,311,43},drop_yes_box={446,386,311,43},drop_prev_box={645,148,54,32},drop_next_box={704,148,54,32};
static bool audio_slider_track(const UiView *v,unsigned kind,Rect *result){
    if(!v||v->queue_open||v->offer_open||v->alerts_modal||v->setup.active||v->update_layer||v->drop_plan||
       v->online_exporting||v->rest_order_phase||(compact_drawer&&(v->workspace_nav||rail_motion.px)))return false;
    if(v->resting){
        if(v->rest_rockola||v->rest_controller_menu)return false;
        if(kind==0&&v->rest_volume_open){*result=rest_volume_track;return true;}
        if(kind==4&&v->rest_seek_open&&!audio_loop_music()&&audio_music_timeline(NULL,NULL)){*result=rest_seek_track;return true;}
        return false;
    }
    if(!v->settings_open||v->cache_page)return false;
    Rect row,clip;
    if(v->settings_page==UI_EFFECTS_PAGE && kind==1){
        row=effects_row(0);row.y-=sc_owner==SC_SETTINGS_OTHER?sc_pos():(int)effects_first(v->settings_selected)*54;
        clip=effects_view;
    }else if(v->settings_page==2 && kind<=3){
        unsigned index=kind==3?10:3+kind;if(!sound_control_enabled(index))return false;
        row=sound_display(player_controls[index],sound_pos);clip=sound_viewport;
    }else return false;
    Rect logical=volume_track(row);Rect box=volume_touch_box(logical);
    if(box.y<clip.y||box.y+box.h>clip.y+clip.h)return false;
    *result=pane_rect(legacy_pane(v),logical);return true;
}
int ui_audio_slider_hit(const UiView *v,int x,int y,int *left,int *right){
    if(workspace_body_hit_blocked(x,y))return -1;
    for(unsigned kind=0;kind<5;++kind){Rect track;if(!audio_slider_track(v,kind,&track))continue;
        if(!contains(volume_touch_box(track),x,y))continue;
        if(left)*left=track.x;if(right)*right=track.x+track.w;return (int)kind;
    }return -1;
}
bool ui_audio_slider_valid(const UiView *v,unsigned kind){Rect track;return audio_slider_track(v,kind,&track);}
int ui_touch(int x, int y, const UiView *view)
{
    if(view->rest_controller_menu){
            if(view->rest_disconnect_target){
                if(contains(rest_disconnect_yes,x,y))return UI_REST_DISCONNECT_ACCEPT;
                if(contains(rest_disconnect_no,x,y))return UI_REST_DISCONNECT_CANCEL;
                return UI_NONE;
            }
            if(contains(rest_controller_back,x,y))return UI_REST_CONTROLLER_CLOSE;
            for(unsigned i=0;i<5;++i)if((!i||(view->rest_controller_mask&(1u<<(i-1))))&&contains(rest_controller_row(i),x,y))
                return UI_REST_CONTROLLER_0-(int)i;
            return UI_NONE;
        }

    if(view->online_plan_stage){
        if(contains(online_plan_back,x,y))return UI_ONLINE_PLAN_BACK;
        if(view->online_plan_stage==1){
            if(contains(online_plan_dump,x,y))return UI_ONLINE_DUMP;
            if(contains(online_plan_active,x,y))return UI_ONLINE_ACTIVE;
            if(view->online_sharing&&contains(online_plan_target,x,y))return UI_ONLINE_TARGET;
        }else if(contains(online_plan_confirm,x,y))return UI_ONLINE_CONFIRM;
        return UI_NONE;
    }
    if(view->online_exporting)return (online_terminal(view->online_export_phase) ||
        online_cancel_allowed(view->online_export_phase,view->online_export_cancel_requested)) &&
        contains(online_export_action_box,x,y)?UI_BACK:UI_NONE;
    if(view->setup.active)return setup_hit(view,x,y);
    if(update_view()->phase==UPDATE_READY)return update_page_touch(view,x,y);
    if(view->update_layer)return up_layer_hit(view->update_layer,x,y);
    if(view->now_playing)return np_touch(view,x,y);
    int np_key=np_touch(view,x,y);if(np_key!=UI_NONE)return np_key;
    if(workspace_body_hit_blocked(x,y))return UI_NONE; /* destination controls are not visible yet */
    if(ui_scroll_handle_at(view,x,y))return UI_NONE; /* the visible rail owns its complete hit strip */
    if(ui_update_sheet(view))return update_page_touch(view,x,y); /* before drawer, notch, pan remap or another dialog */
    if(view->cloud && (drive_view()->restoring || drive_view()->restore_finished)){
        const DriveView *restore=drive_view();
        if(restore->restoring)return UI_NONE;
        if(contains(restore_leave,x,y))return UI_BACK;
        if(restore->restore_failed && !restore->restore.pending &&
           (restore->detail || restore->restore.can_retry) && contains(restore_retry_button,x,y))return UI_DRIVE;
        return UI_NONE;
    }

    if(view->drop_plan)return contains(drop_no_box,x,y)?DROP_NO:contains(drop_yes_box,x,y)?DROP_YES:
        contains(drop_prev_box,x,y)?DROP_PREV:contains(drop_next_box,x,y)?DROP_NEXT:UI_NONE;
    if(drawer_available(view)){
        if(contains(rail_tab(),x,y))return UI_DRAWER_TOGGLE;
        if(view->workspace_nav || rail_motion.px){
            if(view->workspace_nav && rail_motion.px==DRAWER_TRAVEL)
                for(unsigned i=0;i<8;i++)if(contains(proto_nav_row(i),x,y))return UI_NAV0-(int)i;
            return UI_NONE; /* never dismiss by clicking through */
        }
    }
    sc_hit=0;sc_dock_target=false;
    /* The handle owns its screen-space target even on the first tap after a
       morph: neither a sliding row nor the page-level transition may eat it. */
    if(!view->alerts_modal&&!view->offer_open&&!view->dock_close_confirm&&!view->issue_actions&&ui_dock_allows_expansion()){
        const UiView *panel=NULL;bool detail=false;
        if(view->queue_open&&!view->queue_detail){panel=view;detail=view->dock_details;}
        else if(view->settings_open&&view->settings_page==UI_NOTCH_PREVIEW_PAGE&&view->notch_preview_level){
            panel=notch_preview_view(view);detail=view->notch_preview_level==2;
        }
        unsigned available[3];
        if(panel && ui_dock_tabs(panel,available) && panel->dock_tab!=DOCK_ALERTS){
            Rect handle=detail?dock_detail_footer(panel):dock_summary_footer(dock_summary_height(panel));
            const int extent=notch_visible_extent();
            if(extent>=0 && y>=DOCK_TOP){
                /* Do not hit-test rows hidden behind the moving drawer edge.
                   The actual moving handle can still reverse the animation. */
                handle.y=DOCK_TOP+extent-handle.h;
                return extent>=48 && contains(handle,x,y)?UI_DOCK_DETAILS:UI_NONE;
            }
            if(contains(handle,x,y))return UI_DOCK_DETAILS;
        }
    }
    sc_map(view,&x,&y);
    if(y>=70 && !view->queue_open && legacy_pane(view) &&
       (view->settings_page!=UI_NOTCH_PREVIEW_PAGE || !view->notch_preview_level || !ui_dock_allows_expansion()))
        x=pane_unx(true,x);
    if(view->settings_open && view->settings_page==UI_UPDATE_PAGE && !view->queue_open && !view->alerts_modal &&
       !view->offer_open && !view->update_confirm && !view->update_notes_full && contains(update_diag_entry,x,y))return UI_UP_DIAG;
    int action=sc_hit && sc_hit_first>=sc_z[sc_hit].count?UI_NONE:ui_touch_at(x,y,view);
    if(sc_hit>=SC_DOCK_SUM&&sc_hit<=SC_DOCK_TX && action<0 && action!=UI_NONE){
        sc_dock_target=true;sc_mapped_base=sc_hit_first;
    }
    sc_hit=0;return action;
}
/* Read-only hit test: restore pointer dispatch's row mapping exactly as found.
   Do not scan every input poll, click on hover, play while scrolling, or
   invalidate the expensive scene texture just to paint a focus outline. */
void ui_hover_sample(const UiView *view,bool valid,int x,int y,uint64_t ms){
    static uint64_t next,sound_after;
    if(view->setup.active || !valid || !control_prefs.hover || sc_moving()){hover_dirty|=hover_id!=UI_NONE;hover_id=UI_NONE;hover_started=0;hover_box=(Rect){0};next=0;return;}
    const unsigned period=x==hover_x && y==hover_y?160u:16u;
    if(next && ms>=next && ms-next<period)return;
    next=ms;
    const int prev_hit=sc_hit;const size_t prev_first=sc_hit_first,prev_base=sc_mapped_base;
    const bool prev_target=sc_dock_target;
    hover_probe=true;hover_probe_box=(Rect){0};hover_x=x;hover_y=y;
    int hit=ui_touch(x,y,view);hover_probe=false;
    sc_hit=prev_hit;sc_hit_first=prev_first;sc_mapped_base=prev_base;sc_dock_target=prev_target;
    Rect r=hover_probe_box;
    if(hit!=UI_DRAWER_TOGGLE && hit!=UI_DOCK_DETAILS && y>=70 && compact_drawer && !rail_motion.px && !view->workspace_nav && !view->queue_open && !ui_update_sheet(view) && legacy_pane(view) &&
       (view->settings_page!=UI_NOTCH_PREVIEW_PAGE || !view->notch_preview_level)){
        int logical=pane_unx(true,x)+r.x-x;int right=pane_x(true,logical+r.w);r.x=pane_x(true,logical);r.w=right-r.x;
    }
    if(r.w<5 || r.h<5 || r.w>800 || r.h>270)hit=UI_NONE;
    /* A notification's body moves list focus, but is not an action button. */
    if(view->alerts_modal && hit<=UI_MODAL_ROW0 && hit>UI_MODAL_ROW0-(ISSUE_LIMIT+1))hit=UI_NONE;
    int rad=hc_radius(&hover_surfaces,r,-1);
    /* Back has a generous input box, but some layouts paint just a 70px cap. */
    if(rad<0 && hit==UI_BACK && r.w>70){Rect cap=r;cap.w=70;rad=hc_radius(&hover_surfaces,cap,-1);if(rad>=0)r=cap;}
    const bool stepped=hc_stepped(&hover_surfaces,r,solid_style==MATERIAL_ENAMEL);
    if(rad<0)rad=solid_style==MATERIAL_ENAMEL?6:solid_style==MATERIAL_SOLID?5:16;
    hover_clip=(Rect){0,0,WIDTH,HEIGHT};
    const int hover_scope=sc_scope(view);
    if(hit!=UI_NONE && hover_scope>SC_NONE && hover_scope<SC_TOTAL){
        const ScZone *z=&sc_z[hover_scope];Rect c=z->r;
        if(x>=c.x && x<c.x+c.w && y>=c.y && y<c.y+c.h){
            hover_clip=c; /* clip the painted curve; don't round a sliced edge */
        }
    }
    if(hit!=UI_NONE && hit!=hover_id && ms>=sound_after){
        audio_pointer_hover(control_prefs.hover==1);sound_after=ms+(control_prefs.hover==1?155:85);
    }
    hover_dirty|=hit!=hover_id || (hit!=UI_NONE && memcmp(&r,&hover_box,sizeof(r)));
    if(hit!=hover_id || !hc_same(r,hover_box)){hover_started=hit!=UI_NONE?(ms?ms:1):0;}
    hover_dirty|=hover_radius!=rad||hover_stepped!=stepped;hover_radius=rad;hover_stepped=stepped;hover_box=r;hover_id=hit;
}
static int ui_touch_at(int x,int y,const UiView *view)
{
    if(view->alerts_modal && !view->offer_open){
        if(contains(notch_bell,x,y))return UI_DOCK_ALERTS;
        const unsigned n=ui_alert_item_count(view);
        if(view->inbox.popup&&(n||view->inbox.popup==NP_PROBE)){
            if(view->inbox.popup==NP_PROBE)return contains((Rect){177,305,500,33},x,y)?UI_BACK:UI_NONE;
            if(view->inbox.popup!=NP_ACTIONS){
                if(contains(notice_option(1),x,y))return NB_NO;
                if(contains(notice_option(2),x,y))return NB_YES;
            }else{
                for(unsigned i=0;i<3;++i)if((painted_option_buttons&(1u<<i)) && contains(notice_option(i),x,y))return NB_ACTION-(int)i;
                if(contains((Rect){177,305,500,33},x,y))return UI_BACK;
            }
            return UI_NONE;
        }
        /* Between model changes and the next render, only dismissing the
           actually painted footer is safe; never activate a ghost bulk/row. */
        if((painted_foot_buttons&(1u<<NC_BACK)) &&
            contains(alert_foot_for(painted_alerts_empty,NC_BACK),x,y))return NB_FOOT-NC_BACK;
        if(!n||painted_alerts_empty)return UI_NONE;
        for(unsigned col=1;col<4;++col)if((painted_foot_buttons&(1u<<col)) &&
            contains(alert_foot_for(false,col),x,y))return NB_FOOT-(int)col;
        const size_t first=sc_index(alerts_first(n&&view->alerts_cursor>=n?n-1:view->alerts_cursor));
        for(unsigned i=0;i<ALERT_VIEWS&&first+i<n;++i){
            Rect r=alerts_row(i);
            if(!contains(r,x,y))continue;
            for(unsigned c=0;c<NC_COLUMNS;++c)if(contains(alert_btn(r,c),x,y))
                return painted_row_buttons[first+i]&(1u<<c)?NB_ROW-(int)(4*(first+i)+c):UI_NONE;
            return UI_MODAL_ROW0-(int)(first+i);
        }
        return UI_NONE;
    }
    if(view->settings_open && view->settings_page==UI_NOTCH_PREVIEW_PAGE && !view->offer_open){
        const UiView *demo=notch_preview_view(view);
        const unsigned level=ui_dock_allows_expansion()?view->notch_preview_level:0;
        if(!(notch_options&NOTCH_HIDE)){
            NotchTransfer item;
            if(ui_dock_allows_expansion()&&(demo->queue_open||ui_dock_has_content(demo))&&contains(notch_toggle,x,y))return UI_NOTCH_DEMO_PLAY;
            if(!(notch_options&NOTCH_NO_PIN)&&contains(notch_pin_header,x,y)&&notch_header_transfer(demo,&item))return UI_NOTCH_DEMO_PIN;
            if(contains(notch_bell,x,y))return UI_NOTCH_DEMO_ALERT;
        }
        if(level){
            unsigned tabs[3],n=ui_dock_tabs(demo,tabs);
            const int actions[]={UI_DOCK_LINKS,UI_DOCK_QUEUE,UI_DOCK_DOWNLOADS};
            if(demo->dock_tab!=DOCK_ALERTS){
                if(n>1&&contains(dock_shoulder(n,false),x,y))return UI_NOTCH_DEMO_TAB_PREV;
                if(n>1&&contains(dock_shoulder(n,true),x,y))return UI_NOTCH_DEMO_TAB_NEXT;
                for(unsigned i=0;i<n;++i)if(contains(dock_live_tab(i,n),x,y))return actions[tabs[i]];
            }
            int scrolled=dock_scroll_touch(demo,x,y);if(scrolled!=UI_NONE)return scrolled;
            if(n && contains(level==2?dock_detail_footer(demo):dock_summary_footer(dock_summary_height(demo)),x,y))return UI_DOCK_DETAILS;
            if(demo->dock_tab==DOCK_LINKS){
                if(level==2 && contains(dock_link_button(DOCK_SESSION_CLOSE),x,y))
                    return ui_dock_link_action(demo,DOCK_SESSION_CLOSE);
                size_t first=sc_index(level==2?dock_peer_first(demo->dock_peer):dock_summary_first(demo->dock_peer));
                for(unsigned row=0;row<(level==2?DOCK_DETAIL_PEERS:DOCK_SUMMARY_ROWS)&&first+row<demo->connection_count;++row){
                    Rect r=level==2?dock_peer_card(row,demo->connection_count):dock_summary_row(row);
                    if(contains(r,x,y)){
                        int a=level==2?dock_peer_card_touch(demo,r,row,x,y):UI_NONE;
                        if(a!=UI_NONE)return a;
                        return (int)(first+row);
                    }
                }
            }
            if(dock_transfer_tab(demo->dock_tab))return dock_transfer_touch(demo,x,y);
            return UI_NONE;
        }
        for(unsigned i=0;i<8;++i)if(contains(demo_option(i),x,y))return (int)i;
        if(contains(demo_back,x,y))return UI_BACK;
        if(contains(demo_prev,x,y))return UI_NOTCH_DEMO_PREV;
        if(contains(demo_next,x,y))return UI_NOTCH_DEMO_NEXT;
        if(contains(demo_play,x,y)||contains(demo_tab_prev,x,y))return UI_NOTCH_DEMO_PLAY;
        if(contains(demo_tab_next,x,y)){
            if(view->notch_preview_scenario>=2)return UI_DEMO_FREEZE;
        }
        NotchTransfer item;
        if(contains(demo_pin,x,y)&&notch_header_transfer(demo,&item))return UI_NOTCH_DEMO_PIN;
        return UI_NONE;
    }
    if(view->settings_open && view->settings_page==4 && view->music_remove && !view->offer_open)
        return music_library_touch(view,x,y);
    if(view->settings_open && view->settings_page==UI_UPDATE_PAGE && (view->update_confirm||view->update_notes_full) && !view->offer_open)
        return update_page_touch(view,x,y);
    if(contains(rest_hold_button,x,y))return view->resting?UI_REST_RESUME:UI_REST_HOLD;
    if (view->offer_open) {
        for (size_t i = 0; i < 4; ++i)
            if (contains(offer_row(i), x, y)) return UI_OFFER_ONCE - (int)i;
        return UI_NONE;
    }
    if(view->issue_actions) {
        if(contains(issue_popup_close,x,y))return UI_BACK;
        if(contains(issue_popup_exec,x,y) &&
           (view->issue_action.media.path[0] || view->issue_action.retry_batch))return UI_ISSUE_EXECUTE;
        return UI_NONE;
    }
    if (dock_started && y >= DOCK_TOP && !view->offer_open) return UI_NONE;
    if (view->queue_open && view->dock_close_confirm) {
        if (contains(delete_cancel,x,y))return UI_BACK;
        if (contains(delete_accept,x,y))return UI_ALL;
        return UI_NONE;
    }
    if (view->offer_pending && view->queue_open && view->dock_tab == DOCK_ALERTS && contains(dock_offer,x,y)) return UI_OFFER_REVIEW;
    if (view->offer_pending && (!view->queue_open &&
        (view->cloud && drive_view()->page == DRIVE_RECEIVED && !drive_view()->detail)) &&
        contains(offer_review,x,y)) return UI_OFFER_REVIEW;
    if (view->delete_dialog) {
        if (contains(delete_cancel,x,y)) return UI_BACK;
        if (contains(delete_accept,x,y)) return UI_DRIVE_REMOVE;
        return UI_NONE;
    }
    if(view->resting && !view->queue_open) {
        if(view->rest_order_phase){
            if(view->rest_order_phase!=1)return UI_NONE;
            int dy=rest_order_offset(view,OSTicksToMilliseconds(OSGetSystemTime()),(notch_options&NOTCH_REDUCE_MOTION)!=0);
            for(unsigned i=0;i<MUSIC_ORDER_COUNT;++i)if(contains(rest_order_row(i,dy),x,y))return UI_REST_ORDER_0-(int)i;
            return UI_REST_ORDER_CLOSE;
        }
        if(contains(notch_bell,x,y))return UI_DOCK_ALERTS;
        if(ui_dock_allows_expansion() && (view->queue_open||ui_dock_has_content(view)) && contains(notch_toggle,x,y))return UI_QUEUE;
        if(contains(rest_lcd_button,x,y))return UI_REST_SLEEP;
        if(view->rest_rockola){
            if(contains(rockola_back,x,y))return UI_REST_ROCKOLA_CLOSE;
            if(audio_picker_busy())return UI_NONE;
            if(contains(rockola_parent,x,y))return UI_REST_ROCKOLA_PARENT;
            if(contains(rockola_library,x,y))return UI_REST_ROCKOLA_LIBRARY;
            size_t count=audio_rockola_count(),first=sc_index(ui_rockola_first(view->rest_rockola_cursor,count));
            for(size_t i=0;i<UI_ROCKOLA_ROWS && first+i<count;++i) {
                const Rect row=rockola_row(i);
                if(!contains(row,x,y))continue;
                if(audio_rockola_kind(first+i)!=MUSIC_PICK_FOLDER) {
                    if(contains(rockola_favorite(row),x,y))return UI_REST_ROCKOLA_FAVORITE_0-(int)i;
                    if(contains(rockola_exclude(row),x,y))return UI_REST_ROCKOLA_EXCLUDE_0-(int)i;
                }
                return (int)(first+i);
            }
            return UI_NONE;
        }
        if(contains(rest_music_rockola,x,y))return UI_REST_ROCKOLA;
        if(audio_has_tracks()&&audio_music_output_available()&&contains(rest_music_order,x,y))return UI_REST_ORDER_OPEN;
        if(audio_has_tracks() && audio_music_output_available()){
            if(!audio_loop_music()&&audio_music_timeline(NULL,NULL)&&contains(rest_seek_summary,x,y))return UI_REST_SEEK_OPEN;
            if(view->rest_seek_open&&contains(rest_seek_panel,x,y))return UI_NONE;
            if(view->rest_volume_open){
                if(contains(rest_volume_down,x,y))return UI_REST_VOL_DOWN;
                if(contains(rest_volume_up,x,y))return UI_REST_VOL_UP;
            }
            if(contains(rest_music_prev,x,y))return UI_REST_PREV;
            if(contains(rest_music_play,x,y))return UI_REST_MUSIC;
            if(contains(rest_music_next,x,y))return UI_REST_NEXT;
            if(contains(rest_music_mute,x,y))return UI_REST_MUTE;
            if(contains(rest_music_loop,x,y))return UI_REST_LOOP;
        }
        return UI_NONE;
    }
    if (view->gallery && view->media_detail && view->gallery_full && !view->queue_open && !view->settings_open) {
        if (y < DOCK_TOP && contains(notch_bell,x,y)) return UI_DOCK_ALERTS;
        if (y < DOCK_TOP && ui_dock_allows_expansion() && ui_dock_has_content(view) && contains(notch_toggle,x,y)) return UI_QUEUE;
        if (OSGetSystemTime() >= view->gallery_controls_until) return UI_MEDIA_CONTROLS;
        if (contains(gallery_min_button,x,y)) return UI_MEDIA_FULL;
        if (gallery_pair_ready() && contains(viewer_pair,x,y)) return UI_GALLERY_PAIR;
        int playback=gallery_video()?video_touch(x,y,true):UI_NONE;
        if(playback!=UI_NONE)return playback;
        if (contains(gallery_viewer_back(true),x,y)) return UI_BACK;
        if (media_selected() && (contains(gallery_capture_arrow(gallery_full_l,true),x,y) || contains(gallery_capture_film(true,0),x,y))) return UI_PREVIOUS;
        if (media_selected()+1<media_count() && (contains(gallery_capture_arrow(gallery_full_r,true),x,y) || contains(gallery_capture_film(true,2),x,y))) return UI_NEXT;
        return UI_MEDIA_CONTROLS;
    }
    if (contains(notch_bell,x,y)) return UI_DOCK_ALERTS;
    if (ui_dock_allows_expansion() && (view->queue_open||ui_dock_has_content(view)) && contains(notch_toggle,x,y)) return UI_QUEUE;
    if(!(notch_options&(NOTCH_HIDE|NOTCH_NO_PIN)) && contains(notch_pin_header,x,y)) {
        NotchTransfer candidate;
        if(notch_header_transfer(view,&candidate))return UI_DOCK_PIN_HEADER;
    }
    /* Settings is now selected only through the visible lateral menu or the controller shortcut. */
    if(view->lan_ip_open && !view->queue_open && !view->settings_open) {
        for(size_t i=0;i<UI_KEY_COUNT;++i)if(key_visible(view,i)&&contains(key_rect_for(view,i),x,y))return (int)i;
        return UI_NONE;
    }
    if(!compact_drawer && ui_workspace_section(view)>=0 && x>=0 && x<162 && y>=70) {
        for(unsigned i=0;i<8;++i)if(contains(proto_nav_row(i),x,y))return UI_NAV0-(int)i;
        return UI_NONE; /* ZR badge is a controller hint, not a touch gate. */
    }
    if (!view->queue_open && !view->settings_open && view->home) {
        const int hits[] = {UI_LOCAL, UI_CLOUD, UI_SAVED, UI_FILES, UI_HISTORY, UI_SETTINGS};
        for (size_t i = 0; i < sizeof(hits)/sizeof(hits[0]); ++i)
            if (contains(home_tile((unsigned)i), x, y)) return hits[i];
        return UI_NONE;
    }
    if (!view->queue_open && !view->settings_open && view->history) {
        if(view->movement_open)return movement_touch(view,x,y);
        if(contains(history_archive,x,y))return UI_HISTORY_ARCHIVE;
        if(ui_activity_filters_available(view)&&contains(history_device_filter,x,y))return UI_HISTORY_FILTER_DEVICE;
        if(ui_activity_filters_available(view)&&contains(history_state_filter,x,y))return UI_HISTORY_FILTER_STATE;
        for(unsigned i=0;i<HISTORY_TAB_COUNT;++i)if(contains(history_tab_rect(i),x,y))return UI_HISTORY_TAB0-(int)i;
        if(contains(history_l,x,y))return UI_HISTORY_PREV;
        if(contains(history_r,x,y))return UI_HISTORY_NEXT;
        if(contains(history_back,x,y))return UI_HOME;
        size_t cursor=view->activity_cursor,total=ui_activity_count(view);
        if(total&&cursor>=total)cursor=total-1;
        cursor=ui_activity_ordinal(view,cursor);
        if(total&&contains(history_pause,x,y)&&view->activity_tab==HISTORY_SENT&&ui_activity_continue_available(view,cursor))return UI_HISTORY_CONTINUE;
        if(contains(history_pause,x,y)&&ui_history_control_available(view,cursor,
            ui_history_paused(view,cursor)?TRANSFER_RESUME:TRANSFER_PAUSE))return UI_HISTORY_PAUSE;
        if(contains(history_priority,x,y)&&ui_history_control_available(view,cursor,TRANSFER_PRIORITIZE))return UI_HISTORY_PRIORITY;
        if(contains(history_cancel,x,y)&&ui_history_control_available(view,cursor,TRANSFER_CANCEL))return UI_HISTORY_CANCEL;
        size_t count=ui_activity_count(view),selected=view->activity_cursor;
        if(count && selected>=count)selected=count-1;
        size_t first=sc_index(history_first(selected));
        for(unsigned i=0;i<=HISTORY_VISIBLE && first+i<count;++i){
            Rect r=history_card_rect(i);
            if(contains(r,x,y)){
                char name[100],host[16];
                if(contains(history_ip_rect(r),x,y) && !view->lan_private_ips && history_peer(view,ui_activity_ordinal(view,first+i),name,host))return UI_HISTORY_IP_BASE-(int)(first+i);
                return (int)(first+i);
            }
        }
        return UI_NONE;
    }
    int inbox_tab=ui_received_tab(view);
    if (inbox_tab>=0) {
        const int tabs[]={UI_RECEIVED,UI_SENT,UI_RECEIVED_INCIDENTS};
        for (int i=0;i<3;++i) if (contains(received_tabs[i],x,y)) return i==inbox_tab ? UI_NONE : tabs[i];
        if (contains(received_previous,x,y)) return tabs[(inbox_tab+2)%3];
        if (contains(received_next,x,y)) return tabs[(inbox_tab+1)%3];
    }
    if (view->issues_open && !view->queue_open && !view->settings_open) {
        if (contains(saved_button,x,y)) return UI_BACK;
        if (contains(search_button,x,y)) return UI_ISSUES_DRIVE;
        if (contains(host_button,x,y)) return UI_ISSUES_CLEAR;
        if(view->issue_count && contains(issue_action_button,x,y))return UI_ISSUE_ACTIONS;
        size_t first = sc_index(visible_start(view->issue_selected));
        for (size_t row = 0; row < ROWS_SHOWN; ++row)
            if (contains(queue_row(row),x,y)) return (int)(first+row);
        return UI_NONE;
    }
    if (view->files_open && !view->queue_open && !view->settings_open) {
        const BrowserView *files = file_browser_view();
        if(view->file_storage) {
            if(contains(pane_rect(compact_drawer,sd_proto_gallery),x,y))return UI_GALLERY;
            if(contains(pane_rect(compact_drawer,sd_proto_cache),x,y))return UI_STORAGE_CACHE;
            if(contains(pane_rect(compact_drawer,sd_proto_scan),x,y))return UI_FILES_REFRESH;
            if(contains(pane_rect(compact_drawer,sd_proto_files),x,y))return UI_FILES_STORAGE;
            Rect back=pane_rect(compact_drawer,sd_proto_back);back.w=70;
            if(contains(back,x,y))return UI_BACK;
            return UI_NONE;
        }
        const Rect back={saved_button.x,saved_button.y,70,saved_button.h};
        if (contains(view->file_delete?saved_button:back,x,y)) return UI_BACK;
        if (view->file_preview) return UI_NONE;
        const size_t selected=view->files_selected<files->count?view->files_selected:files->count?files->count-1:0;
        if (view->file_delete) return !files->loading&&files->count&&contains(search_button,x,y) ? UI_FILES_DELETE : UI_NONE;
        if(!files->loading){
            if(files->count){
                const BrowserEntry *item=&files->entries[selected];
                const bool supported=file_browser_entry_openable(item);
                if(supported&&contains(host_button,x,y))return UI_FILES_OPEN;
                if(item->removable&&contains(search_button,x,y))return UI_FILES_DELETE;
            }
        }
        if(files->loading)return UI_NONE;
        size_t first = sc_index(visible_start(view->files_selected));
        for (size_t i = 0; i < ROWS_SHOWN && first+i < files->count; ++i)
            if (contains((Rect){36,223+(int)i*42,765,38},x,y)) return (int)(first+i);
        return UI_NONE;
    }
    if (view->sent_open && !view->queue_open && !view->settings_open) {
        if (contains(saved_button,x,y)) return UI_BACK;
        if (view->queue_detail) {
            if (contains(host_button,x,y)) return UI_QUEUE_LOG;
            if (contains(search_button,x,y)) return UI_SEND;
            return UI_NONE;
        }
        if (contains(host_button,x,y)) return UI_QUEUE_DETAIL;
        if (contains(drive_extra,x,y)) return UI_ISSUES_OUT;
        if (contains(search_button,x,y)) return UI_SEND;
        size_t count = view->queue->count + ui_queue_live_rows(view);
        size_t first = sc_index(transfer_start(view->queue_cursor,count));
        for (size_t row = 0; row < TRANSFER_ROWS && first + row < count; ++row)
            if (contains(transfer_row(row),x,y)) return (int)(first+row);
        return UI_NONE;
    }
    const bool service = !view->target && !view->queue_open && !view->settings_open && !view->saved && !view->gallery &&
                         !view->connections_open && !view->drive_rename_open && view->transfer.page == TRANSFER_NONE;
    if (service && inbox_tab<0) {
        const DriveView *drive = drive_view();
        if(view->cloud && view->cloud_progress) {
            if(contains(pane_rect(compact_drawer,cloud_back),x,y))return UI_BACK;
            if(view->cloud_progress==1 && drive->transfer && !drive->transfer_cancelling &&
               contains(pane_rect(compact_drawer,cloud_progress_cancel),x,y))return UI_CLOUD_CANCEL_PROGRESS;
            return UI_NONE;
        }
        if(view->cloud && view->cloud_workspace &&
           (ui_cloud_entrance_active(view) || (cloud_current_workspace(view,drive) &&
            (drive->page!=DRIVE_CLOUD||drive->detail))))
            return contains(pane_rect(compact_drawer,cloud_back),x,y)?UI_BACK:UI_NONE;
        if(view->cloud && cloud_empty_layout(drive)) {
            if(contains(cloud_link,x,y))return UI_DRIVE;
            if(contains(pane_rect(compact_drawer,cloud_back),x,y))return UI_BACK;
            int zone=cloud_zone_hit(260,x,y);if(zone!=UI_NONE)return zone;
            return UI_NONE;
        }
        if (view->cloud && cloud_library_layout(drive))return cloud_library_touch(view,drive,x,y);
        bool ready = view->cloud ? (drive_view()->linked || drive_view()->page == DRIVE_RECEIVED) && !drive_view()->detail && !drive_view()->pending : view->link_count != 0;
        if (ready && contains(context_saves, x, y)) return UI_SAVED;
        if (ready && contains(context_gallery, x, y)) return UI_GALLERY;
        if (!view->cloud && contains(context_home,x,y)) return UI_HOME;
    }
    if (view->target && !view->saved && !view->cloud && !view->gallery && !view->queue_open && !view->settings_open) {
        if (contains(saved_button, x, y)) return UI_VERIFY_BACK;
        return UI_NONE;
    }
    if (view->connections_open && !view->queue_open && !view->settings_open) {
        if(view->lan_detail_open){
            if(contains(lan_detail_back(),x,y))return UI_BACK;
            if(lan_detail_connection(view)&&contains(lan_detail_test(),x,y))return UI_LAN_DETAIL_TEST;
            if(lan_detail_connection(view)&&contains(lan_detail_drop(),x,y))return UI_LAN_DETAIL_DROP;
            if(view->lan_detail_ops_page&&contains(lan_detail_prev(),x,y))return UI_LAN_DETAIL_PREV;
            if((size_t)(view->lan_detail_ops_page+1)*2<ui_lan_detail_ops_count(view)&&contains(lan_detail_next(),x,y))return UI_LAN_DETAIL_NEXT;
            return UI_NONE;
        }
        if (contains(pane_rect(compact_drawer,proto_lan_back),x,y)) return UI_BACK;
        if (contains(pane_rect(compact_drawer,proto_lan_find),x,y)) return UI_SEARCH;
        if (contains(pane_rect(compact_drawer,proto_lan_ip),x,y)) return UI_LAN_IP;
        if (!view->lan_private_ips && contains(pane_rect(compact_drawer,proto_lan_show_ip),x,y)) return UI_LAN_SHOW_IP;
        if (view->connection_count&&contains(pane_rect(compact_drawer,proto_lan_probe_all),x,y)) return UI_TEST_ALL;
        if (contains(pane_rect(compact_drawer,proto_lan_host),x,y)) return view->hosting || view->peer ? UI_STOP : UI_HOST;
        if (view->connection_selected<view->connection_count && contains(pane_rect(compact_drawer,proto_lan_drop),x,y)) return UI_DROP_LINK;
        size_t first = sc_index(lan_map_first(view->connection_selected));
        for (size_t slot = 0; slot < LAN_MAP_CARDS && first + slot < view->connection_count+view->count; ++slot) {
            Rect r=lan_visible_card(slot);
            if(!view->lan_private_ips && contains(lan_map_peer_ip(r),x,y))return UI_LAN_PEER_IP0-(int)slot;
            if(contains(lan_map_action_for(r,view->lan_private_ips),x,y))return UI_LAN_PEER_ACTION0-(int)slot;
            if(contains(r,x,y))return (int)(first+slot);
        }
        return UI_NONE;
    }
    if (view->settings_open && !view->queue_open) {
        if(view->cache_page){
            if(view->cache_page>=4)return UI_NONE;
            if(contains(proto_settings_back,x,y))return UI_BACK;
            if(view->cache_page==1){
                for(unsigned i=0;i<5;++i)if(y>=CACHE_DOC_TOP&&y<CACHE_DOC_TOP+CACHE_DOC_H&&contains(settings_document_row(cache_list_card(i),cache_doc_pos),x,y))return (int)i;
            } else if(view->cache_page==2 && contains(cache_detail_action,x,y))return 0;
            else if(view->cache_page==3){
                if(contains(cache_cancel,x,y))return 0;
                if(contains(cache_confirm,x,y))return 1;
            }
            return UI_NONE;
        }
        if(!view->cache_page && view->settings_page==UI_DEBUG_PAGE)return debug_hit(view,x,y);
        if(!view->cache_page && view->settings_page==UI_LANGUAGE_PAGE)return language_touch(x,y);
        if(!view->cache_page && view->settings_page==UI_UPDATE_PAGE)return update_page_touch(view,x,y);
        if(!view->cache_page && view->settings_page==UI_SAVE_LAYOUT_PAGE)
            return saved_layout_hit(view->saved_preview_grid,view->saved_preview_cursor,x,y);
        if(!view->cache_page && view->settings_page==UI_INPUT_SETTINGS_PAGE) {
            if(contains(proto_settings_back,x,y))return UI_BACK;
            if(contains((Rect){173,150,644,CONTROL_DOC_H-10},x,y))for(unsigned i=0;i<CONTROL_SETTINGS_COUNT;++i)
                if(contains(settings_document_row(controller_option_rect(i),input_doc_pos),x,y))return (int)i;
            return UI_NONE;
        }
        if(!view->cache_page && (view->settings_page==5 || view->settings_page==12 || view->settings_page==13))
            return connection_settings_touch(view,x,y);
        if(!view->cache_page && view->settings_page==6){
            if(contains(proto_settings_back,x,y))return UI_BACK;
            if(contains(online_settings_export,x,y))return 0;
            if(contains(online_settings_share,x,y))return 1;
            if(contains(online_settings_cache,x,y))return 2;
            return UI_NONE; /* destination and status are read-only */
        }
        if (!view->cache_page && (!view->settings_page || view->settings_page==1 || view->settings_page==11) &&
            contains(!view->settings_page?saved_display(proto_settings_back):proto_settings_back,x,y))return UI_BACK;
        if (!view->cache_page && view->settings_page==3) {
            if(contains(music_pick_back,x,y))return UI_MUSIC_ROOT;
            if(audio_picker_busy())return UI_NONE;
            if(audio_picker_has_parent() && contains(music_pick_up,x,y))return UI_MUSIC_PARENT;
            const size_t count=audio_picker_count();
            const size_t first=sc_index(music_pick_first(view->settings_selected,count));
            for(size_t row=0;row<MUSIC_PICK_ROWS && first+row<count;++row)
                if(contains(music_pick_row(row),x,y))return (int)(first+row);
            return UI_NONE;
        }
        if (!view->cache_page && view->settings_page==UI_EFFECTS_PAGE) {
            if(contains(sound_back,x,y))return UI_BACK;
            if(!contains(effects_view,x,y))return UI_NONE;
            size_t first=sc_index(effects_first(view->settings_selected));
            for(size_t i=0;i<EFFECT_SETTINGS_ROWS && first+i<EFFECT_SETTINGS_COUNT;++i){
                Rect row=effects_row(i);
                if(!contains(row,x,y))continue;
                if(first+i>=2 && contains(effects_preview(row),x,y))return UI_EFFECT_PREVIEW_0-(int)(first+i-2);
                return (int)(first+i);
            }
            return UI_NONE;
        }
        if (!view->cache_page && view->settings_page==2) {
            if(contains(sound_back,x,y))return UI_BACK;
            if(!contains(sound_viewport,x,y))return UI_NONE;
            for(int i=0;i<SOUND_OPTION_COUNT;++i)
                if(contains(sound_display(player_controls[i],sound_pos),x,y))return sound_control_enabled((size_t)i)?i:UI_NONE;
            return UI_NONE;
        }
        if (!view->cache_page && view->settings_page==4)return music_library_touch(view,x,y);
        if (!view->cache_page && view->settings_page==0)
            return settings_root_hit(x,y,sc_owner==SC_SETTINGS?(unsigned)sc_output_px:settings_top(view));
        if(!view->cache_page && view->settings_page>=7 && view->settings_page<=10){
            if(contains(about_back,x,y))return UI_BACK;
            if(contains(about_next,x,y))return UI_CREDIT_SECTION_NEXT;
            if(view->settings_page==8){
                if(view->settings_selected && contains(credit_prev,x,y))return UI_CREDIT_PREVIOUS;
                if(view->settings_selected+1<CC_CREDITS_COUNT && contains(credit_next,x,y))return UI_CREDIT_NEXT;
            }
            if(view->settings_page==7&&(contains(about_qr,x,y)||contains(about_link,x,y)))return 0;
            return UI_NONE;
        }
        if (!view->cache_page && view->settings_page==11) {
            if(!contains(notch_doc_viewport,x,y))return UI_NONE;
            for(unsigned i=0;i<=UI_NOTCH_PREVIEW_OPTION;++i)if(contains(settings_document_row(notch_setting_row(i),notch_doc_pos),x,y))return (int)i;
            return UI_NONE;
        }
        if (!view->cache_page && view->settings_page==1) {
            if(y<APP_DOC_TOP||y>=APP_DOC_TOP+APP_DOC_HEIGHT)return UI_NONE;
            y+=appearance_pos;
            for (unsigned i=0;i<THEME_COUNT;++i)
                if (contains(theme_card(i),x,y)) return (int)i+1;
            if(contains(appearance_style,x,y))return APPEARANCE_SOLID;
            if(contains(appearance_aero,x,y))return APPEARANCE_AERO;
            if(contains(appearance_enamel,x,y))return APPEARANCE_ENAMEL;
            if(contains(appearance_light,x,y))return APPEARANCE_LIGHT;
            if(contains(appearance_dark,x,y))return APPEARANCE_DARK;
            if(contains(appearance_save_grid,x,y))return APPEARANCE_SAVE_GRID;
            if(contains(appearance_clock,x,y))return APPEARANCE_CLOCK;
            if(contains(appearance_menu,x,y))return APPEARANCE_DRAWER;
            for(unsigned i=0;i<WALLPAPER_COUNT;++i)
                if(contains(app_wallpaper_card(i),x,y))return APPEARANCE_WALLPAPER_FIRST+(int)i;
            for(unsigned i=0;i<PANEL_PATTERN_COUNT;++i)
                if(contains(app_pattern_card(i),x,y))return APPEARANCE_PATTERN_FIRST+(int)i;
            return contains(appearance_resolution,x,y) ? 0 : UI_NONE;
        }
        if (contains(saved_button,x,y))return UI_BACK;
        size_t first = sc_index(visible_start(view->settings_selected));
        size_t count = view->cache_page == 1 ? 5 : view->cache_page == 2 ? 1 :
                       view->cache_page == 3 ? 1 : ui_settings_count(view);
        for (size_t row = 0; row < ROWS_SHOWN && first + row < count; ++row)
            if (contains(device_row(row), x, y)) return (int)(first + row);
        return UI_NONE;
    }
    if (view->queue_open) {
        unsigned live_tabs[3],live_count=ui_dock_tabs(view,live_tabs);
        if (view->dock_tab!=DOCK_ALERTS && live_count) {
            int scrolled=dock_scroll_touch(view,x,y);if(scrolled!=UI_NONE)return scrolled;
            if (live_count>1 && contains(dock_shoulder(live_count,false),x,y)) return UI_DOCK_PREVIOUS;
            if (live_count>1 && contains(dock_shoulder(live_count,true),x,y)) return UI_DOCK_NEXT;
            const int hits[] = {UI_DOCK_LINKS,UI_DOCK_QUEUE,UI_DOCK_DOWNLOADS,UI_DOCK_ALERTS};
            for(unsigned i=0;i<live_count;++i)
                if(contains(dock_live_tab(i,live_count),x,y))return hits[live_tabs[i]];
            if(contains(view->dock_details?dock_detail_footer(view):dock_summary_footer(dock_summary_height(view)),x,y))return UI_DOCK_DETAILS;
        }
        if(dock_transfer_tab(view->dock_tab)){
            if(y>DOCK_TOP+(view->dock_details?dock_detail_extent(view):(int)dock_summary_height(view)))return UI_BACK;
            return dock_transfer_touch(view,x,y);
        }
        if (view->dock_tab!=DOCK_ALERTS && !view->dock_details) {
            if(y>DOCK_TOP+(int)dock_summary_height(view))return UI_BACK;
            if(view->dock_tab==DOCK_LINKS) {
                size_t first=sc_index(dock_summary_first(view->dock_peer));
                for(unsigned i=0;i<DOCK_SUMMARY_ROWS && first+i<view->connection_count;++i)
                    if(contains(dock_summary_row(i),x,y))return (int)(first+i);
            }
            return UI_NONE;
        }
        if (view->dock_tab == DOCK_ALERTS) {
            if (view->issue_count && contains(dismiss_notice,x,y)) return UI_DOCK_DISMISS;
            if(view->issue_count && contains(issue_dock_action_button,x,y))return UI_ISSUE_ACTIONS;
            size_t first = sc_index(visible_start(view->alert_selected));
            for (size_t i = 0; i < ROWS_SHOWN && first+i < view->issue_count; ++i)
                if (contains(queue_row(i),x,y)) return (int)(first+i);
        }
        if (view->dock_tab==DOCK_LINKS) {
            for(int i=0;i<DOCK_LINK_ACTION_COUNT;++i)
                if(contains(dock_link_button((unsigned)i),x,y))return ui_dock_link_action(view,i);
            size_t first=sc_index(dock_peer_first(view->dock_peer));
            for (unsigned i=0;i<DOCK_DETAIL_PEERS && first+i<view->connection_count;++i)
                if (contains(dock_peer_card(i,view->connection_count),x,y)){
                    Rect r=dock_peer_card(i,view->connection_count);
                    int a=dock_peer_card_touch(view,r,i,x,y);
                    if(a!=UI_NONE)return a;
                    return (int)(first+i);
                }
            return UI_NONE;
        }
        if(view->dock_tab != DOCK_TRANSFERS)return UI_NONE;
        if(view->queue_detail && contains(saved_button,x,y))return UI_BACK;
        if (contains(search_button, x, y)) return UI_SEND;
        if (view->queue_detail) {
            if (contains(host_button, x, y)) return UI_QUEUE_LOG;
            return UI_NONE;
        }
        if (contains(host_button, x, y)) return UI_QUEUE_DETAIL;
        size_t count = view->queue->count + ui_queue_live_rows(view);
        size_t first = sc_index(transfer_start(view->queue_cursor, count));
        for (size_t row = 0; row < TRANSFER_ROWS && first + row < count; ++row)
            if (contains(transfer_row(row), x, y)) return (int)(first + row);
        return UI_NONE;
    }
    if (view->saved || view->transfer.page != TRANSFER_NONE) {
        if (view->account_panel && view->transfer.page == TRANSFER_NONE) {
            if (contains(saved_button,x,y)) return UI_BACK;
            const int actions[] = {UI_ACCOUNT_GAMES,UI_ACCOUNT_MARKED,UI_ACCOUNT_COMPLETE,UI_ACCOUNT_ONLINE};
            uint32_t ids[12];char names[12][64];
            size_t count=saves_accounts(ids,names);
            if(!count)return UI_NONE;
            bool bulk=view->account_selected>=count;
            for (unsigned i=0;i<(bulk?2u:4u);++i)
                if (contains(save_panel_button(i),x,y)) return actions[bulk?i+2:i];
            return UI_NONE;
        }
        if (view->save_panel && view->transfer.page == TRANSFER_NONE) {
            if (contains(pane_rect(compact_drawer,proto_save_back),x,y)) return UI_BACK;
            if (contains(pane_rect(compact_drawer,save_layer_previous),x,y))return UI_SAVE_LAYER_PREVIOUS;
            if (contains(pane_rect(compact_drawer,save_layer_button),x,y)) return UI_SAVE_LAYER;
            if (contains(pane_rect(compact_drawer,save_panel_prev),x,y)) return UI_PREVIOUS;
            if (contains(pane_rect(compact_drawer,save_panel_next),x,y)) return UI_NEXT;
            const int *actions;
            unsigned count=ui_save_actions(view->save_panel_layer,&actions);
            for(unsigned i=0;i<count;++i)
                if(contains(pane_rect(compact_drawer,proto_action_row(i)),x,y))return actions[i];
            return UI_NONE;
        }
        if(proto_saves_layout(view))return saved_library_hit(view,saves_game_count(),x,y);
        const UiTransfer *t = &view->transfer;
        if (t->page != TRANSFER_NONE) {
            if (contains(saved_button, x, y)) return UI_BACK;
            if (t->page == TRANSFER_SCOPE) {
                if(!saves_loading() && saves_profile_count()){
                    if(saves_profile_count()>1 && contains(scope_prev,x,y))return UI_SCOPE_PREV;
                    if(saves_profile_count()>1 && contains(scope_next,x,y))return UI_SCOPE_NEXT;
                    if (contains(choice_one, x, y)) return UI_ONE;
                    if (contains(choice_all, x, y)) return UI_ALL;
                }
            } else if(t->page==TRANSFER_ACCOUNT_ONLINE){
                if(contains(account_offline_card,x,y))return UI_ACCOUNT_WITHOUT_ONLINE;
                if(contains(account_online_card,x,y))return UI_ACCOUNT_WITH_ONLINE;
            } else if(t->page==TRANSFER_CONFIRM) {
                if(contains(scope_confirm,x,y))return UI_SCOPE_CONFIRM;
            } else if (t->page == TRANSFER_ACTIONS) {
                const int actions[] = {UI_COPY, UI_SEND_LAN, UI_DRIVE_UPLOAD};
                for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i)
                    if (contains(action_card(i), x, y)) return actions[i];
            } else if (t->page == TRANSFER_TARGETS) {
                if (t->checked && contains(send_button, x, y)) return UI_SEND;
                if (contains(host_button, x, y)) return UI_SEARCH;
                size_t first = sc_index(visible_start(t->selected));
                for (size_t row = 0; row < ROWS_SHOWN && first + row < t->count; ++row)
                    if (contains(device_row(row), x, y)) return (int)(first + row);
            }
            return UI_NONE;
        }
        const bool wide_profile=view->save_detail&&compact_drawer;
        if (view->multi) {
            if (view->marked && contains(profile_actions(wide_profile), x, y)) return UI_TRANSFER;
        } else if (view->save_detail && saves_profile_count()) {
            if (contains(profile_actions(wide_profile), x, y)) return UI_TRANSFER;
            if (contains(game_find_button, x, y)) return UI_PROFILE_BACKUP;
        }
        if (view->save_search) {
            for (size_t key = 0; key < UI_KEY_COUNT; ++key)
                if (key_visible(view,key) && contains(key_rect_for(view,key), x, y)) return (int)key;
            if (contains(saved_button, x, y)) return UI_BACK;
            return UI_NONE;
        }
        if (view->save_accounts) {
            if(contains(proto_save_accounts,x,y))return UI_SAVE_GAMES_TAB;
            if(contains(proto_account_net,x,y))return UI_ACCOUNT_NETWORK;
            uint32_t ids[12];char names[12][64];
            const size_t total=saves_accounts(ids,names);
            const size_t count=total>1?total+1:total;
            if(view->account_selected<total && contains(proto_account_favorite,x,y))return UI_ACCOUNT_FAVORITE;
            if(view->account_selected && contains(proto_save_prev,x,y))return UI_PREVIOUS;
            if(view->account_selected+1<count && contains(proto_save_next,x,y))return UI_NEXT;
            size_t first=sc_index(proto_save_first(view->account_selected,count));
            for(unsigned i=0;i<PROTO_SAVE_SLOTS && first+i<count;++i)
                if(contains(saved_library_card(i,false),x,y))return (int)(first+i);
            return UI_NONE;
        }
        if (view->account_games) {
            if (contains(saved_button,x,y)) return UI_BACK;
            if (contains(profile_actions(wide_profile),x,y)) return UI_TRANSFER;
            if (contains(drive_entry,x,y)) return UI_CLOUD;
        }
        if (contains(saved_button, x, y) && !view->save_detail && !view->multi) return UI_LOCAL;
        if (view->save_detail && contains(saved_button, x, y)) return UI_BACK;
        if (!view->multi && !view->save_detail) {
            if (contains(save_games_tab,x,y)) return UI_SAVE_GAMES_TAB;
            if (contains(save_accounts_tab,x,y)) return UI_SAVE_ACCOUNTS_TAB;
            if (contains(save_find,x,y)) return UI_FIND_GAME;
            if (contains(save_order,x,y)) return UI_SAVE_ORDER;
            if (contains(save_favorites,x,y)) return UI_SAVE_FAVORITES;
            if (saves_game_count() && contains(save_favorite,x,y)) return UI_SAVE_FAVORITE;
        }
        if (!view->multi && !view->save_detail && contains(drive_entry, x, y)) return UI_CLOUD;
        const size_t count = view->save_detail ? saves_profile_count() : saves_game_count();
        const size_t selected = view->save_detail ? view->profile_selected : view->game_selected;
        if (selected && contains(profile_prev(wide_profile), x, y)) return UI_PREVIOUS;
        if (selected + 1 < count && contains(profile_next(wide_profile), x, y)) return UI_NEXT;
        const size_t first = sc_index(first_save_card(selected, count));
        for (size_t slot = 0; slot < CARDS_SHOWN && first + slot < count; ++slot)
            if (contains(profile_shelf(wide_profile,slot), x, y)) return (int)(first + slot);
        return UI_NONE;
    }
    if (view->gallery) {
        if(proto_media_grid(view)) {
            if(contains(gallery_back_rect(),x,y))return UI_BACK;
            if(!view->media_multi) {
                for(unsigned i=0;i<MEDIA_FILTER_COUNT;++i)
                    if(contains(proto_media_filter(i),x,y))return i==MEDIA_AUDIO?UI_MEDIA_FILTER_AUDIO:UI_MEDIA_FILTER_ALL-(int)i;
                if(contains(proto_media_filter(MEDIA_FILTER_COUNT),x,y))return UI_MEDIA_RECEIVED;
                if(contains(proto_media_filter(MEDIA_FILTER_COUNT+1),x,y))return UI_MEDIA_CAPTURES;
            }
            if(media_selected() && contains(proto_media_prev,x,y))return UI_PREVIOUS;
            if(media_selected()+1<media_count() && contains(proto_media_next,x,y))return UI_NEXT;
            const bool has_action=media_count() && (!view->media_multi || media_mark_count());
            if(has_action && contains(gallery_send,x,y))return UI_MEDIA_SEND;
            if(has_action && contains(gallery_trash,x,y))return UI_MEDIA_TRASH;
            if(has_action && drive_view()->linked && contains(gallery_upload,x,y))return UI_MEDIA_CLOUD;
            size_t first=sc_index(media_first_visible());
            for(unsigned i=0;i<MEDIA_GRID_PAGE && first+i<media_count();++i)
                if(contains(proto_media_cell(i),x,y))return (int)(first+i);
            return UI_NONE;
        }
        if (contains(view->media_detail?gallery_viewer_back(false):gallery_received_back(),x,y))return UI_BACK;
        if(view->media_detail && media_count()) {
            if(contains(gallery_viewer_info(),x,y))return UI_MEDIA_INFO;
            if(view->media_info)return UI_NONE;
            const bool movie=gallery_video();
            unsigned w,h;
            bool ready=movie || media_preview(&w,&h)!=NULL;
            if(!ready && gallery_pair_ready())ready=media_drc_preview(&w,&h)!=NULL;
            if(ready && contains(gallery_max_button,x,y))return UI_MEDIA_FULL;
            if(gallery_pair_ready() && contains(viewer_pair,x,y))return UI_GALLERY_PAIR;
            if(movie) {
                const int playback=video_touch(x,y,false);
                if(playback!=UI_NONE)return playback;
            }
            if(!media_folder_view()&&contains(viewer_delete,x,y))return UI_MEDIA_TRASH;
            if(contains(viewer_send,x,y))return UI_MEDIA_SEND;
            if(drive_view()->linked && contains(viewer_upload,x,y))return UI_MEDIA_CLOUD;
        }
        if(view->media_info)return UI_NONE;
        if(!view->media_detail && media_count() && (!view->media_multi || media_mark_count())) {
            if(contains(gallery_send,x,y))return UI_MEDIA_SEND;
            if(contains(gallery_trash,x,y))return UI_MEDIA_TRASH;
            if(drive_view()->linked && contains(gallery_upload,x,y))return UI_MEDIA_CLOUD;
        }
        size_t selected = media_selected(), count = media_count();
        if (selected && !view->media_info && contains(view->media_detail?gallery_capture_arrow(previous_button,false):gallery_arrow(previous_button,false), x, y)) return UI_PREVIOUS;
        if (selected + 1 < count && !view->media_info && contains(view->media_detail?gallery_capture_arrow(next_button,false):gallery_arrow(next_button,false), x, y)) return UI_NEXT;
        if (view->media_detail && !view->media_info) {
            if (selected && contains(gallery_capture_film(false,0),x,y)) return UI_PREVIOUS;
            if (selected+1<count && contains(gallery_capture_film(false,2),x,y)) return UI_NEXT;
        }
        if (!view->media_detail)
            for (size_t slot = 0; slot < MEDIA_GRID_PAGE; ++slot) {
                size_t index = sc_index(media_first_visible()) + slot;
                if (index < count && contains(photo_card(slot), x, y)) return (int)index;
            }
        return UI_NONE;
    }
    if (view->cloud) {
        if (view->drive_rename_open) {
            if (contains(saved_button,x,y)) return UI_BACK;
            for (size_t key=0; key<UI_KEY_COUNT; ++key)
                if (key_visible(view,key) && contains(key_rect_for(view,key),x,y)) return (int)key;
            return UI_NONE;
        }
        const DriveView *d = drive_view();
        if (d->detail) {
            if (contains(saved_button,x,y)) return UI_DRIVE_BACK;
            if (view->received_picker) {
                if (contains(previous_button,x,y) || contains(recipient_card(0),x,y)) return UI_PREVIOUS;
                if (contains(next_button,x,y) || contains(recipient_card(2),x,y)) return UI_NEXT;
                if (contains(search_button,x,y) || contains(recipient_card(1),x,y)) return UI_RECEIVED_APPLY;
                return UI_NONE;
            }
            if (view->received_actions) {
                if (contains(received_arrows[0],x,y) || contains(received_arrows[1],x,y)) return UI_RECEIVED_MORE;
                const int primary[] = {UI_RECEIVED_PICK,UI_DRIVE_MATCH,UI_DRIVE_SEND,UI_DRIVE_UPLOAD};
                const int more[] = {UI_DRIVE_SLOT,UI_DRIVE_EXPORT,UI_DRIVE_STORAGE,UI_DRIVE_REMOVE};
                for (unsigned i = 0; i < 4; ++i)
                    if (contains(received_button(i),x,y)) return view->received_more ? (d->sd_source && i==3?UI_NONE:more[i]) : primary[i];
                return UI_NONE;
            }
            if (d->backup.count && contains(search_button,x,y)) return d->review ? UI_DRIVE : UI_RECEIVED_ACTIONS;
            if (x>=54 && x<796 && y>=230 && y<374) {
                const unsigned step=d->review?64:48,rows=d->review?2:3;
                size_t cursor=d->review?d->review_cursor:d->profile;
                size_t first=sc_index(cursor>=rows?cursor-rows+1:0);
                size_t index=first+(size_t)(y-230)/step;
                if((unsigned)(y-230)%step<step-6 && index<(d->review?d->restore_destinations:d->backup.count))return (int)index;
            }
            return UI_NONE;
        }
        if (d->page == DRIVE_CLOUD && !d->detail && !d->slot_source && !d->folder[0] &&
            contains(drive_extra,x,y)) return UI_DRIVE_GAME;
        if (drive_can_browse_save() && contains(drive_contents,x,y)) return UI_DRIVE_CONTENTS;
        if (contains(saved_button,x,y)) return UI_BACK;
        if (d->page == DRIVE_RECEIVED && contains(drive_extra,x,y)) return UI_ISSUES_IN;
        if (contains(drive_primary,x,y) && !d->pending) return UI_DRIVE;
        if (contains(search_button,x,y)) return d->page==DRIVE_INCIDENTS ? UI_DRIVE_LOG : UI_DRIVE_REFRESH;
        if (contains(host_button,x,y) && d->page != DRIVE_CLOUD && d->page != DRIVE_RECEIVED && d->page!=DRIVE_HISTORY) return d->pending ? UI_DRIVE_UNLINK : UI_DRIVE_PAGE;
        if (d->page==DRIVE_INCIDENTS && d->count && contains(drive_extra,x,y)) return UI_DRIVE_REMOVE;
        if (d->page == DRIVE_LOCAL && contains(drive_extra,x,y)) return UI_DRIVE_UNLINK;
        if (drive_name_available()) {
            if (!drive_cloud_media() && contains(drive_storage_button,x,y)) return UI_DRIVE_RENAME;
            if (contains(drive_remove,x,y)) return UI_DRIVE_TRASH;
        }
        if (d->page == DRIVE_INCIDENTS && d->count && contains(drive_remove,x,y)) return UI_DRIVE_LOG;
        if ((d->slot_review || (d->page == DRIVE_LOCAL && d->linked && d->count)) &&
            contains(drive_storage_button,x,y)) return UI_DRIVE_SLOT;
        if (!d->pending && x>=54 && x<796 && y>=DRIVE_LIST_TOP && y<DRIVE_LIST_TOP+ROWS_SHOWN*DRIVE_LIST_STEP &&
            (y-DRIVE_LIST_TOP)%DRIVE_LIST_STEP<DRIVE_LIST_HEIGHT) {
            size_t first = sc_index(visible_start(d->selected));
            size_t index = first+(size_t)(y-DRIVE_LIST_TOP)/DRIVE_LIST_STEP;
            if (index<d->count) return (int)index;
        }
        return UI_NONE;
    }
    if (contains(lan_connections, x, y)) return UI_CONNECTIONS;
    if (active(view) && contains(stop_button, x, y)) return UI_STOP;
    if (!active(view) && contains(host_button, x, y)) return UI_HOST;
    if (!view->target && contains(search_button, x, y)) return UI_SEARCH;
    if (view->target) return UI_NONE;
    size_t first = sc_index(visible_start(view->selected));
    for (size_t row = 0; row < ROWS_SHOWN && first + row < view->count; ++row)
        if (contains(device_row(row), x, y)) return (int)(first + row);
    return UI_NONE;
}

/* Three physically distinct materials. The geometry also determines which
 * pixels the cached list face can reuse. */
static int material_radius(Rect r,unsigned material,bool control)
{
    int radius=material==MATERIAL_AERO?(control?16:20):material==MATERIAL_SOLID?5:(control?6:9);
    if(radius>r.w/2)radius=r.w/2;if(radius>r.h/2)radius=r.h/2;
    return radius<0?0:radius;
}
static int rounded_opaque_inset(int radius,int edge)
{
    if(edge<0 || edge>=radius)return 0;
    for(int i=0;i<radius;++i)if(pill_coverage(radius,i,edge)==16)return i;
    return radius;
}
/* The Retro bezel deliberately uses square three-pixel steps. It never
 * changes the global glyph, text, pointer or anti-aliasing renderer. */
static int retro_inset(int radius,int edge)
{
    if(edge<0||edge>=radius)return 0;
    return radius-(edge/3)*3;
}
static int material_opaque_inset(int radius,int edge,unsigned material)
{
    return material==MATERIAL_ENAMEL?retro_inset(radius,edge):rounded_opaque_inset(radius,edge);
}
static bool retro_bounds(Rect r,int radius,int y,int *lo,int *hi)
{
    if(y<r.y||y>=r.y+r.h||r.w<=0||r.h<=0)return false;
    if(radius>r.w/2)radius=r.w/2;if(radius>r.h/2)radius=r.h/2;
    const int dy=y-r.y,edge=dy<r.h-1-dy?dy:r.h-1-dy;
    int inset=retro_inset(radius,edge);
    *lo=r.x+inset;*hi=r.x+r.w-inset;
    return *lo<*hi;
}
static void retro_fill(Rect r,int radius,uint32_t fill)
{
#ifdef CC_HOVER_SHAPES
    if(!capture)hc_record_shape(&hover_surfaces,r,radius,true);
#endif
    int y0=r.y>sc_clip.y?r.y:sc_clip.y,y1=r.y+r.h<sc_clip.y+sc_clip.h?r.y+r.h:sc_clip.y+sc_clip.h;
    for(int y=y0;y<y1;++y){int lo,hi;
        if(retro_bounds(r,radius,y,&lo,&hi))horizontal(lo,y,hi-lo,fill);
    }
}
static uint32_t shadow_over(uint32_t dst,uint32_t cast,unsigned a)
{
    unsigned inv=256-a;
    unsigned r=((dst>>24)*inv+(cast>>24)*a+128)>>8;
    unsigned g=((dst>>16&255)*inv+(cast>>16&255)*a+128)>>8;
    unsigned b=((dst>>8&255)*inv+(cast>>8&255)*a+128)>>8;
    return (r<<24)|(g<<16)|(b<<8)|255;
}
static void shadow_blend_span(int lo,int hi,int y,uint32_t cast,unsigned alpha)
{
    if(y<sc_clip.y || y>=sc_clip.y+sc_clip.h || y<0 || y>=HEIGHT)return;
    if(lo<sc_clip.x)lo=sc_clip.x;if(hi>sc_clip.x+sc_clip.w)hi=sc_clip.x+sc_clip.w;
    if(lo<0)lo=0;if(hi>WIDTH)hi=WIDTH;
    if(content_clip.count&&!cc_content_span(&content_clip,y,&lo,&hi))return;
    if(hi<=lo)return;
    if(capture){
        uint8_t *q=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+lo*3;
        for(int x=lo;x<hi;++x,q+=3){
            uint32_t c=shadow_over(((uint32_t)q[2]<<24)|((uint32_t)q[1]<<16)|((uint32_t)q[0]<<8)|255,cast,alpha);
            q[0]=(uint8_t)(c>>8);q[1]=(uint8_t)(c>>16);q[2]=(uint8_t)(c>>24);
        }
    }else{
        uint32_t *q=canvas+y*WIDTH+lo;
        for(int x=lo;x<hi;++x,++q)*q=shadow_over(*q,cast,alpha);
    }
}
/* Rounded silhouette distance bands for the soft materials. A single
 * translated caster is used for both the side and bottom; its feather rings
 * wrap around the corner continuously rather than meeting at a rectangular
 * strip boundary. Integer row bounds keep the raster allocation-free. */
static bool shadow_round_bounds(Rect box,int radius,int y,int *lo,int *hi)
{
    if(y<box.y||y>=box.y+box.h||box.w<=0||box.h<=0)return false;
    if(radius>box.w/2)radius=box.w/2;if(radius>box.h/2)radius=box.h/2;
    const int row=y-box.y,edge=row<box.h-1-row?row:box.h-1-row;
    int inset=0;
    if(edge<radius){
        const int rr=radius*2,cy=rr-2*edge-1,limit=rr*rr-cy*cy;
        while(inset<radius&&(rr-2*inset-1)*(rr-2*inset-1)>limit)++inset;
    }
    *lo=box.x+inset;*hi=box.x+box.w-inset;
    return *hi>*lo;
}
static void shadow_directional_span(int lo,int hi,int y,uint32_t cast,unsigned alpha,int right,int fade)
{
    if(hi>right)hi=right;
    if(lo>=hi||!alpha)return;
    const int edge=right-fade;
    if(lo<edge){
        int end=hi<edge?hi:edge;
        shadow_blend_span(lo,end,y,cast,alpha);
        lo=end;
    }
    /* The bottom silhouette dissolves before its right endpoint, never
       stamps a straight right-side bar against the card beside it. */
    for(int x=lo;x<hi;++x){
        const unsigned t=(unsigned)(right-1-x)*256u/(unsigned)fade;
        const unsigned gain=t*t*(768u-2u*t)/65536u;
        const unsigned a=alpha*gain/256u;
        if(a)shadow_blend_span(x,x+1,y,cast,a);
    }
}
static void shadow_directional_outside(int lo,int hi,int y,int opaque_lo,int opaque_hi,uint32_t cast,unsigned alpha,int right,int fade)
{
    if(opaque_lo>=opaque_hi){shadow_directional_span(lo,hi,y,cast,alpha,right,fade);return;}
    if(lo<opaque_lo)shadow_directional_span(lo,hi<opaque_lo?hi:opaque_lo,y,cast,alpha,right,fade);
    if(hi>opaque_hi)shadow_directional_span(lo>opaque_hi?lo:opaque_hi,hi,y,cast,alpha,right,fade);
}
/* Aero corner coverage is 4x4 per native pixel (16 sub-pixel samples),
 * cached by radius and the same approved opacity profile. The straight
 * portions retain the exact contact opacity and feather widths; only
 * curved silhouettes gain continuous sample-averaged coverage. */
enum { AERO_AA_RADIUS=20, AERO_AA_SIDE=32 };
static uint8_t aero_shadow_aa[4][AERO_AA_RADIUS+1][AERO_AA_SIDE*AERO_AA_SIDE];
static bool aero_shadow_aa_ready[4][AERO_AA_RADIUS+1];
static const uint8_t *aero_corner_mask(unsigned profile,int radius,int feather,const unsigned *alpha)
{
    if(radius<0||radius>AERO_AA_RADIUS||profile>=4)return NULL;
    uint8_t *mask=aero_shadow_aa[profile][radius];
    if(aero_shadow_aa_ready[profile][radius])return mask;
    const int limit=radius+feather+1;
    for(int y=0;y<limit&&y<AERO_AA_SIDE;++y)for(int x=0;x<limit&&x<AERO_AA_SIDE;++x){
        unsigned total=0;
        for(int sy=1;sy<8;sy+=2)for(int sx=1;sx<8;sx+=2){
            int dx=x*8+sx,dy=y*8+sy;
            const float d=sqrtf((float)(dx*dx+dy*dy))-radius*8.f;
            if(d<=0.f){total+=alpha[0];continue;}
            unsigned band=(unsigned)d/8u;
            if(band>(unsigned)feather)continue;
            unsigned f=((unsigned)d)%8;
            unsigned inner=alpha[band],outer=band==(unsigned)feather?0:alpha[band+1];
            total+=(inner*(8-f)+outer*f+4)/8u;
        }
        mask[y*AERO_AA_SIDE+x]=(uint8_t)((total+8)/16u);
    }
    aero_shadow_aa_ready[profile][radius]=true;
    return mask;
}
static unsigned aero_shadow_pixel(Rect moved,int radius,int feather,const unsigned *alpha,const uint8_t *corners,int x,int y)
{
    /* Corner indices describe distances of pixel centers from the
       quarter-circle center. The LUT contains the exact 16-sample average. */
    int cx=x<moved.x+radius?moved.x+radius-x-1:x>=moved.x+moved.w-radius?x-(moved.x+moved.w-radius):-1;
    int cy=y<moved.y+radius?moved.y+radius-y-1:y>=moved.y+moved.h-radius?y-(moved.y+moved.h-radius):-1;
    if(cx>=0&&cy>=0)return corners&&cx<AERO_AA_SIDE&&cy<AERO_AA_SIDE?corners[cy*AERO_AA_SIDE+cx]:0;
    int dx=x<moved.x?moved.x-x:x>=moved.x+moved.w?x-(moved.x+moved.w-1):0;
    int dy=y<moved.y?moved.y-y:y>=moved.y+moved.h?y-(moved.y+moved.h-1):0;
    const int d=dx>dy?dx:dy;
    return d<=feather?alpha[d]:0;
}
static void aero_shadow_span(Rect moved,int radius,int feather,const unsigned *alpha,const uint8_t *corners,
                             int lo,int hi,int y,uint32_t cast,unsigned gain,int right,int fade)
{
    /* Runs of equal alpha (especially the long straight lower band) are
       blended once; clipped exterior pixels never cause double opacity. */
    if(hi>right)hi=right;if(lo>=hi)return;
    int x=lo;
    while(x<hi){
        unsigned a=aero_shadow_pixel(moved,radius,feather,alpha,corners,x,y)*gain/256u;
        int end=x+1;
        while(end<hi && aero_shadow_pixel(moved,radius,feather,alpha,corners,end,y)*gain/256u==a)++end;
        if(a)shadow_directional_span(x,end,y,cast,a,right,fade);
        x=end;
    }
}
/* Cast is directional, not a halo. The side shadow climbs only the
 * left edge, growing denser lower down; the bottom is smoothly feathered
 * in Aero/Solid. Each destination sample is blended once over its underlay. */
static void surface_shadow_profile(Rect rect,int radius,bool firm,bool dark,unsigned material)
{
    if(material_shadow_skip||rect.w<16||rect.h<12)return;
    const uint32_t cast=appearance_shadow_cast(accent,dark);
    const int bottom=rect.y+rect.h,right=rect.x+rect.w;
    if(material==MATERIAL_ENAMEL){
        /* Hard retro relief: pixel-stepped cast translated bottom-left.
         * Restrict to the left and bottom rather than outlining all edges. */
        const int depth=firm?6:3;
        const uint32_t block=icon_mix(cast,accent,dark?112:18);
        const Rect shifted={rect.x-depth,rect.y+depth,rect.w,rect.h};
        const int y0=shifted.y>sc_clip.y?shifted.y:sc_clip.y,
            y1=shifted.y+shifted.h<sc_clip.y+sc_clip.h?shifted.y+shifted.h:sc_clip.y+sc_clip.h;
        for(int y=y0;y<y1;++y){int lo,hi;
            if(!retro_bounds(shifted,radius,y,&lo,&hi))continue;
            if(y<bottom){int left,right_face;
                if(retro_bounds(rect,radius,y,&left,&right_face)&&hi>left)hi=left;
                else if(hi>rect.x)hi=rect.x;
            }
            if(hi>right)hi=right;
            if(lo<hi)horizontal(lo,y,hi-lo,block);
        }
        return;
    }
    static const unsigned soft_day[]={104,82,62,42,24,12,5},soft_night[]={146,114,84,56,32,16,7};
    static const unsigned strong_day[]={152,122,95,71,50,34,21,12,6,2};
    static const unsigned strong_night[]={180,145,113,85,63,44,29,18,10,6};
    const unsigned *alpha=firm?(dark?strong_night:strong_day):(dark?soft_night:soft_day);
    const int feather=firm?9:6,shift=firm?2:1;
    const int right_fade=feather+3;
    const Rect moved={rect.x-shift,rect.y+1,rect.w,rect.h};
    const uint8_t *aero_mask=material==MATERIAL_AERO?aero_corner_mask((firm?2u:0u)+(dark?1u:0u),radius,feather,alpha):NULL;
    int first=rect.y>sc_clip.y?rect.y:sc_clip.y,
        last=bottom+feather+1<sc_clip.y+sc_clip.h?bottom+feather+1:sc_clip.y+sc_clip.h;
    for(int y=first;y<last;++y){
        /* Smooth cubic rise: the upper-left disappears completely; the
           side is much weaker at mid-height, and approaches the bottom
           density with zero slope. Both sides of the corner therefore
           use one continuous opacity field. */
        const unsigned t=y>=bottom?256u:(unsigned)(y-rect.y)*256u/(unsigned)rect.h;
        const unsigned gain=(t*t/256u)*t*(1024u-3u*t)/65536u;
        if(!gain)continue;
        int opaque_lo=0,opaque_hi=0;
        if(y<bottom){
            const int row=y-rect.y,edge=row<rect.h-1-row?row:rect.h-1-row;
            const int inset=rounded_opaque_inset(radius,edge);
            opaque_lo=rect.x+inset;opaque_hi=right-inset;
        }
        if(aero_mask){
            const int lo=moved.x-feather-1,hi=moved.x+moved.w+feather+1;
            if(opaque_lo>=opaque_hi)aero_shadow_span(moved,radius,feather,alpha,aero_mask,lo,hi,y,cast,gain,right,right_fade);
            else{
                if(lo<opaque_lo)aero_shadow_span(moved,radius,feather,alpha,aero_mask,lo,opaque_lo,y,cast,gain,right,right_fade);
                if(hi>opaque_hi)aero_shadow_span(moved,radius,feather,alpha,aero_mask,opaque_hi,hi,y,cast,gain,right,right_fade);
            }
            continue;
        }
        int lo,hi;
        Rect outer={moved.x-feather,moved.y-feather,moved.w+2*feather,moved.h+2*feather};
        if(!shadow_round_bounds(outer,radius+feather,y,&lo,&hi))continue;
        for(int spread=feather;spread>=0;--spread){
            const unsigned a=alpha[spread]*gain/256u;
            int next_lo,next_hi;
            if(spread>0){
                const int next=spread-1;
                Rect inner={moved.x-next,moved.y-next,moved.w+2*next,moved.h+2*next};
                if(shadow_round_bounds(inner,radius+next,y,&next_lo,&next_hi)){
                    shadow_directional_outside(lo,next_lo,y,opaque_lo,opaque_hi,cast,a,right,right_fade);
                    shadow_directional_outside(next_hi,hi,y,opaque_lo,opaque_hi,cast,a,right,right_fade);
                    lo=next_lo;hi=next_hi;continue;
                }
            }
            shadow_directional_outside(lo,hi,y,opaque_lo,opaque_hi,cast,a,right,right_fade);
            break;
        }
    }
}
static bool large_surface(Rect r){return r.h>=100 && r.w>=145;}
static void surface_shadow_material(Rect r,unsigned material,uint32_t backdrop,bool dark)
{
    (void)backdrop; /* shadow is composited over the actual canvas/underlay */
    surface_shadow_profile(r,material_radius(r,material,false),large_surface(r),dark,material);
}
static void surface_shadow(Rect r,uint32_t fill)
{
    (void)fill;surface_shadow_material(r,solid_style,background,dark_mode);
}
/* Real glass, flat solid, and hard molded bezel. Only the actual face gets
 * these variants; grouped preference rows keep their single parent. */
static void material_face(Rect rect,uint32_t edge,uint32_t fill,uint32_t shine,unsigned material,bool dark,bool control,bool focused)
{
    const int radius=material_radius(rect,material,control);
    const int rim=(material==MATERIAL_AERO?2:material==MATERIAL_ENAMEL?3:1)+(focused?1:0);
    if(rect.w<=2*rim||rect.h<=2*rim){if(material==MATERIAL_ENAMEL)retro_fill(rect,radius,fill);else pill(rect,radius,fill);return;}
    uint32_t shell=edge;
    if(material==MATERIAL_ENAMEL&&!focused)shell=icon_mix(edge,dark?accent:0x141817FF,dark?170:142);
    Rect body={rect.x+rim,rect.y+rim,rect.w-2*rim,rect.h-2*rim};
    const int inner=radius>rim?radius-rim:0;
    /* Never paint a frame pixel that the guaranteed opaque inner face will
     * overwrite. Preserve outer and inner AA samples exactly and keep the
     * one-pass frame cheap even for the larger Aero radius. */
    if(material==MATERIAL_ENAMEL){
#ifdef CC_HOVER_SHAPES
        if(!capture)hc_record_shape(&hover_surfaces,rect,radius,true);
#endif
        /* Sharp stepped outline and flat opaque interior. Paint each row
         * just once where possible so the scroll-plane path stays cheap. */
        int y0=rect.y>sc_clip.y?rect.y:sc_clip.y,y1=rect.y+rect.h<sc_clip.y+sc_clip.h?rect.y+rect.h:sc_clip.y+sc_clip.h;
        for(int y=y0;y<y1;++y){
            int a,b,c,d;if(!retro_bounds(rect,radius,y,&a,&b))continue;
            if(retro_bounds(body,inner,y,&c,&d)){
                if(c<a)c=a;if(d>b)d=b;
                horizontal(a,y,c-a,shell);horizontal(c,y,d-c,fill);horizontal(d,y,b-d,shell);
            }else horizontal(a,y,b-a,shell);
        }
        return;
    }
    if(sc_frame_only && !capture)pill_shaded_mask(rect,radius,shell,shell,shell,body,inner);
    else pill(rect,radius,shell);
    if(material==MATERIAL_AERO){
        /* Rounded luminous glass: a continuous face gradient, strong upper
         * catchlight and gentle colored lower edge. No extra body repaint. */
        const bool inverse=!dark && (fill>>24)+(fill>>16&255)+(fill>>8&255)<450;
        const uint32_t top=icon_mix(fill,0xFFFFFFFF,dark||inverse?16:196);
        const uint32_t bottom=inverse?icon_mix(fill,0x000000FF,16):icon_mix(fill,shine,dark?25:112);
        pill_shaded(body,inner,top,fill,bottom);
        if(rect.w>2*radius+6 && rect.h>14){
            horizontal(rect.x+radius,rect.y+rim+1,rect.w-2*radius,icon_mix(top,0xFFFFFFFF,dark?24:218));
            if(control)horizontal(rect.x+radius+2,rect.y+rim+2,rect.w-2*radius-4,icon_mix(top,fill,32));
        }
    }else{
        pill(body,inner,fill);

    }
}
static void material_control(Rect rect,uint32_t edge,uint32_t fill,uint32_t shine,unsigned material,bool dark,bool focused)
{
    surface_shadow_profile(rect,material_radius(rect,material,true),false,dark,material);
    material_face(rect,edge,fill,shine,material,dark,true,focused);
}
/* Decorative footer: max 16% of the panel height, inset from the rim,
 * anchored to the panel (scroll cache can reuse the same opaque interior).
 * Paint tiny translucent spans on top of the existing surface gradient. */
static void material_footer_pattern(Rect rect,unsigned pattern,uint32_t tone)
{
    if(pattern==PANEL_PATTERN_NONE||pattern>=PANEL_PATTERN_COUNT||!large_surface(rect))return;
    const int h=rect.h*16/100,base=rect.y+rect.h-h;
    const int left=rect.x+12,right=rect.x+rect.w-12,finish=rect.y+rect.h-5;
    for(int y=base;y<finish;++y){
        if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h)continue;
        const int py=y-base;
        /* The darker plastic face has less headroom for a light line.
         * Use an engraved chromatic shadow there instead, so the pattern
         * remains distinguishable without reducing foreground contrast. */
        const bool engraving=dark_mode&&solid_style==MATERIAL_ENAMEL;
        const unsigned strength=engraving?28u+(unsigned)py*40u/(unsigned)h:10u+(unsigned)py*22u/(unsigned)h;
        const uint32_t pigment=engraving?appearance_shadow_cast(tone,true):tone;
        if(pattern==PANEL_PATTERN_SCANLINES){
            if(py%5==3)shadow_blend_span(left,right,y,pigment,strength);
            continue;
        }
        const int shift=(py/12)%2*13;
        for(int x=left;x<right;){
            const int px=x-left;
            unsigned n=1;
            bool draw=false;
            switch(pattern){
            case PANEL_PATTERN_BEANS:{
                int dx=(px+shift)%24-12,dy=py%12-6;
                /* Larger engraved coffee oval, diagonal crevice rather
                   than a barely visible isolated circle. */
                draw=dx*dx+2*dy*dy<=39 && dx!=dy-1;break;
            }
            case PANEL_PATTERN_WAVES:{
                const int phase=px%32;
                const int wave=phase<16?phase/4:(31-phase)/4;
                draw=(py+wave)%9==5;break;
            }
            case PANEL_PATTERN_DOTS:{
                const int sx=(px+shift)%21-5,sy=py%11-5;
                draw=(abs(sx)+abs(sy)<=2)||(sx==9&&sy==3);break;
            }
            case PANEL_PATTERN_CIRCUIT:draw=(py%10==7 && px%26<18)||(px%26==17 && py%10>=3)||(px%26==18 && py%10==3);break;
            default:break;
            }
            if(draw){
                /* Coalesce contiguous sections without allocating a raster or
                 * touching pixels outside the decoration. */
                if(pattern==PANEL_PATTERN_CIRCUIT && py%10==7 && px%26<18)n=(unsigned)(18-px%26);
                if(x+(int)n>right)n=(unsigned)(right-x);
                shadow_blend_span(x,x+(int)n,y,pigment,strength);
            }
            x+=(int)n;
        }
    }
}
static void card(Rect rect, uint32_t edge, uint32_t fill)
{
    surface_shadow(rect,fill);
    material_face(rect,edge,fill,beige,solid_style,dark_mode,false,edge==accent);
    material_footer_pattern(rect,current_pattern,accent);
}
/* A category band is part of its parent face. Each material retains its
 * glass/flat/molded finish, but no extra drop-shadow or hit target is added. */
static uint32_t material_header_band(Rect r,const Palette *p,uint32_t body,unsigned material)
{
    const uint32_t tone=appearance_section_fill(p,body);
    const int radius=material_radius(r,material,true);
    if(material==MATERIAL_AERO){
        pill_shaded(r,radius,icon_mix(tone,body,38),tone,icon_mix(tone,body,12));
    }else if(material==MATERIAL_ENAMEL && r.w>2*radius+2 && r.h>4){
        retro_fill(r,radius,icon_mix(tone,p->outline,95));
        retro_fill((Rect){r.x+1,r.y+1,r.w-2,r.h-2},radius>0?radius-1:0,tone);
    }else pill(r,radius,tone);
    return tone;
}
/* Semantic illustration band, title and two-line detail occupy separate
 * regions of the larger card. The hit target is still the whole card. */
typedef struct {Rect art,icon,title,detail;uint32_t face,band;} HomeTileSurface;
static HomeTileSurface launcher_tile_surface(Rect tile,const Palette *p,bool selected)
{
    const uint32_t fill=selected?icon_mix(p->surface,p->panel,70):p->surface;
    card(tile,selected?p->primary:p->outline,fill);
    const Rect art={tile.x+10,tile.y+10,tile.w-20,32};
    const uint32_t band=material_header_band(art,p,fill,solid_style);
    return (HomeTileSurface){.art=art,.icon={art.x+(art.w-32)/2,art.y+(art.h-32)/2,32,32},
        .title={tile.x+10,tile.y+43,tile.w-20,33},
        .detail={tile.x+10,tile.y+77,tile.w-20,tile.h-87},.face=fill,.band=band};
}
typedef struct {Rect kicker,title,detail,mark;} HomeHeroSurface;
static HomeHeroSurface launcher_hero_surface(Rect hero,const Palette *p)
{
    card(hero,p->outline,p->surface);
    pill((Rect){hero.x+11,hero.y+15,4,hero.h-30},2,p->primary);
    const Rect bay={hero.x+hero.w-106,hero.y+9,94,hero.h-18};
    material_header_band(bay,p,p->surface,solid_style);
    const int x=hero.x+24,w=bay.x-x-14;
    return (HomeHeroSurface){.kicker={x,hero.y+5,w,23},.title={x,hero.y+29,w,33},
        .detail={x,hero.y+63,w,23},.mark={bay.x+(bay.w-72)/2,bay.y+(bay.h-72)/2,72,72}};
}

static void focus_line(Rect rect)
{
    const int radius=material_radius(rect,solid_style,false);
    HcStroke strokes[4];int count=hc_strokes(solid_style,2,0,strokes);
    for(int k=0;k<count;++k){
        const HcStroke stroke=strokes[k];
        HcPoint pts[HC_POINTS];
        int n=hc_material_contour(rect,radius,stroke.inset,solid_style==MATERIAL_ENAMEL,pts);
        for(int i=1;i<n;++i)hud_line(NULL,pts[i-1].x,pts[i-1].y,pts[i].x,pts[i].y,hover_stroke_color(stroke),stroke.opacity);
    }
}

typedef enum { ICON_NONE, ICON_LAN, ICON_CLOUD, ICON_TRAY, ICON_GEAR, ICON_SEARCH, ICON_SAVE, ICON_PHOTO,
    ICON_COPY, ICON_SEND, ICON_BACK, ICON_CHECK, ICON_STOP, ICON_PLAY, ICON_INFO, ICON_TRASH, ICON_HOME,
    ICON_PHONE, ICON_TABLET, ICON_GAMEPAD, ICON_DESKTOP, ICON_NETWORK, ICON_BELL, ICON_STYLUS, ICON_PALETTE, ICON_SPEAKER, ICON_FOLDER, ICON_MOTION, ICON_EMPTY_MEDIA, ICON_EMPTY_PHOTO, ICON_EMPTY_VIDEO, ICON_PAD_B, ICON_EYE, ICON_EYE_OFF, ICON_SUN, ICON_MOON, ICON_REPEAT, ICON_VIBRATE, ICON_UPDATE, ICON_LANGUAGE, ICON_WIIU_CONSOLE, ICON_MII, ICON_ACCOUNTS, ICON_ACCOUNT_PACK, ICON_SD_BACKUP, ICON_FILE, ICON_ZIP, ICON_TXT, ICON_NOTCH, ICON_COUNT } Icon;

static bool icon_circle(float x, float y, float cx, float cy, float radius)
{
    float dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= radius * radius;
}

static bool icon_round_rect(float x, float y, float left, float top, float right, float bottom, float radius)
{
    if (x < left || x > right || y < top || y > bottom) return false;
    float cx = fmaxf(left + radius, fminf(right - radius, x));
    float cy = fmaxf(top + radius, fminf(bottom - radius, y));
    return icon_circle(x, y, cx, cy, radius);
}

static bool icon_line(float x, float y, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay;
    float t = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy);
    t = fmaxf(0, fminf(1, t));
    return icon_circle(x,y,ax+t*dx,ay+t*dy,0.048f);
}

#define LINE(a,b,c,d) icon_line(x,y,a,b,c,d)
#define BOX(a,b,c,d,r) icon_round_rect(x,y,a,b,c,d,r)

static bool action_glyph(Icon icon, float x, float y)
{
    switch (icon) {
    case ICON_LANGUAGE: {
        /* Globe with one curved meridian and a short equator. Generated into
         * the shared antialiased mask, not a palette-specific bitmap. */
        const float dx=x-.50f,dy=y-.50f,r=dx*dx+dy*dy;
        const float m=dx*dx/(.176f*.176f)+dy*dy/(.375f*.375f);
        return (r>.352f*.352f && r<.421f*.421f) ||
               (r<.385f*.385f && (fabsf(dy)<.034f || (m>.70f && m<1.38f)));
    }
    case ICON_UPDATE: {
        /* Mirrored sweep with two separate, tangential arrowheads. */
        if(y>.5f){x=1.f-x;y=1.f-y;}
        const float dx=x-.5f,dy=y-.5f,r=dx*dx+dy*dy;
        return (r>=.086f&&r<=.157f&&!(x<.5f&&y>.40f)) ||
               LINE(.842f,.468f,.872f,.281f) || LINE(.842f,.468f,.68f,.383f);
    }
    case ICON_REPEAT: {
        /* Opposed bent arrows. Rounded 180-degree end turns and open tips,
         * rendered through the same supersampled mask as the other icons. */
        const float dl=sqrtf((x-.32f)*(x-.32f)+(y-.5f)*(y-.5f));
        const float dr=sqrtf((x-.68f)*(x-.68f)+(y-.5f)*(y-.5f));
        return (x<=.32f && y<=.50f && fabsf(dl-.22f)<=.048f) ||
               (x>=.68f && y>=.50f && fabsf(dr-.22f)<=.048f) ||
               LINE(.10f,.50f,.10f,.59f) || LINE(.90f,.50f,.90f,.41f) ||
               LINE(.32f,.28f,.78f,.28f) ||
               LINE(.65f,.14f,.79f,.28f) || LINE(.79f,.28f,.65f,.42f) ||
               LINE(.68f,.72f,.22f,.72f) ||
               LINE(.35f,.58f,.21f,.72f) || LINE(.21f,.72f,.35f,.86f);
    }
    case ICON_VIBRATE: {
        const bool shell=BOX(.22f,.30f,.78f,.70f,.13f) && !BOX(.30f,.38f,.70f,.62f,.06f);
        const bool controls=LINE(.38f,.46f,.38f,.54f)||LINE(.34f,.50f,.42f,.50f)||
            icon_circle(x,y,.59f,.47f,.028f)||icon_circle(x,y,.65f,.53f,.028f);
        return shell || controls ||
            LINE(.10f,.28f,.055f,.41f)||LINE(.055f,.41f,.10f,.53f)||LINE(.10f,.53f,.055f,.66f)||
            LINE(.90f,.28f,.945f,.41f)||LINE(.945f,.41f,.90f,.53f)||LINE(.90f,.53f,.945f,.66f);
    }
    case ICON_SUN:
        return icon_circle(x,y,.5f,.5f,.235f) ||
            LINE(.50f,.08f,.50f,.20f)||LINE(.50f,.80f,.50f,.92f)||
            LINE(.08f,.50f,.20f,.50f)||LINE(.80f,.50f,.92f,.50f)||
            LINE(.20f,.20f,.29f,.29f)||LINE(.71f,.71f,.80f,.80f)||
            LINE(.20f,.80f,.29f,.71f)||LINE(.71f,.29f,.80f,.20f);
    case ICON_MOON:
        return icon_circle(x,y,.47f,.52f,.39f) &&
            !icon_circle(x,y,.65f,.33f,.36f);
    case ICON_STYLUS: {
        // The nib meets the center of a ripple drawn in the plane of the screen.
        float dx=x-.265f, dy=y-.72f;
        float along=.81f*dx-.586f*dy;
        float across=.586f*dx+.81f*dy;
        float half_width=fminf(.057f,.031f+(along-.076f)*.18f);
        bool nib=icon_circle(along,across,.025f,0,.026f) ||
                 (along>=.025f && along<=.09f && fabsf(across)<=.026f);
        bool barrel=along>=.076f && along<=.682f && fabsf(across)<=half_width;
        bool cap=icon_round_rect(along,across,.605f,-.087f,.764f,.068f,.04f) &&
                 !icon_round_rect(along,across,.618f,.012f,.724f,.043f,.013f);
        float ring=dx*dx/(.203f*.203f)+dy*dy/(.124f*.124f);
        bool ripple=ring>=.72f && ring<=1.28f && (dy>-.036f || dx<-.083f);
        return nib || barrel || cap || ripple;
    }
    case ICON_PHONE:
        return (BOX(.25f,.07f,.75f,.93f,.11f) && !BOX(.34f,.17f,.66f,.77f,.03f)) &&
            !icon_circle(x,y,.50f,.85f,.035f);
    case ICON_TABLET:
        return BOX(.17f,.09f,.83f,.91f,.10f) && !BOX(.25f,.18f,.75f,.82f,.03f);
    case ICON_ACCOUNTS:
    case ICON_ACCOUNT_PACK: {
        /* Two people, not an arbitrary single account portrait. A compact
         * save/archive base distinguishes the package containing games. */
        const bool pack=icon==ICON_ACCOUNT_PACK;
        float yy=pack?y/.70f:y;
        const bool faces=icon_circle(x,yy,.38f,.27f,.155f)||icon_circle(x,yy,.70f,.31f,.125f);
        const bool bodies=(icon_round_rect(x,yy,.12f,.47f,.62f,.78f,.14f)||
                           icon_round_rect(x,yy,.64f,.50f,.91f,.76f,.10f));
        return faces||bodies||(pack&&(BOX(.16f,.66f,.84f,.95f,.075f)&&
               !BOX(.30f,.74f,.70f,.83f,.025f)));
    }
    case ICON_MII: {
        /* Original portrait silhouette: swept fringe, oval cheeks and a
           small smile. Same coverage mask/palette as the native glyphs. */
        float dx=x-.5f,dy=y-.49f,head=dx*dx/.135f+dy*dy/.186f;
        const bool outline=head<1.f&&head>.68f;
        const float fringe=.33f-.10f*dx+(.09f-fminf(.09f,fabsf(x-.38f)*.85f));
        const bool hair=head<=1.f&&(y<fringe || (fabsf(dx)>.264f&&y<.49f));
        float sx=x-.50f;
        const bool smile=fabsf(sx)<.117f && fabsf(y-(.71f-2.8f*sx*sx))<.018f;
        return hair||outline||icon_circle(x,y,.372f,.513f,.043f)||
            icon_circle(x,y,.628f,.513f,.043f)||smile;
    }
    case ICON_WIIU_CONSOLE:
        return BOX(.025f,.29f,.975f,.73f,.12f) && !BOX(.12f,.40f,.67f,.47f,.026f) && !icon_circle(x,y,.83f,.54f,.043f);
    case ICON_GAMEPAD:
        return (BOX(.05f,.23f,.95f,.77f,.20f) && !BOX(.29f,.34f,.71f,.66f,.04f)) &&
            !icon_circle(x,y,.17f,.48f,.043f) && !icon_circle(x,y,.83f,.56f,.043f);
    case ICON_DESKTOP:
        return (BOX(.09f,.12f,.91f,.69f,.10f) && !BOX(.18f,.22f,.82f,.58f,.04f)) ||
            LINE(.5f,.66f,.5f,.85f) || LINE(.29f,.85f,.71f,.85f);
    case ICON_NETWORK:
        return BOX(.38f,.08f,.62f,.34f,.05f) || BOX(.09f,.66f,.35f,.89f,.05f) ||
            BOX(.65f,.66f,.91f,.89f,.05f) || LINE(.5f,.33f,.5f,.50f) ||
            LINE(.22f,.50f,.78f,.50f) || LINE(.22f,.50f,.22f,.69f) || LINE(.78f,.50f,.78f,.69f);
    case ICON_SEARCH:
        return (icon_circle(x,y,.40f,.39f,.28f) && !icon_circle(x,y,.40f,.39f,.19f)) ||
               LINE(.59f,.58f,.85f,.84f);
    case ICON_SAVE:
        return BOX(.14f,.12f,.86f,.88f,.10f) &&
            !BOX(.30f,.12f,.68f,.39f,.04f) && !BOX(.29f,.57f,.71f,.78f,.06f);
    case ICON_FILE:
    case ICON_ZIP:
    case ICON_TXT: {
        /* Folded page with distinct zipper/text/unknown interior.
           Standard vector mask, not text or a pixel-art asset. */
        const bool edge=LINE(.20f,.08f,.60f,.08f)||LINE(.60f,.08f,.81f,.29f)||
            LINE(.81f,.29f,.81f,.90f)||LINE(.81f,.90f,.20f,.90f)||LINE(.20f,.90f,.20f,.08f)||
            LINE(.60f,.08f,.60f,.29f)||LINE(.60f,.29f,.81f,.29f);
        if(icon==ICON_ZIP)return edge||BOX(.45f,.12f,.54f,.65f,.02f)||
            BOX(.37f,.21f,.48f,.27f,.01f)||BOX(.51f,.30f,.62f,.36f,.01f)||
            BOX(.37f,.39f,.48f,.45f,.01f)||BOX(.51f,.48f,.62f,.54f,.01f)||
            (BOX(.39f,.63f,.61f,.80f,.04f)&&!BOX(.46f,.68f,.54f,.74f,.02f));
        if(icon==ICON_TXT)return edge||LINE(.32f,.43f,.69f,.43f)||LINE(.32f,.57f,.69f,.57f)||LINE(.32f,.71f,.59f,.71f);
        return edge||icon_circle(x,y,.51f,.75f,.042f)||
            LINE(.43f,.42f,.52f,.36f)||LINE(.52f,.36f,.61f,.44f)||LINE(.61f,.44f,.51f,.59f)||LINE(.51f,.59f,.51f,.64f);
    }
    case ICON_SD_BACKUP:
        /* A chamfered SD card, with contacts and a downward arrow inside.
           Native supersampled strokes stay readable at 16, 24 and 32 px. */
        return LINE(.18f,.09f,.60f,.09f)||LINE(.60f,.09f,.82f,.31f)||
               LINE(.82f,.31f,.82f,.91f)||LINE(.82f,.91f,.18f,.91f)||LINE(.18f,.91f,.18f,.09f)||
               LINE(.31f,.17f,.31f,.28f)||LINE(.43f,.17f,.43f,.28f)||
               LINE(.50f,.39f,.50f,.75f)||LINE(.33f,.58f,.50f,.75f)||LINE(.67f,.58f,.50f,.75f);
    case ICON_PHOTO:
        return (BOX(.08f,.17f,.92f,.83f,.12f) && !BOX(.18f,.27f,.82f,.73f,.03f)) ||
            icon_circle(x,y,.35f,.42f,.07f) ||
            LINE(.23f,.72f,.45f,.55f) || LINE(.45f,.55f,.56f,.65f) ||
            LINE(.56f,.65f,.71f,.48f) || LINE(.71f,.48f,.84f,.59f);
    case ICON_COPY:
        return (BOX(.31f,.29f,.87f,.89f,.10f) && !BOX(.41f,.39f,.77f,.79f,.03f)) ||
            LINE(.16f,.69f,.16f,.13f) || LINE(.16f,.13f,.69f,.13f);
    case ICON_SEND:
        return LINE(.12f,.39f,.89f,.12f) || LINE(.89f,.12f,.69f,.87f) ||
            LINE(.69f,.87f,.48f,.55f) || LINE(.48f,.55f,.12f,.39f) ||
            LINE(.48f,.55f,.89f,.12f);
    case ICON_BACK:
        return LINE(.18f,.50f,.85f,.50f) || LINE(.18f,.50f,.46f,.24f) || LINE(.18f,.50f,.46f,.76f);
    case ICON_CHECK:
        return LINE(.16f,.51f,.39f,.74f) || LINE(.39f,.74f,.84f,.25f);
    case ICON_STOP:
        return BOX(.22f,.22f,.78f,.78f,.11f);
    case ICON_PLAY:
        return x >= .29f && x <= .84f && fabsf(y-.50f) <= (.84f-x)*.65f;
    case ICON_FOLDER:
        return LINE(.10f,.27f,.42f,.27f) || LINE(.42f,.27f,.53f,.38f) ||
               (BOX(.09f,.37f,.91f,.84f,.10f) && !BOX(.18f,.47f,.82f,.75f,.05f)) ||
               LINE(.10f,.27f,.10f,.62f);
    case ICON_MOTION:
        return (BOX(.08f,.13f,.92f,.87f,.12f) && !BOX(.17f,.23f,.83f,.77f,.06f)) ||
               LINE(.22f,.68f,.39f,.49f) || LINE(.39f,.49f,.51f,.60f) ||
               LINE(.60f,.38f,.60f,.63f) || LINE(.60f,.38f,.77f,.51f) || LINE(.60f,.63f,.77f,.51f);
    case ICON_EMPTY_MEDIA:
    case ICON_EMPTY_PHOTO:
    case ICON_EMPTY_VIDEO: {
        const bool stack=icon==ICON_EMPTY_MEDIA, video=icon==ICON_EMPTY_VIDEO;
        const float right=stack?.82f:.91f,bottom=stack?.72f:.79f;
        bool frame=BOX(.09f,.20f,right,bottom,.075f) && !BOX(.13f,.24f,right-.04f,bottom-.04f,.04f);
        if(stack)frame |= (BOX(.20f,.29f,.94f,.83f,.075f) &&
            !BOX(.24f,.33f,.90f,.79f,.04f) && (x>.83f || y>.73f));
        if(video || stack) {
            const float cx=stack?.47f:.50f,cy=stack?.46f:.50f,dx=x-cx;
            return frame || (dx>=-.068f && dx<=.105f && fabsf(y-cy)<(.105f-dx)*.71f);
        }
        return frame || icon_circle(x,y,.31f,.38f,.047f) ||
            (x>=.19f && x<=.81f && fabsf(y-(x<.45f?.66f-(x-.19f)*.65f:
            x<.57f?.491f+(x-.45f)*.68f:.5726f-(x-.57f)*.48f))<.021f);
    }
    case ICON_EYE:
    case ICON_EYE_OFF: {
        float a=fabsf(x-.50f), b=fabsf(y-.50f);
        float outer=a/.44f+b*b/.073f;
        float inner=a/.35f+b*b/.036f;
        bool shape=(outer<=1.f && inner>=1.f) || icon_circle(x,y,.50f,.50f,.115f);
        return icon==ICON_EYE ? shape :
            LINE(.16f,.16f,.84f,.84f) || (shape && fabsf(x-y)>.13f);
    }
    case ICON_PAD_B:
        return BOX(.22f,.19f,.32f,.81f,.025f) ||
            ((BOX(.25f,.19f,.71f,.53f,.14f) && !BOX(.31f,.275f,.61f,.446f,.065f)) ||
             (BOX(.25f,.46f,.76f,.81f,.14f) && !BOX(.31f,.55f,.66f,.72f,.065f)));
    case ICON_PALETTE:
        return (icon_circle(x,y,.48f,.48f,.42f) && !icon_circle(x,y,.48f,.48f,.34f) &&
                !(x>.57f && y>.58f)) || icon_circle(x,y,.32f,.34f,.075f) ||
               icon_circle(x,y,.53f,.25f,.075f) || icon_circle(x,y,.69f,.39f,.075f) ||
               icon_circle(x,y,.30f,.57f,.075f) || LINE(.76f,.65f,.57f,.82f);
    case ICON_SPEAKER: {
        float wave=(x-.50f)*(x-.50f)+(y-.50f)*(y-.50f);
        return BOX(.09f,.37f,.25f,.63f,.03f) || LINE(.23f,.37f,.49f,.19f) ||
               LINE(.23f,.63f,.49f,.81f) || LINE(.49f,.19f,.49f,.81f) ||
               (x>.59f && y>.20f && y<.80f &&
                ((wave>.196f && wave<.244f) || (wave>.066f && wave<.102f)));
    }
    case ICON_INFO:
        return (icon_circle(x,y,.5f,.5f,.43f) && !icon_circle(x,y,.5f,.5f,.34f)) ||
            icon_circle(x,y,.5f,.32f,.057f) || LINE(.5f,.50f,.5f,.71f);
    case ICON_TRASH:
        return LINE(.15f,.28f,.85f,.28f) || LINE(.38f,.14f,.62f,.14f) ||
            (BOX(.24f,.38f,.76f,.88f,.10f) && !BOX(.34f,.37f,.66f,.78f,.03f));
    case ICON_HOME:
        return LINE(.10f,.48f,.50f,.13f) || LINE(.50f,.13f,.90f,.48f) ||
            (BOX(.24f,.45f,.76f,.88f,.04f) && !BOX(.42f,.59f,.58f,.90f,.03f));
    case ICON_NOTCH:
        /* Status strip with a wide center drawer and two symmetric necks.
           Distinct from the independent notifications bell. */
        return (BOX(.07f,.13f,.93f,.86f,.13f)&&!BOX(.15f,.22f,.85f,.78f,.07f)) ||
            LINE(.31f,.22f,.31f,.38f)||LINE(.69f,.22f,.69f,.38f)||
            LINE(.31f,.38f,.69f,.38f)||LINE(.40f,.57f,.60f,.57f);
    case ICON_BELL:
        return icon_circle(x,y,.5f,.2f,.09f) ||
            icon_round_rect(x,y,.26f,.23f,.74f,.71f,.23f) ||
            icon_round_rect(x,y,.14f,.64f,.86f,.77f,.06f) ||
            icon_circle(x,y,.5f,.85f,.09f);
    case ICON_TRAY:
        return LINE(.20f,.53f,.12f,.79f) || LINE(.80f,.53f,.88f,.79f) ||
            LINE(.12f,.79f,.88f,.79f) || LINE(.50f,.12f,.50f,.58f) ||
            LINE(.33f,.43f,.50f,.58f) || LINE(.67f,.43f,.50f,.58f);
    default:
        return false;
    }
}

#undef LINE
#undef BOX

static bool theme_icon_glyph(Icon icon, float x, float y)
{
    /* These proportions match ThemeIcon in the shared Android and Windows UI. */
    const float half_stroke = 0.035f;
    if (icon == ICON_CLOUD) {
        return icon_circle(x, y, 0.35f, 0.58f, 0.28f) ||
               icon_circle(x, y, 0.55f, 0.42f, 0.22f) ||
               icon_circle(x, y, 0.72f, 0.58f, 0.20f) ||
               icon_round_rect(x, y, 0.22f, 0.52f, 0.84f, 0.80f, 0.14f);
    }
    if (icon == ICON_LAN) {
        float dx = x - 0.50f, dy = y - 0.64f;
        float distance = sqrtf(dx * dx + dy * dy);
        if (distance <= 0.075f) return true;
        if (dy >= 0.0f || fabsf(dx) > -dy * 3.73205f) return false;
        for (int i = 0; i < 3; ++i)
            if (fabsf(distance - 0.42f * (1.0f - i * 0.27f)) <= half_stroke) return true;
        return false;
    }

    if (icon != ICON_GEAR) return action_glyph(icon,x,y);

    float dx = x - 0.50f, dy = y - 0.50f;
    float distance = sqrtf(dx * dx + dy * dy);
    if (fabsf(distance - 0.14f) <= half_stroke || fabsf(distance - 0.30f) <= half_stroke) return true;
    if (distance < 0.24f || distance > 0.46f) return false;
    static const float directions[][2] = {
        {1, 0}, {0.866025f, 0.5f}, {0.5f, 0.866025f}, {0, 1},
        {-0.5f, 0.866025f}, {-0.866025f, 0.5f}, {-1, 0}, {-0.866025f, -0.5f},
        {-0.5f, -0.866025f}, {0, -1}, {0.5f, -0.866025f}, {0.866025f, -0.5f}
    };
    for (size_t i = 0; i < sizeof(directions) / sizeof(directions[0]); ++i) {
        float ux = directions[i][0], uy = directions[i][1];
        float projection = fmaxf(0.30f, fminf(0.40f, dx * ux + dy * uy));
        if (icon_circle(dx, dy, ux * projection, uy * projection, half_stroke * 1.7f)) return true;
    }
    return false;
}

static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)
{
    uint32_t result = 255;
    for (unsigned shift = 8; shift <= 24; shift += 8) {
        unsigned a = (from >> shift) & 255, b = (to >> shift) & 255;
        result |= ((a * (255 - amount) + b * amount + 127) / 255) << shift;
    }
    return result;
}

static uint32_t theme_fill(uint32_t original,uint32_t hue)
{
    return dark_mode?icon_mix(cream,hue,30):original;
}
static uint32_t theme_warning(void){return dark_mode?0xF3BC83FF:0x895105FF;}
static uint32_t theme_error(void){return dark_mode?0xFFACA6FF:0xA12E29FF;}
/* Semantic status uses readable content over a subtle red-tinted surface.
   Keep the same contour/selection shape in every material. */
static uint32_t error_surface(uint32_t base,bool focused)
{
    return icon_mix(base,theme_error(),focused?44:28);
}
static void semantic_status_card(Rect r,bool error,bool focused,uint32_t normal)
{
    card(r,error?(focused?theme_error():icon_mix(border,theme_error(),105)):(focused?accent:border),
        error?error_surface(normal,focused):normal);
}

typedef struct { uint16_t x,y,width; uint8_t shade; } VisualRun;
#include "theme_art.inc"

typedef struct { const VisualRun *runs; size_t count; } ThemeMask;
#define MASK(name) ((ThemeMask){name,sizeof(name)/sizeof((name)[0])})

static void paint_theme_mask(ThemeMask mask,int x,int y,uint32_t fill,uint32_t tint,bool subtle)
{
    const unsigned illustration[]={0,24,48,80,112,160,208,255};
    const unsigned pattern[]={0,10,18,26,34,44,56,68};
    const unsigned *shades=subtle ? pattern : illustration;
    uint32_t colors[8];
    for (size_t i=1;i<8;++i) colors[i]=icon_mix(fill,tint,shades[i]);
    for (size_t i=0;i<mask.count;++i) {
        const VisualRun *run=&mask.runs[i];
        horizontal(x+run->x,y+run->y,run->width,colors[run->shade]);
    }
}

/* Built-in wallpapers are opaque, static, and independent from palette/material.
   Original retains the exact historic gradient and ornament for existing users.
   Context-keyed caching keeps normal screen/scroll/video draws unchanged. */
static void build_wallpaper(uint32_t *dst,int w,int h,const Palette *p,unsigned material,unsigned id,bool wizard)
{
    if(id!=WALLPAPER_ORIGINAL){wallpaper_raster(dst,w,h,id,p,(p->base>>24)<128);return;}
    if(material!=MATERIAL_AERO||wizard){
        for(int i=0;i<w*h;i++)dst[i]=p->base;
        return;
    }
    bool dark=(p->base>>24)<128;
    const uint32_t sky=icon_mix(p->base,0xFFFFFFFF,dark?10:112);
    const uint32_t ground=icon_mix(p->base,p->primary,dark?9:12);
    for(int y=0;y<h;y++){
        uint32_t color=icon_mix(sky,ground,(unsigned)y*255/(h-1));
        for(int x=0;x<w;x++)dst[y*w+x]=color;
    }
    static const unsigned shades[]={0,10,18,26,34,44,56,68};
    uint32_t colors[8];
    for(unsigned i=0;i<8;i++)colors[i]=icon_mix(p->base,p->primary,shades[i]);
    for(size_t i=0;i<sizeof(pattern_app)/sizeof(pattern_app[0]);++i){
        const VisualRun *run=&pattern_app[i];
        int y=run->y*h/HEIGHT,x=run->x*w/WIDTH,right=(run->x+run->width)*w/WIDTH;
        if(y<0||y>=h)continue;if(right>w)right=w;
        for(;x<right;x++)dst[y*w+x]=colors[run->shade];
    }
}
static void wallpaper_blit(Rect r,const uint32_t *src){
    int left=r.x>sc_clip.x?r.x:sc_clip.x,top=r.y>sc_clip.y?r.y:sc_clip.y;
    int right=r.x+r.w<sc_clip.x+sc_clip.w?r.x+r.w:sc_clip.x+sc_clip.w;
    int bottom=r.y+r.h<sc_clip.y+sc_clip.h?r.y+r.h:sc_clip.y+sc_clip.h;
    if(left<0)left=0;if(top<0)top=0;if(right>WIDTH)right=WIDTH;if(bottom>HEIGHT)bottom=HEIGHT;
    if(left>=right||top>=bottom)return;
    for(int y=top;y<bottom;y++){
        const uint32_t *row=src+(y-r.y)*r.w+left-r.x;
        if(!capture)memcpy(canvas+y*WIDTH+left,row,(right-left)*sizeof(*row));
        else {
            uint8_t *pixel=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+left*3;
            for(int x=left;x<right;x++){uint32_t c=*row++;*pixel++=c>>8;*pixel++=c>>16;*pixel++=c>>24;}
        }
    }
}
static void draw_app_wallpaper(const Palette *p,unsigned material,unsigned id,bool wizard)
{
    static uint32_t *wall;
    static const Palette *last;
    static unsigned last_style,last_id;
    static bool last_wizard,attempted;
    if(!attempted){wall=malloc(sizeof(canvas));attempted=true;}
    if(!wall){
        /* Keep a legible fallback if memory is scarce, avoid frame-by-frame allocation. */
        for(int y=0;y<HEIGHT;y++)horizontal(0,y,WIDTH,p->base);
        return;
    }
    if(last!=p||last_style!=material||last_id!=id||last_wizard!=wizard){
        build_wallpaper(wall,WIDTH,HEIGHT,p,material,id,wizard);
        last=p;last_style=material;last_id=id;last_wizard=wizard;
    }
    wallpaper_blit((Rect){0,0,WIDTH,HEIGHT},wall);
}
enum { WALL_THUMB_W=152,WALL_THUMB_H=80 };
static void draw_wallpaper_sample(Rect r,const Palette *p,unsigned material,unsigned id)
{
    static uint32_t *preview[WALLPAPER_COUNT];static const Palette *last;
    static unsigned last_style;static bool valid[WALLPAPER_COUNT],attempted[WALLPAPER_COUNT];
    if(id>=WALLPAPER_COUNT)return;
    if(last!=p||last_style!=material){last=p;last_style=material;memset(valid,0,sizeof valid);}
    if(!attempted[id]){preview[id]=malloc(WALL_THUMB_W*WALL_THUMB_H*sizeof(uint32_t));attempted[id]=true;}
    if(!preview[id]){pill(r,4,p->base);return;}
    if(!valid[id]){build_wallpaper(preview[id],WALL_THUMB_W,WALL_THUMB_H,p,material,id,false);valid[id]=true;}
    wallpaper_blit((Rect){r.x,r.y,WALL_THUMB_W,WALL_THUMB_H},preview[id]);
}

static void container_pattern(ThemeMask mask,Rect rect,uint32_t fill)
{
    if (rect.w>=255 && rect.h>=120)
        paint_theme_mask(mask,rect.x+rect.w-186,rect.y+rect.h-118,fill,accent,true);
}

static void empty_panel(Rect rect,ThemeMask pattern,ThemeMask picture,const char *title,const char *description)
{
    card(rect,border,cream);
    container_pattern(pattern,rect,cream);
    paint_theme_mask(picture,rect.x+6,rect.y+(rect.h-108)/2,cream,accent,false);
    int middle=rect.y+rect.h/2;
    label(rect.x+177,middle-23,rect.w-190,3,ink,title);
    if (description && *description) label(rect.x+177,middle+9,rect.w-190,2,muted,description);
}

static void draw_solid_icon(int x, int y, int scale, Icon icon, uint32_t tone)
{
    enum { MAX_SIZE = 56, SAMPLES = 4 };
    static uint8_t masks[ICON_COUNT][6][MAX_SIZE*MAX_SIZE];
    static bool ready[ICON_COUNT][6];
    if ((unsigned)icon>=ICON_COUNT || scale<2 || scale>7)return;
    int size = scale*8;
    uint8_t *mask = masks[icon][scale-2];
    if (!ready[icon][scale-2]) {
        for (int row = 0; row < size; ++row)
            for (int col = 0; col < size; ++col) {
                unsigned count = 0;
                for (unsigned sy = 0; sy < SAMPLES; ++sy)
                    for (unsigned sx = 0; sx < SAMPLES; ++sx)
                        count += theme_icon_glyph(icon,(col+(sx+.5f)/SAMPLES)/size,
                                                     (row+(sy+.5f)/SAMPLES)/size);
                mask[row*size+col] = count*255/(SAMPLES*SAMPLES);
            }
        ready[icon][scale-2] = true;
    }
    int y0=sc_clip.y-y,y1=sc_clip.y+sc_clip.h-y,x0=sc_clip.x-x,x1=sc_clip.x+sc_clip.w-x;
    if(y0<0)y0=0;if(x0<0)x0=0;if(y1>size)y1=size;if(x1>size)x1=size;
    for (int row = y0; row < y1; ++row)
        for (int col = x0; col < x1; ++col) {
            int px = x+col, py = y+row;
            unsigned alpha = mask[row*size+col];
            if (!alpha || px < 0 || py < 0 || px >= WIDTH || py >= HEIGHT) continue;
            uint32_t color = tone;
            if (alpha < 255) {
                uint32_t under = canvas[py*WIDTH+px];
                if (capture) {
                    const uint8_t *p = capture+(HEIGHT-1-py)*CAPTURE_STRIDE+px*3;
                    under = (uint32_t)p[2]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[0]<<8;
                }
                color = icon_mix(under,tone,alpha);
            }
            horizontal(px,py,1,color);
        }
}

static void action_icon(int x, int y, int scale, Icon icon, uint32_t tone)
{
    if (icon != ICON_NONE) draw_solid_icon(x,y,scale,icon,tone);
}

static void device_icon(int x, int y, const char *type, uint32_t color, uint32_t fill)
{
    (void)fill;
    Icon icon = ICON_NETWORK;
    if (strstr(type,"tablet") || !strncmp(type,"ipad",4)) icon = ICON_TABLET;
    else if (!strncmp(type,"android",7) || !strncmp(type,"ios",3)) icon = ICON_PHONE;
    else if (!strncmp(type,"wiiu",4)) icon = ICON_WIIU_CONSOLE;
    else if (!strncmp(type,"windows",7) || !strncmp(type,"linux",5) || !strncmp(type,"mac",3))
        icon = ICON_DESKTOP;
    action_icon(x+5,y,3,icon,color);
}

static Icon shortcut_icon(const char *text)
{
    if(!strcmp(text,cc_text(CC_TX_ALL_ACCOUNT_SAVES_3950)))return ICON_ACCOUNT_PACK;
    if(!strcmp(text,cc_text(CC_TX_ALL_ACCOUNTS_ONLY_3951)))return ICON_ACCOUNTS;
    if (strstr(text,"Sound") || strstr(text,"Vibration"))return ICON_SPEAKER;
    if (strstr(text,"Browse files") || strstr(text,"Folder"))return ICON_FOLDER;
    if (strstr(text,"Analyze") || strstr(text,"Search") || strstr(text,"Refresh") || strstr(text,"Find devices"))return ICON_SEARCH;
    if (strstr(text,"Hide") && strstr(text,"IP"))return ICON_EYE_OFF;
    if (strstr(text,"Show") && strstr(text,"IP"))return ICON_EYE;
    if (strstr(text,"Settings"))return ICON_GEAR;
    if (strstr(text,"Gallery") || strstr(text,"Screenshots"))return ICON_PHOTO;
    if (strstr(text,"Drive") || strstr(text,"Link") || strstr(text,"Upload"))return ICON_CLOUD;
    if (strstr(text,"Save") || strstr(text,"Backup"))return ICON_SAVE;
    if (strstr(text,"Send"))return ICON_SEND;
    if (strstr(text,"Copy") || strstr(text,"Export") || strstr(text,"Clone"))return ICON_COPY;
    if (strstr(text,"Delete") || strstr(text,"Trash") || strstr(text,"Remove"))return ICON_TRASH;
    if (strstr(text,"Connection") || strstr(text,"LAN"))return ICON_LAN;
    if (strstr(text,"Back") || strstr(text,"Close") || strstr(text,"Previous"))return ICON_BACK;
    if (strstr(text,"Home"))return ICON_HOME;
    if (strstr(text,"Details"))return ICON_INFO;
    if (strstr(text,"Stop") || strstr(text,"Cancel"))return ICON_STOP;
    if (strstr(text,"Start") || strstr(text,"Open"))return ICON_PLAY;
    if (strstr(text,"Confirm") || strstr(text,"Mark") || strstr(text,"Choose"))return ICON_CHECK;

    if (strstr(text,"Sonido") || strstr(text,"Vibración"))return ICON_SPEAKER;
    if (strstr(text,"Explorar archivos") || !strcmp(text,"R  Archivos"))return ICON_FOLDER;
    if (strstr(text,"Analizar") || strstr(text,"Analizando"))return ICON_SEARCH;
    if (strstr(text,"Ocultar") && strstr(text,"IP"))return ICON_EYE_OFF;
    if (strstr(text,"Mostrar") && strstr(text,"IP"))return ICON_EYE;
    if (strstr(text, "Ajustes")) return ICON_GEAR;
    if (strstr(text,"Actualizaciones") || strstr(text,"Reintentar búsqueda"))return ICON_UPDATE;
    if (strstr(text, "Buscar") || strstr(text, "Actualizar")) return ICON_SEARCH;
    if (strstr(text, "Galería") || strstr(text, "Capturas")) return ICON_PHOTO;
    if (strstr(text, "Drive") || strstr(text, "Vincular") || strstr(text,"Subir")) return ICON_CLOUD;
    if (strstr(text, "Guardados") || strstr(text, "Respaldo")) return ICON_SAVE;
    if (strstr(text, "Enviar")) return ICON_SEND;
    if (strstr(text, "Copiar") || strstr(text, "Exportar") || strstr(text, "Clonar")) return ICON_COPY;
    if (strstr(text, "Eliminar") || strstr(text, "Papelera") || strstr(text, "Quitar")) return ICON_TRASH;
    if (strstr(text, "Conex") || strstr(text, "LAN")) return ICON_LAN;
    if (strstr(text, "Volver") || strstr(text, "Cerrar") || strstr(text, "anterior")) return ICON_BACK;
    if (strstr(text, "Inicio")) return ICON_HOME;
    if (strstr(text, "Info") || strstr(text, "detalle")) return ICON_INFO;
    if (strstr(text, "Apagar") || strstr(text, "Cancelar")) return ICON_STOP;
    if (strstr(text, "Iniciar") || strstr(text, "Abrir")) return ICON_PLAY;
    if (strstr(text, "Confirmar") || strstr(text, "Marcar") || strstr(text, "Elegir")) return ICON_CHECK;
    return ICON_NONE;
}

static void glossy_button_fill(Rect rect,uint32_t edge,uint32_t fill,uint32_t shine)
{
    material_control(rect,edge,fill,shine,solid_style,dark_mode,edge==accent);
}
static void glossy_button_state(Rect rect, bool focused)
{
    glossy_button_fill(rect,focused?accent:border,focused?icon_mix(beige,accent,60):beige,focused?beige:cream);
}

typedef struct { uint32_t surface, outline, legend; } PadColors;

static PadButton pad_button(const char *text, size_t length)
{
    static const struct { const char *name; PadButton button; } names[] = {
        {"A",PAD_A},{"B",PAD_B},{"X",PAD_X},{"Y",PAD_Y},{"L",PAD_L},{"R",PAD_R},
        {"ZL",PAD_ZL},{"ZR",PAD_ZR},{"L3",PAD_L3},{"R3",PAD_R3},{"HOME",PAD_HOME},{"Stylus",PAD_STYLUS},
        {"+",PAD_PLUS},{"-",PAD_MINUS},{"−",PAD_MINUS},{"←",PAD_LEFT},{"→",PAD_RIGHT},
        {"↑",PAD_UP},{"↓",PAD_DOWN}
    };
    for (size_t i=0;i<sizeof(names)/sizeof(names[0]);++i)
        if (strlen(names[i].name)==length && !memcmp(names[i].name,text,length)) return names[i].button;
    return PAD_NONE;
}

static int pad_width(PadButton button)
{
    if (button==PAD_ZL || button==PAD_ZR) return 34;
    if (button==PAD_L || button==PAD_R || button==PAD_L3 || button==PAD_R3 || button==PAD_STYLUS) return 28;
    return 22;
}

static PadColors pad_colors(bool focused)
{
    return focused ? (PadColors){accent,ink,cream} : (PadColors){cream,accent,ink};
}

#include "control_symbols.h"
static void draw_pad_symbol(int cx,int cy,ControlSymbol symbol,PadColors colors)
{
    if(symbol<CONTROL_CROSS||symbol>CONTROL_SHARE)return;
    static uint8_t masks[CONTROL_SHARE+1][CC_PAD_SYMBOL_SIDE*CC_PAD_SYMBOL_SIDE];
    static bool ready[CONTROL_SHARE+1];
    uint8_t *mask=masks[symbol];
    if(!ready[symbol]){
        for(unsigned y=0;y<CC_PAD_SYMBOL_SIDE;y++)for(unsigned x=0;x<CC_PAD_SYMBOL_SIDE;x++)
            mask[y*CC_PAD_SYMBOL_SIDE+x]=cc_pad_symbol_alpha(symbol,x,y);
        ready[symbol]=true;
    }
    for(int y=0;y<CC_PAD_SYMBOL_SIDE;y++)for(int x=0;x<CC_PAD_SYMBOL_SIDE;x++){
        unsigned a=mask[y*CC_PAD_SYMBOL_SIDE+x];
        if(a)hud_pixel(cx-CC_PAD_SYMBOL_SIDE/2+x,cy-CC_PAD_SYMBOL_SIDE/2+y,colors.legend,a);
    }
}
/* Use the existing high-DPI font, reducing alpha with area coverage once.
 * This retains the selected button labels and colors at the 22px logical
 * UI size, without loading a platform logo/font or stretching a 5x7 bitmap. */
static bool draw_pad_legend(int cx,int cy,int maxw,int maxh,uint32_t tone,const char *text)
{
    if(!clock_font||!*text||strlen(text)>3||maxw<=0||maxh<=0)return false;
    typedef struct {TTF_Font *font;char text[4];unsigned mw,mh,w,h;uint8_t alpha[CC_PAD_TEXT_W*CC_PAD_TEXT_H];} Legend;
    static Legend cache[32];static unsigned next;
    if(maxw>CC_PAD_TEXT_W)maxw=CC_PAD_TEXT_W;if(maxh>CC_PAD_TEXT_H)maxh=CC_PAD_TEXT_H;
    Legend *entry=NULL;
    for(unsigned i=0;i<32;i++)if(cache[i].font==clock_font&&cache[i].mw==(unsigned)maxw&&cache[i].mh==(unsigned)maxh&&!strcmp(cache[i].text,text)){entry=&cache[i];break;}
    if(!entry){
        SDL_Surface *raw=TTF_RenderUTF8_Blended(clock_font,text,(SDL_Color){255,255,255,255});
        if(!raw)return false;
        SDL_Surface *surface=SDL_ConvertSurfaceFormat(raw,SDL_PIXELFORMAT_RGBA8888,0);SDL_FreeSurface(raw);
        if(!surface)return false;
        int x0=surface->w,y0=surface->h,x1=-1,y1=-1;
        for(int y=0;y<surface->h;y++){
            const uint32_t *row=(const uint32_t*)((const uint8_t*)surface->pixels+y*surface->pitch);
            for(int x=0;x<surface->w;x++)if(row[x]&255u){if(x<x0)x0=x;if(x>x1)x1=x;if(y<y0)y0=y;if(y>y1)y1=y;}
        }
        unsigned sw=x1>=x0?(unsigned)(x1-x0+1):0,sh=y1>=y0?(unsigned)(y1-y0+1):0;
        uint8_t src[160*96];
        if(!sw||!sh||sw>160||sh>96){SDL_FreeSurface(surface);return false;}
        for(unsigned y=0;y<sh;y++){
            const uint32_t *row=(const uint32_t*)((const uint8_t*)surface->pixels+(y+y0)*surface->pitch);
            for(unsigned x=0;x<sw;x++)src[y*sw+x]=(uint8_t)(row[x+x0]&255u);
        }
        SDL_FreeSurface(surface);
        unsigned dw=sw,dh=sh;
        if(dh>(unsigned)maxh){dw=(dw*(unsigned)maxh+dh/2)/dh;dh=(unsigned)maxh;}
        if(dw>(unsigned)maxw){dh=(dh*(unsigned)maxw+dw/2)/dw;dw=(unsigned)maxw;}
        if(!dw)dw=1;if(!dh)dh=1;
        entry=&cache[next++%32];entry->font=clock_font;entry->mw=maxw;entry->mh=maxh;entry->w=dw;entry->h=dh;
        snprintf(entry->text,sizeof(entry->text),"%s",text);
        for(unsigned y=0;y<dh;y++)for(unsigned x=0;x<dw;x++)
            entry->alpha[y*dw+x]=cc_pad_alpha_area(src,sw,sh,sw,dw,dh,x,y);
    }
    const int x0=cx-(int)entry->w/2,y0=cy-(int)entry->h/2;
    for(unsigned y=0;y<entry->h;y++)for(unsigned x=0;x<entry->w;x++)
        hud_pixel(x0+(int)x,y0+(int)y,tone,entry->alpha[y*entry->w+x]);
    return true;
}

/* Direction keys share this renderer regardless of the page that asks for
 * a hint. A bounded two-entry cache per style/direction keeps the 4x edge
 * sampling out of repeated scene refreshes. */
static void draw_dpad_rows(int x,int y,PadButton direction,PadColors colors,ControllerStyle style,unsigned first,unsigned last)
{
    typedef struct { uint32_t surface,outline,legend,pixels[DPAD_SIDE*DPAD_SIDE];bool ready; } Mark;
    static Mark cache[CONTROL_STYLE_COUNT][4][2];
    static unsigned toggle[CONTROL_STYLE_COUNT][4];
    if(direction<PAD_LEFT || direction>PAD_DOWN)return;
    if((unsigned)style>=CONTROL_STYLE_COUNT)style=CONTROL_WIIU;
    const unsigned dir=(unsigned)(direction-PAD_LEFT);
    Mark *entry=NULL;
    for(unsigned i=0;i<2;++i) {
        Mark *m=&cache[style][dir][i];
        if(m->ready && m->surface==colors.surface && m->outline==colors.outline && m->legend==colors.legend){
            entry=m;break;
        }
    }
    if(!entry) {
        entry=&cache[style][dir][toggle[style][dir]++&1u];
        const uint32_t tint=icon_mix(colors.outline,colors.legend,132);
        const uint32_t roles[DPAD_PART_COUNT]={
            0,colors.outline,colors.surface,icon_mix(colors.surface,colors.outline,104),tint,colors.surface
        };
        for(unsigned row=0;row<DPAD_SIDE;++row)for(unsigned col=0;col<DPAD_SIDE;++col)
            entry->pixels[row*DPAD_SIDE+col]=dpad_pixel(style,direction,col,row,roles);
        entry->surface=colors.surface;entry->outline=colors.outline;entry->legend=colors.legend;entry->ready=true;
    }
    for(unsigned row=first;row<last;++row)for(unsigned col=0;col<DPAD_SIDE;++col) {
        const uint32_t pixel=entry->pixels[row*DPAD_SIDE+col];
        if(pixel&255u)hud_pixel(x+(int)col,y+(int)row,pixel|255u,pixel&255u);
    }
}

static void draw_control_dpad(int x,int y,PadButton direction,PadColors colors,ControllerStyle style){
    draw_dpad_rows(x,y,direction,colors,style,0,DPAD_SIDE);
}
static void draw_pad_button_as(int x,int y,PadButton button,PadColors colors,ControllerStyle style)
{
    const int w=pad_width(button), h=22;
    const bool shoulder=button>=PAD_L && button<=PAD_ZR;
    if(button>=PAD_LEFT && button<=PAD_DOWN){draw_control_dpad(x,y,button,colors,style);return;}
    if (shoulder) {
        // Rounded trigger with an arched top and a flat lower edge.
        pill((Rect){x,y,w,h},10,colors.outline);
        pill((Rect){x+1,y+1,w-2,h-2},9,colors.surface);
        pill((Rect){x+4,y+h-5,w-8,2},1,icon_mix(colors.surface,colors.outline,115));
    } else {
        const int radius=(button<=PAD_Y || button==PAD_L3 || button==PAD_R3) ?
            (style==CONTROL_PS4?8:h/2):6;
        pill((Rect){x,y,w,h},radius,colors.outline);
        pill((Rect){x+1,y+1,w-2,h-2},radius-1,colors.surface);
    }

    colors.legend=input_face_tone(style,button,colors.surface,colors.legend);
    const ControlSymbol symbol=input_symbol(style,button);
    if(symbol!=CONTROL_TEXT) {
        draw_pad_symbol(x+w/2,y+h/2,symbol,colors);
    } else if (button==PAD_HOME) {
        action_icon(x+3,y+3,2,ICON_HOME,colors.legend);
    } else if (button==PAD_STYLUS) {
        action_icon(x+2,y-1,3,ICON_STYLUS,colors.legend);
    } else if (button==PAD_B && style==CONTROL_WIIU) {
        action_icon(x+(w-16)/2,y+3,2,ICON_PAD_B,colors.legend);
    } else if (button==PAD_PLUS || button==PAD_MINUS) {
        horizontal(x+6,y+10,10,colors.legend);
        horizontal(x+6,y+11,10,colors.legend);
        if (button==PAD_PLUS)
            for (int row=y+6;row<y+16;++row) horizontal(x+10,row,2,colors.legend);
    } else {
        const char *legend=input_legend(style,button);
        if(!draw_pad_legend(x+w/2,y+h/2,w-6,h-9,colors.legend,legend)){
            int width=(int)strlen(legend)*12-2;
            if (body_font) TTF_SizeUTF8(body_font,legend,&width,NULL);
            label(x+(w-width)/2,y+4,width+1,2,colors.legend,legend);
        }
    }
}

static bool render_wiimote;

static bool visible_pad_button(PadButton button)
{
    return !render_wiimote || input_remote_has_button(button);
}
static void draw_wiimote_dpad(int x,int y,PadButton direction,PadColors colors)
{
    /* The plain Wii Remote uses the same native cross as the Wii U. */
    draw_control_dpad(x,y,direction,colors,CONTROL_WIIU);
}
static void draw_touch_chevron(int x,int y,bool forward,uint32_t color)
{
    /* A navigation action, not a fake L/R button or a controller legend. */
    const int sign=forward?1:-1;
    for(int i=-5;i<=5;++i)
        horizontal(x+sign*(5-abs(i))-1,y+i,3,color);
}
static void draw_pad_button(int x,int y,PadButton button,PadColors colors)
{
    if(!render_wiimote) {
        draw_pad_button_as(x,y,button,colors,control_prefs.style);
        return;
    }
    if(!visible_pad_button(button))return;
    if(button==PAD_X || button==PAD_Y) {
        const char *legend=button==PAD_X?"1":"2";
        pill((Rect){x,y,22,22},11,colors.outline);
        pill((Rect){x+1,y+1,20,20},10,colors.surface);
        if(!draw_pad_legend(x+11,y+11,14,13,colors.legend,legend)){
            int w=9;
            if(body_font)TTF_SizeUTF8(body_font,legend,&w,NULL);
            label(x+(22-w)/2,y+4,w+2,2,colors.legend,legend);
        }
    } else if(button>=PAD_LEFT && button<=PAD_DOWN)draw_wiimote_dpad(x,y,button,colors);
    else draw_pad_button_as(x,y,button,colors,CONTROL_WIIU);
}

static size_t shortcut_buttons(const char *text,PadButton buttons[2],const char **description,char *join)
{
    const char *end=strstr(text,"  ");
    if (!end) {
        const char *space=strchr(text,' ');
        end=space && pad_button(text,(size_t)(space-text))?space:text+strlen(text);
    }
    *description=end;
    while (**description==' ') ++*description;
    *join=0;
    const char *separator=strstr(text," + ");
    if (!separator || separator>=end) {
        separator=strstr(text," / ");
        if (separator && separator<end) *join='/';
    } else *join='+';

    size_t skip=3;
    if (!*join) {
        separator=memchr(text,'+',(size_t)(end-text));
        if (separator && separator>text && separator+1<end) { *join='+'; skip=1; }
        else {
            separator=memchr(text,'/',(size_t)(end-text));
            if(separator && separator>text && separator+1<end){*join='/';skip=1;}
        }
    }
    if (*join) {
        buttons[0]=pad_button(text,(size_t)(separator-text));
        buttons[1]=pad_button(separator+skip,(size_t)(end-separator-skip));
        return buttons[0] && buttons[1] ? 2 : 0;
    }
    buttons[0]=pad_button(text,(size_t)(end-text));
    return buttons[0] ? 1 : 0;
}

static int draw_pad_hint_resolved(int x,int y,int width,const char *text,const char *translated,bool focused)
{
    PadButton buttons[2];
    const char *description;
    char join;
    size_t count=shortcut_buttons(text,buttons,&description,&join);
    const size_t original=count;const PadButton first=original?buttons[0]:PAD_NONE;
    if(translated!=text){
        PadButton translated_buttons[2];const char *translated_description;char translated_join;
        if(shortcut_buttons(translated,translated_buttons,&translated_description,&translated_join)==original)
            description=translated_description;
    }
    text=translated;
    if(render_wiimote)count=input_remote_shortcut(buttons,count,join);
    if(original && !count) {
        /* An unmapped action is still a normal clickable button. Its own
         * caption (and optional semantic icon from the caller) is sufficient;
         * do not add a pointing-finger badge or reserve space for one. */
        if(*description)label(x,y+4,width,2,ink,description);
        else if(first==PAD_L || first==PAD_R)draw_touch_chevron(x+width/2,y+11,first==PAD_R,ink);
        return 0;
    }
    int badge_width=count ? pad_width(buttons[0]) : 0;
    if (count==2) badge_width+=12+pad_width(buttons[1]);
    if (!count || badge_width>width) {
        label(x,y+4,width,2,ink,render_wiimote && original && *description?description:text);
        return 0;
    }
    if (!*description) x+=(width-badge_width)/2;
    PadColors colors=pad_colors(focused);
    draw_pad_button(x,y,buttons[0],colors);
    if (count==2) {
        int offset=pad_width(buttons[0]);
        if (join=='+') {
            horizontal(x+offset+4,y+10,5,colors.outline);
            for (int row=y+8;row<=y+12;++row) horizontal(x+offset+6,row,1,colors.outline);
        } else {
            for (int row=0;row<7;++row) horizontal(x+offset+8-row/2,y+7+row,1,colors.outline);
        }
        draw_pad_button(x+offset+12,y,buttons[1],colors);
    }
    int used=badge_width+7;
    if (*description && width>used) label(x+used,y+4,width-used,2,ink,description);
    return used;
}

static int draw_pad_hint(int x,int y,int width,const char *text,bool focused)
{
    return draw_pad_hint_resolved(x,y,width,text,text,focused);
}
static int draw_pad_hint_id(int x,int y,int width,CcTextId id,bool focused)
{
    return draw_pad_hint_resolved(x,y,width,cc_source(id),cc_text(id),focused);
}

/* A single fixed cross. Both arrowheads stay visible with reduced motion. */
static void draw_vertical_pad(int x,int y){
    ControllerStyle style=render_wiimote?CONTROL_WIIU:control_prefs.style;
    if((unsigned)style>=CONTROL_STYLE_COUNT)style=CONTROL_WIIU;
    PadColors up=pad_colors(false),down=up;
    if(!(notch_options&NOTCH_REDUCE_MOTION) && !add_motion((Rect){x,y,DPAD_SIDE,DPAD_SIDE},accent,MOTION_VERTICAL_PAD) && !capture){
        const unsigned t=(unsigned)OSTicksToMilliseconds(OSGetSystemTime());
        settings_axis_painted=t/180u;settings_axis_software=true;
        up.legend=icon_mix(up.legend,accent,cc_axis_glow(t,0));
        down.legend=icon_mix(down.legend,accent,cc_axis_glow(t,1));
    }
    draw_dpad_rows(x,y,PAD_UP,up,style,0,DPAD_SIDE/2);
    draw_dpad_rows(x,y,PAD_DOWN,down,style,DPAD_SIDE/2,DPAD_SIDE);
}
static void draw_direction_caption(int x,int y,int width,PadButton direction,PadButton second,const char *caption,uint32_t color)
{
    if(direction==PAD_UP && second==PAD_DOWN){
        draw_vertical_pad(x,y-4);
        if(width>DPAD_SIDE+6)fit_label(x+DPAD_SIDE+6,y,width-DPAD_SIDE-6,1,color,caption);
        return;
    }
    draw_pad_button(x,y-4,direction,pad_colors(false));
    int used=pad_width(direction)+5;
    if(second!=PAD_NONE){draw_pad_button(x+used,y-4,second,pad_colors(false));used+=pad_width(second)+5;}
    if(width>used)fit_label(x+used,y,width-used,1,color,caption);
}
static void shortcut_state_tinted(Rect rect,const char *text,const char *translated,bool focused,uint32_t tint)
{
    if(text[0]=='B' && text[1]==' ' && (strstr(text,"Volver") || strstr(text,"Cerrar") || strstr(text,"Back") || strstr(text,"Close"))) {
        Rect r={rect.x,rect.y,rect.w<70?rect.w:70,rect.h};
        glossy_button_state(r,focused);
        const unsigned clip=material_content_begin(r,solid_style,true,focused,0);
        action_icon(r.x+8,r.y+(r.h-16)/2,2,ICON_BACK,accent);
        draw_pad_button(r.x+35,r.y+(r.h-22)/2,PAD_B,pad_colors(focused));
        material_content_end(clip);
        return;
    }
    if(tint)glossy_button_fill(rect,focused?tint:icon_mix(border,tint,125),
        icon_mix(beige,tint,focused?79:47),icon_mix(cream,tint,29));
    else glossy_button_state(rect,focused);
    const unsigned clip=material_content_begin(rect,solid_style,true,focused,0);
    Icon icon=shortcut_icon(text);
    PadButton buttons[2];
    const char *description;
    char join;
    size_t count=shortcut_buttons(text,buttons,&description,&join);
    if (rect.w<85 || (count==2 && rect.w<205) ||
        (count && (buttons[0]==PAD_L || buttons[0]==PAD_R) && rect.w<=137)) icon=ICON_NONE;
    int icon_size=rect.h>=32 ? 24 : 16;
    if (icon) action_icon(rect.x+9,rect.y+(rect.h-icon_size)/2,icon_size/8,icon,accent);
    int pad=icon ? icon_size+14 : 10;
    if (!count) label(rect.x+pad,rect.y+(rect.h-14)/2,rect.w-pad-8,2,ink,translated);
    else draw_pad_hint_resolved(rect.x+pad,rect.y+(rect.h-22)/2,rect.w-pad-8,text,translated,focused);
    material_content_end(clip);
}
static void shortcut_state_resolved(Rect rect,const char *text,const char *translated,bool focused)
{
    shortcut_state_tinted(rect,text,translated,focused,0);
}

static void shortcut_state(Rect rect,const char *text,bool focused)
{
    shortcut_state_resolved(rect,text,text,focused);
}
static void shortcut_state_id(Rect rect,CcTextId id,bool focused)
{
    shortcut_state_resolved(rect,cc_source(id),cc_text(id),focused);
}

static void shortcut(Rect rect, const char *text)
{
    shortcut_state(rect,text,false);
}
static void shortcut_id(Rect rect,CcTextId id)
{
    shortcut_state_id(rect,id,false);
}

/* A physical d-pad hint centered in the full existing touch rectangle.
 * Unlike text shortcuts, the 38–43 px controls cannot clip a 22 px badge
 * by reserving extra left/right text margins. */
static void direction_button(Rect rect,bool forward)
{
    glossy_button_state(rect,false);
    const unsigned clip=material_content_begin(rect,solid_style,true,false,0);
    const PadButton key=forward?PAD_RIGHT:PAD_LEFT;
    draw_pad_button(rect.x+(rect.w-pad_width(key))/2,rect.y+(rect.h-22)/2,key,pad_colors(false));
    material_content_end(clip);
}

/* The outer arrows of the game context are actually shoulder actions;
 * keep their physical mapping honest, including a semantic touch chevron
 * when the plain Wii Remote has no corresponding L/R button. */
static void save_game_shoulder(Rect rect,bool forward,bool enabled)
{
    card(rect,border,enabled?beige:cream);
    const unsigned clip=material_content_begin(rect,solid_style,false,false,0);
    const PadButton key=forward?PAD_R:PAD_L;
    if(visible_pad_button(key))
        draw_pad_button(rect.x+(rect.w-pad_width(key))/2,rect.y+(rect.h-22)/2,key,
                        pad_colors(false));
    else draw_touch_chevron(rect.x+rect.w/2,rect.y+rect.h/2,forward,enabled?ink:muted);
    material_content_end(clip);
}

static void small_picture(int x, int y, int size, const uint32_t *pixels, Icon fallback)
{
    if (!pixels) {
        action_icon(x + (size - 16) / 2, y + (size - 16) / 2, 2, fallback, accent);
        return;
    }
    for (int row = 0; row < size; ++row)
        for (int col = 0; col < size; ++col) {
            uint32_t color = pixels[(row * SAVE_ICON / size) * SAVE_ICON + col * SAVE_ICON / size];
            if ((color & 255) >= 80) horizontal(x + col, y + row, 1, color | 255);
        }
}

static bool resident_cover_blit(int x,int y,int side,const uint32_t *src,bool opaque)
{
    if(!src || capture)return false;
    int left=sc_clip.x>x?sc_clip.x:x,top=sc_clip.y>y?sc_clip.y:y;
    int right=x+side,bottom=y+side;
    if(right>sc_clip.x+sc_clip.w)right=sc_clip.x+sc_clip.w;
    if(bottom>sc_clip.y+sc_clip.h)bottom=sc_clip.y+sc_clip.h;
    if(left<0)left=0;if(top<0)top=0;if(right>WIDTH)right=WIDTH;if(bottom>HEIGHT)bottom=HEIGHT;
    if(left>=right || top>=bottom)return true;
    for(int row=top;row<bottom;++row){
        int lo=left,hi=right;
        if(content_clip.count&&!cc_content_span(&content_clip,row,&lo,&hi))continue;
        uint32_t *dst=canvas+(size_t)row*WIDTH+lo;
        const uint32_t *p=src+(size_t)(row-y)*side+lo-x;
        if(opaque)memcpy(dst,p,(size_t)(hi-lo)*sizeof(uint32_t));
        else for(int col=0;col<hi-lo;++col)if(p[col]&255)dst[col]=p[col];
    }
    return true;
}

static void save_icon(int x, int y, const SaveItem *item, bool profile, uint32_t fill)
{
    enum { LARGE_ICON = SAVE_ICON };
    if (!item->has_icon) {
        pill((Rect){x, y, LARGE_ICON, LARGE_ICON}, 12, beige);
        if (profile) {
            pill((Rect){x + 37, y + 24, 22, 22}, 11, accent);
            pill((Rect){x + 28, y + 52, 40, 23}, 9, accent);
        } else {
            device_icon(x + 31, y + 36, "wiiu_app", accent, beige);
        }
        return;
    }
    if(!profile && item->cover_opaque && resident_cover_blit(x,y,LARGE_ICON,item->pixels,true))return;
    pill((Rect){x, y, LARGE_ICON, LARGE_ICON}, 9, fill);
    for (int row = 0; row < LARGE_ICON; ++row) {
        for (int col = 0; col < LARGE_ICON; ++col) {
            uint32_t color = item->pixels[row * LARGE_ICON + col];
            unsigned a = color & 255;
            if (!a) continue;
            if (a != 255) {
                unsigned r = ((color >> 24) * a + (fill >> 24) * (255 - a)) / 255;
                unsigned g = ((color >> 16 & 255) * a + (fill >> 16 & 255) * (255 - a)) / 255;
                unsigned b = ((color >> 8 & 255) * a + (fill >> 8 & 255) * (255 - a)) / 255;
                color = (r << 24) | (g << 16) | (b << 8);
            }
            if (capture) horizontal(x + col, y + row, 1, color | 255);
            else if(sc_point(x+col,y+row))canvas[(y + row) * WIDTH + x + col] = color | 255;
        }
    }
}

static void draw_search(const UiView *view)
{
    const char *title = view->lan_ip_open ? cc_text(CC_TX_CONNECT_BY_IP_0295) : view->upload_prompt_step == 1 ? cc_text(CC_TX_SLOT_NAME_0705) :
        view->upload_prompt_step == 2 ? cc_text(CC_TX_GOOGLE_DRIVE_NOTE_0708) :
        view->drive_rename_open ? cc_text(CC_TX_RENAME_SLOT_0246) : cc_text(CC_TX_FIND_GAME_0233);
    label(36,85,782,3,ink,title);
    const char *query = view->lan_ip_open ? view->lan_ip : view->drive_rename_open ? view->rename : view->query;
    card((Rect){36,117,782,44},accent,theme_fill(0xD7EBE3FF,green));
    const char *hint = view->lan_ip_open ? cc_text(CC_TX_DEVICE_IPV4_ADDRESS_0370) : view->upload_prompt_step == 1 ? cc_text(CC_TX_LEAVE_BLANK_TO_GENERATE_A_NAME_1042) :
        view->upload_prompt_step == 2 ? cc_text(CC_TX_OPTIONAL_NOTE_0707) :
        view->drive_rename_open ? cc_text(CC_TX_ENTER_THE_SLOT_NAME_0430) : cc_text(CC_TX_ENTER_THE_GAME_NAME_0429);
    size_t length = strlen(query);
    const char *visible = query + (length > 60 ? length - 60 : 0);
    while (((unsigned char)*visible & 0xC0) == 0x80) ++visible;
    int text_width = 0;
    if (*visible && body_font) {
        while (TTF_SizeUTF8(body_font,visible,&text_width,NULL) == 0 && text_width > 728 && *visible) {
            do { ++visible; } while (((unsigned char)*visible & 0xC0) == 0x80);
        }
    } else text_width = (int)strlen(visible)*12;
    label(52,130,742,2,*query ? ink : muted,*query ? visible : cc_text(CC_TX_EMPTY));
    int cursor = 52 + (text_width > 728 ? 728 : text_width);
    pill((Rect){cursor,128,2,21},1,accent);
    if (!*query) label(61,130,734,2,muted,hint);
    if(view->lan_ip_open && view->notice && *view->notice)fit_label(42,167,763,1,muted,cc_tr(view->notice));
    for (size_t key = 0; key < UI_KEY_COUNT; ++key) {
        if (!key_visible(view,key)) continue;
        Rect rect = key_rect_for(view,key);
        bool selected = key == view->key_selected;
        if (key == UI_KEY_CLOSE) {
            shortcut_state_id(rect,CC_TX_CLOSE_KEYBOARD_0280,selected);
        } else if (key == UI_KEY_SHIFT) {
            glossy_button_state(rect,selected || view->shift_mode);
            uint32_t color = view->shift_mode ? (dark_mode?accent:0x674225FF) : ink;
            draw_pad_hint_id(rect.x+14,rect.y+12,38,CC_TX_Y_1235,selected);
            int x = rect.x + rect.w / 2 + 12, y = rect.y + 10;
            for (int row = 0; row < 13; ++row)
                horizontal(x-row,y+row,row*2+1,color);
            pill((Rect){x-5,y+12,11,11},2,color);
            if (view->shift_mode == 2)
                pill((Rect){rect.x+rect.w-16,rect.y+8,7,7},3,color);
        } else if (key >= UI_KEY_LAYER) {
            const char *actions[] = {view->numeric_keys ? cc_text(CC_TX_R3_ABC_1276) : cc_text(CC_TX_R3_123_1277),cc_text(CC_TX_EMPTY),
                                     cc_text(CC_TX_B_DELETE_0201),cc_text(CC_TX_X_SPACE_1109),
                                     view->upload_prompt_step == 1 ? cc_text(CC_TX_NEXT_0040) :
                                     view->upload_prompt_step == 2 ? cc_text(CC_TX_UPLOAD_0041) :
                                     view->drive_rename_open ? cc_text(CC_TX_SAVE_0039) : cc_text(CC_TX_SEARCH_0038)};
            const char *action=actions[key-UI_KEY_LAYER];
            if(view->lan_ip_open){
                if(key==UI_KEY_ERASE)action=cc_text(view->wiimote_control?CC_TX_IP_REMOTE_ERASE:CC_TX_Y_DELETE_1129);
                else if(key==UI_KEY_SUBMIT)action=cc_text(view->wiimote_control?CC_TX_IP_REMOTE_SEARCH:CC_TX_IP_PLUS_SEARCH);
                else if(key==UI_KEY_SPACE&&view->wiimote_control)action=cc_text(CC_TX_IP_SPACE);
            }
            shortcut_state(rect,action,selected);
        } else {
            char text[2] = {key_char(view,key),0};
            card(rect,selected ? accent : border,selected ? beige : cream);
            if (selected) focus_line(rect);
            int w=10;
            if(body_font && TTF_SizeUTF8(body_font,text,&w,NULL)==0 &&
               draw_font(body_font,rect.x+(rect.w-w)/2,rect.y,rect.w,rect.h,ink,text,false)){}
            else label(rect.x+(rect.w-10)/2,rect.y+(rect.h-14)/2,rect.w,2,ink,text);
        }
    }
    draw_pad_hint_id(241,420,216,CC_TX_A_PRESS_KEY_0079,false);
}

static void save_title(Rect rect, const char *name)
{
    char line[256];
    snprintf(line, sizeof(line), "%s", name);
    const int width = rect.w - 28;
    size_t split = 0;
    for (size_t i = 0; line[i]; ++i) {
        if (line[i] != ' ') continue;
        int pixels = 0;
        line[i] = 0;
        if (body_font) TTF_SizeUTF8(body_font, line, &pixels, NULL);
        else pixels = (int)i * 12;
        line[i] = ' ';
        if (pixels > width) break;
        split = i;
    }
    int pixels = 0;
    if (body_font) TTF_SizeUTF8(body_font, line, &pixels, NULL);
    else pixels = (int)strlen(line) * 12;
    if (split && pixels > width) {
        line[split] = 0;
        label(rect.x + 14, rect.y + 102, width, 2, ink, line);
        label(rect.x + 14, rect.y + 122, width, 2, ink, line + split + 1);
    } else {
        label(rect.x + 14, rect.y + 105, width, 2, ink, name);
    }
}

// A negative value denotes work without a measurable total. The renderer
// and the software fallback share the same segment geometry and timing.
static void progress_segment(int *x, int *width, unsigned ms)
{
    int span = *width / 4;
    if (span > 96) span = 96;
    unsigned phase = ms % 1800;
    if (phase > 900) phase = 1800 - phase;
    *x += (int)(phase * (unsigned)(*width - span) / 900);
    *width = span;
}

static void progress_bar(Rect track, int percent, uint32_t color)
{
    if (track.w <= 0 || track.h <= 0) return;
    pill(track,track.h/2,border);
    if (percent < 0) {
        if (add_motion(track,color,MOTION_BAR)) return;
        progress_segment(&track.x,&track.w,(unsigned)OSTicksToMilliseconds(OSGetSystemTime()));
    } else {
        if (!percent) return;
        if (percent > 100) percent = 100;
        track.w = (track.w * percent + 99) / 100;
    }
    int radius = (track.w < track.h ? track.w : track.h)/2;
    pill(track,radius,color);
}

static void activity_line(int x, int y, int width)
{
    progress_bar((Rect){x,y,width,6},-1,accent);
}

static int lan_percent_for_view(const UiView *view)
{
    if (view->lan_receive_progress >= 0) return view->lan_receive_progress;
    for (size_t i=0; i<view->queue->count; ++i)
        if ((view->queue->rows[i].state==UPLOADING||view->queue->rows[i].state==RECONNECTING)) return view->queue->rows[i].progress;
    return -1;
}

static void format_cache_size(char *out, size_t capacity, uint64_t bytes)
{
    file_browser_size(out,capacity,bytes);
}

static void skeleton_block(Rect area);
static int cloud_wrap(int x,int y,int width,int size,uint32_t color,const char *text,int max_lines);
#include "workspace_draw.inc"
static void shared_setting_tile(Rect,const Palette*,bool,Icon,const char*,const char*,unsigned);
static void settings_panel_heading(int,int,int,const Palette*,const char*);
static void settings_panel_row(Rect,const Palette*,bool,bool);
static void settings_panel_tile(Rect,const Palette*,bool,Icon,const char*,const char*);
static void settings_panel_choice(Rect,const Palette*,bool,bool,bool);
static void draw_cache_settings(const UiView *v)
{
#include "workspace_begin.inc"
    static const CcTextId names[]={CC_TX_CACHE_NAME_GAME,CC_TX_CACHE_NAME_MII,CC_TX_CACHE_NAME_INDEX,CC_TX_CACHE_NAME_BOTH,CC_TX_GALLERY_THUMBNAILS_0603};
    static const CcTextId help[]={CC_TX_REUSES_EACH_GAME_S_ICON_WHEN_YOU_BROWS_0904,CC_TX_STORES_EACH_PROFILE_PORTRAIT_AND_UPDAT_0478,
        CC_TX_REMEMBERS_TITLES_AND_RESULTS_TO_SPEED_0862,CC_TX_REMOVES_ICONS_AND_PORTRAITS_KEEPS_THE_0400,CC_TX_CLEARS_GALLERY_THUMBNAILS_WITHOUT_TOUC_0401};
    static const Icon icons[]={ICON_GAMEPAD,ICON_MII,ICON_SEARCH,ICON_COPY,ICON_PHOTO};
    const unsigned g=v->cache_group<5?v->cache_group:0;
    const uint64_t *b=v->cache.bytes,bytes[]={b[0],b[1],b[2],b[0]+b[1],v->media_cache_bytes};
    const size_t *c=v->cache.counts,count[]={c[0],c[1],c[2],c[0]+c[1],v->media_cache_count};
    const bool overview=v->cache_page==1,ask=v->cache_page==3,busy=v->cache_page>=4;
    const bool can_clear=v->cache.ready && count[g]>0;
    char size[48],detail[156];
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    if(!sc_partial_rows){
    draw_proto_shell(v,7);draw_notch(v);
    fit_label(169,81,642,1,muted,cc_text(CC_TX_SETTINGS_0154));
    fit_label(169,101,628,3,ink,cc_text(CC_TX_CACHE_AND_STORAGE_0241));
    }
    if(busy){
        card((Rect){168,165,670,211},border,cream);
        settings_panel_heading(pane_x(pane_wide,182),175,pane_x(pane_wide,823)-pane_x(pane_wide,182),p,
            cc_text(v->cache_page==4?CC_TX_CACHE_CLEANING:CC_TX_CACHE_MEASURE));
        pill((Rect){191,221,35,35},9,beige);action_icon(197,228,3,ICON_SAVE,accent);
        if(v->cache_page==4){
            format_cache_size(size,sizeof(size),v->cache_reclaimed);
            snprintf(detail,sizeof(detail),cc_text(CC_TX_CACHE_FILE_PROGRESS),(unsigned)v->cache_processed,(unsigned)v->cache_expected,size);
            fit_label(256,226,551,1,muted,detail);
            pill((Rect){191,269,623,10},5,beige);
            unsigned n=v->cache_expected?(unsigned)(623.0*(double)v->cache_processed/v->cache_expected):0;
            if(n>623)n=623;
            if(n)pill((Rect){191,269,(int)n,10},5,accent);
        } else {
            skeleton_block((Rect){256,225,440,12});skeleton_block((Rect){191,269,586,13});
        }
        cloud_wrap(191,304,623,1,muted,cc_text(CC_TX_CACHE_SAFETY),2);
        return;
    }
    format_cache_size(size,sizeof(size),overview?bytes[0]+bytes[1]+bytes[2]+bytes[4]:bytes[g]);
    if(overview){
        const Rect viewport={180,CACHE_DOC_TOP,634,CACHE_DOC_H};
        if(!sc_partial_rows){
        card((Rect){168,130,670,270},border,cream); /* one panel for all cache categories */
        settings_panel_heading(pane_x(pane_wide,180),140,pane_x(pane_wide,814)-pane_x(pane_wide,180),p,cc_text(CC_TX_CACHE_OVERVIEW));
        snprintf(detail,sizeof(detail),"%s: %s",cc_text(CC_TX_TOTAL_1218),size);
        fit_label(654,154,151,1,accent,detail);
        }
        if(cache_doc_last!=v->settings_selected){
            cache_doc_pos=settings_document_reveal(cache_doc_pos,cache_list_card(v->settings_selected<5?v->settings_selected:0),CACHE_DOC_TOP,CACHE_DOC_H,CACHE_DOC_RANGE);
            cache_doc_last=v->settings_selected;
        }
        cache_doc_pos=(int)sc_open(SC_CACHE_SETTINGS,viewport,1,1,CACHE_DOC_H,0,CACHE_DOC_H+CACHE_DOC_RANGE,(size_t)cache_doc_pos);
        if(!sc_paint)sc_clip=pane_rect(pane_wide,viewport);
        for(unsigned i=0;i<5;++i){
            Rect r=settings_document_row(cache_list_card(i),cache_doc_pos);
            if(!settings_document_visible(r,CACHE_DOC_TOP,CACHE_DOC_H))continue;
            format_cache_size(size,sizeof(size),bytes[i]);
            snprintf(detail,sizeof(detail),cc_text(CC_TX_U_FILES_S_0023),(unsigned)count[i],size);
            settings_panel_tile(pane_rect(pane_wide,r),p,v->settings_selected==i&&!v->workspace_nav,icons[i],cc_text(names[i]),detail);
        }
        sc_close();
        if(sc_partial_rows)return;
        if(v->settings_notice[0]){
            format_cache_size(size,sizeof(size),v->cache_reclaimed);
            snprintf(detail,sizeof(detail),cc_text(CC_TX_CACHE_RECLAIMED),size);
            const uint32_t feedback=v->cache_failed?theme_warning():accent;
            action_icon(176,408,2,v->cache_failed?ICON_INFO:ICON_CHECK,feedback);
            if(v->cache_feedback_until && !(notch_options&NOTCH_REDUCE_MOTION))
                add_motion((Rect){202,431,199,3},feedback,MOTION_FOCUS);
            fit_label(203,409,454,1,ink,v->settings_notice);
            if(!v->cache_failed)fit_label(669,409,167,1,accent,detail);
        } else cloud_wrap(172,404,659,1,muted,cc_text(v->cache.ready?help[v->settings_selected<5?v->settings_selected:0]:CC_TX_COULD_NOT_READ_THE_ENTIRE_CACHE_CHECK_0692),2);
    } else {
        card((Rect){168,147,670,272},ask?theme_warning():border,cream);
        settings_panel_heading(pane_x(pane_wide,182),157,pane_x(pane_wide,823)-pane_x(pane_wide,182),p,
            cc_text(ask?CC_TX_CONFIRM_CLEANUP_0307:names[g]));
        if(ask){
            fit_label(186,205,626,1,muted,cc_text(CC_TX_CACHE_SCOPE));
            fit_label(186,232,628,2,ink,cc_text(names[g]));
        } else cloud_wrap(186,208,625,1,muted,cc_text(help[g]),2);
        snprintf(detail,sizeof(detail),cc_text(CC_TX_U_FILES_S_0023),(unsigned)count[g],size);
        fit_label(186,263,624,2,accent,detail);
        cloud_wrap(186,303,625,1,muted,cc_text(CC_TX_CACHE_SAFETY),2);
        if(ask){
            settings_panel_choice(pane_rect(pane_wide,cache_cancel),p,v->settings_selected==0,false,true);
            settings_panel_choice(pane_rect(pane_wide,cache_confirm),p,v->settings_selected==1,false,true);
            fit_label(cache_cancel.x+16,cache_cancel.y+12,cache_cancel.w-32,2,ink,cc_text(CC_TX_CANCEL_0254));
            fit_label(cache_confirm.x+16,cache_confirm.y+12,cache_confirm.w-32,2,theme_warning(),cc_text(CC_TX_CONFIRM_CLEANUP_0307));
        } else {
            settings_panel_choice(pane_rect(pane_wide,cache_detail_action),p,can_clear,false,can_clear);
            fit_label(199,372,604,can_clear?2:1,can_clear?ink:muted,cc_text(can_clear?CC_TX_CLEAR_THIS_CATEGORY_0574:
                v->cache.ready?CC_TX_CACHE_NO_FILES:CC_TX_COULD_NOT_READ_THE_ENTIRE_CACHE_CHECK_0692));
        }
    }
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
#include "workspace_end.inc"
}

size_t ui_settings_count(const UiView *v)
{
    if (v->settings_page==1) return APPEARANCE_END;
    if (v->settings_page==UI_LANGUAGE_PAGE || v->settings_page==UI_MOVEMENT_PAGE) return 3;
    if (v->settings_page==UI_UPDATE_PAGE) return 1;
    if (v->settings_page==11) return 9;
    if(v->settings_page==UI_NOTCH_PREVIEW_PAGE)return 1;
    if (v->settings_page==5) return CONNECTION_OPTIONS;
    if (v->settings_page==12) return 1;
    if (v->settings_page==13) return privacy_count(v);
    if (v->settings_page==UI_INPUT_SETTINGS_PAGE) return CONTROL_SETTINGS_COUNT;
    if (v->settings_page==6) return 3;
    if (v->settings_page == UI_EFFECTS_PAGE) return EFFECT_SETTINGS_COUNT;
    if (v->settings_page == 2) return SOUND_OPTION_COUNT;
    if (v->settings_page == 4) return v->music_count;
    if (v->settings_page == 3) return audio_picker_count();
    /* Acerca de / Créditos / Licencia / Términos: solo lectura. */
    if (v->settings_page == 8) return CC_CREDITS_COUNT;
    if (v->settings_page == 7 ||
        v->settings_page == 9 || v->settings_page == 10) return 1;
    return sizeof(proto_settings_order)/sizeof(proto_settings_order[0]);
}

/* Enlace del proyecto y QR dibujado con qrcodegen. */
static const char *const project_url = "https://github.com/CubyCuboy/Cream-Cloud";

static void draw_source_qr(int x, int y, int target, const char *url)
{
    static uint8_t qr[qrcodegen_BUFFER_LEN_MAX];
    static const char *last_url;
    if (!qr[0] || last_url!=url) {
        last_url=NULL;
        uint8_t scratch[qrcodegen_BUFFER_LEN_MAX];
        if (!qrcodegen_encodeText(url, scratch, qr, qrcodegen_Ecc_MEDIUM,
                                  qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                                  qrcodegen_Mask_AUTO, true)) return;
        last_url=url;
    }
    int size = qrcodegen_getSize(qr);
    if (size <= 0) return;
    int scale = target / (size + 8);
    if (scale < 1) scale = 1;
    int width = (size + 8) * scale;
    pill((Rect){x, y, width, width}, 0, 0xFFFFFFFF);
    for (int row = 0; row < size; ++row) {
        for (int col = 0; col < size; ++col) {
            if (qrcodegen_getModule(qr, col, row))
                pill((Rect){x + (col + 4) * scale, y + (row + 4) * scale, scale, scale}, 0, 0x000000FF);
        }
    }
}

/* Texto largo con saltos: usa label() por línea para poder ajustar el ancho. */
static void wrapped_text(int x, int y, int width, int size, uint32_t color,
                         const CcTextId *lines, size_t count, int step)
{
    for (size_t i = 0; i < count; ++i) label(x, y + (int)i * step, width, size, color, cc_text(lines[i]));
}

/* Textos de las páginas Acerca de / Agradecimientos / Licencia / Términos. */
static const CcTextId about_lines[]={
    CC_TX_WORKS_WITH_WII_U_AROMA_TIRAMISU_AND_CE_0470,
    CC_TX_ON_ANDROID_PC_WINDOWS_LINUX_MACOS_AND_1169,
    CC_TX_EMPTY,
    CC_TX_YOUR_SAVES_AND_ACCOUNTS_STAY_ON_YOUR_L_1035,
    CC_TX_CHOOSE_TO_SYNC_THEM_WITH_GOOGLE_DRIVE_1167
};

static const CcTextId license_lines[]={
    CC_TX_SEE_LICENSE_NOTICES_IN_THE_PROJECT_REP_0310,
    CC_TX_EMPTY,
    CC_TX_THIRD_PARTY_COMPONENTS_0286,
    CC_TX_SDL2_AND_SDL_TTF_ZLIB_LIBPNG_LIBPNG_LI_1188,
    CC_TX_QRCODEGEN_AND_CJSON_MIT_LIBCURL_CURL_L_1190,
    CC_TX_SOUND_NOTICES_ARE_INCLUDED_IN_THE_WII_1185,
    CC_TX_EMPTY,
    CC_TX_CREAM_CLOUD_IS_NOT_AFFILIATED_WITH_NIN_0324
};

static const CcTextId terms_lines[]={
    CC_TX_BY_USING_CREAM_CLOUD_YOU_AGREE_THAT_0156,
    CC_TX_EMPTY,
    CC_TX_1_YOU_USE_IT_AT_YOUR_OWN_RISK_IT_CHANG_0044,
    CC_TX_AND_PROFILES_ON_YOUR_CONSOLE_OR_EMULAT_0003,
    CC_TX_2_ONLY_USE_ONLINE_FILES_YOU_HAVE_THE_R_0046,
    CC_TX_3_NO_PERSONAL_DATA_IS_COLLECTED_CONNEC_0047,
    CC_TX_USB_OR_SD_FOLDER_UNLESS_YOU_LINK_GOOGL_0001,
    CC_TX_4_GOOGLE_DRIVE_LINKING_IS_OPTIONAL_AND_0049,
    CC_TX_AT_ANY_TIME_IN_SETTINGS_0002,
    CC_TX_5_THE_AUTHORS_ARE_NOT_RESPONSIBLE_FOR_0050
};

static bool cache_date(char out[32],int64_t stored)
{
    const time_t stamp=(time_t)stored;
    struct tm local;
    return stored>0 && (int64_t)stamp==stored && localtime_r(&stamp,&local) &&
           strftime(out,32,"%d/%m/%Y a las %H:%M",&local)>0;
}

static const char *connection_global_rule(unsigned rule)
{
    const char *names[]={cc_text(CC_TX_ASK_PER_DEVICE_RULES_0778),cc_text(CC_TX_ACCEPT_ALL_TRANSFERS_0131),cc_text(CC_TX_REJECT_ALL_TRANSFERS_0848)};
    return names[rule<3?rule:0];
}

static void draw_connections_settings(const UiView *view)
{
#include "workspace_begin.inc"
    if(!sc_partial_rows){
    draw_proto_shell(view,7);
    draw_notch(view);
    label(169,82,648,1,muted,cc_text(CC_TX_SETTINGS_NETWORK_AND_PRIVACY_0109));
    label(169,100,648,3,ink,cc_text(CC_TX_CONNECTION_SETTINGS_0302));
    }
    const bool server=view->hosting;
    const bool linked=view->link_count!=0;
    const bool shown=!view->lan_private_ips && view->lan_show_ip && view->own_ip && *view->own_ip;
    const uint32_t network_tone=server||linked?green:muted;
    char info[128],peers[48],permissions[52];
    const LanNetworkInfo *net=&view->lan_network;
    snprintf(info,sizeof(info),cc_text(CC_TX_NETWORK_S_0865),*net->name?net->name:cc_text(CC_TX_NAME_UNAVAILABLE_0706));
    snprintf(peers,sizeof(peers),"%u %s",(unsigned)view->link_count,view->link_count==1?cc_text(CC_TX_CONNECTED_DEVICE_1172):cc_text(CC_TX_CONNECTED_DEVICES_1173));
    const size_t saved=lan_permission_groups();
    snprintf(permissions,sizeof(permissions),"%u %s",(unsigned)saved,saved==1?cc_text(CC_TX_SAVED_NAME_1176):cc_text(CC_TX_SAVED_NAMES_1177));
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    /* Network summary and all grouped options share one continuous panel. */
    if(!sc_partial_rows){
    card((Rect){168,135,671,296},border,cream);
    settings_panel_row(pane_rect(pane_wide,connection_status),p,false,true);
    pill((Rect){181,158,39,39},10,beige);
    action_icon(188,165,3,ICON_NETWORK,accent);
    fit_label(232,153,341,2,ink,info);
    snprintf(info,sizeof(info),cc_text(CC_TX_TYPE_S_1024),lan_network_transport(net->kind));
    fit_label(232,182,341,1,muted,info);
    pill((Rect){586,159,8,8},4,network_tone);
    fit_label(606,150,217,2,ink,peers);
    fit_label(606,172,217,1,muted,server?cc_text(CC_TX_LAN_SERVER_0927):linked?cc_text(CC_TX_LAN_CLIENT_0283):cc_text(CC_TX_NO_LAN_SESSION_0974));
    char ip[48];
    snprintf(ip,sizeof(ip),cc_text(CC_TX_LOCAL_IP_S_0499),shown?view->own_ip:cc_text(CC_TX_HIDDEN_1178));
    fit_label(606,190,186,1,muted,ip);
    if(!view->lan_private_ips) {
        pill(connection_ip,8,beige);
        action_icon(connection_ip.x+10,connection_ip.y+4,2,shown?ICON_EYE_OFF:ICON_EYE,accent);
    }

    }
    CloudZonePreference tz=drive_timezone();
    char zone[100],fixed[100];drive_timezone_label(tz,cc_language_mode(),zone,sizeof(zone));
    CloudZonePreference fixed_pref=tz.zone==CC_ZONE_FIXED?tz:(CloudZonePreference){CC_ZONE_FIXED,CC_ZONE_OFF_ZERO};
    drive_timezone_label(fixed_pref,cc_language_mode(),fixed,sizeof(fixed));
    const char *titles[]={cc_text(CC_TX_LAN_RECEIVING_0844),cc_text(CC_TX_IP_VISIBILITY_1079),cc_text(CC_TX_REAL_TIME_STATUS_0448),cc_text(CC_TX_INTERNET_SPEED_TEST_0798),cc_text(CC_TX_SAVED_DEVICES_0376),
        cc_text(CC_TX_CLOUD_TZ_CYCLE),cc_text(CC_TX_CLOUD_TZ_OFFSET_DEC),cc_text(CC_TX_CLOUD_TZ_OFFSET_INC)};
    const char *values[]={connection_global_rule(lan_global_rule()),
        view->lan_private_ips?cc_text(CC_TX_ALWAYS_HIDDEN_0718):cc_text(CC_TX_HIDDEN_BY_DEFAULT_0723),view->lan_live_status?cc_text(CC_TX_ENABLED_0138):cc_text(CC_TX_DISABLED_0348),
        cc_text(CC_TX_LATENCY_DOWNLOAD_AND_UPLOAD_0565),permissions,zone,fixed,fixed};
    const Icon icons[]={ICON_TRAY,view->lan_private_ips?ICON_EYE_OFF:ICON_EYE,ICON_MOTION,ICON_NETWORK,ICON_LAN,ICON_CLOUD,ICON_INFO,ICON_INFO};
    if(connection_doc_last!=view->settings_selected){
        connection_doc_pos=settings_document_reveal(connection_doc_pos,connection_options[view->settings_selected<CONNECTION_OPTIONS?view->settings_selected:0],CONNECTION_DOC_TOP,CONNECTION_DOC_H,CONNECTION_DOC_RANGE);
        connection_doc_last=view->settings_selected;
    }
    Rect viewport={168,CONNECTION_DOC_TOP,654,CONNECTION_DOC_H};
    connection_doc_pos=(int)sc_open(SC_CONNECTION_SETTINGS,viewport,1,1,CONNECTION_DOC_H,0,CONNECTION_DOC_H+CONNECTION_DOC_RANGE,(size_t)connection_doc_pos);
    if(!sc_paint)sc_clip=pane_rect(pane_wide,viewport);
    const CcTextId sections[]={CC_TX_LAN_CONNECTION_0298,CC_TX_CONNECTION_DIAGNOSTIC_GROUP,CC_TX_CLOUD_TZ_TITLE};
    for(unsigned h=0;h<3;++h){
        int y=connection_headings[h]-connection_doc_pos;
        if(y>=viewport.y && y+SETTINGS_SECTION_H<=viewport.y+viewport.h)
            settings_panel_heading(pane_x(pane_wide,180),y,pane_x(pane_wide,822)-pane_x(pane_wide,180),p,cc_text(sections[h]));
    }
    for(unsigned i=0;i<CONNECTION_OPTIONS;++i){
        Rect r=settings_document_row(connection_options[i],connection_doc_pos);
        if(!settings_document_visible(r,CONNECTION_DOC_TOP,CONNECTION_DOC_H))continue;
        settings_panel_tile(pane_rect(pane_wide,r),p,view->settings_selected==i&&!view->workspace_nav,icons[i],titles[i],values[i]);
    }
    sc_close();
    if(sc_partial_rows)return;
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    fit_label(249,451,585,1,muted,view->settings_notice[0]?view->settings_notice:
        view->settings_selected>=5?drive_timezone_hint():cc_text(CC_TX_PRESS_A_OR_TAP_AN_OPTION_0809));
#include "workspace_end.inc"
}

static void draw_privacy_settings(const UiView *view)
{
#include "workspace_begin.inc"
    if(!sc_partial_rows){
    draw_proto_shell(view,7);
    draw_notch(view);
    label(169,82,648,1,muted,cc_text(CC_TX_CONNECTION_SETTINGS_PRIVACY_0236));
    }
    const bool detail=view->lan_rule_addresses;
    const bool show_ip=!view->lan_private_ips && view->lan_rules_show_ip;
    LanServer group={0};
    if(detail)lan_permission_group_peer(view->lan_rule_group,0,&group);
    if(!sc_partial_rows)fit_label(169,100,648,3,ink,detail&&*group.name?group.name:cc_text(CC_TX_SAVED_DEVICES_0376));
    const unsigned rule=lan_global_rule();
    const char *subtitle=rule?cc_text(CC_TX_THE_GLOBAL_RULE_TAKES_PRECEDENCE_OVER_0550):detail?
        cc_text(CC_TX_EVERY_ADDRESS_HAS_ITS_OWN_RULE_PERMISS_0242):
        cc_text(CC_TX_THE_DEVICE_RULE_APPLIES_IF_NONE_EXISTS_0916);
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    if(!sc_partial_rows){
    card((Rect){privacy_policy.x,privacy_policy.y,privacy_policy.w,268},border,cream);
    char info[96];snprintf(info,sizeof(info),cc_text(CC_TX_RECEPTION_S_0846),connection_global_rule(rule));
    settings_panel_heading(pane_x(pane_wide,180),147,pane_x(pane_wide,820)-pane_x(pane_wide,180),p,info);
    fit_label(184,193,635,1,muted,subtitle);
    }
    const size_t count=privacy_count(view),first=sc_open(SC_PRIVACY,(Rect){180,215,640,180},46,1,4,0,count,privacy_first(view->settings_selected,count));
    for(unsigned i=0;i<(PRIVACY_ROWS+sc_extra) && first+i<count;++i) {
        const size_t index=first+i;
        const size_t addresses=detail?1:lan_permission_group_size(index);
        LanServer peer;
        if(!(detail?lan_permission_group_peer(view->lan_rule_group,index,&peer):
                    lan_permission_group_peer(index,0,&peer)))continue;
        const bool focus=index==view->settings_selected && !view->workspace_nav;
        const Rect row=sc_box(privacy_row(i)),badge={row.x+row.w-188,row.y+6,174,30};
        settings_panel_row(pane_rect(pane_wide,row),p,focus,index+1<count);
        action_icon(row.x+12,row.y+12,2,ICON_LAN,accent);
        char title[100],marker[40];
        if(detail)snprintf(title,sizeof(title),cc_text(CC_TX_SAVED_ADDRESS_U_0371),(unsigned)index+1);
        else snprintf(title,sizeof(title),"%s",*peer.name?peer.name:cc_text(CC_TX_UNNAMED_DEVICE_0425));
        fit_label(row.x+40,row.y+10,274,2,ink,title);
        if(show_ip && addresses==1 && *peer.host)
            fit_label(row.x+324,row.y+11,126,1,muted,peer.host);
        if(addresses>1) {
            snprintf(marker,sizeof(marker),cc_text(CC_TX_U_ADDRESSES_0028),(unsigned)addresses);
            pill(badge,10,icon_mix(focus?beige:cream,accent,44));
            fit_label(badge.x+9,badge.y+4,badge.w-37,2,ink,marker);
            fit_label(badge.x+badge.w-23,badge.y+4,18,2,ink,cc_text(CC_TX_SYMBOL_1236));
        } else {
            const unsigned permission=lan_device_rule(&peer)%3;
            const char *values[]={cc_text(CC_TX_ASK_0777),cc_text(CC_TX_ALWAYS_ACCEPT_0130),cc_text(CC_TX_ALWAYS_REJECT_0346)};
            pill(badge,10,icon_mix(focus?beige:cream,permission==1?green:accent,44));
            fit_label(badge.x+9,badge.y+4,badge.w-18,2,ink,values[permission]);
        }
    }
    sc_close();
    if(sc_partial_rows)return;
    if(!count) {
        action_icon(191,241,3,ICON_LAN,accent);
        fit_label(233,235,569,2,ink,cc_text(CC_TX_NO_SAVED_PERMISSIONS_0637));
        fit_label(233,264,560,1,muted,cc_text(CC_TX_THEY_APPEAR_WHEN_YOU_REMEMBER_A_LAN_RE_0169));
    }
    fit_label(180,410,642,1,muted,detail?cc_text(CC_TX_HIDING_AN_IP_HERE_DOES_NOT_HIDE_IT_FRO_0722):
        cc_text(CC_TX_DUPLICATE_NAMES_ARE_GROUPED_EACH_ADDRE_0584));
    fit_label(180,424,642,1,muted,view->settings_notice[0]?view->settings_notice:
        (detail?cc_text(CC_TX_PRESS_A_OR_TAP_AN_ADDRESS_TO_CHANGE_IT_0807):cc_text(CC_TX_PRESS_A_OR_TAP_A_ROW_TO_OPEN_OR_CHANGE_0808)));
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    if(count && !view->lan_private_ips)shortcut_id(privacy_ip,show_ip?CC_TX_Y_HIDE_IP_1136:CC_TX_Y_SHOW_IP_1135);
#include "workspace_end.inc"
}

static void draw_speed_settings(const UiView *view)
{
#include "workspace_begin.inc"
    const SpeedView *speed=speed_view();
    const bool testing=connection_speed_testing();
    const CcSpeedSample *saved=speed_history_sample();
    const bool offline_sample=!speed_has_network() && saved;
    const bool show_saved=!testing && saved && (offline_sample || speed->stage!=SPEED_DONE);
    draw_proto_shell(view,7);
    draw_notch(view);
    label(169,84,624,1,muted,cc_text(CC_TX_SETTINGS_CONNECTION_SETTINGS_0105));
    label(169,103,624,3,ink,cc_text(CC_TX_INTERNET_SPEED_1045));
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    card((Rect){168,135,671,296},border,cream);
    settings_panel_row(pane_rect(pane_wide,(Rect){180,145,646,66}),p,false,true);
    char buf[160];
    const LanNetworkInfo *net=&view->lan_network;
    const char *name=!speed_has_network()?cc_text(CC_TX_OFFLINE_0940):
        *net->name?net->name:cc_text(CC_TX_NAME_UNAVAILABLE_0706);
    snprintf(buf,sizeof(buf),cc_text(CC_TX_NETWORK_S_0865),name);
    pill((Rect){181,150,40,40},10,beige);
    action_icon(189,158,3,ICON_NETWORK,accent);
    fit_label(232,145,341,2,ink,buf);
    const LanNetworkKind kind=offline_sample?(LanNetworkKind)saved->network_kind:net->kind;
    snprintf(buf,sizeof(buf),cc_text(CC_TX_TYPE_S_1024),lan_network_transport(kind));
    fit_label(232,174,341,1,muted,buf);
    if(!offline_sample) {
        const bool show_ip=!view->lan_private_ips && view->lan_show_ip && view->own_ip && *view->own_ip;
        snprintf(buf,sizeof(buf),cc_text(CC_TX_LOCAL_IP_S_0499),show_ip?view->own_ip:cc_text(CC_TX_HIDDEN_1178));
        fit_label(581,145,242,1,muted,buf);
        if(!view->lan_private_ips && speed_has_network())shortcut_id(internet_ip,view->lan_show_ip?CC_TX_Y_HIDE_IP_1146:CC_TX_Y_SHOW_IP_1145);
        else if(view->lan_private_ips)fit_label(581,176,242,1,muted,cc_text(CC_TX_PRIVACY_ENABLED_0787));
    } else fit_label(581,145,242,1,muted,cc_text(CC_TX_LAST_AVAILABLE_SAMPLE_1203));
    settings_panel_heading(pane_x(pane_wide,180),221,pane_x(pane_wide,826)-pane_x(pane_wide,180),p,cc_text(CC_TX_CONNECTION_MEASUREMENTS));
    const char *names[]={cc_text(CC_TX_HTTP_LATENCY_0564),cc_text(CC_TX_DOWNLOAD_0349),cc_text(CC_TX_UPLOAD_0996)};
    const int values[]={show_saved?saved->latency_ms:speed->latency_ms,
        show_saved?saved->download_kbps:speed->download_kbps,show_saved?saved->upload_kbps:speed->upload_kbps};
    const Icon icons[]={ICON_NETWORK,ICON_TRAY,ICON_SEND};
    for(unsigned i=0;i<3;++i) {
        Rect block=internet_metric(i);
        const bool active=speed->stage==(SpeedStage)(i+SPEED_LATENCY);
        settings_panel_row(pane_rect(pane_wide,block),p,active,false);
        if(i<2)pill((Rect){block.x+block.w+4,block.y+7,1,block.h-14},0,border);
        action_icon(block.x+13,block.y+8,2,icons[i],accent);
        fit_label(block.x+40,block.y+8,block.w-46,2,ink,names[i]);
        if(values[i]<0 || (!show_saved && speed->stage==SPEED_IDLE))snprintf(buf,sizeof(buf),cc_text(CC_TX_SYMBOL_1260));
        else if(!i)snprintf(buf,sizeof(buf),"%d ms",values[i]);
        else snprintf(buf,sizeof(buf),"%d,%02d Mb/s",values[i]/1000,(values[i]%1000)/10);
        fit_label(block.x+14,block.y+33,block.w-26,3,ink,buf);
        if(active) {
            const int progress=speed->progress<0?0:speed->progress>100?100:speed->progress;
            const Rect meter={block.x+14,block.y+72,block.w-26,6};
            if(i)progress_bar(meter,progress,accent);
            else if(!(notch_options&NOTCH_REDUCE_MOTION))activity_line(meter.x,meter.y,meter.w);
            else fit_label(meter.x,meter.y-4,meter.w,1,muted,cc_text(CC_TX_MEASURING_RESPONSE_0602));
        } else if(values[i]>=0 && (show_saved || speed->stage!=SPEED_IDLE)) {
            action_icon(block.x+15,block.y+67,2,ICON_CHECK,green);
            fit_label(block.x+41,block.y+66,block.w-47,1,muted,show_saved?cc_text(CC_TX_RESULT_SAVED_0903):cc_text(CC_TX_MEASUREMENT_COMPLETE_0596));
        }
    }
    if(testing) {
        if(speed->stage==SPEED_LATENCY)snprintf(buf,sizeof(buf),cc_text(CC_TX_CONNECTING_AND_MEASURING_THE_RESPONSE_0294));
        else snprintf(buf,sizeof(buf),"%s · %d%%",speed->stage==SPEED_UPLOAD?cc_text(CC_TX_UPLOADING_SAMPLE_1001):cc_text(CC_TX_DOWNLOADING_SAMPLE_0354),speed->progress);
    } else if(speed->stage==SPEED_ERROR)snprintf(buf,sizeof(buf),show_saved?
        cc_text(CC_TX_NOT_COMPLETED_D_SHOWING_THE_PREVIOUS_M_0646):cc_text(CC_TX_TEST_INCOMPLETE_D_YOU_CAN_RETRY_0548),speed->error);
    else if(speed->stage==SPEED_CANCELLED)snprintf(buf,sizeof(buf),show_saved?
        cc_text(CC_TX_TEST_CANCELED_SHOWING_THE_PREVIOUS_RES_0796):cc_text(CC_TX_TEST_CANCELED_0795));
    else if(speed->stage==SPEED_DONE)snprintf(buf,sizeof(buf),"%s",speed_cache_status());
    else if(!speed_has_network())snprintf(buf,sizeof(buf),cc_text(CC_TX_OFFLINE_LAST_SAVED_MEASUREMENT_RETAINE_0966));
    else snprintf(buf,sizeof(buf),cc_text(CC_TX_ONLY_MEASURES_WHEN_YOU_PRESS_START_YOU_0990));

    const uint32_t error_tone=dark_mode?0xFFAB9EFF:0x982F27FF;
    horizontal(pane_x(pane_wide,180),362,pane_x(pane_wide,826)-pane_x(pane_wide,180),p->outline);
    action_icon(181,374,2,testing?ICON_MOTION:ICON_INFO,speed->stage==SPEED_ERROR?error_tone:accent);
    cloud_wrap(208,369,611,1,speed->stage==SPEED_ERROR?error_tone:ink,view->settings_notice[0]?view->settings_notice:buf,2);
    if(show_saved && !testing) {
        char when[32];
        if(cache_date(when,saved->date))
            snprintf(buf,sizeof(buf),"%s: %s",offline_sample?cc_text(CC_TX_LAST_OFFLINE_SAMPLE_1204):cc_text(CC_TX_LAST_MEASUREMENT_ON_THIS_NETWORK_1200),when);
        else snprintf(buf,sizeof(buf),cc_text(CC_TX_LAST_SAVED_MEASUREMENT_1201));
        fit_label(180,408,646,2,ink,buf);
    }
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    shortcut_state_id(internet_run,testing?CC_TX_A_CANCEL_0094:CC_TX_A_START_TEST_0096,true);
#include "workspace_end.inc"
}

static const Rect rest_music_art={72,368,47,35};
static bool settings_music_meter(const UiView *view)
{
    return view && !view->queue_open && !view->offer_open &&
           (view->settings_open && view->settings_page==2 && !view->cache_page &&
             settings_document_fully_visible(player_art,sound_viewport.y,sound_viewport.h,sound_pos)) &&
           audio_has_tracks() && !audio_music_art(view->resting,NULL,NULL);
}
static Rect music_bar(Rect area,unsigned index,unsigned level)
{
    int step=(area.w-10)/AUDIO_SPECTRUM_BARS;
    int bar=2+(int)level*(area.h-13)/100;
    return (Rect){area.x+5+(int)index*step,area.y+area.h-5-bar,step-2,bar};
}
/* Cache already fits this box, down to the actual output pixel. Never
   stretch the filmstrip thumbnail to replace the gallery's album master. */
static void album_blit(Rect area,const uint32_t *src,unsigned w,unsigned h){
    if(!src || !w || !h || w>(unsigned)area.w || h>(unsigned)area.h)return;
    int x0=area.x+(area.w-(int)w)/2,y0=area.y+(area.h-(int)h)/2;
    int first=x0<sc_clip.x?sc_clip.x-x0:0,last=(int)w;
    if(x0+last>sc_clip.x+sc_clip.w)last=sc_clip.x+sc_clip.w-x0;
    if(first>=last)return;
    for(unsigned j=0;j<h;j++){
        int y=y0+(int)j;if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h)continue;
        for(int i=first;i<last;i++){
            unsigned x=(unsigned)(x0+i);uint32_t c=src[(size_t)j*w+i];if(!(c&255))continue;
            if(capture){unsigned char *p=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;
                uint32_t bg=(uint32_t)p[2]<<24|(uint32_t)p[1]<<16|(uint32_t)p[0]<<8|255;
                horizontal((int)x,y,1,album_on(c,bg));
            }else{uint32_t *out=canvas+y*WIDTH+x;*out=album_on(c,*out);}
        }
    }
}
static void draw_music_identity(Rect area)
{
    unsigned w=0,h=0;
    const uint32_t *art=audio_music_art(area.h==rest_music_art.h,&w,&h);
    pill(area,10,cream);
    if(!audio_has_tracks()) {
        action_icon(area.x+(area.w-18)/2,area.y+(area.h-18)/2,2,ICON_SPEAKER,muted);
        return;
    }
    if(!art){
        if(area.h==rest_music_art.h){int x=area.x+area.w/2,y=area.y+area.h/2;
            pill((Rect){x-10,y+3,13,8},4,accent);pill((Rect){x,y-11,3,19},1,accent);pill((Rect){x,y-11,9,3},1,accent);return;}
        unsigned level[AUDIO_SPECTRUM_BARS]={0};
        if(!renderer && !audio_paused_music())audio_music_spectrum(level);
        for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i){
            pill(music_bar(area,i,level[i]),2,icon_mix(beige,accent,105+(int)i*15));
        }
        return;
    }
    album_blit(area,art,w,h);
}

static void draw_music_picker(const UiView *view)
{
    const char *folder=audio_picker_folder();
    const bool inbox=!strcmp(folder,CREAM_MEDIA_DIR);
    const size_t count=audio_picker_count();
    const size_t first=sc_open(SC_MUSIC_PICK,(Rect){37,138,780,249},51,1,5,0,count,music_pick_first(view->settings_selected,count));
    char trail[700],total[56];
    label(37,66,656,3,ink,cc_text(CC_TX_ADD_FROM_SD_0150));
    if(!*folder)snprintf(trail,sizeof(trail),cc_text(CC_TX_COULD_NOT_OPEN_THE_SD_CARD_0658));
    else snprintf(trail,sizeof(trail),"%sSD:%s",inbox?cc_text(CC_TX_RECEIVED_MEDIA_0851):"",folder);
    fit_label(37,102,778,1,muted,trail);
    for(size_t row=0;row<(MUSIC_PICK_ROWS+sc_extra) && first+row<count;++row){
        const size_t index=first+row;
        const MusicPickerKind kind=audio_picker_kind(index);
        const bool selected=index==view->settings_selected;
        const Rect area=sc_box(music_pick_row(row));
        card(area,selected?accent:border,selected?beige:cream);
        action_icon(area.x+14,area.y+11,2,kind==MUSIC_PICK_FOLDER?ICON_FOLDER:ICON_SPEAKER,accent);
        fit_label(area.x+47,area.y+10,555,2,ink,audio_picker_name(index));
        fit_label(area.x+618,area.y+14,145,1,muted,cc_text(music_picker_kind_text(kind)));
    }
    sc_close();
    if(!count && *folder)fit_label(48,166,730,2,muted,cc_text(CC_TX_THIS_FOLDER_HAS_NO_COMPATIBLE_AUDIO_FI_0443));
    if(count>0){
        snprintf(total,sizeof(total),"%lu / %lu",(unsigned long)(view->settings_selected+1),(unsigned long)count);
        fit_label(690,438,118,2,muted,total);
    }
    if(audio_picker_busy()){
        progress_bar((Rect){38,411,777,7},-1,accent);
        shortcut_id(music_pick_back,CC_TX_B_CANCEL_0202);
    }else{
        shortcut_id(music_pick_back,CC_TX_BACK_TO_SOUND_1089);
        if(audio_picker_has_parent())shortcut_id(music_pick_up,CC_TX_B_PARENT_FOLDER_0203);
        fit_label(426,445,255,1,muted,cc_text(CC_TX_A_OPEN_OR_COPY_0054));
    }
    if(view->settings_notice[0])fit_label(39,394,779,1,ink,cc_tr(view->settings_notice));
    else if(audio_picker_scanning())fit_label(39,394,779,1,muted,cc_text(CC_TX_READING_SD_FOLDER_0568));
    else if(!audio_picker_busy())fit_label(39,394,779,1,muted,audio_picker_supported_formats());
}

static void draw_input_hand_preview(int cx,int cy,unsigned size)
{
    int width,height,tx,ty,px,py;pointer_metrics(&width,&height,&tx,&ty,&px,&py);
    const unsigned scale=input_pointer_scale(size);
    int h=(int)(24*scale/100),w=width*h/height;
    if(w<1)w=1;if(h<1)h=1;
    const unsigned tw=pointer_texture_width(),th=pointer_texture_height();
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const uint32_t c=pointer_tex_pixel((unsigned)x*tw/(unsigned)w,(unsigned)y*th/(unsigned)h);
        hud_pixel(cx-w/2+x,cy-h/2+y,c,c&255u);
    }
}
static void draw_input_sample(Rect tile,unsigned option,unsigned value)
{
    const Rect saved=sc_clip;
    int x0=tile.x>saved.x?tile.x:saved.x,y0=tile.y>saved.y?tile.y:saved.y;
    int x1=tile.x+tile.w<saved.x+saved.w?tile.x+tile.w:saved.x+saved.w;
    int y1=tile.y+tile.h<saved.y+saved.h?tile.y+tile.h:saved.y+saved.h;
    if(x1<=x0||y1<=y0)return;
    sc_clip=(Rect){x0,y0,x1-x0,y1-y0};
    int x=tile.x+tile.w-16,y=tile.y+tile.h/2;
    uint32_t glow=icon_mix(cream,accent,168);
    if(option==CONTROL_POINTER_SIZE)draw_input_hand_preview(tile.x+tile.w/2,y,value);
    else if(option==CONTROL_HOVER){
        /* Exactly three levels: an unlit button (Off), fine contour (Low)
           or the double, brighter contour (Normal). Same position in each. */
        const Rect box={tile.x+(tile.w-30)/2,tile.y+(tile.h-22)/2,30,22};
        uint32_t tone=value?icon_mix(border,accent,value==1?140:255):border;
        pill(box,6,tone);
        const int rim=value==2?2:1;
        pill((Rect){box.x+rim,box.y+rim,box.w-2*rim,box.h-2*rim},6-rim,cream);
        if(value==2)pill((Rect){box.x+5,box.y+5,box.w-10,3},1,icon_mix(cream,accent,130));
    }
    else if(option==CONTROL_POINTER_LIGHT || option==CONTROL_TOUCH_CLICK || option==CONTROL_TOUCH_HOLD) {
        if(value) {
            if(option==CONTROL_POINTER_LIGHT)hud_spotlight(NULL,x-8,y,accent,input_effect_alpha(value,140),6+(int)value*2);
            else {
                hud_ring(NULL,x-8,y,10,option==CONTROL_TOUCH_HOLD?18:24,glow,input_effect_alpha(value,240));
                hud_ring(NULL,x-8,y,11,option==CONTROL_TOUCH_HOLD?18:24,glow,input_effect_alpha(value,160));
            }
        }
    } else if(option==CONTROL_POINTER_TRAIL || option==CONTROL_TOUCH_TRAIL) {
        if(value)hud_round_stroke(NULL,x-28,y+7,x-3,y-5,glow,input_effect_alpha(value,210),2+(int)value);
    } else {
        for(unsigned i=0;i<3;++i)
            pill((Rect){x-24+(int)i*8,y+5-(int)i*5,5,7+(int)i*5},2,i<value?accent:border);
    }
    sc_clip=saved;
}
#include "debug_ui.inc"
/* Round portrait or neutral silhouette. The optional worker filters actual
 * source pixels for these exact display sizes; no nearest-neighbor upscale. */
static void draw_drive_face(const DriveProfile *p,int x,int y,int side,uint32_t fill,uint32_t tone){
    pill((Rect){x,y,side,side},side/2,fill);
    const uint8_t *rgba=dp_picture(p,(unsigned)side);
    if(!rgba){
        int n=side/3;pill((Rect){x+(side-n)/2,y+side/5,n,n},n/2,tone);
        pill((Rect){x+side/5,y+side*55/100,side*3/5,side/4},side/8,tone);return;
    }
    for(int row=0;row<side;row++)for(int col=0;col<side;col++){
        int u=2*col+1-side,v=2*row+1-side;
        if(u*u+v*v>(side-1)*(side-1))continue;
        const uint8_t *a=rgba+4*((size_t)row*side+col);
        if(!a[3])continue;
        uint32_t rgb=(uint32_t)a[0]<<24 | (uint32_t)a[1]<<16 | (uint32_t)a[2]<<8 | 255u;
        horizontal(x+col,y+row,1,a[3]==255?rgb:icon_mix(fill,rgb,a[3]));
    }
}
static void draw_drive_account_card(Rect r,bool offline,bool interactive){
    const DriveProfile *p=drive_profile();if(!p)return;
    card(r,border,cream);
    int size=r.h-10;draw_drive_face(p,r.x+6,r.y+5,size,beige,accent);
    int lx=r.x+size+16,tail=interactive?37:9;
    fit_label(lx,r.y+5,r.x+r.w-lx-tail,2,ink,*p->name?p->name:cc_text(CC_TX_GOOGLE_DRIVE_1256));
    fit_label(lx,r.y+r.h-19,r.x+r.w-lx-tail,1,offline?muted:accent,
              cc_text(offline?CC_TX_OFFLINE_0940:CC_TX_SETUP_30));
    if(interactive)action_icon(r.x+r.w-29,r.y+(r.h-18)/2,2,ICON_INFO,accent);
}
#include "setup_ui.inc"

static void draw_language_settings(const UiView *view)
{
#include "workspace_begin.inc"
    static const CcLanguageMode modes[]={CC_LANG_SYSTEM,CC_LANG_SPANISH,CC_LANG_ENGLISH};
    draw_proto_shell(view,7);draw_notch(view);
    fit_label(169,81,620,1,muted,cc_text(CC_TX_SETTINGS_0154));
    action_icon(170,103,3,ICON_LANGUAGE,accent);
    fit_label(208,101,618,3,ink,cc_text(CC_TX_LANGUAGE_0502));
    fit_label(170,142,662,1,muted,cc_text(CC_TX_LANGUAGE_APPLY_HINT));
    char system[100];
    snprintf(system,sizeof(system),cc_text(cc_system_language_supported()?CC_TX_LANGUAGE_CONSOLE:CC_TX_LANGUAGE_SYSTEM_FALLBACK),
             cc_source(cc_system_language()==CC_LANG_ENGLISH?CC_TX_ENGLISH_1226:CC_TX_ESPANOL_1227));
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    card((Rect){168,160,671,240},border,cream);
    settings_panel_heading(pane_x(pane_wide,180),170,pane_x(pane_wide,826)-pane_x(pane_wide,180),p,cc_text(CC_TX_SETUP_02));
    for(unsigned i=0;i<3;++i){
        Rect r=pane_rect(pane_wide,language_choice(i));
        shared_language_tile(r,p,view->settings_selected==i,
            cc_language_mode()==modes[i],i,cc_language_mode(),system,solid_style,true);
    }
    if(view->settings_notice[0])fit_label(170,412,661,1,muted,view->settings_notice);
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    draw_direction_caption(288,454,538,PAD_UP,PAD_DOWN,cc_text(CC_TX_MOVE_APPLY_WITH_A_0613),muted);
#include "workspace_end.inc"
}

static void draw_controller_settings(const UiView *view)
{
#include "workspace_begin.inc"
    if(!sc_partial_rows){
    draw_proto_shell(view,7);draw_notch(view);
    label(168,78,670,1,muted,cc_text(CC_TX_SETTINGS_INPUT_0106));
    action_icon(170,97,3,ICON_GAMEPAD,accent);
    label(208,96,608,3,ink,cc_text(CC_TX_CONTROLS_0314));
    fit_label(168,126,650,1,muted,cc_text(CC_TX_CONTROL_SETTINGS_DETAIL));
    }
    if(input_doc_last!=view->settings_selected){
        input_doc_pos=settings_document_reveal(input_doc_pos,controller_option_rect(view->settings_selected<CONTROL_SETTINGS_COUNT?view->settings_selected:0),150,CONTROL_DOC_H-10,CONTROL_SETTINGS_DOC_RANGE);
        input_doc_last=view->settings_selected;
    }
    const Rect panel={168,145,654,CONTROL_DOC_H};
    const Rect viewport={173,150,644,CONTROL_DOC_H-10};
    if(!sc_partial_rows)card(panel,border,cream); /* single parent, stationary rim */
    input_doc_pos=(int)sc_open(SC_INPUT_SETTINGS,viewport,1,1,CONTROL_DOC_H-10,0,CONTROL_DOC_H-10+CONTROL_SETTINGS_DOC_RANGE,(size_t)input_doc_pos);
    if(!sc_paint)sc_clip=pane_rect(pane_wide,viewport);
    const unsigned panel_clip=material_content_begin(pane_rect(pane_wide,panel),solid_style,false,false,0);
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    shared_controls_headings(pane_x(pane_wide,168+CONTROL_DOC_INSET),145-input_doc_pos,pane_x(pane_wide,822-CONTROL_DOC_INSET)-pane_x(pane_wide,168+CONTROL_DOC_INSET),p,cc_language_mode(),145,425);
    const int power_heading=145+CONTROL_POWER_HEADING-input_doc_pos;
    if(power_heading>=150&&power_heading+SETTINGS_SECTION_H<=425)
        settings_panel_heading(pane_x(pane_wide,168+CONTROL_DOC_INSET),power_heading,
            pane_x(pane_wide,822-CONTROL_DOC_INSET)-pane_x(pane_wide,168+CONTROL_DOC_INSET),p,cc_text(CC_TX_POWER_SECTION));
    for(unsigned i=0;i<CONTROL_SETTINGS_COUNT;++i){
        Rect r=settings_document_row(controller_option_rect(i),input_doc_pos);
        if(!settings_document_visible(r,145,CONTROL_DOC_H))continue;
        if(i<CONTROL_OPTION_COUNT)shared_control_tile(pane_rect(pane_wide,r),p,view->settings_selected==i, i,control_prefs,
            (notch_options&NOTCH_REDUCE_MOTION)!=0,view->gamepad_control,cc_language_mode(),solid_style);
        else{
            Rect q=pane_rect(pane_wide,r);bool focused=view->settings_selected==i;
            settings_panel_row(q,p,focused,i==CONTROL_POWER_SETTINGS);
            const unsigned scope=material_content_begin(q,solid_style,true,focused,1);
            pill((Rect){q.x+12,q.y+12,34,34},9,p->panel);
            action_icon(q.x+20,q.y+20,2,ICON_GAMEPAD,p->primary);
            fit_label(r.x+55,r.y+7,r.w-154,2,ink,cc_text(i==CONTROL_POWER_SETTINGS?CC_TX_POWER_MANAGEMENT:CC_TX_SENSOR_AUTO_TITLE));
            if(i==CONTROL_POWER_SETTINGS){
                fit_label(r.x+55,r.y+32,r.w-125,1,muted,cc_text(CC_TX_POWER_MANAGEMENT_DETAIL));
                action_icon(r.x+r.w-45,r.y+22,2,ICON_PLAY,accent);
            }else {
                const CcTextId detail=view->sensor_bar_status==REST_SENSOR_REQUESTED?CC_TX_SENSOR_REQUESTED:
                    view->sensor_bar_status==REST_SENSOR_FAILED?CC_TX_SENSOR_FAILED:
                    view->sensor_bar_auto?CC_TX_SENSOR_WAITING:CC_TX_SENSOR_AUTO_DETAIL;
                fit_label(r.x+55,r.y+32,r.w-145,1,muted,cc_text(detail));
                setting_switch((Rect){q.x+q.w-66,q.y+(q.h-28)/2,52,28},p,view->sensor_bar_auto,true);
            }
            material_content_end(scope);
        }
    }
    material_content_end(panel_clip);
    sc_close();
    if(sc_partial_rows)return;
    /* Shared scrollbar is drawn once by the HUD. No second baked rail. */
    shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);
    fit_label(284,441,550,1,muted,view->settings_notice[0]?view->settings_notice:cc_text(CC_TX_PRESS_A_OR_TAP_TO_CHANGE_LIVE_PREVIEW_0101));
    fit_label(284,459,550,1,muted,private_hand_kind==1?cc_text(CC_TX_LOCAL_PNG_POINTER_0816):
        private_hand_kind==2?cc_text(CC_TX_PRIVATE_TEST_REFERENCE_0867):cc_text(CC_TX_INCLUDED_ALTERNATE_POINTER_0817));
#include "workspace_end.inc"
    if(view->rest_controller_menu)draw_rest_controllers(view);
}

/* Physical drawing rectangles are shared with input. Use pane_rect once so
   artwork, labels, levels and switches align in both navigation modes. */
static bool sound_control_enabled(size_t i){
    return (i>=4&&i!=8)||(audio_has_tracks()&&audio_music_output_available());
}
static const char *music_order_label(MusicOrder order)
{
    const CcTextId labels[]={CC_TX_REST_ORDER_SHORT,CC_TX_ORDER_SHUFFLE,CC_TX_ORDER_MANUAL};
    return cc_text(labels[(unsigned)order%MUSIC_ORDER_COUNT]);
}
static const char *music_order_caption(void){return music_order_label(audio_music_order());}
static void order_arrow_head(int x,int y,uint32_t tone){for(int i=0;i<=6;++i){horizontal(x-i,y-i,3,tone);horizontal(x-i,y+i,3,tone);}}
static void music_order_icon(int x,int y,MusicOrder order,uint32_t tone)
{
    if(order==MUSIC_ORDER_SEQUENTIAL){
        for(int j=-1;j<=1;++j)horizontal(x-12,y+j,22,tone);order_arrow_head(x+10,y,tone);
    }else if(order==MUSIC_ORDER_SHUFFLE){
        for(int i=-10;i<=9;++i){horizontal(x+i,y+i*7/10,3,tone);horizontal(x+i,y-i*7/10,3,tone);}
        order_arrow_head(x+10,y-7,tone);order_arrow_head(x+10,y+7,tone);
    }else{
        for(int j=-1;j<=1;++j)horizontal(x-12,y+j,18,tone);order_arrow_head(x+6,y,tone);
        for(int i=-8;i<=8;++i)horizontal(x+11,y+i,3,tone);
    }
}
static void music_order_glyph(int x,int y,uint32_t tone){music_order_icon(x,y,audio_music_order(),tone);}
static const char *remote_sample_hint(void)
{
    switch(audio_remote_sample_status()){
    case REMOTE_SAMPLE_PENDING:return cc_text(CC_TX_REMOTE_SAMPLE_PENDING);
    case REMOTE_SAMPLE_SENT:return cc_text(CC_TX_REMOTE_SAMPLE_SENT);
    case REMOTE_SAMPLE_NO_REMOTE:return cc_text(CC_TX_REMOTE_SAMPLE_NO_REMOTE);
    case REMOTE_SAMPLE_MUTED:return cc_text(audio_remote_speaker_level()?CC_TX_REMOTE_SAMPLE_SYSTEM_MUTED:CC_TX_REMOTE_SAMPLE_MUTED);
    case REMOTE_SAMPLE_UNAVAILABLE:return cc_text(CC_TX_REMOTE_SAMPLE_UNAVAILABLE);
    default:return cc_text(CC_TX_REMOTE_SAMPLE_HINT);
    }
}
/* Shared slider geometry; focus enlarges its grab knob without changing outer
 * touch range. Physical coordinates keep the wide retráctil variant aligned. */
static void draw_audio_slider(Rect track,unsigned level,bool focus,uint32_t tone){
    if(level>100)level=100;
    const int cy=track.y+track.h/2,knob=focus?18:13,h=focus?9:6;
    const int x=track.x+track.w*(int)level/100;
    pill((Rect){track.x,cy-h/2,track.w,h},h/2,border);
    if(level)pill((Rect){track.x,cy-h/2,x-track.x,h},h/2,tone);
    pill((Rect){x-knob/2,cy-knob/2,knob,knob},knob/2,tone);
}
static void draw_sound_settings(const UiView *view){
#include "workspace_begin.inc"
    if(!sc_partial_rows){
    draw_proto_shell(view,7);draw_notch(view);
    label(168,78,670,1,muted,cc_text(CC_TX_SETTINGS_0154));
    action_icon(170,97,3,ICON_SPEAKER,accent);
    fit_label(208,96,608,3,ink,cc_text(CC_TX_SOUND_AND_VIBRATION_0992));
    fit_label(168,126,650,1,muted,cc_text(CC_TX_SOUND_SETTINGS_DETAIL));
    }
    if(sound_last!=view->settings_selected && view->settings_selected<SOUND_OPTION_COUNT){
        sound_pos=settings_document_reveal(sound_pos,player_controls[view->settings_selected],sound_viewport.y,sound_viewport.h,SOUND_DOC_RANGE);
        sound_last=view->settings_selected;
    }
    if(!sc_partial_rows)card(sound_viewport,border,cream); /* one surface; all sound groups are internal */
    sound_pos=(int)sc_open(SC_SETTINGS_OTHER,sound_viewport,1,1,sound_viewport.h,0,sound_viewport.h+SOUND_DOC_RANGE,(size_t)sound_pos);
    if(!sc_paint)sc_clip=pane_rect(pane_wide,sound_viewport);
    const unsigned panel_clip=material_content_begin(pane_rect(pane_wide,sound_viewport),solid_style,false,false,0);
    const int sy=sound_pos;
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    const CcTextId heads[]={CC_TX_SOUND_PLAYBACK,CC_TX_JUKEBOX_0907,CC_TX_EFFECTS_0383,CC_TX_SOUND_SECTION_OUTPUT};
    for(unsigned h=0;h<sizeof(heads)/sizeof(heads[0]);++h){
        int y=sound_heading_tops[h]-sy;
        if(y>=sound_viewport.y&&y+SETTINGS_SECTION_H<=sound_viewport.y+sound_viewport.h)
            settings_panel_heading(pane_x(pane_wide,180),y,pane_x(pane_wide,810)-pane_x(pane_wide,180),p,cc_text(heads[h]));
    }
    const bool output=audio_music_output_available(),has_music=audio_has_tracks()&&output;
    Rect pc=sound_display(player_card,sy);
    if(sound_visible(pc)){
        /* Transport belongs to the document, not another elevated panel. */
        draw_music_identity(pane_rect(pane_wide,sound_display(player_art,sy)));
        fit_label(282,209-sy,334,1,muted,cc_text(CC_TX_CURRENT_TRACK_0738));
        const char *track=audio_current();
        fit_label(282,235-sy,525,2,ink,*track?track:has_music?cc_text(CC_TX_CHOOSE_A_TRACK_0399):cc_text(CC_TX_NO_MUSIC_0956));
        Rect badge={644,206-sy,163,24};
        pill(badge,8,beige);
        fit_label(badge.x+9,badge.y+5,badge.w-18,1,ink,!output?cc_text(CC_TX_AUDIO_UNAVAILABLE_0192):!has_music?cc_text(CC_TX_LIBRARY_EMPTY_0213):
             audio_paused_music()?cc_text(CC_TX_PAUSED_0408):audio_music_read_waiting()?cc_text(CC_TX_RETRYING_SD_0870):audio_music_buffering()?cc_text(CC_TX_LOADING_AUDIO_0264):cc_text(CC_TX_PLAYING_0885));
    }
    const char *names[]={cc_text(CC_TX_PREVIOUS_0165),audio_paused_music()?cc_text(CC_TX_PLAY_0890):cc_text(CC_TX_PAUSE_0755),cc_text(CC_TX_NEXT_0932),
        cc_text(CC_TX_MUSIC_0621),cc_text(CC_TX_EFFECTS_0383),cc_text(CC_TX_VIBRATION_1069),cc_text(CC_TX_LIBRARY_0211),cc_text(CC_TX_ADD_FROM_SD_0150),
        audio_loop_music()?cc_text(CC_TX_REPEAT_ON_0884):cc_text(CC_TX_REPEAT_OFF_0883)};
    const char *bank_names[]={cc_text(CC_TX_BANK_ORIGINAL),"Qvantor","DAEDAL","NSFRL"};
    for(size_t i=0;i<SOUND_OPTION_COUNT;++i){
        Rect r=sound_display(player_controls[i],sy);if(!sound_visible(r))continue;
        bool allowed=sound_control_enabled(i),focus=view->settings_selected==i&&allowed;
        if(i<3||i==8){
            bool repeating=i==8&&audio_loop_music()&&allowed;
            settings_panel_choice(pane_rect(pane_wide,r),p,focus,repeating,allowed);
            const int cy=r.y+r.h/2,cx=pane_x(pane_wide,r.x+19);
            uint32_t tone=!allowed?muted:repeating?accent:ink;
            if(i==1){if(audio_paused_music())action_icon(r.x+11,cy-8,2,ICON_PLAY,tone);else player_pause_glyph(cx,cy,tone);}
            else if(i==8)player_repeat_glyph(cx,cy,tone);
            else player_skip_glyph(cx,cy,i==2,tone);
            fit_label(r.x+35,cy-7,r.w-42,1,tone,names[i]);
            continue;
        }
        if((i>=3&&i<=5)||i==10){
            settings_panel_row(pane_rect(pane_wide,r),p,focus,i!=5);
            const uint32_t tone=allowed?ink:muted;
            pill((Rect){r.x+9,r.y+8,33,32},8,beige);
            if(i==5)action_icon(r.x+13,r.y+12,3,ICON_VIBRATE,tone);
            else action_icon(r.x+17,r.y+16,2,ICON_SPEAKER,tone);
            fit_label(r.x+53,r.y+5,i==10?276:204,2,tone,i==10?cc_text(CC_TX_SOUND_REMOTE_TITLE):names[i]);
            const CcTextId hints[]={CC_TX_SOUND_MUSIC_HINT,CC_TX_SOUND_EFFECT_HINT,CC_TX_SOUND_RUMBLE_HINT};
            fit_label(r.x+53,r.y+27,255,1,muted,i==10?remote_sample_hint():cc_text(hints[i-3]));
            const int level=i==10?(int)audio_remote_speaker_level():audio_level(i-3);
            draw_audio_slider(pane_rect(pane_wide,volume_track(r)),(unsigned)level,focus||view->audio_slider_active==(unsigned)(i==10?4:i-2),allowed?accent:muted);
            char value[16];snprintf(value,sizeof value,"%d%%",level);
            fit_label(r.x+545,r.y+10,75,2,tone,value);
            continue;
        }
        const Rect actual=pane_rect(pane_wide,r);
        if(i==6||i==7){
            settings_panel_tile(actual,p,focus,i==6?ICON_SPEAKER:ICON_FOLDER,names[i],
                cc_text(i==6?CC_TX_SOUND_LIBRARY_HINT:CC_TX_SOUND_IMPORT_HINT));
        }else if(i==11){
            settings_panel_row(actual,p,focus,false);
            action_icon(r.x+15,r.y+20,2,ICON_SPEAKER,accent);
            fit_label(r.x+46,r.y+7,r.w-124,2,ink,cc_text(CC_TX_SOUND_SHARED_TITLE));
            fit_label(r.x+46,r.y+33,r.w-124,1,muted,cc_text(audio_shared_playback()?CC_TX_AUDIO_SHARED_ON:CC_TX_AUDIO_SHARED_OFF));
            setting_switch_keyed((Rect){actual.x+actual.w-66,actual.y+(actual.h-28)/2,52,28},p,audio_shared_playback(),true,0);
        }else if(i==9){
            settings_panel_tile(actual,p,focus,ICON_GEAR,cc_text(CC_TX_EFFECTS_CUSTOMIZE),bank_names[audio_effect_bank()%4]);
        }else if(i==12){
            settings_panel_row(actual,p,focus,true);
            pill((Rect){r.x+9,r.y+8,33,32},8,beige);
            music_order_glyph(pane_x(pane_wide,r.x+25),r.y+24,accent);
            fit_label(r.x+53,r.y+5,270,2,ink,cc_text(CC_TX_MUSIC_ORDER_TITLE));
            fit_label(r.x+53,r.y+27,270,1,muted,cc_text(CC_TX_MUSIC_ORDER_HINT));
            card((Rect){r.x+332,r.y+5,285,38},focus?accent:border,beige);
            draw_pad_button(r.x+341,r.y+13,PAD_LEFT,pad_colors(false));
            fit_label(r.x+378,r.y+15,200,1,ink,music_order_caption());
            draw_pad_button(r.x+582,r.y+13,PAD_RIGHT,pad_colors(false));
        }
    }
    material_content_end(panel_clip);
    sc_close();
    if(sc_partial_rows)return;
    shortcut_id(sound_back,CC_TX_B_BACK_0208);
    if(view->settings_notice[0])fit_label(284,441,550,1,ink,cc_tr(view->settings_notice));
    else if(!output||!has_music)fit_label(284,441,550,1,muted,!output?cc_text(CC_TX_AUDIO_UNAVAILABLE_RESTART_CREAMCLOUD_0194):cc_text(CC_TX_THE_LIBRARY_IS_EMPTY_ADD_A_TRACK_FROM_0539));
    else fit_label(284,441,550,1,muted,cc_text(CC_TX_SOUND_LEVEL_HINT));
    draw_direction_caption(284,459,550,PAD_UP,PAD_DOWN,cc_text(CC_TX_MOVE_APPLY_WITH_A_0613),muted);
#include "workspace_end.inc"
}

static const char *effect_choice_caption(unsigned choice)
{
    const char *banks[]={cc_text(CC_TX_GENERAL_1219),cc_text(CC_TX_BANK_ORIGINAL),"Qvantor","DAEDAL","NSFRL",cc_text(CC_TX_EFFECTS_OFF)};
    return choice<AUDIO_EFFECT_CHOICE_COUNT?banks[choice]:banks[0];
}
static const char *effect_action_caption(unsigned i)
{
    static const CcTextId actions[]={
       CC_TX_EFFECT_KEY,CC_TX_EFFECT_MOVE,CC_TX_EFFECT_CONFIRM,CC_TX_EFFECT_BACK,
       CC_TX_EFFECT_START,CC_TX_EFFECT_SUCCESS,CC_TX_EFFECT_ERROR,CC_TX_EFFECT_OPEN,
       CC_TX_EFFECT_TAB,CC_TX_EFFECT_MARK,CC_TX_EFFECT_UNMARK,CC_TX_EFFECT_SEARCH,
       CC_TX_EFFECT_RESULTS,CC_TX_EFFECT_PROFILE,CC_TX_EFFECT_DISCONNECT,CC_TX_EFFECT_FAVORITE_ADD,
       CC_TX_EFFECT_FAVORITE_REMOVE,CC_TX_EFFECT_SHIFT_ON,CC_TX_EFFECT_SHIFT_OFF,CC_TX_EFFECT_ERASE,
       CC_TX_EFFECT_SPACE,CC_TX_EFFECT_EMPTY
    };
    return i<sizeof(actions)/sizeof(actions[0])?cc_text(actions[i]):"";
}
static void draw_effect_settings(const UiView *view)
{
#include "workspace_begin.inc"
    if(!sc_partial_rows){
        draw_proto_shell(view,7);draw_notch(view);
        label(168,78,670,1,muted,cc_text(CC_TX_SOUND_AND_VIBRATION_0992));
        action_icon(170,97,3,ICON_SPEAKER,accent);
        fit_label(208,96,608,3,ink,cc_text(CC_TX_EFFECTS_CUSTOMIZE));
        fit_label(168,126,650,1,muted,cc_text(CC_TX_EFFECTS_HINT));
        card((Rect){168,141,654,289},border,cream);
    }
    size_t first=sc_open(SC_SETTINGS_OTHER,effects_view,54,1,EFFECT_SETTINGS_ROWS,0,EFFECT_SETTINGS_COUNT,effects_first(view->settings_selected));
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    for(size_t i=0;i<EFFECT_SETTINGS_ROWS+sc_extra && first+i<EFFECT_SETTINGS_COUNT;++i){
        size_t index=first+i;Rect row=sc_box(effects_row(i));bool focus=index==view->settings_selected;
        settings_panel_row(pane_rect(pane_wide,row),p,focus,index+1<EFFECT_SETTINGS_COUNT);
        pill((Rect){row.x+8,row.y+7,34,34},8,beige);
        static const Icon actions[SOUND_REST_POUR]={ICON_STYLUS,ICON_MOTION,ICON_CHECK,ICON_BACK,ICON_PLAY,ICON_CHECK,ICON_STOP,
            ICON_FOLDER,ICON_FILE,ICON_CHECK,ICON_TRAY,ICON_SEARCH,ICON_INFO,ICON_MII,ICON_NETWORK,ICON_CHECK,ICON_TRASH,
            ICON_STYLUS,ICON_MOTION,ICON_TRASH,ICON_FILE,ICON_EMPTY_MEDIA};
        action_icon(row.x+17,row.y+16,2,index==0?ICON_SPEAKER:index==1?ICON_GEAR:actions[index-2],accent);
        if(!index){
            fit_label(row.x+52,row.y+6,275,2,ink,cc_text(CC_TX_SOUND_EFFECT_HINT));
            fit_label(row.x+52,row.y+28,275,1,muted,cc_text(CC_TX_EFFECTS_VOLUME));
            const int level=audio_level(1);
            draw_audio_slider(pane_rect(pane_wide,volume_track(row)),(unsigned)level,focus||view->audio_slider_active==2,accent);
            char value[16];snprintf(value,sizeof value,"%d%%",level);
            fit_label(row.x+545,row.y+10,75,2,ink,value);
        }else if(index==1){
            fit_label(row.x+52,row.y+6,275,2,ink,cc_text(CC_TX_SOUND_BANK_TITLE));
            fit_label(row.x+52,row.y+28,275,1,muted,cc_text(CC_TX_EFFECTS_DEFAULT_BANK));
            draw_pad_button(row.x+330,row.y+13,PAD_LEFT,pad_colors(false));
            draw_pad_button(row.x+588,row.y+13,PAD_RIGHT,pad_colors(false));
            fit_label(row.x+367,row.y+14,210,2,accent,effect_choice_caption(audio_effect_bank()+1));
        }else{
            SoundCue cue=(SoundCue)(index-2);const unsigned choice=audio_effect_choice(cue);
            fit_label(row.x+52,row.y+7,275,2,ink,effect_action_caption(index-2));
            fit_label(row.x+52,row.y+29,294,1,muted,choice==AUDIO_EFFECT_DEFAULT?effect_choice_caption(audio_effect_bank()+1):cc_text(CC_TX_EFFECTS_OVERRIDE));
            draw_pad_button(row.x+320,row.y+13,PAD_LEFT,pad_colors(false));
            draw_pad_button(row.x+524,row.y+13,PAD_RIGHT,pad_colors(false));
            fit_label(row.x+356,row.y+14,158,2,choice==AUDIO_EFFECT_OFF?muted:accent,effect_choice_caption(choice));
            Rect preview=effects_preview(row);card(preview,border,beige);
            action_icon(preview.x+19,preview.y+10,2,ICON_PLAY,choice==AUDIO_EFFECT_OFF?muted:accent);
        }
    }
    sc_close();
    if(!sc_partial_rows){
        shortcut_id(sound_back,CC_TX_B_BACK_0208);
        fit_label(286,441,548,1,muted,view->settings_notice[0]?view->settings_notice:cc_text(CC_TX_EFFECTS_FOOTER));
        draw_direction_caption(286,459,548,PAD_LEFT,PAD_RIGHT,cc_text(CC_TX_EFFECTS_ADJUST),muted);
    }
#include "workspace_end.inc"
}

static void draw_saved_shelf_card(Rect,bool,const SaveItem*,bool,bool,const Palette*,Icon);
static void draw_saved_shelf_filters(const UiView *view,bool preview){
    const CcTextId locations[]={CC_TX_SAVE_LOCATION_ALL,CC_TX_SAVE_LOCATION_MLC,CC_TX_SAVE_LOCATION_USB};
    unsigned location=preview?0:saves_location_filter();
    shortcut_state_id(saved_display(proto_save_location),locations[location%SAVE_LOCATION_COUNT],!preview&&(view->save_control==4||location));
}
static void draw_saved_shelf_heading(const UiView *view,bool preview){
    Rect title=saved_display((Rect){169,82,220,42});
    fit_label(title.x,title.y,title.w,1,muted,cc_text(preview?CC_TX_PREVIEW_1083:CC_TX_LOCAL_LIBRARY_0209));
    fit_label(title.x,title.y+16,title.w,3,ink,cc_text(CC_TX_SAVED_GAMES_0481));
    if(preview)return; /* options are illustrative only; no hit or misleading button */
    shortcut_state_id(saved_display(proto_save_search),CC_TX_X_SEARCH_1101,view->save_control==1);
    shortcut_state_id(saved_display(proto_save_favs),!preview&&saves_favorites_only()?CC_TX_Y_VIEW_ALL_1140:CC_TX_Y_FAVORITES_1133,
        !preview&&(view->save_control==2||saves_favorites_only()));
    shortcut_state_id(saved_display(proto_save_accounts),CC_TX_R_ACCOUNTS_0828,!preview&&view->save_control==3);
}
static void draw_saved_layout(const UiView *view)
{
    draw_proto_shell(view,7);draw_notch(view);draw_saved_shelf_heading(view,true);
    const bool grid=view->saved_preview_grid;
    const size_t cursor=view->saved_preview_cursor<UI_SAVE_LAYOUT_EXAMPLES?view->saved_preview_cursor:UI_SAVE_LAYOUT_EXAMPLES-1u;
    const unsigned slots=saved_layout_slots(grid);
    const size_t first=sc_open(SC_SAVE_PREVIEW,(Rect){compact_drawer?48:169,140,compact_drawer?796:669,251},
        compact_drawer?(grid?132:199):(grid?112:169),grid?SAVE_GRID_ROWS:1,
        grid?SAVE_GRID_COLUMNS:PROTO_SAVE_SLOTS,1,UI_SAVE_LAYOUT_EXAMPLES,saved_layout_first(grid,cursor));
    static const CcTextId demos[]={
        CC_TX_CIRCUIT_0281, CC_TX_ISLAND_0520, CC_TX_STADIUM_0446, CC_TX_FOREST_0220, CC_TX_RALLY_1232, CC_TX_LIGHTHOUSE_0463, CC_TX_ORBIT_1198, CC_TX_CASTLE_0277, CC_TX_AURORA_1233,
        CC_TX_DUNES_0379, CC_TX_BRIDGE_0805, CC_TX_REEF_0191, CC_TX_VALLEY_1043, CC_TX_PORT_0806, CC_TX_SUMMIT_0339, CC_TX_CITY_0282, CC_TX_LAKE_0556, CC_TX_GARDEN_0521
    };
    _Static_assert(sizeof(demos)/sizeof(*demos)==UI_SAVE_LAYOUT_EXAMPLES,"preview sample count");
    const unsigned color_ids[]={2,1,5,3,6,4,0};
    static const Icon icons[]={ICON_MOTION,ICON_PHOTO,ICON_HOME,ICON_GAMEPAD,ICON_PLAY,ICON_NETWORK};
    /* Same title/cover/card geometry and selected state as the actual shelf.
       Fictional titles and covers, no storage reads or changes in this preview. */
    static SaveItem demo;
    for(unsigned i=0;i<slots+sc_extra && first+i<UI_SAVE_LAYOUT_EXAMPLES;++i){
        const size_t index=first+i;
        snprintf(demo.name,sizeof(demo.name),"%s \xC2\xB7 %s",cc_text(demos[index]),index%3?"USB":"Consola");
        draw_saved_shelf_card(sc_box(saved_layout_card(i,grid)),grid,&demo,index==cursor,index%5==1,
            appearance_palette(color_ids[index%7],dark_mode),icons[index%6]);
    }
    sc_close();
    if(ui_saved_preview_move(grid,cursor,0,0,-1)!=cursor)direction_button(saved_display(saved_layout_prev),false);
    if(ui_saved_preview_move(grid,cursor,0,0,1)!=cursor)direction_button(saved_display(saved_layout_next),true);
    char marker[100];
    if(grid)snprintf(marker,sizeof(marker),cc_text(CC_TX_PAGE_U_U_U_OF_U_GAMES_0819),(unsigned)(cursor/slots+1),
        (UI_SAVE_LAYOUT_EXAMPLES+slots-1)/slots,(unsigned)cursor+1,UI_SAVE_LAYOUT_EXAMPLES);
    else snprintf(marker,sizeof(marker),cc_text(CC_TX_U_U_GAMES_0019),(unsigned)cursor+1,UI_SAVE_LAYOUT_EXAMPLES);
    /* Search, favorites, accounts and location are not usable here. */
    Rect status=saved_display((Rect){232,409,540,22});
    setup_copy(status,1,muted,marker,true);
    const Rect options[]={saved_layout_carousel,saved_layout_grid};
    const CcTextId modes[]={CC_TX_CAROUSEL_0276,CC_TX_GRID_0330};
    const CcTextId amounts[]={CC_TX_4_GAMES_ONE_ROW_0048,CC_TX_12_GAMES_2_ROWS_OF_6_0045};
    for(unsigned m=0;m<2;++m){
        Rect r=saved_display(options[m]);bool chosen=grid==(m!=0),applied=save_grid_mode==(m!=0);
        settings_panel_choice(r,appearance_material_palette(current_theme,dark_mode,solid_style),chosen,applied,true);
        int pad=render_wiimote?10:40;
        if(!render_wiimote)draw_pad_button(r.x+8,r.y+13,m?PAD_R:PAD_L,pad_colors(chosen));
        fit_label(r.x+pad,r.y+7,r.w-pad-25,2,ink,cc_text(modes[m]));
        fit_label(r.x+pad,r.y+30,r.w-pad-7,1,muted,cc_text(amounts[m]));
        if(applied) action_icon(r.x+r.w-20,r.y+10,2,ICON_CHECK,green);
    }
    shortcut_id(saved_display(proto_settings_back),CC_TX_B_BACK_0208);
    shortcut_state_id(saved_display(saved_layout_apply),CC_TX_A_APPLY_LAYOUT_0059,grid!=save_grid_mode);
}

enum { UPDATE_NOTES_WIDTH=597 }; /* reader width stays independent of rail */
static int cloud_measure(const char*,int);
static int cloud_font_height(int size);
static size_t cloud_line(char line[192],const char *text,int width,int size);
static void cloud_top_label(int x,int top,int width,int size,uint32_t color,const char *text);
static int cloud_wrap(int x,int y,int width,int size,uint32_t color,const char *text,int max_lines);

typedef struct {
    char raw[sizeof(((UpdateView *)0)->notes)],text[sizeof(((UpdateView *)0)->notes)];
    uint16_t offset[sizeof(((UpdateView *)0)->notes)];
    size_t count;int width;
} UpdateNotes;
static UpdateNotes update_notes_cache;

static void update_notes_index(const char *notes,int width)
{
    UpdateNotes *cache=&update_notes_cache;
    if(cache->width==width&&!strcmp(notes,cache->raw))return;
    cache->width=width;
    snprintf(cache->raw,sizeof(cache->raw),"%s",notes);
    memcpy(cache->text,cache->raw,sizeof(cache->text));
    /* Accept CRLF release notes without rendering carriage returns. */
    for(char *p=cache->text;*p;++p)
        if(*p=='\r')*p=' ';
    cache->count=0;
    const char *cur=cache->text;
    while(*cur && cache->count<sizeof(cache->offset)/sizeof(cache->offset[0])) {
        char row[192];
        const size_t n=cloud_line(row,cur,width,1);
        if(!n)break;
        cache->offset[cache->count++]=(uint16_t)(cur-cache->text);
        cur+=n;
    }
}
static int update_notes_pitch(void){int h=cloud_font_height(1);return (h>0&&h<=128?h:7)+2;}
static unsigned update_reader_visible(void){return (unsigned)update_reader_body.h/(unsigned)update_notes_pitch();}
size_t ui_update_full_limit(const UiView *view){
    const char *notes=view->update_notes_current?update_installed_notes():update_view()->notes;
    update_notes_index(*notes?notes:cc_text(CC_TX_UP_NO_NOTES),UPDATE_NOTES_WIDTH);
    unsigned rows=update_reader_visible();
    return update_notes_cache.count>rows?update_notes_cache.count-rows:0;
}
static const char *update_phase_title(UpdatePhase phase)
{
    switch(phase) {
    case UPDATE_CHECKING:return cc_text(CC_TX_CHECKING_FOR_UPDATES_0225);
    case UPDATE_CURRENT:return cc_text(CC_TX_YOU_HAVE_THE_LATEST_VERSION_1023);
    case UPDATE_AVAILABLE:return cc_text(CC_TX_UPDATE_AVAILABLE_0145);
    case UPDATE_DOWNLOADING:return cc_text(CC_TX_DOWNLOADING_PACKAGE_0355);
    case UPDATE_VERIFYING:return cc_text(CC_TX_VERIFYING_PACKAGE_1061);
    case UPDATE_INSTALLING:return cc_text(CC_TX_SAVING_NEW_VERSION_0485);
    case UPDATE_READY:return cc_text(CC_TX_NEW_VERSION_READY_0716);
    case UPDATE_ERROR:return cc_text(CC_TX_UPDATE_INCOMPLETE_0647);
    default:return cc_text(CC_TX_CHECK_FOR_A_NEW_VERSION_0223);
    }
}
static const char *update_action_title(const UiView *view)
{
    switch(ui_update_primary(view)) {
    case UI_UPDATE_CHECK:return update_view()->phase==UPDATE_ERROR?cc_text(CC_TX_A_RETRY_CHECK_0082):cc_text(CC_TX_A_CHECK_FOR_UPDATES_0061);
    case UI_UPDATE_INSTALL:return cc_text(update_view()->downgrade?CC_TX_UP_CONFIRM_OLDER:CC_TX_A_DOWNLOAD_AND_INSTALL_0071);
    case UI_UPDATE_CANCEL:return cc_text(CC_TX_A_CANCEL_0062);
    case UI_UPDATE_EXIT:return cc_text(CC_TX_A_RETURN_TO_WII_U_MENU_0091);
    default:return NULL;
    }
}
/* A stage rail is not an interactive row. Keep its exact material backing
 * and repaint this small band only while a genuine phase transition runs. */
enum { UP_MOTION_NONE,UP_MOTION_RAIL,UP_MOTION_DISCOVERY };
static const Rect up_stage_band={30,198,794,76},up_discovery_band={68,32,59,61};
static UpdateStageMotion up_stage_motion;
static UpdateDiscoveryMotion up_discovery_motion;
static uint64_t up_motion_sample_ms;
static struct {Rect area;unsigned mode;bool valid;uint32_t pixels[794*76];} up_motion_cache;
/* Independent note-card layer: preserve the status card's existing shadow
 * underneath, and never repaint the complete scene on a choreography tick. */
static const Rect up_notes_band={0,318,854,102};
static struct {bool valid;uint32_t pixels[854*102];} up_notes_cache;
static uint64_t up_notes_sample_ms;
static char up_notes_version[sizeof(((UpdateView*)0)->version)];
static bool up_notes_older;
static bool update_notes_visible(const UiView *v){
    return !v->update_layer&&ui_update_sheet(v)==3&&update_view()->phase!=UPDATE_READY;
}
/* Network setup or a rejected local preparation can fail before a worker
 * exists. These are the explicit localized failures set by update_input,
 * not an inferred network outcome. Preserve the real backend phase so its
 * available retry/consent action is untouched. */
static UpdatePhase update_display_phase(const UiView *v,UpdatePhase *failed){
    const UpdateView *u=update_view();*failed=u->failed_phase;
    if(u->phase==UPDATE_ERROR||u->phase==UPDATE_READY||update_ui_busy(u->phase)||!v->settings_notice[0])return u->phase;
    if(!strcmp(v->settings_notice,cc_text(CC_TX_OFFLINE_CHECK_THE_WII_U_CONNECTION_AND_0965))||
       !strcmp(v->settings_notice,cc_text(CC_TX_COULD_NOT_START_SEARCH_0683))){
        *failed=UPDATE_CHECKING;return UPDATE_ERROR;
    }
    if(!strcmp(v->settings_notice,cc_text(CC_TX_COULD_NOT_PREPARE_THE_DOWNLOAD_CHECK_T_0695))){
        *failed=UPDATE_DOWNLOADING;return UPDATE_ERROR;
    }
    return u->phase;
}
static unsigned update_motion_mode(const UiView *v){
    if(v->setup.active||v->online_exporting)return UP_MOTION_NONE;
    if(update_view()->phase==UPDATE_READY)return update_is_recovery()?UP_MOTION_NONE:UP_MOTION_RAIL;
    if(v->update_layer==UPDATE_LAYER_OFFER)return UP_MOTION_DISCOVERY;
    return !v->update_layer&&ui_update_sheet(v)==3?UP_MOTION_RAIL:UP_MOTION_NONE;
}
static bool update_motion_due(const UiView *v){
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)!=0;
    if(reduce)return false;
    const unsigned mode=update_motion_mode(v);
    if(mode==UP_MOTION_DISCOVERY)return !up_discovery_motion.active||!up_discovery_motion.settled;
    if(mode==UP_MOTION_RAIL){
        UpdatePhase failed;const UpdatePhase phase=update_display_phase(v,&failed);
        return !up_stage_motion.initialized||up_stage_motion.phase!=phase||
            up_stage_motion.failed_phase!=failed||update_stage_due(&up_stage_motion,false)||
            (update_notes_visible(v)&&(!up_notes_motion.initialized||
                up_notes_motion.to!=(update_has_selected_notes(update_view())?1000u:0u)||
                update_notes_due(&up_notes_motion,false)));
    }
    return false;
}
static void update_motion_save(Rect area,unsigned mode){
    if(capture)return;
    up_motion_cache.area=area;up_motion_cache.mode=mode;up_motion_cache.valid=true;
    for(int y=0;y<area.h;++y)memcpy(up_motion_cache.pixels+(size_t)y*area.w,
        canvas+(area.y+y)*WIDTH+area.x,(size_t)area.w*4);
}
static void update_motion_restore(void){
    const Rect a=up_motion_cache.area;
    for(int y=0;y<a.h;++y)memcpy(canvas+(a.y+y)*WIDTH+a.x,
        up_motion_cache.pixels+(size_t)y*a.w,(size_t)a.w*4);
}
static void draw_update_stage_nodes(const UpdateStageMotion *motion,uint64_t now,bool reduced){
    const UpdateStageState v=motion->stage;
    const char *steps[]={cc_text(CC_TX_UP_CHECKING_STAGE),cc_text(CC_TX_DOWNLOADING_0353),
        cc_text(CC_TX_UP_VERIFYING_STAGE),cc_text(CC_TX_UP_SD_STAGE)};
    const Icon marks[]={ICON_SEARCH,ICON_TRAY,ICON_CHECK,ICON_SAVE};
    const uint32_t problem=dark_mode?0xFFAB9EFF:0x982F27FF;
    UpdateStageNode node[UPDATE_STAGE_COUNT];
    for(unsigned i=0;i<v.visible;++i)node[i]=update_stage_node(motion,i,now,reduced);
    /* Only draw a connector as the next real stage becomes visible. */
    for(unsigned i=1;i<v.visible;++i){
        const int width=(node[i].x-node[i-1].x)*(int)node[i].connector/1000;
        if(width>0)pill((Rect){node[i-1].x,223,width,3},2,
            (int)i==v.failed?problem:i<v.completed?green:accent);
    }
    for(unsigned i=0;i<v.visible;++i){
        const int cx=node[i].x;
        const bool done=i<v.completed,active=(int)i==v.active,failed=(int)i==v.failed;
        const uint32_t tint=failed?problem:done?green:active?accent:muted;
        const int radius=17*(int)node[i].scale/100;
        pill((Rect){cx-radius,225-radius,radius*2,radius*2},radius,
             failed||active?tint:icon_mix(cream,tint,65));
        if(active||failed)pill((Rect){cx-radius+3,228-radius,radius*2-6,radius*2-6},radius-3,cream);
        if(failed){
            /* Explicit failure mark: red X, never a checked completion. */
            for(int k=-6;k<=6;++k){
                horizontal(cx+k-1,225+k,3,problem);
                horizontal(cx-k-1,225+k,3,problem);
            }
        }else action_icon(cx-8,217,2,done?ICON_CHECK:marks[i],tint);
        if(active&&motion->phase==UPDATE_CHECKING&&!reduced){
            const uint64_t elapsed=now>=motion->started?now-motion->started:0;
            for(int trail=5;trail>=0;--trail){
                const UpdateCheckDot dot=update_check_dot(elapsed,(unsigned)trail);
                const int d=(int)dot.diameter;
                pill((Rect){cx+dot.x-d/2,225+dot.y-d/2,d,d},d/2,
                    icon_mix(cream,accent,dot.intensity));
            }
        }
        if(node[i].label){
            const uint32_t label_tone=icon_mix(cream,active?ink:tint,node[i].label*255/1000);
            const int l=cx-94<34?34:cx-94,r=cx+94>820?820:cx+94;
            const char *label=motion->phase==UPDATE_IDLE&&i==0?cc_text(CC_TX_CHECK_0287):steps[i];
            centered_notch_label(cx,l,r,252,1,label_tone,label);
        }
    }
}
static void draw_update_stage_rail(const UiView *v){
    UpdatePhase failed;const UpdatePhase phase=update_display_phase(v,&failed);
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    const bool visible=update_motion_mode(v)==UP_MOTION_RAIL;
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)||!visible||capture;
    UpdateStageMotion copy=up_stage_motion,*m=capture?&copy:&up_stage_motion;
    update_stage_sync(m,phase,failed,now,reduce);
    if(visible){update_motion_save(up_stage_band,UP_MOTION_RAIL);if(!capture)up_motion_sample_ms=now;}
    draw_update_stage_nodes(m,now,reduce);
}
/* One short arrival pulse on the actual discovered-update icon. Nothing
 * waits for the animation, and the buttons remain in their real positions. */
static void draw_update_discovery_badge(uint64_t now,bool reduced){
    const unsigned age=reduced?UPDATE_PULSE_MS:update_discovery_age(&up_discovery_motion,now);
    const int extra=5*(int)update_pulse(age,UPDATE_PULSE_MS)/1000;
    pill((Rect){76-extra,41-extra,43+extra*2,43+extra*2},12+extra,icon_mix(cream,accent,43+(unsigned)extra*10));
    action_icon(86,51,3,ICON_TRAY,accent);
}
static void draw_update_offer_animated_icon(void){
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    const bool reduced=(notch_options&NOTCH_REDUCE_MOTION)!=0||capture;
    if(!capture)update_discovery_sync(&up_discovery_motion,true,now,reduced);
    update_motion_save(up_discovery_band,UP_MOTION_DISCOVERY);
    if(!capture)up_motion_sample_ms=now;
    draw_update_discovery_badge(now,reduced);
}
/* Paint a note action as a full-width tile or a half tile. Keep title
 * and version on one visual axis, but allocate each its own text extent. */
static void draw_update_note_content(Rect r,const char *title,const char *version,PadButton key){
    const int cy=r.y+r.h/2;
    action_icon(r.x+16,cy-12,3,ICON_INFO,accent);
    const int key_x=r.x+50;
    draw_pad_button(key_x,cy-11,key,pad_colors(false));
    const int text_x=key_x+pad_width(key)+9;
    const int version_right=r.x+r.w-42;
    const int available=version_right-text_x;
    int vw=cloud_measure(version,1);
    if(vw>available)vw=available;
    const int version_x=version_right-vw;
    const int title_w=version_x-text_x-12;
    /* Ordinary version tags fit the same horizontal axis. For unusually
     * long tags use two separated rows instead of truncating the action. */
    if(title_w>=cloud_measure(title,2)){
        fit_label(text_x,cy-7,title_w,2,ink,title);
        if(vw>0)fit_label(version_x,cy-3,vw,1,muted,version);
    }else if(available>0){
        fit_label(text_x,cy-20,available,2,ink,title);
        if(vw>0)fit_label(version_x,cy+10,vw,1,muted,version);
    }
    draw_touch_chevron(r.x+r.w-20,cy,true,accent);
}
static void draw_update_note_cards(const UiView *v,uint64_t now,bool reduced){
    const UpdateView *u=update_view();
    const bool selected=update_has_selected_notes(u);
    const unsigned split=update_notes_split(&up_notes_motion,now,reduced);
    const UpdateNotesWidths widths=update_notes_widths(split);
    const Rect a={update_notes_open.x,update_notes_open.y,(int)widths.left,update_notes_open.h};
    const Rect b={update_notes_open.x+update_notes_open.w-(int)widths.right,update_notes_open.y,(int)widths.right,update_notes_open.h};
    const bool divided=selected||split!=0;
    /* Bound both the full draw and partial repaint to the same layer. A
     * directional left shadow from the growing card cannot stain its sibling. */
    const Rect layer_clip=sc_clip;
    sc_clip=up_notes_band;
    if(b.w>=12){
        card(b,accent,icon_mix(cream,accent,20));
        /* Retain the selected tile's right-aligned content as it slides
         * under the actual growing clip. No drawing into its neighbour. */
        const Rect old=sc_clip;
        const Rect final={update_notes_open.x+update_notes_open.w-(UPDATE_NOTES_W-UPDATE_NOTES_GAP)/2,
            b.y,(UPDATE_NOTES_W-UPDATE_NOTES_GAP)/2,b.h};
        sc_clip=b;
        draw_update_note_content(final,cc_text(up_notes_older?CC_TX_UP_NOTES_SELECTED_CARD:CC_TX_UP_NOTES_NEW_CARD),
            up_notes_version,v->wiimote_control?PAD_Y:PAD_R);
        sc_clip=old;
    }
    card(a,accent,icon_mix(cream,accent,20));
    draw_update_note_content(a,cc_text(divided?CC_TX_UP_NOTES_INSTALLED_CARD:CC_TX_UP_VIEW_NOTES_ACTION),CREAM_UPDATE_VERSION,
        v->wiimote_control?PAD_X:PAD_L);
    sc_clip=layer_clip;
    if(!capture){up_notes_motion.painted=split;up_notes_sample_ms=now;}
}
static void draw_update_notes_actions(const UiView *v){
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    const bool visible=update_notes_visible(v);
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)||!visible||capture;
    const UpdateView *u=update_view();
    const bool selected=update_has_selected_notes(u);
    if(capture){
        /* Capture must not advance an in-flight geometry or overwrite the
         * pointer's last-presented hit rect. */
        UpdateNotesMotion saved=up_notes_motion;
        char version[sizeof(up_notes_version)];memcpy(version,up_notes_version,sizeof(version));
        const bool older=up_notes_older;
        update_notes_sync(&up_notes_motion,selected,now,true);
        if(selected){snprintf(up_notes_version,sizeof(up_notes_version),"%s",u->version);up_notes_older=u->downgrade;}
        draw_update_note_cards(v,now,true);
        up_notes_motion=saved;memcpy(up_notes_version,version,sizeof(version));up_notes_older=older;
        return;
    }
    if(selected){snprintf(up_notes_version,sizeof(up_notes_version),"%s",u->version);up_notes_older=u->downgrade;}
    update_notes_sync(&up_notes_motion,selected,now,reduce);
    if(visible){
        for(int y=0;y<up_notes_band.h;++y)memcpy(up_notes_cache.pixels+(size_t)y*up_notes_band.w,
            canvas+(up_notes_band.y+y)*WIDTH+up_notes_band.x,(size_t)up_notes_band.w*4);
        up_notes_cache.valid=true;
    }
    draw_update_note_cards(v,now,reduce);
}
/* Called only on lightweight animation ticks in the modal, after its static
 * content has been uploaded. No worker data, selection, or full-screen
 * blur/snapshot is modified. */
static bool update_motion_partial(const UiView *v){
    const unsigned mode=update_motion_mode(v);
    if(!mode||!up_motion_cache.valid||up_motion_cache.mode!=mode||!update_motion_due(v))return false;
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    if(mode==UP_MOTION_RAIL){
        UpdatePhase failed;const UpdatePhase phase=update_display_phase(v,&failed);
        if(up_stage_motion.phase!=phase||up_stage_motion.failed_phase!=failed)return false;
    }
    bool full_upload=false;
    const bool notes=update_notes_visible(v)&&up_notes_cache.valid&&update_notes_due(&up_notes_motion,false);
    if(mode!=UP_MOTION_RAIL||update_stage_due(&up_stage_motion,false)){
        update_motion_restore();up_motion_sample_ms=now;
        if(mode==UP_MOTION_RAIL)draw_update_stage_nodes(&up_stage_motion,now,false);
        else draw_update_discovery_badge(now,false);
        if(renderer){
            Rect r=up_motion_cache.area;SDL_Rect band={r.x,r.y,r.w,r.h};
            full_upload=!upload_scene_part(&band,canvas+(size_t)r.y*WIDTH+r.x);
        }
    }
    if(notes){
        for(int y=0;y<up_notes_band.h;++y)memcpy(canvas+(up_notes_band.y+y)*WIDTH+up_notes_band.x,
            up_notes_cache.pixels+(size_t)y*up_notes_band.w,(size_t)up_notes_band.w*4);
        draw_update_note_cards(v,now,false);
        if(renderer){
            const Rect r=up_notes_band;SDL_Rect band={r.x,r.y,r.w,r.h};
            if(!upload_scene_part(&band,canvas+(size_t)r.y*WIDTH+r.x))full_upload=true;
        }
    }
    if(renderer){
        if(full_upload)update_scene();
        for(unsigned i=0;i<2;++i)if(shelf_scene[i].tv==texture)shelf_scene[i].valid=false;
    }
    return true;
}
static void update_motion_presented(const UiView *v){
    const unsigned mode=update_motion_mode(v);
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)!=0;
    if(mode==UP_MOTION_RAIL)update_stage_presented(&up_stage_motion,
        up_stage_motion.changed?now:up_motion_sample_ms,reduce);
    else if(mode==UP_MOTION_DISCOVERY)update_discovery_presented(&up_discovery_motion,
        up_discovery_motion.fresh?now:up_motion_sample_ms,reduce);
    if(mode!=UP_MOTION_DISCOVERY && !v->update_notes_from_offer)
        update_discovery_sync(&up_discovery_motion,false,now,reduce);
    if(update_notes_visible(v))update_notes_presented(&up_notes_motion,now,up_notes_sample_ms,reduce);
    else {
        up_notes_cache.valid=false;
        if(!ui_update_sheet(v))up_notes_motion=(UpdateNotesMotion){0};
    }
    if(!mode)up_motion_cache.valid=false;
}

static void update_version_pair(Rect box,const char *next,bool highlighted,bool selected)
{
    card(box,highlighted?accent:border,cream);
    const int middle=box.x+box.w/2;
    const int side=box.w/2-48;
    fit_label(box.x+18,box.y+11,side,1,muted,cc_text(CC_TX_INSTALLED_VERSION_1067));
    fit_label(box.x+18,box.y+36,side,3,ink,CREAM_UPDATE_VERSION);
    pill((Rect){middle-23,box.y+(box.h-32)/2,46,32},16,icon_mix(cream,accent,31));
    draw_touch_chevron(middle,box.y+box.h/2,true,highlighted?accent:muted);
    fit_label(middle+40,box.y+11,side,1,highlighted?accent:muted,cc_text(selected?CC_TX_UP_SELECTED_VERSION:CC_TX_NEW_VERSION_0715));
    fit_label(middle+40,box.y+36,side,3,highlighted?accent:ink,next);
}
/* The only targets are the explicit actions. The four stages are a connected
   status rail, not a row of faux buttons or focusable surfaces. */
static void update_version_failure(Rect box,const char *status,uint32_t tone){
    card(box,tone,cream);
    const int middle=box.x+box.w/2,side=box.w/2-48;
    fit_label(box.x+18,box.y+11,side,1,muted,cc_text(CC_TX_INSTALLED_VERSION_1067));
    fit_label(box.x+18,box.y+36,side,3,ink,CREAM_UPDATE_VERSION);
    pill((Rect){middle-23,box.y+(box.h-32)/2,46,32},16,icon_mix(cream,tone,31));
    draw_touch_chevron(middle,box.y+box.h/2,true,tone);
    fit_label(middle+40,box.y+7,side,1,tone,cc_text(CC_TX_ERROR_1216));
    cloud_wrap(middle+40,box.y+27,side,1,tone,status,2);
}
static void draw_update_settings(const UiView *view)
{
    const UpdateView *update=update_view();
    UpdatePhase failed;const UpdatePhase phase=update_display_phase(view,&failed);
    const char *error_status=phase==UPDATE_ERROR&&update->phase!=UPDATE_ERROR?
        view->settings_notice:update->status;
    const uint32_t problem=dark_mode?0xFFAB9EFF:0x982F27FF;
    const uint32_t tone=phase==UPDATE_ERROR?problem:phase==UPDATE_CURRENT?green:accent;
    const bool waiting=update_ui_busy(phase);
    for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,background);
    pill((Rect){24,20,50,50},14,icon_mix(cream,accent,44));
    action_icon(34,30,4,ICON_TRAY,accent);
    fit_label(87,19,484,1,muted,cc_text(CC_TX_CREAMCLOUD_WII_U_1238));
    fit_label(87,42,484,3,ink,cc_text(CC_TX_UPDATES_0142));
    if(!waiting){
        /* Remote 2 belongs to selected-release notes when both tiles are
         * present. The diagnostics touch target remains available. */
        if(view->wiimote_control&&update_has_selected_notes(update))
            shortcut_id(update_diag_entry,CC_TX_UP_DIAG_PLAIN);
        else shortcut_id(update_diag_entry,CC_TX_UP_DIAG_ENTRY);
    }

    const bool has_new=phase!=UPDATE_CURRENT && update->version[0];
    const char *new_version=has_new?update->version:phase==UPDATE_CURRENT?cc_text(CC_TX_NO_NEW_VERSION_0979):
        phase==UPDATE_CHECKING?cc_text(CC_TX_CHECKING_0311):cc_text(CC_TX_NOT_CHECKED_0941);
    const bool browsing=!waiting&&update->release_count>1;
    if(phase==UPDATE_ERROR)update_version_failure((Rect){24,78,806,67},
        *error_status?error_status:cc_text(CC_TX_UPDATE_INCOMPLETE_0647),problem);
    else update_version_pair((Rect){24,78,806,67},browsing?update->version:new_version,has_new,browsing||update->downgrade);

    card(update_card,tone,cream);
    action_icon(45,169,2,phase==UPDATE_ERROR?ICON_INFO:phase==UPDATE_CURRENT?ICON_CHECK:ICON_UPDATE,tone);
    fit_label(70,168,phase==UPDATE_DOWNLOADING?600:745,2,ink,
        update->downgrade&&phase==UPDATE_AVAILABLE?cc_text(CC_TX_UP_OLDER_SELECTED):update_phase_title(phase));
    const unsigned percent=update->progress>100?100:update->progress;
    if(phase==UPDATE_DOWNLOADING){
        char pct[16];snprintf(pct,sizeof(pct),"%u%%",percent);
        fit_label(724,167,83,2,tone,pct);
    }
    draw_update_stage_rail(view);
    /* Actual received-byte progress only. Unknown-duration phases keep just
       their labelled activity state and ring, never animate a false percentage. */
    if(phase==UPDATE_DOWNLOADING)progress_bar((Rect){42,278,770,4},(int)percent,tone);
    else if(phase!=UPDATE_ERROR)pill((Rect){42,278,770,2},1,border);
    const char *status=phase==UPDATE_ERROR&&*error_status?error_status:
        view->settings_notice[0]?view->settings_notice:
        *update->status?update->status:cc_text(CC_TX_CHECK_PUBLISHED_VERSIONS_NOTHING_DOWNL_0224);
    char measured[128];
    if(!view->settings_notice[0] && phase==UPDATE_DOWNLOADING && update->expected_bytes){
        char got[32],total[32],rate[32];
        file_browser_size(got,sizeof(got),update->received_bytes);
        file_browser_size(total,sizeof(total),update->expected_bytes);
        if(update->elapsed_seconds){
            file_browser_size(rate,sizeof(rate),update->received_bytes/update->elapsed_seconds);
            snprintf(measured,sizeof(measured),cc_text(CC_TX_UP_BYTES_RATE),got,total,rate);
        }else snprintf(measured,sizeof(measured),cc_text(CC_TX_UP_BYTES),got,total);
        status=measured;
    }
    if(phase==UPDATE_ERROR)cloud_wrap(42,278,770,1,problem,status,2);
    else fit_label(42,294,770,1,muted,status);

    /* One notes viewer; the card morphs into two independently addressed
     * installed/selected actions only when a real alternate release exists. */
    draw_update_notes_actions(view);
    if(phase!=UPDATE_VERIFYING && phase!=UPDATE_INSTALLING)shortcut_id(update_back,CC_TX_B_BACK_0208);
    if(browsing){
        const bool newer=update->release_index>0,older=update->release_index+1<update->release_count;
        /* A single explicit selector; disabled ends have no hit regions. */
        glossy_button_state(update_version_prev,older);
        glossy_button_state(update_version_next,newer);
        draw_touch_chevron(update_version_prev.x+22,update_version_prev.y+22,false,older?accent:muted);
        draw_touch_chevron(update_version_next.x+22,update_version_next.y+22,true,newer?accent:muted);
        /* The oldest verifiable entry is 1, the newest is N at the right. */
        char count[64];snprintf(count,sizeof(count),cc_text(CC_TX_U_OF_U_0024),update->release_count-update->release_index,update->release_count);
        centered_notch_label(262,161,363,426,1,muted,cc_text(CC_TX_UP_CATALOG_VERSIONS));
        centered_notch_label(262,161,363,446,1,ink,count);
    }
    const char *action=update_action_title(view);
    if(action)shortcut_state(update_primary_button,action,true);
}

/* Foreground only: all coordinates are actual screen pixels regardless of
 * rail width. The notes' measure, scroll clip, gutter and footer never share
 * pixels, even while a partial row follows a finger. */
static void update_reader_tab(Rect r,CcTextId id,bool chosen,bool selected_release)
{
    if(!render_wiimote){shortcut_state_id(r,id,chosen);return;}
    /* Keep the same physical Remote 1/2 notes shortcuts as the overview.
     * Left/right navigation still works as an additional reader shortcut. */
    const PadButton key=selected_release?PAD_Y:PAD_X;
    const int key_w=pad_width(key),text_x=r.x+key_w+21;
    const char *description=cc_text(id);
    if(description[0]&&description[1]==' '&&description[2]==' ')description+=3;
    glossy_button_state(r,chosen);
    draw_pad_button(r.x+10,r.y+(r.h-22)/2,key,pad_colors(chosen));
    fit_label(text_x,r.y+(r.h-14)/2,r.x+r.w-text_x-10,2,ink,description);
}
static void draw_update_sheet(const UiView *view)
{
    const UpdateView *update=update_view();const int step=update_notes_pitch();
    if(view->update_notes_full){
        card(update_reader,accent,cream);
        pill((Rect){89,51,42,42},12,icon_mix(cream,accent,40));
        action_icon(97,59,3,ICON_UPDATE,accent);
        fit_label(146,52,589,3,ink,cc_text(view->update_notes_current?CC_TX_UP_INSTALLED_NOTES:CC_TX_UP_SELECTED_NOTES));
        fit_label(147,83,584,1,muted,view->update_notes_current?CREAM_UPDATE_VERSION:update->version);
        pill((Rect){89,103,671,2},1,border);
        const size_t max=ui_update_full_limit(view);const unsigned rows=update_reader_visible();
        Rect body=update_reader_body;body.h=(int)rows*step;
        const size_t first=sc_open(SC_NOTES_FULL,body,step,1,rows,0,update_notes_cache.count,view->update_scroll<max?view->update_scroll:max);
        for(unsigned i=0;i<rows+sc_extra&&first+i<update_notes_cache.count;++i){
            char line[192];
            cloud_line(line,update_notes_cache.text+update_notes_cache.offset[first+i],UPDATE_NOTES_WIDTH,1);
            cloud_top_label(body.x,body.y+(int)i*step-sc_diff,body.w,1,ink,line);
        }
        const bool partial=sc_diff!=0;
        sc_close();
        if(max){
            glossy_button_state(update_reader_up,first>0);
            glossy_button_state(update_reader_down,first<max);
            draw_pad_button(update_reader_up.x+10,update_reader_up.y+8,PAD_UP,pad_colors(false));
            draw_pad_button(update_reader_down.x+10,update_reader_down.y+8,PAD_DOWN,pad_colors(false));
        }
        pill((Rect){89,358,671,2},1,border);
        shortcut_id(update_reader_back,CC_TX_B_BACK_0206);
        update_reader_tab(update_reader_installed,CC_TX_UP_NOTE_CURRENT,view->update_notes_current,false);
        if(update_has_selected_notes(update))
            update_reader_tab(update_reader_new,CC_TX_UP_NOTE_SELECTED,!view->update_notes_current,true);
        char range[80];const size_t shown=first+rows+partial;
        const size_t last=shown<update_notes_cache.count?shown:update_notes_cache.count;
        if(last){snprintf(range,sizeof(range),cc_text(CC_TX_LINES_U_U_OF_U_0588),(unsigned)first+1,(unsigned)last,(unsigned)update_notes_cache.count);
            fit_label(update_reader_range.x,update_reader_range.y,update_reader_range.w,1,muted,range);}
        return;
    }
    card(update_confirm_panel,accent,cream);
    pill((Rect){101,83,50,50},14,icon_mix(cream,accent,42));
    action_icon(111,94,4,ICON_UPDATE,accent);
    fit_label(169,86,563,3,ink,cc_text(update->downgrade?CC_TX_UP_OLDER_SELECTED:CC_TX_DOWNLOAD_AND_INSTALL_0357));
    if(update->version[0])fit_label(170,116,558,2,muted,update->version);
    pill((Rect){101,151,652,2},1,border);
    if(update->downgrade){
        const int step=cloud_font_height(1)+2;
        const int warning_y=179+cloud_wrap(105,172,647,1,ink,cc_text(CC_TX_UPDATE_STAGE_CONSENT),3);
        const uint32_t warning=dark_mode?0xFFAB9EFF:0x982F27FF;
        if(step>0&&warning_y<304)
            cloud_wrap(105,warning_y,647,1,warning,cc_text(CC_TX_UP_OLDER_WARNING),(304-warning_y)/step);
    }else cloud_wrap(105,172,647,2,ink,cc_text(CC_TX_UPDATE_STAGE_CONSENT),4);
    fit_label(105,304,644,1,muted,update->status[0]?update->status:cc_text(CC_TX_DOWNLOAD_BEGINS_WHEN_YOU_CONFIRM_0541));
    pill((Rect){101,333,652,2},1,border);
    shortcut_state_id(update_confirm_cancel,CC_TX_B_CANCEL_0202,view->settings_selected==0);
    shortcut_state_id(update_confirm_ok,update->downgrade?CC_TX_UP_CONFIRM_OLDER:CC_TX_A_DOWNLOAD_AND_INSTALL_0071,view->settings_selected!=0);

}

static void draw_music_library(const UiView *view)
{
    label(36,93,780,3,ink,cc_text(CC_TX_MUSIC_LIBRARY_0212));
    fit_label(36,122,782,1,muted,cc_text(CC_TX_SAME_LIBRARY_FOR_SOUND_AND_REST_MODE_0544));
    const size_t first=sc_open(SC_MUSIC_LIB,(Rect){36,145,782,210},54,1,4,0,view->music_count,visible_start(view->settings_selected));
    if(!view->music_count) {
        const Rect empty={36,149,782,211};
        card(empty,border,cream);
        action_icon(62,226,4,ICON_SPEAKER,muted);
        label(126,218,460,3,ink,cc_text(CC_TX_NO_MUSIC_0956));
        fit_label(126,259,664,1,muted,cc_text(CC_TX_ADD_A_TRACK_FROM_SD_TO_ENABLE_THE_CONT_0149));
    }
    for(size_t row=0;row<(ROWS_SHOWN+sc_extra) && first+row<view->music_count;++row) {
        const size_t i=first+row;
        const Rect area=sc_box(library_row(row));
        const bool focused=i==view->settings_selected,playing=audio_library_current(i);
        card(area,focused?accent:border,focused?beige:cream);
        action_icon(area.x+13,area.y+14,2,playing?ICON_PLAY:ICON_SPEAKER,playing?accent:muted);
        fit_label(area.x+48,area.y+12,537,2,ink,audio_library_name(i));
        if(audio_library_builtin(i))
            fit_label(area.x+592,area.y+12,104,1,muted,cc_text(CC_TX_INCLUDED_0508));
        if(playing)fit_label(area.x+696,area.y+12,74,1,ink,cc_text(CC_TX_CURRENT_0141));
    }
    sc_close();
    if(view->music_count) {
        char count[48];
        snprintf(count,sizeof(count),"%u / %u",(unsigned)view->settings_selected+1,(unsigned)view->music_count);
        fit_label(696,375,120,1,muted,count);
    }
    fit_label(36,394,780,1,muted,view->settings_notice[0]?view->settings_notice:
        view->music_count?cc_text(CC_TX_A_PLAY_X_REMOVE_FROM_LIBRARY_0102):cc_text(CC_TX_Y_ADD_FROM_SD_1150));
    shortcut_id(library_back,CC_TX_B_BACK_0208);
    if(audio_has_hidden_system_music())shortcut_id(library_restore,CC_TX_SYSTEM_MUSIC_RESTORE_BUTTON);
    shortcut_id(library_add,CC_TX_Y_ADD_FROM_SD_1141);
    if(view->music_count)shortcut_id(library_remove,CC_TX_X_REMOVE_TRACK_1122);
    if(view->music_remove) {
        card(library_confirm,accent,cream);
        label(182,164,495,2,ink,cc_text(CC_TX_REMOVE_THIS_TRACK_FROM_THE_LIBRARY_0824));
        fit_label(182,193,487,2,ink,audio_track_label(view->music_remove_id));
        const char *reason=!audio_track_bundled(view->music_remove_id)?
            cc_text(CC_TX_ONLY_CREAMCLOUD_S_COPY_IS_REMOVED_THE_0989):
            cc_text(CC_TX_HIDE_THE_BUNDLED_TRACK_THE_CREAMCLOUD_0920);
        cloud_wrap(182,231,487,1,muted,reason,2);
        shortcut_id(library_cancel,CC_TX_B_CANCEL_0207);
        shortcut_id(library_accept,CC_TX_A_REMOVE_TRACK_0097);
    }
}

static void draw_notch_preview(const UiView *view);
/* The archive is an Activity subpage, not a Settings document. All boxes use
   the same physical workspace transform for both drawing and hit targets. */
static const Rect movement_back={168,441,100,32},movement_prev={282,441,66,32},movement_next={355,441,66,32},movement_clear={625,441,214,32};
static const Rect movement_categories={168,137,386,36},movement_errors={563,137,276,36};
enum { MOVEMENT_PITCH=80,MOVEMENT_VISIBLE=3 };
static Rect movement_row(unsigned i){return history_control((Rect){168,182+(int)i*MOVEMENT_PITCH,671,74});}
static size_t movement_selected(const UiView *v){return v->movement_page*3+v->movement_cursor;}
static size_t movement_first(const UiView *v){const size_t i=movement_selected(v);return i>=2?i-2:0;}
static int movement_touch(const UiView *v,int x,int y){
    if(contains(history_control(movement_back),x,y))return UI_BACK;
    if(v->movement_detail)return UI_NONE;
    if(movement_count()&&contains(history_control(movement_clear),x,y))return 2;
    if(v->movement_confirm)return UI_NONE;
    if(movement_count()&&contains(history_control(movement_categories),x,y))return 3;
    if(movement_count()&&contains(history_control(movement_errors),x,y))return 4;
    const size_t count=movement_count_filtered(v->movement_filter,v->movement_errors),selected=movement_selected(v);
    if(selected&&contains(history_control(movement_prev),x,y))return 0;
    if(selected+1<count&&contains(history_control(movement_next),x,y))return 1;
    const size_t first=sc_index(movement_first(v));
    for(unsigned i=0;i<=MOVEMENT_VISIBLE&&first+i<count;++i)
        if(contains(movement_row(i),x,y))return 10+(int)(first+i);
    return UI_NONE;
}
static void movement_route(const MovementReceipt *m,char from[100],char to[100]){
    char unused[16];activity_peer_name(m->origin,from,100,unused);activity_peer_name(m->destination,to,100,unused);
    if(!*from)snprintf(from,100,"%s",cc_text(CC_TX_ACT_NOT_LOGGED));
    if(!*to)snprintf(to,100,"%s",cc_text(CC_TX_ACT_NOT_LOGGED));
}
static void movement_stamp(char out[36],int64_t date){
    time_t t=(time_t)date;struct tm local;
    if(t>0&&localtime_r(&t,&local))strftime(out,36,"%d/%m/%Y %H:%M:%S",&local);
    else snprintf(out,36,"%s",cc_text(CC_TX_NOT_RECORDED_0644));
}
static CcTextId movement_category_title(unsigned filter){
    static const CcTextId names[]={CC_TX_ALL_1031,CC_TX_MOVEMENT_LAN_SENT,CC_TX_MOVEMENT_LAN_RECEIVED,
        CC_TX_MOVEMENT_CLOUD_UP,CC_TX_MOVEMENT_CLOUD_DOWN};
    return names[filter<MOVEMENT_CATEGORIES?filter:0];
}
static void movement_type_icon(Rect r,const MovementReceipt *m){
    const uint32_t tone=m->failed?theme_error():accent;
    if(!strcmp(m->channel,"Google Drive"))action_icon(r.x+11,r.y+9,4,ICON_CLOUD,tone);
    else if(m->device_type[0])device_icon(r.x+11,r.y+9,m->device_type,tone,cream);
    else if(!strcmp(m->channel,"LAN"))action_icon(r.x+11,r.y+9,4,ICON_LAN,tone);
    else action_icon(r.x+11,r.y+9,4,ICON_FILE,tone);
    if(m->general)action_icon(r.x+20,r.y+46,2,ICON_INFO,tone);
    else action_icon(r.x+20,r.y+46,2,m->sent?ICON_SEND:ICON_TRAY,tone);
}
static void draw_movements(const UiView *v){
    draw_proto_shell(v,6);draw_notch(v);
    const int x=pane_x(compact_drawer,168),w=840-x;
    label(x+2,82,w-8,1,muted,cc_text(CC_TX_MOVEMENT_OLD));
    label(x,103,w-8,3,ink,cc_text(CC_TX_MOVEMENTS));
    const size_t total=movement_count(),count=movement_count_filtered(v->movement_filter,v->movement_errors);
    const size_t selected=movement_selected(v)<count?movement_selected(v):count?count-1:0;
    if(v->movement_detail){
        MovementReceipt m;
        Rect r={x,146,w,269};
        if(movement_read_filtered(v->movement_filter,v->movement_errors,selected,&m)){
            semantic_status_card(r,m.failed,false,cream);
            char from[100],to[100],size[40],stamp[36],elapsed[32];
            movement_route(&m,from,to);movement_stamp(stamp,m.finished);history_elapsed(elapsed,m.elapsed_ms);
            if(m.bytes)file_browser_size(size,sizeof(size),m.bytes);else snprintf(size,sizeof(size),"%s",cc_text(CC_TX_NO_RECORDED_SIZE_0975));
            fit_label(x+17,159,w-34,3,ink,m.name);
            static const CcTextId keys[]={CC_TX_SOURCE_0729,CC_TX_ACT_DESTINATION,CC_TX_ACT_CONNECTION,CC_TX_ACT_FINISH,CC_TX_ACT_DURATION,CC_TX_SIZE_1011,CC_TX_ACT_STATUS,CC_TX_ACT_ERROR};
            const char *values[]={from,to,m.channel,stamp,elapsed,size,cc_text(m.failed?CC_TX_ERROR_1216:m.sent?CC_TX_SENT_0412:CC_TX_RECEIVED_0850),cc_text(CC_TX_ACT_NOT_LOGGED)};
            const int col=(w-40)/2;
            for(unsigned i=0;i<(m.failed?6u:8u);++i){int cx=x+17+(int)(i%2)*col,cy=199+(int)(i/2)*49;
                fit_label(cx,cy,col-10,1,muted,cc_text(keys[i]));
                fit_label(cx,cy+16,col-10,2,ink,values[i]);}
            if(m.failed){
                Rect error={x+14,343,w-28,60};semantic_status_card(error,true,false,cream);
                fit_label(error.x+10,error.y+8,error.w-20,1,theme_error(),cc_text(CC_TX_ACT_ERROR));
                cloud_wrap(error.x+10,error.y+22,error.w-20,1,ink,m.error[0]?m.error:cc_text(CC_TX_ACT_NOT_LOGGED),2);
            }
        }else {semantic_status_card(r,true,false,cream);fit_label(x+18,193,w-36,2,muted,cc_text(CC_TX_MOVEMENT_ERROR));}
        shortcut_id(history_control(movement_back),CC_TX_B_BACK_0208);return;
    }
    Rect filters[]={history_control(movement_categories),history_control(movement_errors)};
    const char *labels[]={cc_text(movement_category_title(v->movement_filter)),
        cc_text(v->movement_errors?CC_TX_MOVEMENT_ONLY_ERRORS:CC_TX_ACTIVITY_ALL_STATES)};
    for(unsigned i=0;i<2;++i){
        Rect r=filters[i];const bool focus=total&&v->movement_filter_focus==(int)i;
        card(r,focus?accent:border,total?(focus?beige:cream):background);
        fit_label(r.x+10,r.y+11,r.w-35,2,total?ink:muted,labels[i]);
        if(total)draw_touch_chevron(r.x+r.w-14,r.y+r.h/2,true,accent);
    }
    const size_t first=sc_open(SC_HISTORY,(Rect){x,182,w,240},MOVEMENT_PITCH,1,MOVEMENT_VISIBLE,0,count,movement_first(v));
    for(unsigned i=0;i<(unsigned)(MOVEMENT_VISIBLE+sc_extra)&&first+i<count;++i){
        MovementReceipt m;if(!movement_read_filtered(v->movement_filter,v->movement_errors,first+i,&m))continue;
        Rect r=sc_box(movement_row(i));const bool focus=first+i==selected&&v->movement_filter_focus<0;
        semantic_status_card(r,m.failed,focus,focus?beige:cream);
        movement_type_icon(r,&m);
        char route[256],from[100],to[100],stamp[36],elapsed[32],size[40],meta[126];
        movement_route(&m,from,to);
        snprintf(route,sizeof(route),m.general?"%s":"%s > %s",m.general?m.channel:from,to);
        fit_label(r.x+56,r.y+9,r.w-260,2,ink,m.name);fit_label(r.x+56,r.y+34,r.w-260,1,muted,route);
        if(m.bytes)file_browser_size(size,sizeof(size),m.bytes);else snprintf(size,sizeof(size),"%s",cc_text(CC_TX_NO_RECORDED_SIZE_0975));
        snprintf(meta,sizeof(meta),"%s / %s",m.channel,size);
        fit_label(r.x+56,r.y+53,r.w-260,1,muted,m.failed&&m.error[0]?m.error:meta);
        const int right=r.x+r.w-195;
        fit_label(right,r.y+9,185,1,m.failed?theme_error():accent,cc_text(m.failed?CC_TX_ERROR_1216:m.sent?CC_TX_SENT_0412:CC_TX_RECEIVED_0850));
        movement_stamp(stamp,m.finished);fit_label(right,r.y+32,185,1,ink,stamp);
        history_elapsed(elapsed,m.elapsed_ms);fit_label(right,r.y+53,185,1,muted,elapsed);
    }
    sc_close();
    if(!count)fit_label(x+16,240,w-32,2,muted,cc_text(total?CC_TX_ACTIVITY_FILTER_EMPTY:CC_TX_MOVEMENT_EMPTY));
    if(v->movement_confirm){Rect confirm=history_control((Rect){204,192,586,87});card(confirm,accent,beige);
        cloud_wrap(confirm.x+14,211,confirm.w-28,2,ink,cc_text(CC_TX_MOVEMENT_CONFIRM),2);}
    shortcut_id(history_control(movement_back),CC_TX_B_BACK_0208);
    if(selected)shortcut_id(history_control(movement_prev),CC_TX_L_1250);
    if(selected+1<count)shortcut_id(history_control(movement_next),CC_TX_R_1251);
    if(total)shortcut_state_id(history_control(movement_clear),v->movement_confirm?CC_TX_CONFIRM_CLEANUP_0307:CC_TX_MOVEMENT_CLEAR,v->movement_confirm);
    Rect note=history_control((Rect){426,442,189,31});
    char summary[80];
    snprintf(summary,sizeof(summary),"%u / %u%s",count?(unsigned)(selected+1):0,(unsigned)count,movement_truncated()?" +":"");
    fit_label(note.x+6,note.y+11,note.w-12,1,muted,v->settings_notice[0]?v->settings_notice:summary);
}
static void appearance_heading(int y,CcTextId caption)
{
    if(y+SETTINGS_SECTION_H>APP_DOC_TOP&&y<APP_DOC_TOP+APP_DOC_HEIGHT)
        settings_panel_heading(pane_x(pane_wide,180),y,pane_x(pane_wide,828)-pane_x(pane_wide,180),
            appearance_material_palette(current_theme,dark_mode,solid_style),cc_text(caption));
}
static void notch_option_panel_row(Rect logical,const Palette *p,bool focus,unsigned i,const char *name){
    Rect r=pane_rect(pane_wide,logical);
    const bool on=i<6?!(notch_options&(1u<<i)):!!(notch_options&NOTCH_REDUCE_MOTION);
    settings_panel_row(r,p,focus,(i%2)==0 || i<6);
    setup_copy((Rect){r.x+12,r.y+3,r.w-86,r.h-6},2,p->text,name,false);
    if(i<7)setting_switch_keyed((Rect){r.x+r.w-65,r.y+(r.h-28)/2,52,28},p,on,true,i);
    else draw_pad_button_as(r.x+r.w-39,r.y+(r.h-24)/2,PAD_A,(PadColors){p->panel,p->primary,p->text},render_wiimote?CONTROL_WIIU:control_prefs.style);
}
#include "online_export_settings.inc"

static void draw_settings(const UiView *view)
{
#include "workspace_begin.inc"
    settings_axis_software=false;
    if (view->cache_page) { draw_cache_settings(view); return; }
    unsigned page=view->settings_page;
    if(page!=11){notch_doc_last=(size_t)-1;notch_doc_pos=0;}
    if(page==UI_NOTCH_PREVIEW_PAGE){draw_notch_preview(view);return;}
    if(page==5){draw_connections_settings(view);return;}
    if(page==6){draw_online_settings(view);return;}
    if(page==12){draw_speed_settings(view);return;}
    if(page==13){draw_privacy_settings(view);return;}
    if(page==UI_DEBUG_PAGE){draw_debug(view);return;}
    if(page==UI_LANGUAGE_PAGE){draw_language_settings(view);return;}
    if(page==UI_INPUT_SETTINGS_PAGE){draw_controller_settings(view);return;}
    if(page==UI_SAVE_LAYOUT_PAGE){draw_saved_layout(view);return;}
    if(page==2){draw_sound_settings(view);return;}
    if(page==UI_EFFECTS_PAGE){draw_effect_settings(view);return;}
    if(page==3){draw_music_picker(view);return;}
    if(page==4){draw_music_library(view);return;}
    if(!page || page==1 || page==11) {
        if(!sc_partial_rows){
        draw_proto_shell(view,7);
        draw_notch(view);
        const int title_x=!page&&compact_drawer?48:169;
        crisp_settings_heading((Rect){title_x,73,624,23},false,muted,!page?cc_text(CC_TX_CREAMCLOUD_WII_U_1238):cc_text(CC_TX_SETTINGS_EXPERIENCE_0107));
        crisp_settings_heading((Rect){title_x,94,625,32},true,ink,!page?cc_text(CC_TX_SETTINGS_0154):page==1?cc_text(CC_TX_APPEARANCE_0170):cc_text(CC_TX_NOTCH_1221));
        }
        if(!page) {
            const char *titles[]={cc_text(CC_TX_APPEARANCE_0170),cc_text(CC_TX_CACHE_AND_STORAGE_0241),cc_text(CC_TX_SOUND_AND_VIBRATION_0992),cc_text(CC_TX_CONNECTION_SETTINGS_0302),
                cc_text(CC_TX_ONLINE_FILES_0189),cc_text(CC_TX_ABOUT_CREAMCLOUD_0134),cc_text(CC_TX_NOTCH_1221),cc_text(CC_TX_CONTROLS_0314),cc_text(CC_TX_UPDATES_0142),cc_text(CC_TX_LANGUAGE_0502),cc_text(CC_TX_MOVEMENTS),cc_text(1800),cc_text(2000)};
            const char *sub[]={cc_text(CC_TX_PALETTES_FINISH_AND_TV_FORMAT_0740),cc_text(CC_TX_SD_DATA_COVER_ART_AND_ACCOUNT_0345),
                cc_text(CC_TX_VOLUME_EFFECTS_AND_MUSIC_LIBRARY_1087),cc_text(CC_TX_LAN_RECEPTION_PERMISSIONS_0763),
                cc_text(CC_TX_CONSOLE_TOOLS_0493),cc_text(CC_TX_CREDITS_LICENSES_AND_TERMS_0328),cc_text(CC_TX_STAGES_INDICATORS_AND_DEVICES_0453),cc_text(CC_TX_ICON_STYLE_AND_TOUCHSCREEN_0452),
                cc_text(CC_TX_SETTINGS_BUILD_NOTES),cc_language_caption(),cc_text(CC_TX_MOVEMENT_OLD),cc_text(1801),cc_text(2001)};
            const Icon icons[]={ICON_PALETTE,ICON_SAVE,ICON_SPEAKER,ICON_LAN,ICON_NETWORK,ICON_INFO,ICON_NOTCH,ICON_GAMEPAD,ICON_UPDATE,ICON_LANGUAGE,ICON_TRAY,ICON_INFO,ICON_CHECK};
            const Rect panel=settings_root_viewport();
            const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
            if(!sc_partial_rows)card(panel,border,cream); /* one parent for all three groups */
            const int offset=(int)sc_open(SC_SETTINGS,panel,1,1,SETTINGS_DOC_H,0,SETTINGS_DOC_END,settings_top(view));
            if(!sc_paint)sc_clip=panel;
            const unsigned panel_clip=material_content_begin(panel,solid_style,false,false,0);
            const CcTextId headings[]={CC_TX_ROOT_EXPERIENCE,CC_TX_ROOT_NETWORK_DATA,CC_TX_SYSTEM_0980};
            for(unsigned h=0;h<3;h++){
                const int y=SETTINGS_DOC_TOP+SETTINGS_PAD+(int)h*SETTINGS_GROUP_H-offset;
                if(y>=panel.y&&y+SETTINGS_GROUP_HEAD<=panel.y+panel.h)
                    settings_panel_heading(panel.x+12,y,panel.w-24,p,cc_text(headings[h]));
            }
            for(unsigned i=0;i<SETTINGS_TILES;++i){
                const Rect r=settings_document_row(proto_settings_tile(i),offset);
                if(!settings_document_visible(r,panel.y,panel.h))continue;
                const unsigned id=proto_settings_order[i];
                settings_panel_tile(r,p,view->settings_selected==id&&!view->workspace_nav,icons[id],titles[id],sub[id]);
            }
            material_content_end(panel_clip);
            sc_close();
            if(sc_partial_rows)return;
            if(view->settings_notice[0])fit_label(panel.x+118,444,panel.w-126,1,muted,view->settings_notice);
            else draw_direction_caption(panel.x+118,451,panel.w-126,PAD_UP,PAD_DOWN,cc_text(CC_TX_MOVE_APPLY_WITH_A_0613),muted);
        } else if(page==1) {
/* Scroll only the document. Fixed heading, sidebar handle and footer stay interactive. */
            if(appearance_last!=view->settings_selected){
                appearance_pos=app_reveal(appearance_pos,app_choice(view->settings_selected));
                appearance_last=view->settings_selected;
            }
            const Rect viewport={168,APP_DOC_TOP,672,APP_DOC_HEIGHT};
            if(!sc_partial_rows)card(viewport,border,cream); /* one scrolling appearance document */
            appearance_pos=(int)sc_open(SC_APPEARANCE,viewport,1,1,APP_DOC_HEIGHT,0,APP_DOC_HEIGHT+APP_DOC_RANGE,(size_t)appearance_pos);
            if(!sc_paint)sc_clip=pane_rect(pane_wide,viewport);
            const unsigned panel_clip=material_content_begin(pane_rect(pane_wide,viewport),solid_style,false,false,0);
            appearance_heading(APP_COLOR_HEADING-appearance_pos,CC_TX_STYLE_COLORS);
            for(unsigned i=0;i<THEME_COUNT;i++){
                Rect r=app_display(theme_card(i),appearance_pos);const Palette *p=appearance_material_palette(i,dark_mode,solid_style);
                if(r.y+r.h<=APP_DOC_TOP||r.y>=APP_DOC_TOP+APP_DOC_HEIGHT)continue;
                shared_palette_tile(pane_rect(pane_wide,r),p,i==current_theme,view->settings_selected==i+1,cc_language_mode());
            }
            /* The final two unused cells become a live preview, not fake actions. */
            Rect sample=app_display(app_palette_sample(),appearance_pos);
            if(sample.y+sample.h>APP_DOC_TOP && sample.y<APP_DOC_TOP+APP_DOC_HEIGHT){
                const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
                card(sample,p->outline,p->base);
                Rect mini={sample.x+11,sample.y+10,94,50};
                card(mini,p->outline,p->surface);
                pill((Rect){mini.x+6,mini.y+6,17,38},5,p->panel);
                pill((Rect){mini.x+10,mini.y+12,9,9},4,p->primary);
                pill((Rect){mini.x+29,mini.y+8,50,6},3,p->secondary);
                pill((Rect){mini.x+29,mini.y+19,55,9},4,p->panel);
                pill((Rect){mini.x+29,mini.y+33,29,9},4,p->primary);
                fit_label(sample.x+119,sample.y+13,sample.w-130,1,p->secondary,cc_text(CC_TX_PREVIEW_1083));
                fit_label(sample.x+119,sample.y+37,sample.w-130,2,p->text,cc_text(p->name));
            }
            appearance_heading(APP_MATERIAL_HEADING-appearance_pos,CC_TX_STYLE_MATERIAL);
            const Rect materials[]={appearance_aero,appearance_style,appearance_enamel};
            const size_t material_ids[]={APPEARANCE_AERO,APPEARANCE_SOLID,APPEARANCE_ENAMEL};
                  for(unsigned i=0;i<MATERIAL_COUNT;i++){
                Rect r=app_display(materials[i],appearance_pos);
                if(!settings_document_visible(r,APP_DOC_TOP,APP_DOC_HEIGHT))continue;
                const bool selected=solid_style==i;const unsigned saved=solid_style;
                SetupOptions staged=ui_setup_current(false,false);staged.solid=i;
                solid_style=i;
                shared_appearance_choice(pane_rect(pane_wide,r),appearance_material_palette(current_theme,dark_mode,solid_style),view->settings_selected==material_ids[i],1,&staged,cc_language_mode());
                solid_style=saved;
                if(selected)action_icon(r.x+r.w-26,r.y+8,2,ICON_CHECK,accent);
            }
            appearance_heading(APP_MODE_HEADING-appearance_pos,CC_TX_STYLE_COLOR_MODE);
            for(unsigned mode=0;mode<2;mode++){
                bool dark=mode!=0;Rect r=app_display(dark?appearance_dark:appearance_light,appearance_pos);
                if(!settings_document_visible(r,APP_DOC_TOP,APP_DOC_HEIGHT))continue;
                const Palette *p=appearance_material_palette(current_theme,dark,solid_style);
                SetupOptions staged=ui_setup_current(false,false);staged.dark=dark;
                shared_appearance_choice(pane_rect(pane_wide,r),p,view->settings_selected==(dark?APPEARANCE_DARK:APPEARANCE_LIGHT),0,&staged,cc_language_mode());
                if(dark==dark_mode)action_icon(r.x+r.w-24,r.y+8,2,ICON_CHECK,p->success);
            }
            appearance_heading(APP_DISPLAY_HEADING-appearance_pos,CC_TX_STYLE_DISPLAY);
            const unsigned options[]={0,APPEARANCE_SAVE_GRID,APPEARANCE_CLOCK};
            SetupOptions display=ui_setup_current(false,false);
            for(unsigned i=0;i<3;i++){
                Rect opt=app_display(app_choice(options[i]),appearance_pos);
                if(!settings_document_visible(opt,APP_DOC_TOP,APP_DOC_HEIGHT))continue;
                shared_appearance_display(pane_rect(pane_wide,opt),appearance_material_palette(current_theme,dark_mode,solid_style),view->settings_selected==options[i],i,&display,cc_language_mode());
            }
            appearance_heading(APP_NAV_HEADING-appearance_pos,CC_TX_NAVIGATION_0625);
            const Rect r=app_display(appearance_menu,appearance_pos);
            SetupOptions staged=ui_setup_current(false,false);
            if(settings_document_visible(r,APP_DOC_TOP,APP_DOC_HEIGHT))
                shared_appearance_choice(pane_rect(pane_wide,r),appearance_material_palette(current_theme,dark_mode,solid_style),view->settings_selected==APPEARANCE_DRAWER,2,&staged,cc_language_mode());
            appearance_heading(APP_WALLPAPER_HEADING-appearance_pos,CC_TX_WALLPAPER_SECTION);
            const Palette *wall_palette=appearance_material_palette(current_theme,dark_mode,solid_style);
            for(unsigned i=0;i<WALLPAPER_COUNT;i++){
                Rect tile=app_display(app_wallpaper_card(i),appearance_pos);
                if(!settings_document_visible(tile,APP_DOC_TOP,APP_DOC_HEIGHT))continue;
                shared_wallpaper_tile(pane_rect(pane_wide,tile),wall_palette,solid_style,i,i==current_wallpaper,
                    view->settings_selected==APPEARANCE_WALLPAPER_FIRST+i,cc_language_mode());
            }
            appearance_heading(APP_PATTERN_HEADING-appearance_pos,CC_TX_PANEL_PATTERN_SECTION);
            for(unsigned i=0;i<PANEL_PATTERN_COUNT;++i){
                Rect tile=app_display(app_pattern_card(i),appearance_pos);
                if(!settings_document_visible(tile,APP_DOC_TOP,APP_DOC_HEIGHT))continue;
                shared_pattern_tile(pane_rect(pane_wide,tile),wall_palette,solid_style,i,i==current_pattern,
                    view->settings_selected==APPEARANCE_PATTERN_FIRST+i,cc_language_mode());
            }
            material_content_end(panel_clip);
            sc_close();
            if(sc_partial_rows)return;
        } else {
            const char *labels[]={cc_text(CC_TX_SHOW_NOTCH_0611),cc_text(CC_TX_ALLOW_EXPANSION_0764),cc_text(CC_TX_HIGHLIGHT_ALERTS_0891),cc_text(CC_TX_SHOW_DEVICES_0610),
                cc_text(CC_TX_COUNT_UPLOADS_AND_DOWNLOADS_0313),cc_text(CC_TX_SHOW_PINNED_TRANSFER_0612),cc_text(CC_TX_REDUCE_MOTION_0866),cc_text(CC_TX_RESET_NOTCH_0900)};
            const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
            if(notch_doc_last!=view->settings_selected){
                notch_doc_pos=settings_document_reveal(notch_doc_pos,notch_setting_row(view->settings_selected<=UI_NOTCH_PREVIEW_OPTION?view->settings_selected:0),NOTCH_DOC_TOP,NOTCH_DOC_H,NOTCH_DOC_RANGE);
                notch_doc_last=view->settings_selected;
            }
            if(!sc_partial_rows)card(notch_doc_viewport,border,cream);
            notch_doc_pos=(int)sc_open(SC_SETTINGS_OTHER,notch_doc_viewport,1,1,NOTCH_DOC_H,0,NOTCH_DOC_H+NOTCH_DOC_RANGE,(size_t)notch_doc_pos);
            if(!sc_paint)sc_clip=pane_rect(pane_wide,notch_doc_viewport);
            const unsigned panel_clip=material_content_begin(pane_rect(pane_wide,notch_doc_viewport),solid_style,false,false,0);
            const int heads[]={NOTCH_HEAD_A,NOTCH_HEAD_B};
            const CcTextId captions[]={CC_TX_STAGES_INDICATORS_AND_DEVICES_0453,CC_TX_CONTROLS_GENERAL};
            for(unsigned h=0;h<2;h++){
                int y=heads[h]-notch_doc_pos;
                if(y>=NOTCH_DOC_TOP&&y+SETTINGS_SECTION_H<=NOTCH_DOC_TOP+NOTCH_DOC_H)
                    settings_panel_heading(pane_x(pane_wide,180),y,pane_x(pane_wide,810)-pane_x(pane_wide,180),p,cc_text(captions[h]));
            }
            for(unsigned i=0;i<8;++i){
                Rect r=settings_document_row(notch_setting_row(i),notch_doc_pos);
                if(settings_document_visible(r,NOTCH_DOC_TOP,NOTCH_DOC_H))notch_option_panel_row(r,p,view->settings_selected==i,i,labels[i]);
            }
            Rect sim=settings_document_row(notch_setting_row(UI_NOTCH_PREVIEW_OPTION),notch_doc_pos);
            if(settings_document_visible(sim,NOTCH_DOC_TOP,NOTCH_DOC_H)){
                settings_panel_choice(pane_rect(pane_wide,sim),p,view->settings_selected==UI_NOTCH_PREVIEW_OPTION,false,true);
                action_icon(sim.x+12,sim.y+12,2,ICON_PLAY,accent);
                fit_label(sim.x+39,sim.y+12,sim.w-54,2,ink,cc_text(CC_TX_A_TRY_NOTCH_SIMULATION_0078));
            }
            material_content_end(panel_clip);
            sc_close();
            if(sc_partial_rows)return;
        }
        shortcut_id(!page?saved_display(proto_settings_back):proto_settings_back,CC_TX_B_BACK_0208);
        if(page)fit_label(284,453,page==1?220:550,1,muted,cc_tr(view->settings_notice));
        return;
    }
    const char *titles[]={cc_text(CC_TX_SETTINGS_0301),cc_text(CC_TX_APPEARANCE_0170),cc_text(CC_TX_SOUND_AND_VIBRATION_0992),cc_text(CC_TX_ADD_MUSIC_0151),
        cc_text(CC_TX_MUSIC_LIBRARY_0212),cc_text(CC_TX_LAN_CONSENT_0308),cc_text(CC_TX_ONLINE_FILES_0189),cc_text(CC_TX_ABOUT_CREAM_CLOUD_0133),
        cc_text(CC_TX_ACKNOWLEDGEMENTS_0148),cc_text(CC_TX_LICENSE_0573),cc_text(CC_TX_TERMS_OF_USE_1037)};
    /* Unknown/stale settings page must never index past the fallback title list. */
    if(page>=sizeof(titles)/sizeof(titles[0])){shortcut_id(proto_settings_back,CC_TX_B_BACK_0208);return;}
    if(page>=7 && page<=10){
        draw_proto_shell(view,7);draw_notch(view);
        fit_label(168,78,670,1,muted,cc_text(CC_TX_SETTINGS_0154));
        fit_label(168,98,670,3,ink,titles[page]);
        Rect panel={168,139,670,285};card(panel,border,cream);
        if(page==7){
            char version[112];snprintf(version,sizeof(version),cc_text(CC_TX_VERSION_S_FREE_AND_OPEN_SOURCE_PROJECT_1066),CREAM_CLOUD_VERSION);
            action_icon(183,154,4,ICON_INFO,accent);
            fit_label(229,154,595,2,ink,version);
            cloud_wrap(182,192,640,1,muted,cc_text(CC_TX_CREAM_CLOUD_WIRELESS_WII_U_SAVE_AND_AC_0325),2);
            int y=228;
            for(unsigned i=0;i<sizeof(about_lines)/sizeof(*about_lines);++i)
                if(about_lines[i]!=CC_TX_EMPTY)y+=cloud_wrap(182,y,486,1,ink,cc_text(about_lines[i]),2)+7;
            const Rect q=pane_rect(pane_wide,about_qr);
            draw_source_qr(q.x,q.y,about_qr.w,project_url);
            fit_label(182,352,486,1,accent,cc_text(CC_TX_PROJECT_ON_GITHUB_0792));
            card(about_link,border,beige);fit_label(193,about_link.y+12,about_link.w-22,1,ink,project_url);
            fit_label(684,351,145,1,muted,cc_tr(view->settings_notice));
        }else if(page==8){
            size_t i=view->settings_selected<CC_CREDITS_COUNT?view->settings_selected:0;
            const CcCredit *entry=&cc_credits[i];
            const CcTextId categories[]={CC_TX_CREDIT_MUSIC,CC_TX_CREDIT_SFX,CC_TX_CREDIT_ART,CC_TX_CREDIT_FONT,
                CC_TX_CREDIT_MEDIA,CC_TX_CREDIT_WIIU,CC_TX_CREDIT_APP,CC_TX_CREDIT_COMMUNITY};
            char pos[32];snprintf(pos,sizeof(pos),"%u / %u",(unsigned)i+1,(unsigned)CC_CREDITS_COUNT);
            fit_label(183,152,459,1,accent,cc_text(categories[entry->group]));
            fit_label(715,152,105,1,muted,pos);
            cloud_wrap(182,185,485,2,ink,entry->name,2);
            cloud_wrap(182,244,485,2,ink,entry->author,2);
            cloud_wrap(182,287,485,1,muted,entry->license,2);
            const Rect q=pane_rect(pane_wide,credit_qr);
            draw_source_qr(q.x,q.y,credit_qr.w,entry->url);
            if(i){card(credit_prev,border,beige);fit_label(credit_prev.x+13,credit_prev.y+10,credit_prev.w-28,2,ink,cc_text(CC_TX_PREVIOUS_0165));}
            if(i+1<CC_CREDITS_COUNT){card(credit_next,border,beige);fit_label(credit_next.x+13,credit_next.y+10,credit_next.w-28,2,ink,cc_text(CC_TX_NEXT_0932));}
            fit_label(183,399,639,1,muted,cc_text(CC_TX_CREDIT_SCAN));
        }else{
            const CcTextId *ids=page==9?license_lines:terms_lines;
            const size_t count=page==9?sizeof(license_lines)/sizeof(*ids):sizeof(terms_lines)/sizeof(*ids);
            int y=153;
            for(size_t i=0;i<count && y<385;++i){
                if(ids[i]==CC_TX_EMPTY){y+=7;continue;}
                y+=cloud_wrap(183,y,638,1,ink,cc_text(ids[i]),2)+8;
            }
            fit_label(183,398,635,1,muted,cc_tr(view->settings_notice));
        }
        const CcTextId next[]={CC_TX_ACKNOWLEDGEMENTS_0148,CC_TX_LICENSE_0573,CC_TX_TERMS_OF_USE_1037,CC_TX_ABOUT_CREAM_CLOUD_0133};
        shortcut_id(about_back,CC_TX_B_BACK_0208);
        draw_direction_caption(282,453,240,PAD_LEFT,PAD_RIGHT,cc_text(CC_TX_CREDIT_PAGES),muted);
        card(about_next,border,beige);action_icon(about_next.x+9,about_next.y+8,2,ICON_PLAY,accent);
        fit_label(about_next.x+37,about_next.y+8,about_next.w-49,1,ink,cc_text(next[page-7]));
        return;
    }
    label(36,85,782,3,ink,titles[page]);
    if (page==1) {
        label(36,387,782,2,muted,cc_tr(view->settings_notice));
        shortcut_id(saved_button,CC_TX_B_BACK_0206);
        draw_direction_caption(244,423,565,PAD_LEFT,PAD_RIGHT,cc_text(CC_TX_MOVE_APPLY_WITH_A_0613),muted);
        return;
    }
    label(36,132,782,2,muted,cc_text(CC_TX_CREAM_CLOUD_PREFERENCES_0776));
    size_t first=sc_open(SC_SETTINGS_OTHER,(Rect){36,188,782,180},46,1,4,0,ui_settings_count(view),visible_start(view->settings_selected));
    for (size_t row=0; row<(ROWS_SHOWN+sc_extra) && first+row<ui_settings_count(view); ++row) {
        size_t i=first+row;
        Rect r=sc_box(device_row(row));
        bool focus=i==view->settings_selected;
        card(r,focus ? accent : border,focus ? beige : cream);
        if (focus) focus_line(r);
        const char *root[]={cc_text(CC_TX_APPEARANCE_0170),cc_text(CC_TX_SD_CARD_CACHE_0240),cc_text(CC_TX_SOUND_AND_VIBRATION_0992),cc_text(CC_TX_LAN_CONSENT_0308),cc_text(CC_TX_ONLINE_FILES_0189),cc_text(CC_TX_ABOUT_THE_PROJECT_0135)};
        const char *name=!page ? root[i] : page==3 ? audio_track(i) : i ? audio_track(i-1) : audio_track_label("");
        label(54,r.y+13,740,2,ink,name);
    }
    sc_close();
    if (page==3 && !view->music_count) label(54,204,742,2,muted,cc_text(CC_TX_NO_MP3_OR_PCM_WAV_FILES_IN_THE_IMPORT_0630));
    label(36,376,782,2,muted,cc_tr(view->settings_notice));
    shortcut_id(saved_button,CC_TX_B_BACK_0206);
    draw_pad_hint_id(241,420,560,page==2?CC_TX_ADJUST_LEVEL_A_SELECT_1210:CC_TX_A_SELECT_0085,false);
#include "workspace_end.inc"
}

static void skeleton_block(Rect area)
{
    const Palette *palette=appearance_material_palette(current_theme,dark_mode,solid_style);
    const uint32_t tone=appearance_skeleton(palette,0);
    if(notch_options&NOTCH_REDUCE_MOTION){pill(area,6,tone);return;}
#ifndef CREAM_PERF_BASELINE
    if (add_motion(area,tone,MOTION_SKELETON)) {
        pill(area,6,tone);
        return;
    }
#endif
    const unsigned phase=(unsigned)OSTicksToMilliseconds(OSGetSystemTime());
    pill(area,6,appearance_skeleton(palette,phase));
}

static void skeleton_card(Rect rect, bool icon_only)
{
    skeleton_block((Rect){rect.x + (rect.w - SAVE_ICON) / 2, rect.y + 7, SAVE_ICON, SAVE_ICON});
    if (!icon_only) {
        skeleton_block((Rect){rect.x + 14, rect.y + 109, 148, 14});
        skeleton_block((Rect){rect.x + 14, rect.y + 132, 102, 12});
    }
}

static void draw_save_panel(const UiView *view)
{
    unsigned elapsed = (unsigned)OSTicksToMilliseconds(OSGetSystemTime()-view->save_panel_start);
    unsigned left = elapsed < 200 ? 200-elapsed : 0;
    int offset = (int)(left*left*330/40000);
    const SaveItem *game = view->account_panel ? NULL : saves_game(view->game_selected);
    bool bulk=false,available=true;
    Rect tile = {246-offset/3,166,216,190};
    card(tile,accent,cream);
    if (game) {
        save_icon(tile.x+(tile.w-SAVE_ICON)/2,tile.y+8,game,false,cream);
        save_title(tile,game->name);
    } else if (view->account_panel) {
        uint32_t ids[12]; char names[12][64];
        size_t count = saves_accounts(ids,names);
        available=count!=0;bulk=count&&view->account_selected>=count;
        if(available&&!bulk)
            small_picture(tile.x+(tile.w-SAVE_ICON)/2,tile.y+8,SAVE_ICON,
                          saves_account_picture(ids[view->account_selected], names[view->account_selected]),ICON_MII);
        else if(bulk)action_icon(tile.x+(tile.w-56)/2,tile.y+25,7,
                                 view->save_panel_choice==3?ICON_ACCOUNTS:ICON_ACCOUNT_PACK,accent);
        save_title(tile,!available?cc_text(CC_TX_NO_ACCOUNTS_AVAILABLE_0631):bulk?
                   cc_text(CC_TX_ALL_ACCOUNTS_1029):names[view->account_selected]);
    }
    card((Rect){505+offset,120,307,267},border,cream);
    label(521+offset,139,270,3,ink,view->account_panel ? cc_text(CC_TX_ACCOUNT_ACTIONS_0124) : cc_text(CC_TX_GAME_ACTIONS_0126));
    if(!available)return;
    const char *account_actions[]={cc_text(CC_TX_VIEW_SAVES_1050),cc_text(CC_TX_BACK_UP_SELECTION_0895),
        cc_text(bulk?CC_TX_ALL_ACCOUNT_SAVES_3950:CC_TX_ACCOUNT_AND_ALL_SAVES_0335),
        cc_text(bulk?CC_TX_ALL_ACCOUNTS_ONLY_3951:CC_TX_ACCOUNT_ONLY_0986)};
    for(unsigned i=0;i<(bulk?2u:4u);++i) {
        Rect rect=save_panel_button(i);
        rect.x+=offset;
        const unsigned action=bulk?i+2:i;
        shortcut_state(rect,account_actions[action],action==view->save_panel_choice);
    }
}

static void draw_save_tabs(bool accounts)
{
    const Rect tabs[] = {save_games_tab,save_accounts_tab};
    const char *labels[] = {cc_text(CC_TX_L_SAVES_0527),cc_text(CC_TX_R_ACCOUNTS_0828)};
    for (unsigned layer = 0; layer < 2; ++layer) {
        unsigned i = layer ? (unsigned)accounts : (unsigned)!accounts;
        Rect r = tabs[i];
        if (!layer) r.y += 5;
        uint32_t edge = layer ? accent : dark_mode?border:0xC6AA8AFF;
        uint32_t fill = theme_fill(layer?0xF2DBBFFF:0xE1C7ACFF,layer?accent:border);
        pill((Rect){r.x+4,r.y,r.w/2,r.h-4},7,edge);
        pill((Rect){r.x,r.y+8,r.w,r.h-11},7,edge);
        pill((Rect){r.x+2,r.y+10,r.w-4,r.h-14},5,fill);
        draw_pad_hint(r.x+11,r.y+11,r.w-17,labels[i],layer != 0);
    }
}

static void draw_favorite_star(int x,int y);

static void draw_save_accounts(const UiView *view)
{
    if(!sc_partial_rows){
    draw_proto_shell(view,3);
    draw_notch(view);
    label(169,82,326,1,muted,cc_text(CC_TX_LOCAL_LIBRARY_0209));
    label(169,98,354,3,ink,cc_text(CC_TX_ACCOUNTS_0336));
    }
    uint32_t ids[12];char names[12][64];
    size_t total=saves_accounts(ids,names),count=total>1?total+1:total;
    size_t selected=view->account_selected<count?view->account_selected:0;
    size_t first=sc_open(SC_ACCOUNTS,(Rect){compact_drawer?48:169,140,compact_drawer?796:669,251},compact_drawer?199:169,1,4,1,count,proto_save_first(selected,count));
    if(!count)empty_panel((Rect){compact_drawer?48:169,140,compact_drawer?796:668,251},MASK(pattern_saves),MASK(empty_saves_local),
            saves_loading()?cc_text(CC_TX_LOADING_ACCOUNTS_0267):cc_text(CC_TX_NO_ACCOUNTS_FOUND_0942),
            cc_text(CC_TX_CONSOLE_PROFILES_WILL_APPEAR_HERE_0585));
    for(unsigned slot=0;slot<(PROTO_SAVE_SLOTS+sc_extra) && first+slot<count;++slot) {
        size_t idx=first+slot;
        const bool focused=idx==selected&&!view->workspace_nav;
        Rect r=sc_box(saved_library_card(slot,false));
        uint32_t fill=focused?beige:cream;
        const bool favorite=idx<total && ids[idx]==saves_favorite_account();
        if(sc_card_copy(r,idx,focused?accent:border,fill)){
            if(favorite)draw_favorite_star(r.x+r.w-28,r.y+10);
            continue;
        }
        card(r,focused?accent:border,fill);
        if(idx==total) {
            action_icon(r.x+(r.w-56)/2,r.y+42,7,ICON_ACCOUNT_PACK,accent);
            fit_label(r.x+10,r.y+156,r.w-20,2,ink,cc_text(CC_TX_ALL_ACCOUNTS_1029));
            fit_label(r.x+10,r.y+189,r.w-20,1,muted,cc_text(CC_TX_ACCOUNT_PACK_HINT_3952));
        } else {
            SaveItem item={0};
            const uint32_t *pic=saves_account_picture(ids[idx],names[idx]);
            if(pic){item.has_icon=true;memcpy(item.pixels,pic,sizeof(item.pixels));}
            save_icon(r.x+(r.w-SAVE_ICON)/2,r.y+25,&item,true,fill);
            fit_label(r.x+10,r.y+156,r.w-20,2,ink,names[idx]);
            char id[16];snprintf(id,sizeof(id),"%08X",(unsigned)ids[idx]);
            fit_label(r.x+10,r.y+189,r.w-20,1,muted,id);
        }
        sc_card_store(r,idx); /* Cache the card without the live favorite marker. */
        if(favorite)draw_favorite_star(r.x+r.w-28,r.y+10);
    }
    sc_close();
    if(sc_partial_rows)return;
    if(selected)direction_button(proto_save_prev,false);
    if(selected+1<count)direction_button(proto_save_next,true);
    shortcut_id(proto_save_accounts,CC_TX_L_SAVED_GAMES_0526);
    const char *nets[]={cc_text(CC_TX_Y_PRETENDO_1279),cc_text(CC_TX_Y_PROTARIUM_1280),cc_text(CC_TX_Y_BOTH_1125)};
    shortcut(proto_account_net,nets[view->account_network%3]);
    if(selected<total)shortcut_id(proto_account_favorite,ids[selected]==saves_favorite_account()?
        CC_TX_ACCOUNT_FAVORITE_REMOVE:CC_TX_ACCOUNT_FAVORITE_SET);
    char position[35];
    if(count){snprintf(position,sizeof(position),"%u / %u",(unsigned)selected+1,(unsigned)count);
        label(230,416,68,1,muted,position);}
}

static void draw_save_game_title(Rect rect,int title_y,int storage_y,const SaveItem *game)
{
    const char *suffixes[]={" \xC2\xB7 USB"," \xC2\xB7 Consola"};
    const char *storage[]={cc_text(CC_TX_USB_1237),cc_text(CC_TX_INTERNAL_MEMORY_0600)};
    size_t len=strlen(game->name);
    const char *medium=cc_text(CC_TX_EMPTY);
    for(unsigned i=0;i<2;++i){
        size_t n=strlen(suffixes[i]);
        if(len>=n && !strcmp(game->name+len-n,suffixes[i])){len-=n;medium=storage[i];break;}
    }
    char title[256];snprintf(title,sizeof(title),"%.*s",(int)len,game->name);
    const bool compact=rect.w<120;
    const int pad=compact?6:10;
    if(compact && medium==storage[1])medium="Interna";
    fit_label(rect.x+pad,title_y,rect.w-2*pad,2,ink,title);
    fit_label(rect.x+pad,storage_y,rect.w-2*pad,1,muted,medium);
}

static void draw_favorite_star(int x,int y)
{
    // Convex tips and concave valleys, in quarter-pixel units.
    static const int px[]={40,50,78,57,63,40,17,23,2,30};
    static const int py[]={2,28,29,47,75,60,75,47,29,28};
    static uint8_t coverage[20][20];
    static bool built;
    if(!built) {
    for (int row=0;row<20;++row) for (int col=0;col<20;++col) {
        unsigned cover=0;
        for(int sy=0;sy<4;++sy) for(int sx=0;sx<4;++sx) {
            int cx=col*4+sx,cy=row*4+sy;
            bool inside=false;
            for(int i=0,j=9;i<10;j=i++) {
                if ((py[i]>cy)==(py[j]>cy)) continue;
                int dy=py[j]-py[i];
                int delta=(px[j]-px[i])*(cy-py[i])-(cx-px[i])*dy;
                if (dy>0?delta>0:delta<0) inside=!inside;
            }
            cover+=inside;
        }
        coverage[row][col]=(uint8_t)cover;
    }
    built=true;
    }
    for(int row=0;row<20;++row)for(int col=0;col<20;++col) {
        unsigned cover=coverage[row][col];
        int dx=x+col,dy=y+row;
        if (!cover || dx<0 || dx>=WIDTH || dy<0 || dy>=HEIGHT) continue;
        uint32_t color=accent;
        if(canvas && !capture && cover<16)color=icon_mix(canvas[dy*WIDTH+dx],accent,cover*255/16);
        horizontal(dx,dy,1,color);
    }
}
static void draw_game_context(const UiView *view)
{
    const SaveItem *game=saves_game(view->game_selected);
    if(!game)return;
    unsigned layer=view->save_panel_layer%SAVE_CONTEXT_LAYERS;
    const char *levels[]={cc_text(CC_TX_BACKUP_AND_SEND_0898),cc_text(CC_TX_PROFILES_AND_DESTINATION_0761),cc_text(CC_TX_ORGANIZE_0728)};
    const char *labels[SAVE_CONTEXT_LAYERS][4]={
        {cc_text(CC_TX_BACK_UP_TO_SD_0491),cc_text(CC_TX_CHOOSE_LAN_DESTINATION_0394),cc_text(CC_TX_UPLOAD_TO_CLOUD_1004)},
        {cc_text(CC_TX_COPY_AND_SEND_0322),cc_text(CC_TX_VIEW_PROFILES_AND_DESTINATION_1051)},
        {cc_text(CC_TX_REVIEW_RESTORATION_0906),cc_text(CC_TX_VERSION_HISTORY_0494),
          saves_game_favorite(view->game_selected)?cc_text(CC_TX_REMOVE_FROM_FAVORITES_0823):cc_text(CC_TX_ADD_TO_FAVORITES_0487)}
    };
    card(pane_rect(compact_drawer,proto_save_modal),border,cream);
    pill((Rect){pane_x(compact_drawer,proto_save_modal.x)+12,proto_save_modal.y+8,48,3},2,accent);
    const Rect feature=pane_rect(compact_drawer,proto_save_feature);
    card(feature,border,beige);
    save_icon(feature.x+(feature.w-SAVE_ICON)/2,feature.y+31,game,false,beige);
    draw_save_game_title(feature,265,295,game);
    if(saves_game_favorite(view->game_selected))draw_favorite_star(feature.x+feature.w-28,feature.y+12);
    label(pane_x(compact_drawer,514),110,compact_drawer?292:245,1,muted,cc_text(CC_TX_GAME_ACTIONS_0103));
    direction_button(pane_rect(compact_drawer,save_layer_previous),false);
    direction_button(pane_rect(compact_drawer,save_layer_button),true);
    char caption[90];
    snprintf(caption,sizeof(caption),"%u / 3 · %s",layer+1,levels[layer]);
    fit_label(pane_x(compact_drawer,558),148,compact_drawer?195:163,1,ink,caption);
    const int *ids;unsigned n=ui_save_actions(layer,&ids);
    for(unsigned i=0;i<n;++i) {
        Rect action=pane_rect(compact_drawer,proto_action_row(i));
        const bool focused=i==view->save_panel_choice;
        card(action,focused?accent:border,focused?beige:cream);
        Icon action_icons[3][3]={{ICON_COPY,ICON_DESKTOP,ICON_CLOUD},{ICON_SEND,ICON_MII},{ICON_INFO,ICON_TRAY,ICON_INFO}};
        if(ids[i]==UI_SAVE_FAVORITE)draw_favorite_star(action.x+8,action.y+(action.h-16)/2);
        else action_icon(action.x+8,action.y+(action.h-16)/2,2,action_icons[layer][i],ink);
        if(layer==0 && i==1)action_icon(action.x+18,action.y+action.h/2,1,ICON_SEND,accent);
        cloud_top_label(action.x+36,action.y+(action.h-19)/2,action.w-46,2,ink,labels[layer][i]);
    }
    snprintf(caption,sizeof(caption),"%02u / %u",(unsigned)view->game_selected+1,(unsigned)saves_game_count());
    fit_label(pane_x(compact_drawer,331),369,compact_drawer?122:102,1,ink,caption);
    save_game_shoulder(pane_rect(compact_drawer,save_panel_prev),false,view->game_selected!=0);
    save_game_shoulder(pane_rect(compact_drawer,save_panel_next),true,view->game_selected+1<saves_game_count());
    shortcut_id(pane_rect(compact_drawer,proto_save_back),CC_TX_B_BACK_0208);
}

enum { SAVE_BACK_X=166,SAVE_BACK_Y=79,SAVE_BACK_W=674,SAVE_BACK_H=361 };
static uint32_t *save_blur, *save_blur_work;
static bool save_blur_ready;
#include "smooth_blur.h"
static void save_context_backdrop(void)
{
    const int left=compact_drawer?48:SAVE_BACK_X,width=840-left;
    static int previous_width;
    if(previous_width!=width){previous_width=width;save_blur_ready=false;}
    size_t bytes=(size_t)806*SAVE_BACK_H*sizeof(uint32_t);
    if(!save_blur)save_blur=malloc(bytes);
    if(!save_blur_work)save_blur_work=malloc(bytes);
    if(!save_blur || !save_blur_work) {
        for(int y=SAVE_BACK_Y;y<SAVE_BACK_Y+SAVE_BACK_H;++y)
            for(int x=left;x<left+width;++x)
                canvas[y*WIDTH+x]=over_text(canvas[y*WIDTH+x],0x000000FF,110);
        return;
    }
    if(!save_blur_ready) {
        /* Two contiguous box passes along each axis: cached per opening,
           never sample beyond the document region (including at its edges). */
        cc_blur_pass(canvas+SAVE_BACK_Y*WIDTH+left,WIDTH,save_blur_work,width,width,SAVE_BACK_H,0,256);
        cc_blur_pass(save_blur_work,width,save_blur,width,width,SAVE_BACK_H,0,256);
        cc_blur_pass(save_blur,width,save_blur_work,width,width,SAVE_BACK_H,1,256);
        cc_blur_pass(save_blur_work,width,save_blur,width,width,SAVE_BACK_H,1,148);
        save_blur_ready=true;
    }
    for(int y=0;y<SAVE_BACK_H;++y)memcpy(canvas+(y+SAVE_BACK_Y)*WIDTH+left,
        save_blur+y*width,width*sizeof(uint32_t));
}
static void draw_saved_shelf_card(Rect box,bool grid,const SaveItem *game,bool focused,bool favorite,const Palette *demo_palette,Icon demo_icon){
    const uint32_t fill=focused?beige:cream;
    card(box,focused?accent:border,fill);
    unsigned saved_clip=material_content_begin(box,solid_style,false,focused,1);
        if(grid) {
            Rect art={box.x+(box.w-58)/2,box.y+9,58,58};
            if(demo_palette){pill(art,9,demo_palette->primary);action_icon(art.x+17,art.y+17,3,demo_icon,demo_palette->base);}
            else if(!game || game->pending_icon)skeleton_block(art);
            else {
                pill(art,9,icon_mix(fill,accent,22));
                if(!game->has_icon || art.w!=SAVE_GRID_COVER || !resident_cover_blit(art.x,art.y,art.w,game->grid_pixels,game->cover_opaque))
                    small_picture(art.x,art.y,art.w,game->has_icon?game->pixels:NULL,ICON_SAVE);
            }
            if(game) {
                draw_save_game_title(box,box.y+80,box.y+101,game);
                if(favorite)draw_favorite_star(box.x+box.w-23,box.y+6);
            } else {
                skeleton_block((Rect){box.x+8,box.y+79,box.w-16,10});
                skeleton_block((Rect){box.x+8,box.y+101,box.w/2,7});
            }
        } else if(game) {
            if(demo_palette){Rect art={box.x+(box.w-SAVE_ICON)/2,box.y+25,SAVE_ICON,SAVE_ICON};pill(art,12,demo_palette->primary);
                action_icon(art.x+28,art.y+28,5,demo_icon,demo_palette->base);}
            else if(game->pending_icon)skeleton_block((Rect){box.x+23,box.y+24,112,112});
            else save_icon(box.x+(box.w-SAVE_ICON)/2,box.y+25,game,false,fill);
            draw_save_game_title(box,box.y+156,box.y+189,game);
            if(favorite)draw_favorite_star(box.x+box.w-25,box.y+10);
        } else skeleton_card(box,false);
    material_content_end(saved_clip);
}

static void draw_proto_saves(const UiView *view)
{
    if(!sc_partial_rows){
    draw_proto_shell(view,3);
    draw_notch(view);
    draw_saved_shelf_heading(view,false);
    }
    const bool grid=ui_saved_grid_active(view);
    const unsigned slots=grid?SAVE_GRID_SLOTS:PROTO_SAVE_SLOTS;
    const size_t count=saves_game_count(),first=sc_open(SC_SAVES,(Rect){compact_drawer?48:169,140,compact_drawer?796:669,251},compact_drawer?(grid?132:199):(grid?112:169),grid?SAVE_GRID_ROWS:1,grid?SAVE_GRID_COLUMNS:PROTO_SAVE_SLOTS,1,count,grid?save_grid_view_first(view->game_selected,count):proto_save_first(view->game_selected,count));
    const bool busy=saves_loading()||saves_filter_busy();
    for(unsigned i=0;i<(slots+sc_extra);++i) {
        size_t index=first+i;
        const SaveItem *game=index<count?saves_game(index):NULL;
        const bool focused=index==view->game_selected && !view->save_control;
        if(!game && !busy)continue;
        Rect box=sc_box(saved_library_card(i,grid));
        const uint32_t fill=focused?beige:cream;
        if(game && !game->pending_icon && sc_card_copy(box,index,focused?accent:border,fill))continue;
        draw_saved_shelf_card(box,grid,game,focused,game&&saves_game_favorite(index),NULL,ICON_NONE);
        if(game && !game->pending_icon)sc_card_store(box,index);
    }
    sc_close();
    if(!busy && !capture)saves_warm_edges(first,slots+sc_extra,count);
    if(sc_partial_rows)return;
    if(!count && !busy)empty_panel(saved_display((Rect){169,170,669,205}),MASK(pattern_saves),MASK(empty_saves_local),
        cc_text(CC_TX_NO_GAMES_FOUND_0648),view->query[0]?cc_text(CC_TX_TRY_A_DIFFERENT_NAME_0797):cc_text(CC_TX_THE_CONSOLE_S_SAVED_GAMES_WILL_APPEAR_0582));
    if(grid?saved_grid_has_page(view->game_selected,count,-1):view->game_selected!=0)direction_button(saved_display(proto_save_prev),false);
    if(grid?saved_grid_has_page(view->game_selected,count,1):view->game_selected+1<count)direction_button(saved_display(proto_save_next),true);
    char position[78];
    if(grid && count) {
        const unsigned pages=(unsigned)((count+slots-1)/slots);
        unsigned page=(unsigned)(view->game_selected/slots+1);
        if(sc_owner==SC_SAVES)
            page=saved_grid_has_page(view->game_selected,count,1)?(unsigned)(first/slots+1):pages;
        snprintf(position,sizeof(position),cc_text(CC_TX_PAGE_U_U_U_OF_U_GAMES_0819),
            page,pages,(unsigned)view->game_selected+1,(unsigned)count);
    } else if(count)snprintf(position,sizeof(position),cc_text(CC_TX_U_U_GAMES_0019),(unsigned)view->game_selected+1,(unsigned)count);
    else snprintf(position,sizeof(position),"%s",busy?cc_text(CC_TX_LOADING_SAVES_0271):cc_text(CC_TX_NO_GAMES_0952));
    draw_saved_shelf_filters(view,false);
    setup_copy(saved_count_box(),1,muted,position,true);
    if(view->save_panel) {
        save_context_backdrop();
        draw_game_context(view);
    }
}

static void draw_saves(const UiView *view)
{
    if(proto_saves_layout(view)) {draw_proto_saves(view);return;}
    if (view->save_search) {
        draw_search(view);
        return;
    }
    if (view->account_panel) {
        draw_save_panel(view);
        shortcut_id(saved_button, CC_TX_B_BACK_0206);
        return;
    }
    if (view->save_accounts) {
        draw_save_accounts(view);
        return;
    }

    const bool detail = view->save_detail,wide_profile=detail&&compact_drawer;
    const SaveItem *game = detail ? saves_game(view->game_selected) : NULL;
    label(36, 88, detail ? 500 : 320, 3, ink, detail ? cc_text(CC_TX_PROFILES_WITH_SAVES_0760) : view->account_games ? cc_text(CC_TX_ACCOUNT_SAVES_0750) : cc_text(CC_TX_SAVED_GAMES_0751));
    fit_label(36, 124, detail ? 495 : 780, 2, muted, game ? game->name :
          view->account_games ? cc_text(CC_TX_A_MARK_SAVES_X_BACK_UP_ALL_OR_MARKED_0076) :
          view->query[0] ? view->query : cc_text(CC_TX_CONSOLE_AND_USB_STORAGE_0599));
    if (!view->multi && !detail) {
        draw_save_tabs(view->account_games);
        if (!view->account_games) shortcut_id(save_find, CC_TX_X_SEARCH_1101);
        shortcut_state_id(drive_entry,CC_TX_CLOUD_0713,view->save_control == (saves_game_count() ? 4u : 3u));
    }
    if (!view->multi && detail && saves_profile_count()) {
        shortcut_state_id(game_find_button,CC_TX_BACK_UP_PROFILE_0894,view->save_control != 0);
    }
    const size_t count = detail ? saves_profile_count() : saves_game_count();
    const size_t selected = detail ? view->profile_selected : view->game_selected;
    const bool searching = !detail && saves_filter_busy();
    const bool loading = saves_loading();
    if (!count) {
        const char *message = saves_read_failed() ? cc_text(CC_TX_COULD_NOT_READ_THE_SAVED_GAMES_CATALOG_0689) :
            loading ? cc_text(CC_TX_LOADING_SAVES_0271) : searching ? cc_text(CC_TX_FINDING_GAMES_0229) : detail ? cc_text(CC_TX_NO_PROFILES_FOR_THIS_SAVE_0636) :
            view->query[0] ? cc_text(CC_TX_NO_MATCHES_PRESS_X_FOR_A_NEW_SEARCH_0939) :
            saves_favorites_only() ? cc_text(CC_TX_NO_FAVORITES_SELECT_VIEW_ALL_TO_RETURN_0633) : cc_text(CC_TX_NO_GAME_SAVES_FOUND_0649);
        if (loading || searching) {
            for (size_t slot = 0; slot < CARDS_SHOWN; ++slot) {
                Rect rect = profile_shelf(wide_profile,slot);
                card(rect, border, cream);
                skeleton_card(rect, false);
            }
            label(96, 365, 660, 2, muted, message);
            activity_line(96,390,663);
        } else empty_panel((Rect){36,183,782,155},MASK(pattern_saves),
                           view->query[0] ? MASK(empty_search) : MASK(empty_saves_local),
                           saves_read_failed() ? cc_text(CC_TX_SAVED_GAMES_UNAVAILABLE_0482) :
                           view->query[0] ? cc_text(CC_TX_NO_RESULTS_0973) : detail ? cc_text(CC_TX_NO_PROFILES_0959) : cc_text(CC_TX_NO_SAVES_0958),message);
    }
    const size_t first = sc_open(SC_SAVE_LEGACY,(Rect){wide_profile?48:94,169,wide_profile?792:664,179},wide_profile?265:224,1,3,1,count,first_save_card(selected, count));
    for (size_t slot = 0; slot < (CARDS_SHOWN+sc_extra) && first + slot < count; ++slot) {
        const size_t index = first + slot;
        const SaveItem *item = detail ? saves_profile(index) : saves_game(index);
        if (!item) continue;
        const bool focused = selected == index;
        const uint32_t fill = focused ? theme_fill(0xF0E0D0FF,accent) : cream;
        Rect rect = sc_box(profile_shelf(wide_profile,slot));
        bool marked = view->multi && (detail ? view->marked_profiles[index] : view->marked_games[index]);
        card(rect, marked ? green : focused ? accent : border, marked ? theme_fill(0xE2EFE5FF,green) : fill);
        if (focused && !view->save_control) focus_line(rect);
        if (marked) label(rect.x + 14, rect.y + 14, 44, 2, green, cc_text(CC_TX_YES_1007));
        else if (!detail && saves_game_favorite(index))
            label(rect.x + 14, rect.y + 14, 44, 2, accent, cc_text(CC_TX_SYMBOL_1242));
        bool name_pending = !detail && item->pending_icon && strlen(item->name) == 16 &&
                            strspn(item->name, "0123456789ABCDEF") == 16;
        if (!detail && item->pending_icon) skeleton_card(rect, !name_pending);
        else save_icon(rect.x + (rect.w - SAVE_ICON) / 2, rect.y + 7, item, detail, fill);
        if (!name_pending) save_title(rect, item->name);
        if (detail && item->detail[0])
            label(rect.x + 14, rect.y + 145, rect.w - 28, 2, muted, item->detail);
        else if (focused && !view->multi && !detail)
            draw_pad_hint_id(rect.x+14,rect.y+140,rect.w-28,view->account_games ? CC_TX_A_MARK_0075 : CC_TX_A_ACTIONS_0056,false);
    }
    sc_close();
    if (selected) direction_button(profile_prev(wide_profile),false);
    if (selected + 1 < count) direction_button(profile_next(wide_profile),true);
    if (count) {
        char position[64];
        snprintf(position, sizeof(position), !detail && view->query[0] ? cc_text(CC_TX_U_U_RESULTS_0020) : "%u / %u",
                 (unsigned)selected + 1, (unsigned)count);
        if (view->multi)
            snprintf(position, sizeof(position), view->account_games ? cc_text(CC_TX_U_SAVES_MARKED_0035) :
                     cc_text(CC_TX_U_MARKED_B_EXIT_SELECTION_0034), (unsigned)view->marked);
        label(203, 373, 598, 2, muted, position);
    }
    if (view->account_games) {
        shortcut_id(saved_button, CC_TX_B_ACCOUNTS_0205);
        if (!saves_filter_busy())
            shortcut_id(profile_actions(wide_profile), view->marked ? CC_TX_X_BACK_UP_SELECTION_1114 : CC_TX_X_BACK_UP_ALL_1115);
    } else if (view->multi) {
        if (view->marked) shortcut_id(profile_actions(wide_profile), CC_TX_X_ACTIONS_1098);
    } else if (detail) {
        shortcut_id(saved_button, CC_TX_B_BACK_0206);
        if (count) shortcut_id(profile_actions(wide_profile), CC_TX_X_ACTIONS_1098);
    } else {
        shortcut_id(saved_button, CC_TX_B_BACK_0206);
        char order[64];
        snprintf(order,sizeof(order),cc_text(CC_TX_ORDER_S_0727),saves_order_name());
        shortcut_state(save_order,order,view->save_control == 1);
        shortcut_state_id(save_favorites,saves_favorites_only() ? CC_TX_VIEW_ALL_1052 : CC_TX_FAVORITES_0465,view->save_control == 2);
        if (count) shortcut_state_id(save_favorite,saves_game_favorite(selected) ?
            CC_TX_Y_REMOVE_FAVORITE_1137 : CC_TX_Y_ADD_FAVORITE_1128,view->save_control == 3);
    }

}

#ifndef CREAM_PERF_BASELINE
static bool add_motion(Rect area, uint32_t color, MotionKind kind)
{
    if (!renderer || capture || motion_count == sizeof(motion) / sizeof(motion[0])) return false;
    if(sc_paint && (!sc_point(area.x,area.y)||!sc_point(area.x+area.w-1,area.y+area.h-1)))return false;
    motion[motion_count++] = (Motion){area, color, kind};
    return true;
}
#else
static bool add_motion(Rect area, uint32_t color, MotionKind kind)
{
    (void)area; (void)color; (void)kind;
    return false;
}
#endif

static bool sending(SendState state);
static bool notch_measured(const UiConnection *link);

static const char *connection_type(const LanServer *device);
static OSTime lan_arrival(const LanServer *peer,OSTime now);
static void draw_transfer(const UiView *view)
{
    const UiTransfer *t = &view->transfer;
    const SaveItem *game = saves_game(view->game_selected);
    const SaveItem *profile = saves_profile(view->profile_selected);
    label(36, 96, 782, 3, ink, t->multimedia ? cc_text(CC_TX_SEND_FILE_0416) : t->received ? cc_text(CC_TX_SEND_RECEIVED_BACKUP_0417) :
          t->account ? cc_text(CC_TX_BACK_UP_ACCOUNT_0893) :
          t->page == TRANSFER_SCOPE ? cc_text(CC_TX_CHOOSE_PROFILES_0397) : cc_text(CC_TX_SAVE_ACTIONS_0125));
    if (t->multimedia) label(36, 132, 782, 2, muted, t->media_many ? cc_text(CC_TX_MARKED_FILES_0188) : t->media_name);
    else if (t->received) label(36, 132, 782, 2, muted, drive_view()->backup.title);
    else if (t->account) label(36,132,782,2,muted,cc_text(t->page==TRANSFER_ACCOUNT_ONLINE?
          CC_TX_ACCOUNT_ONLINE_QUESTION:CC_TX_ACCOUNT_CHOOSE_CONTENT));
    else if (t->profile_backup && profile) label(36, 132, 782, 2, muted, profile->name);
    else if (t->selection) {
        char text[96];
        snprintf(text, sizeof(text), cc_text(CC_TX_U_S_SELECTED_0017), (unsigned)view->marked,
                 view->save_detail ? cc_text(CC_TX_PROFILES_1180) : cc_text(CC_TX_GAMES_1175));
        label(36, 132, 782, 2, muted, text);
    } else if (game) label(36, 132, 782, 2, muted, game->name);
    if (t->page == TRANSFER_SCOPE) {
        const size_t count=saves_profile_count();
        if(saves_loading()||!count){
            card((Rect){36,179,782,173},border,cream);
            centered_notch_label(WIDTH/2,52,802,241,2,muted,cc_text(saves_loading()?CC_TX_SCOPE_LOADING:CC_TX_SCOPE_EMPTY));
            if(saves_loading())skeleton_block((Rect){160,280,534,14});
        }else{
            card(choice_one,t->scope_choice==1?accent:border,t->scope_choice==1?beige:cream);
            card(choice_all,t->scope_choice==2?accent:border,t->scope_choice==2?beige:cream);
            /* Profile loader already resolves and caches the Mii raster; no decoding here. */
            pill((Rect){54,194,92,92},14,icon_mix(t->scope_choice==1?beige:cream,accent,24));
            small_picture(58,198,84,profile&&profile->has_icon?profile->pixels:NULL,ICON_MII);
            fit_label(158,200,238,2,muted,cc_text(CC_TX_ONE_PROFILE_1039));
            fit_label(158,235,238,3,ink,profile?profile->name:"");
            uint32_t profile_id=0;const char *profile_name=NULL;
            if(saves_export_profile(view->profile_selected,&profile_id,&profile_name) &&
               profile_id && profile_id==saves_favorite_account()){
                draw_favorite_star(158,268);
                fit_label(184,270,210,1,accent,cc_text(CC_TX_ACCOUNT_FAVORITE_LABEL));
            }
            action_icon(451,197,3,ICON_SAVE,accent);
            label(484,200,320,3,ink,cc_text(CC_TX_ALL_PROFILES_1032));
            char summary[96];snprintf(summary,sizeof(summary),cc_text(CC_TX_SCOPE_COUNT),(unsigned)count);
            label(453,241,345,2,ink,summary);
            fit_label(453,271,345,1,muted,cc_text(CC_TX_INCLUDES_SHARED_SAVE_IF_PRESENT_0510));
            if(count>1){
                direction_button(scope_prev,false);direction_button(scope_next,true);
                char profile_count[40];snprintf(profile_count,sizeof(profile_count),"%u / %u",(unsigned)view->profile_selected+1,(unsigned)count);
                centered_notch_label(233,116,350,331,2,muted,profile_count);
            }
            centered_notch_label(WIDTH/2,52,802,407,1,muted,cc_text(CC_TX_SCOPE_PICK_HINT));
            if(t->scope_choice)draw_pad_hint_id(241,438,210,CC_TX_A_CONTINUE_0066,false);
        }
    } else if(t->page==TRANSFER_CONFIRM){
        card((Rect){36,172,782,154},border,cream);
        const char *destination=t->action==0?cc_text(CC_TX_COPY_TO_SD_0321):t->action==1?cc_text(CC_TX_SEND_VIA_LAN_0415):cc_text(CC_TX_UPLOAD_TO_CLOUD_1004);
        action_icon(58,196,4,t->action==0?ICON_COPY:t->action==1?ICON_SEND:ICON_CLOUD,accent);
        label(107,197,690,3,ink,destination);
        char summary[100];
        if(t->selection && !view->save_detail)snprintf(summary,sizeof(summary),cc_text(CC_TX_SCOPE_MARKED_GAMES),(unsigned)view->marked);
        else if(t->selection)snprintf(summary,sizeof(summary),cc_text(CC_TX_SCOPE_COUNT),(unsigned)view->marked);
        else if(t->all)snprintf(summary,sizeof(summary),cc_text(CC_TX_SCOPE_COUNT),(unsigned)saves_profile_count());
        else snprintf(summary,sizeof(summary),"%s",profile?profile->name:cc_text(CC_TX_SCOPE_EMPTY));
        label(107,240,690,2,muted,summary);
        if(t->action==1){
            unsigned n=0;for(size_t i=0;i<t->count;++i)if(t->checked&(1u<<i))++n;
            snprintf(summary,sizeof(summary),cc_text(CC_TX_SCOPE_DESTINATIONS),n);
            label(107,274,690,2,muted,summary);
        }else fit_label(107,274,690,1,muted,cc_text(t->action==0?CC_TX_SCOPE_LOCAL_ONLY:CC_TX_SCOPE_CLOUD_ONLY));
        shortcut_id(scope_confirm,CC_TX_SCOPE_CONFIRM_ACTION);
    } else if(t->page==TRANSFER_ACCOUNT_ONLINE){
        bool without=t->account_online==ACCOUNT_ONLINE_EXCLUDE,with=t->account_online==ACCOUNT_ONLINE_INCLUDE;
        card(account_offline_card,without?accent:border,without?beige:cream);
        card(account_online_card,with?accent:border,with?beige:cream);
        if(without)focus_line(account_offline_card);
        if(with)focus_line(account_online_card);
        action_icon(54,199,3,ICON_MII,accent);
        fit_label(94,200,304,3,ink,cc_text(CC_TX_ACCOUNT_WITHOUT_ONLINE));
        fit_label(54,244,345,2,muted,cc_text(CC_TX_ACCOUNT_PUBLIC_FIELDS));
        fit_label(54,269,345,2,muted,cc_text(CC_TX_ACCOUNT_NO_KEYS));
        fit_label(54,304,345,1,muted,cc_text(CC_TX_ACCOUNT_OFFLINE_HINT));
        action_icon(450,199,3,ICON_NETWORK,accent);
        fit_label(490,200,308,3,ink,cc_text(CC_TX_ACCOUNT_WITH_ONLINE));
        fit_label(450,244,345,2,muted,cc_text(CC_TX_ACCOUNT_ONLINE_FILES));
        fit_label(450,269,345,2,muted,cc_text(CC_TX_ACCOUNT_ONLINE_PRIVATE));
        fit_label(450,304,345,1,muted,cc_text(CC_TX_ACCOUNT_TRUSTED_DEST));
        uint32_t ids[12];char names[12][64];char scope[160];
        size_t total=saves_accounts(ids,names);
        const char *destination=cc_text(t->action==0?CC_TX_COPY_TO_SD_0321:
            t->action==1?CC_TX_SEND_VIA_LAN_0415:CC_TX_UPLOAD_TO_CLOUD_1004);
        const char *who=view->account_selected<total?names[view->account_selected]:cc_text(CC_TX_ALL_ACCOUNTS_1029);
        snprintf(scope,sizeof(scope),"%s  ·  %.64s",destination,who);
        centered_notch_label(WIDTH/2,48,806,368,2,ink,scope);
        centered_notch_label(WIDTH/2,48,806,397,1,muted,cc_text(CC_TX_ACCOUNT_EXPLICIT_HINT));
        if(without||with)draw_pad_hint_id(241,420,210,CC_TX_A_CONTINUE_0066,false);
    } else if (t->page == TRANSFER_ACTIONS) {
        const char *labels[] = {cc_text(CC_TX_COPY_TO_SD_0321), cc_text(CC_TX_SEND_VIA_LAN_0415), cc_text(CC_TX_UPLOAD_TO_CLOUD_1004)};
        const char *details[] = {cc_text(t->account?CC_TX_ACCOUNT_PROFILE_ONLY_SD:CC_TX_SAVE_A_ZIP_TO_THE_CARD_0489),
                                 cc_text(t->account?CC_TX_ACCOUNT_PROFILE_ONLY_LAN:CC_TX_CHOOSE_ONE_OR_MORE_DEVICES_0395),
                                 t->account?cc_text(t->all?CC_TX_ACCOUNT_CLOUD_WITH_SAVES:CC_TX_ACCOUNT_CLOUD_WITHOUT_SAVES):
                                 drive_view()->linked ? cc_text(CC_TX_CREATE_A_SLOT_OR_UPLOAD_BACKUP_0327) : cc_text(CC_TX_LINK_GOOGLE_DRIVE_1078)};
        for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); ++i) {
            Rect rect = action_card(i);
            bool selected = i == t->action;
            card(rect, selected ? accent : border, selected ? beige : cream);
            if (selected) focus_line(rect);
            const Icon icons[] = {ICON_COPY, ICON_SEND, ICON_CLOUD};
            action_icon(53, rect.y + 17, 3, icons[i], accent);
            label(94, rect.y + 9, 700, 2, ink, labels[i]);
            label(94, rect.y + 30, 700, 2, muted, details[i]);
        }
        draw_pad_hint(241,420,550,t->account && t->action == 2 ?
                      (t->all ? cc_text(CC_TX_ACCOUNT_X_WITHOUT_SAVES) : cc_text(CC_TX_ACCOUNT_X_WITH_SAVES)) :
                      cc_text(CC_TX_A_CHOOSE_DESTINATION_0072),false);
    } else if (t->page == TRANSFER_TARGETS) {
        label(36, 160, 782, 2, ink, t->multimedia ? cc_text(CC_TX_MARK_DEVICES_TO_RECEIVE_THE_FILE_0592) : cc_text(CC_TX_VERIFY_AND_MARK_DEVICES_TO_RECEIVE_THE_1055));
        const size_t first = sc_open(SC_TARGETS,(Rect){36,188,782,180},46,1,4,0,t->count,visible_start(t->selected));
        for (size_t row = 0; row < (ROWS_SHOWN+sc_extra) && first + row < t->count; ++row) {
            const size_t index = first + row;
            const LanServer *device = &t->devices[index];
            const bool checked = (t->checked & (1u << index)) != 0;
            Rect rect = sc_box(device_row(row));
            const uint32_t fill=checked?theme_fill(0xE1EDE1FF,green):cream;
            OSTime now=OSGetSystemTime(),arrived=lan_arrival(device,now);
            unsigned elapsed=(unsigned)OSTicksToMilliseconds(now-arrived);
            uint32_t edge=index==t->selected?accent:border;
            if(elapsed<440 && !(notch_options&NOTCH_REDUCE_MOTION))
                edge=icon_mix(edge,accent,(440-elapsed)*180/440);
            card(rect,edge,fill);
            pill((Rect){rect.x+8,rect.y+5,42,32},9,icon_mix(fill,accent,34));
            device_icon(50,rect.y+9,device->type,accent,fill);
            fit_label(96,rect.y+4,400,2,ink,device->name);
            fit_label(96,rect.y+22,336,1,muted,connection_type(device));
            bool verified = false;
            const UiConnection *link = NULL;
            for (size_t i = 0; i < view->link_count; ++i)
                if (view->links[i].port == device->port && !strcmp(view->links[i].host,device->host)) verified = true;
            for (size_t i = 0; i < view->connection_count; ++i)
                if (view->connections[i].device.port == device->port &&
                    !strcmp(view->connections[i].device.host,device->host)) {
                    link = &view->connections[i];
                    break;
                }
            const SendRow *tx = NULL;
            for (size_t i = 0; i < view->queue->count; ++i)
                if (sending(view->queue->rows[i].state) &&
                    view->queue->rows[i].port == device->port &&
                    !strcmp(view->queue->rows[i].host,device->host)) {
                    tx = &view->queue->rows[i];
                    break;
                }
            if (tx) {
                char detail[118];
                snprintf(detail,sizeof(detail),"%u%% · %.88s",tx->progress,tx->game);
                fit_label(454,rect.y+4,293,2,ink,detail);
                progress_bar((Rect){454,rect.y+23,292,4},tx->progress,accent);
            } else {
                Rect state={rect.x+433,rect.y+5,283,32};
                pill(state,8,icon_mix(fill,verified?green:accent,26));
                fit_label(state.x+11,state.y+4,state.w-51,2,verified ? green : ink,link && link->status ? cc_tr(link->status) :
                          verified ? cc_text(CC_TX_CONNECTED_0292) : cc_text(CC_TX_A_LINK_0090));
                if(!verified)fit_label(state.x+11,state.y+22,state.w-28,1,muted,cc_text(CC_TX_NOT_MEASURED_0953));
                if (link && notch_measured(link)) {
                    unsigned ms = (unsigned)link->probe_ms;
                    unsigned bars = ms <= 20 ? 4 : ms <= 60 ? 3 : ms <= 150 ? 2 : 1;
                    for (unsigned i = 0; i < 4; ++i)
                        pill((Rect){707+8*(int)i,rect.y+29-4*(int)(i+1),5,4*(int)(i+1)},1,
                             i < bars ? (bars > 2 ? green : accent) : border);
                }
            }
            if (verified) {
                card((Rect){761,rect.y+9,24,24},checked ? green : border,cream);
                if (checked) action_icon(765,rect.y+13,2,ICON_CHECK,green);
            }
        }
    sc_close();
        if (!t->count)
            label(54, 221, 744, 2, muted, view->activity == UI_SCANNING ?
                  cc_text(CC_TX_SEARCHING_FOR_DEVICES_0226) : cc_text(CC_TX_OPEN_LAN_CONNECTION_ON_ANDROID_OR_PC_A_0110));
        if (view->activity == UI_SCANNING) activity_line(36,371,782);
        shortcut_id(host_button,view->wiimote_control?
            (view->activity==UI_SCANNING?CC_TX_LAN_Y_CANCEL_SEARCH_3052:CC_TX_LAN_Y_SEARCH_3053):
            (view->activity==UI_SCANNING?CC_TX_LAN_X_CANCEL_SEARCH_3051:CC_TX_X_FIND_DEVICES_1103));
        if (t->message[0]) label(36,384,782,2,muted,t->message);
        if (t->checked) shortcut_id(send_button, CC_TX_R_SEND_0829);
    } else {
        card((Rect){36, 190, 782, 132}, border, cream);
        label(56, 217, 742, 2, ink, cc_tr(t->message));
    }
    shortcut_id(saved_button, CC_TX_B_BACK_0206);
}

static const char *send_state(SendState state)
{
    switch (state) {
        case PACKING: return cc_text(CC_TX_PREPARING_ZIP_0779);
        case UPLOADING: return cc_text(CC_TX_SENDING_0413);
        case RECONNECTING: return cc_text(CC_TX_RECONNECTING_0857);
        case SENT: return cc_text(CC_TX_DELIVERED_0411);
        case OFFERED: return cc_text(CC_TX_READY_TO_DOWNLOAD_0745);
        case SEND_REJECTED: return cc_text(CC_TX_REJECTED_0847);
        case SEND_FAILED: return cc_text(CC_TX_ERROR_1216);
        case SEND_CANCELLED: return cc_text(CC_TX_CANCELED_0248);
        default: return cc_text(CC_TX_WAITING_0406);
    }
}

static bool sending(SendState state) { return state == PACKING || state == UPLOADING || state == RECONNECTING; }

static const char *send_row_state(const SendRow *row){
    if(row->local_copy){
        if(row->paused)return cc_text(CC_TX_PAUSED_0753);
        if(row->state==PACKING||row->state==UPLOADING)return cc_text(CC_TX_UP_SD_STAGE);
        if(row->state==SENT)return cc_text(CC_TX_RESULT_SAVED_0903);
    }
    return send_state(row->state);
}
static bool sd_backup_active(const SendRow *row){
    return row->local_copy&&!row->paused&&!row->pause_requested&&(row->state==PACKING||row->state==UPLOADING);
}
static unsigned dock_local_backup_count(const UiView *view){
    unsigned n=0;
    for(size_t i=0;i<view->queue->count;++i){
        const SendRow *q=&view->queue->rows[i];
        n+=q->local_copy&&(q->state==QUEUED||sending(q->state));
    }
    return n;
}
static void sd_backup_cue(Rect r,bool active,uint32_t tone){
    int side=r.w<r.h?r.w:r.h,scale=side/8;
    if(scale<1)return;
    side=scale*8;
    Rect icon={r.x+(r.w-side)/2,r.y+(r.h-side)/2,side,side};
    action_icon(icon.x,icon.y,scale,ICON_SD_BACKUP,tone);
    /* This is an activity light, not estimated bytes or a fake percentage.
       The static down arrow stays visible if motion is reduced or unavailable. */
    if(active&&!(notch_options&NOTCH_REDUCE_MOTION))add_motion(icon,tone,MOTION_SD_DOWN);
}

static void draw_connection_status(const char *status, bool linked, bool reconnecting)
{
    enum { X = 629, Y = 36, W = 176, H = 30 };
    static uint32_t pixels[W * H];
    static char previous[144];
    static bool previous_link, previous_reconnect;
    static unsigned cached_theme;
    static bool cached_english;
    if (!capture && cached_english==cc_language_english() && cached_theme==appearance_rev && previous_link == linked && previous_reconnect == reconnecting &&
        !strcmp(previous,status)) {
        for (int row = 0; row < H; ++row)
            memcpy(canvas+(Y+row)*WIDTH+X,pixels+row*W,W*sizeof(uint32_t));
        return;
    }
    pill((Rect){X,Y,W,H},14,linked ? theme_fill(0xE2EFE5FF,green) : beige);
    pill((Rect){640,47,8,8},4,reconnecting ? theme_warning() : linked ? green : muted);
    label(656,44,141,2,ink,cc_tr(status));
    if (!capture) {
        for (int row = 0; row < H; ++row)
            memcpy(pixels+row*W,canvas+(Y+row)*WIDTH+X,W*sizeof(uint32_t));
        snprintf(previous,sizeof(previous),"%s",status);
        cached_theme=appearance_rev;cached_english=cc_language_english();
        previous_link = linked;
        previous_reconnect = reconnecting;
    }
}

static bool notch_measured(const UiConnection *link)
{
    return strcmp(link->status,"Probando.") && link->probe_ended && link->probe_ok && link->probe_ms>=0 &&
        strcmp(link->status,"Desconectado") && strcmp(link->status,"Sin respuesta") &&
        strcmp(link->status,"Reconectando…");
}
static unsigned connection_bars(const UiConnection *link)
{
    if(!link->live_measured && !notch_measured(link))return 0;
    unsigned ms=(unsigned)(link->live_measured?link->status_ms:link->probe_ms);
    return ms<=20?4:ms<=60?3:ms<=150?2:1;
}
static void draw_connection_bars(int x,int y,unsigned bars)
{
    const uint32_t quality=bars>=3?green:bars==2?theme_warning():theme_error();
    for(unsigned i=0;i<4;++i) {
        int h=4+3*(int)i;
        Rect bar={x+7*(int)i,y-h,5,h};
        pill(bar,1,i<bars?quality:icon_mix(cream,ink,130));
        if(i>=bars && h>4)pill((Rect){bar.x+1,bar.y+1,bar.w-2,bar.h-2},0,cream);
    }
}
/* A neutral travelling highlight means measuring, not a signal reading. */
static unsigned signal_scan_weight(unsigned ms,unsigned bar){
    unsigned t=(ms%1000u+1000u-(bar%4u)*155u)%1000u;
    return t<175?255u*t/175u:t<350?255u*(350u-t)/175u:0u;
}
static void draw_link_strength(int x,int y,unsigned bars,bool checking){
    if(!checking){draw_connection_bars(x,y,bars);return;}
    if(notch_options&NOTCH_REDUCE_MOTION){draw_connection_bars(x,y,0);return;}
#ifndef CREAM_PERF_BASELINE
    if(add_motion((Rect){x,y-13,26,13},accent,MOTION_SIGNAL_SCAN))return;
#endif
    unsigned ms=(unsigned)OSTicksToMilliseconds(OSGetSystemTime());
    for(unsigned i=0;i<4;++i){int h=4+3*i;uint32_t c=icon_mix(border,accent,signal_scan_weight(ms,i));
        pill((Rect){x+(int)i*7,y-h,5,h},1,c);}
}
static const char *connection_type(const LanServer *device)
{
    if(!strncmp(device->type,"wiiu",4))return cc_text(CC_TX_WII_U_1217);
    if(!strcmp(device->type,"windows") || !strcmp(device->type,"desktop") || !strcmp(device->type,"pc"))return cc_text(CC_TX_COMPUTER_0289);
    if(strstr(device->type,"tablet"))return cc_text(CC_TX_TABLET_1010);
    if(strstr(device->type,"android") || strstr(device->type,"phone"))return cc_text(CC_TX_PHONE_0278);
    return cc_text(CC_TX_DEVICE_0372);
}
static void connection_detail(const UiConnection *link,char *text,size_t cap)
{
    if(!strcmp(link->status,"Probando."))snprintf(text,cap,cc_text(CC_TX_TESTING_0790));
    else if(link->live_measured)snprintf(text,cap,cc_text(CC_TX_LIVE_D_MS_0410),link->status_ms);
    else if(notch_measured(link))snprintf(text,cap,"%s · %d ms",link->probe_ms<=60?cc_text(CC_TX_STABLE_0445):cc_text(CC_TX_VARIABLE_1044),link->probe_ms);
    else if(link->probe_ended && !link->probe_ok && strcmp(link->status,"Desconectado"))
        snprintf(text,cap,cc_text(CC_TX_NO_RESPONSE_0969));
    else snprintf(text,cap,"%s",cc_tr(link->status));
}

static void cloud_cue(Rect r,bool down,bool active,uint32_t tone)
{
    const int side=r.w>34?4:r.w>25?3:2;
    action_icon(r.x+(r.w-8*side)/2,r.y,side,ICON_CLOUD,active?icon_mix(cream,tone,130):tone);
    /* The animated glyph has a clipped sweep through the cached cloud mask.
     * Leave a static direction arrow for paused/reduced-motion modes. */
    if(active && !(notch_options&NOTCH_REDUCE_MOTION) && add_motion(r,tone,down?MOTION_CLOUD_DOWN:MOTION_CLOUD_UP))return;
    int x=r.x+r.w/2,y=r.y+r.h-8,dir=down?1:-1;
    pill((Rect){x-1,y-3,2,7},1,tone);
    for(int k=0;k<3;++k){
        pill((Rect){x-k-1,y+(3-k)*dir,2,2},1,tone);
        pill((Rect){x+k-1,y+(3-k)*dir,2,2},1,tone);
    }
}
static uint64_t notch_transfer_label_key(const char *label,unsigned source)
{
    uint64_t n=5381;
    for(const unsigned char *p=(const unsigned char *)(label?label:"");*p;++p)n=((n<<5)+n)^*p;
    return ((uint64_t)source<<60)|(n&UINT64_C(0x0fffffffffffffff));
}
static bool notch_transfer_at(const UiView *view,unsigned tab,size_t row,NotchTransfer *out)
{
    const DriveView *drive=notch_drive(view);
    if(view->notch_demo && tab==DOCK_DOWNLOADS && view->lan_incoming){
        static const CcTextId names[]={CC_TX_TV_SCREENSHOT_PNG_0257,CC_TX_WII_U_ACCOUNT_ZIP_0334,CC_TX_SAMPLE_VIDEO_MP4_1093};
        static const CcTextId sources[]={CC_TX_SAMPLE_PC_0737,CC_TX_SAMPLE_PHONE_0620,CC_TX_SAMPLE_PC_0737};
        static const CcTextId types[]={CC_TX_IMAGE_0505,CC_TX_ACCOUNT_0331,CC_TX_VIDEO_1092};
        {
            unsigned hidden=view->notch_preview_completed|view->notch_preview_cancelled;
            unsigned i=preview_order_at(&view->preview_queue,0,(unsigned)row,hidden,view->notch_preview_paused);
            if(i>=3)return false;
            unsigned bit=1u<<i;
            *out=(NotchTransfer){.key=(UINT64_C(5)<<60)|i,.name=cc_text(names[i]),.tab=tab,
                .percent=(int)(view->preview_queue.elapsed[i]*100/preview_duration(i)),
                .cloud=view->notch_preview_scenario==4&&i==2,.source=view->notch_preview_scenario==4&&i==2?"Google Drive":cc_text(sources[i]),.destination=cc_text(CC_TX_WII_U_1217),.type=cc_text(types[i]),
                .bytes=UINT64_C(1536000)*(i+1),.elapsed=view->preview_queue.elapsed[i],
                .paused=!!(view->notch_preview_paused&bit),.can_pause=true,.can_cancel=true,.waiting=row>0,
                .priority=!!(view->notch_preview_priority&bit),.can_priority=row>0||!!(view->notch_preview_paused&bit)};
            return true;
        }
        return false;
    }
    if(tab==DOCK_DOWNLOADS && view->lan_incoming) {
        size_t count=lan_receive_count();
        if(row<count){
            static LanReceiveInfo cache[9];
            if(row>=9||!lan_receive_at(row,&cache[row]))return false;
            const LanReceiveInfo *in=&cache[row];
            *out=(NotchTransfer){.key=(UINT64_C(1)<<60)|in->key,.name=in->name,.percent=(int)in->progress,.tab=tab,
                .reconnecting=in->reconnecting,.waiting=in->deferred,.source=in->sender[0]?in->sender:in->host,
                .destination="Wii U",.type=in->type,.bytes=in->bytes,.elapsed=in->elapsed_ms,.paused=in->paused,
                .can_pause=in->can_pause,.can_cancel=true,.can_priority=in->can_priority,.priority=in->priority};
            return true;
        }
        row-=count;
    }
    if(drive->transfer && tab==(drive->downloading?DOCK_DOWNLOADS:DOCK_TRANSFERS)) {
        if(!row) {
            *out=(NotchTransfer){.key=notch_transfer_label_key(drive->transfer_label,drive->downloading?2:3),
                .name=(strstr(drive->transfer_label," · ") ? strstr(drive->transfer_label," · ")+strlen(" · ") : drive->transfer_label),
                .percent=(int)drive->percent,.tab=tab,.cloud=true,.source=drive->downloading?"Google Drive":"Wii U",
                .destination=drive->downloading?"Wii U":"Google Drive",.type=cc_text(CC_TX_FILE_0180),.bytes=drive->transfer_bytes,
                .elapsed=drive->transfer_elapsed_ms,.paused=drive->transfer_paused,.pause_requested=drive->transfer_pause_requested,
                .can_pause=drive->transfer_can_pause,.can_cancel=true};
            return true;
        }
        --row;
    }
    if(tab==DOCK_TRANSFERS)for(size_t i=0;i<view->queue->count;++i) {
        const SendRow *q=&view->queue->rows[i];
        if(q->state!=QUEUED && q->state!=PACKING && q->state!=UPLOADING && q->state!=RECONNECTING)continue;
        if(row){--row;continue;}
        uint64_t key=(UINT64_C(4)<<60)|((uint64_t)q->batch<<16)|(uint64_t)(q->target&0xffff);
        *out=(NotchTransfer){.key=key,.name=q->game,.percent=(q->state==UPLOADING||q->state==RECONNECTING||q->progress)?(int)q->progress:-1,
            .tab=tab,.cloud=view->notch_demo&&view->notch_preview_scenario==4&&q->target==2,.local_copy=q->local_copy,.reconnecting=q->state==RECONNECTING,
            .source="Wii U",.destination=q->local_copy?cc_text(CC_TX_SD_CARD_1009):q->device,.type=q->scope,
            .bytes=q->bytes,.elapsed=q->elapsed_ms,.batch=q->batch,.target=q->target,
            .paused=q->paused,.pause_requested=q->pause_requested,.can_pause=q->can_pause,
            .can_cancel=true,.waiting=q->state==QUEUED,.packing=q->state==PACKING,.priority=q->priority,.can_priority=q->state==QUEUED&&(!q->priority||q->paused)};
        return true;
    }
    return false;
}
static bool notch_header_transfer(const UiView *view,NotchTransfer *out)
{
    NotchTransfer candidate;
    bool any=false;
    const unsigned tabs[]={DOCK_DOWNLOADS,DOCK_TRANSFERS};
    for(unsigned column=0;column<2;++column) {
        for(size_t row=0;notch_transfer_at(view,tabs[column],row,&candidate);++row) {
            if(!any){*out=candidate;any=true;}
            if(candidate.key==view->notch_pinned){*out=candidate;return true;}
            if(!view->notch_pinned)return true;
        }
    }
    return any;
}
size_t ui_dock_transfer_count(const UiView *view){
    return dock_count_for(view,view->dock_tab);
}
int ui_dock_transfer_action(const UiView *view,int focus){
    NotchTransfer item;
    if(!notch_transfer_at(view,view->dock_tab,view->dock_transfer,&item))return UI_NONE;
    return focus==0&&item.can_pause?UI_DOCK_TRANSFER_PAUSE:focus==1&&item.can_cancel?UI_DOCK_TRANSFER_CANCEL:
           focus==2&&item.can_priority?UI_DOCK_TRANSFER_PRIORITY:focus==3&&!(notch_options&NOTCH_NO_PIN)?UI_DOCK_PIN_ROW0:UI_NONE;
}
uint64_t ui_dock_transfer_key(const UiView *view){
    NotchTransfer item;return notch_transfer_at(view,view->dock_tab,view->dock_transfer,&item)?item.key:0;
}
bool ui_dock_transfer_control(UiView *view,int action){
    NotchTransfer item;
    if(!notch_transfer_at(view,view->dock_tab,view->dock_transfer,&item)||item.key!=view->dock_transfer_key)return false;
    TransferControl cmd;
    if(action==UI_DOCK_TRANSFER_PAUSE&&item.can_pause)cmd=item.paused||item.pause_requested?TRANSFER_RESUME:TRANSFER_PAUSE;
    else if(action==UI_DOCK_TRANSFER_CANCEL&&item.can_cancel)cmd=TRANSFER_CANCEL;
    else if(action==UI_DOCK_TRANSFER_PRIORITY&&item.can_priority)cmd=TRANSFER_PRIORITIZE;
    else return false;
    switch(item.key>>60){
        case 4:return send_queue_control(item.batch,item.target,cmd);
        case 1:return lan_receive_key_control(item.key&UINT64_C(0x0fffffffffffffff),cmd);
        case 2:case 3:return drive_transfer_control(cmd);
        default:return false;
    }
}
bool ui_toggle_transfer_pin(UiView *view,int row)
{
    NotchTransfer item;
    if(!(row<0?notch_header_transfer(view,&item):notch_transfer_at(view,view->dock_tab,ui_scroll_dock_base(view->dock_details?dock_transfer_first(view->dock_transfer):dock_summary_first(view->dock_transfer))+(size_t)row,&item)))return false;
    view->notch_pinned=view->notch_pinned==item.key?0:item.key;
    return true;
}
static void draw_pin(Rect button,bool pinned)
{
    glossy_button_state(button,pinned);
    int x=button.x+button.w/2,y=button.y+5;
    uint32_t tone=pinned?accent:muted;
    pill((Rect){x-4,y,9,2},1,tone);
    pill((Rect){x-2,y+2,5,5},0,tone);
    pill((Rect){x-5,y+7,11,2},1,tone);
    pill((Rect){x,y+9,1,7},0,tone);
}

static Rect notch_surface(bool detailed,int extension){
    (void)detailed;
    return extension?(Rect){20,0,WIDTH-40,DOCK_TOP+extension}:(Rect){74,0,WIDTH-148,DOCK_TOP};
}
/* Mirrored neck fits the larger corner HUD (clock with AM/PM, or cup).
   Cache quarter-pixel coverage of the exterior and its inner stroke. */
enum { NOTCH_EDGE_HEIGHT=76,NOTCH_EDGE_WIDTH=70,NOTCH_EDGE_X=20 };
static float notch_left_edge(float y){
    if(y<8.f){float d=8.f-y;return 82.f-sqrtf(64.f-d*d);}
    if(y<50.f)return 74.f;
    if(y>=76.f)return NOTCH_EDGE_X;
    float t=(y-50.f)/26.f;return 74.f-54.f*t*t*(3.f-2.f*t);
}
typedef struct {uint8_t outer,inner;} NotchCoverage;
static void notch_edge_coverage(NotchCoverage mask[NOTCH_EDGE_HEIGHT][NOTCH_EDGE_WIDTH]){
    for(int y=0;y<NOTCH_EDGE_HEIGHT;y++){
        float edge[4],inner[4];
        for(int j=0;j<4;j++){
            float sy=y+(.5f+j)*.25f;
            edge[j]=notch_left_edge(sy);
            float slope=(notch_left_edge(sy+.1f)-notch_left_edge(sy-.1f))*5.f;
            inner[j]=edge[j]+sqrtf(1.f+slope*slope);
        }
        for(int x=0;x<NOTCH_EDGE_WIDTH;x++){
            unsigned outer=0,inside=0;
            for(int j=0;j<4;j++)for(int k=0;k<4;k++){
                float sx=NOTCH_EDGE_X+x+(k+.5f)*.25f;
                outer+=sx>=edge[j];inside+=sx>=inner[j];
            }
            mask[y][x]=(NotchCoverage){(uint8_t)outer,(uint8_t)inside};
        }
    }
}
static uint32_t notch_under_pixel(int x,int y){
    if(!capture)return canvas[y*WIDTH+x];
    uint8_t *p=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+3*x;
    return (uint32_t)p[2]<<24|(uint32_t)p[1]<<16|(uint32_t)p[0]<<8|255;
}
/* Entry and expanded states share one silhouette. The shoulder is a
 * fixed smooth neck beneath the clock/cup; the rounded bottom travels with
 * the visible height. On a short drawer, the neck is still only partly
 * extended, never a full-width rectangular slab. */
typedef struct {int lo,hi;NotchCoverage edge[24];} NotchRow;
static float notch_rim_left(float y,int height){
    float x=notch_left_edge(y),rad=height==DOCK_TOP?10.f:12.f;
    float remain=(float)height-y;
    if(remain<rad){float d=rad-remain;if(d>rad)d=rad;if(d<0)d=0;x+=rad-sqrtf(rad*rad-d*d);}
    return x;
}
static NotchRow notch_scanline(int y,int height,bool retro){
    NotchRow out={0};if(y<0||y>=height)return out;
    if(retro){
        int row=(y/3)*3,base=((int)ceilf(notch_left_edge((float)row))+2)/3*3;
        const int edge=height-1-y;
        if(edge<9)base+=9-(edge/3)*3;
        if(base<20)base=20;
        out.lo=base;out.hi=base+3;
        for(int i=0;i<3;i++)out.edge[i]=(NotchCoverage){16,0};
        if(edge<3){out.hi=WIDTH/2;return out;}
        return out;
    }
    float edge[4],inner[4];float low=WIDTH/2,high=0;
    for(int j=0;j<4;j++){
        float sy=y+(j+.5f)*.25f;
        edge[j]=notch_rim_left(sy,height);
        float slope=(notch_rim_left(sy+.05f,height)-notch_rim_left(sy-.05f,height))*10.f;
        float normal=sqrtf(1.f+slope*slope);if(normal>6)normal=6;
        inner[j]=edge[j]+normal;
        if(edge[j]<low)low=edge[j];if(inner[j]>high)high=inner[j];
    }
    out.lo=(int)floorf(low);out.hi=(int)ceilf(high);
    if(out.lo<20)out.lo=20;
    if(out.hi-out.lo>24)out.hi=out.lo+24;
    for(int x=out.lo;x<out.hi;x++){
        unsigned outer=0,inside=0;
        for(int j=0;j<4;j++)for(int k=0;k<4;k++){
            float sx=x+(k+.5f)*.25f;
            outer+=sx>=edge[j];
            inside+=(y+(j+.5f)*.25f<(float)height-1.f)&&sx>=inner[j];
        }
        out.edge[x-out.lo]=(NotchCoverage){(uint8_t)outer,(uint8_t)inside};
    }
    return out;
}
static uint32_t notch_face_tone(bool retro){
    return retro?icon_mix(background,0x000000FF,dark_mode?76:8):cream;
}
static uint32_t notch_rim_tone(bool retro){
    return retro?icon_mix(border,dark_mode?accent:0x141817FF,dark_mode?170:142):border;
}
static void draw_notch_rows(int height,int start,bool retro,uint32_t shell,uint32_t rim){
    /* The long uncurved sides are one span each. Subpixel work is confined
       to the symmetric neck and final corner pixels. */
    for(int y=start;y<height;y++){
        if(y>=NOTCH_EDGE_HEIGHT && y<height-12){
            int stroke=retro?3:1;
            horizontal(20,y,stroke,rim);horizontal(20+stroke,y,WIDTH-40-2*stroke,shell);
            horizontal(WIDTH-20-stroke,y,stroke,rim);continue;
        }
        NotchRow row=notch_scanline(y,height,retro);
        if(retro&&row.hi==WIDTH/2){horizontal(row.lo,y,WIDTH-2*row.lo,rim);continue;}
        for(int x=row.lo;x<row.hi;x++){
            NotchCoverage c=row.edge[x-row.lo];if(!c.outer)continue;
            uint32_t tone=icon_mix(rim,shell,(c.inner*255u)/c.outer);
            int rr=WIDTH-1-x;
            horizontal(x,y,1,c.outer==16?tone:icon_mix(notch_under_pixel(x,y),tone,c.outer*255u/16));
            horizontal(rr,y,1,c.outer==16?tone:icon_mix(notch_under_pixel(rr,y),tone,c.outer*255u/16));
        }
        horizontal(row.hi,y,WIDTH-2*row.hi,y>=height-(retro?3:1)?rim:shell);
    }
}
static void draw_notch_surface(bool detailed,int extension)
{
    const Rect r=notch_surface(detailed,extension);const bool retro=solid_style==MATERIAL_ENAMEL;
    draw_notch_rows(r.h,0,retro,notch_face_tone(retro),notch_rim_tone(retro));
    if(!solid_style)pill((Rect){85,2,WIDTH-170,6},3,icon_mix(cream,dark_mode?accent:0xFFFFFFFF,dark_mode?58:92));
}
static unsigned notch_device_kind(const char *type){
    if(strstr(type,"android")||strstr(type,"phone"))return 0;
    if(strstr(type,"windows")||strstr(type,"desktop")||!strcmp(type,"pc"))return 1;
    if(strstr(type,"wii"))return 2;
    if(strstr(type,"tablet"))return 3;
    return 4;
}
static size_t dock_count_for(const UiView *view,unsigned tab){
    const DriveView *d=notch_drive(view);
    if(tab==DOCK_LINKS)return view->connection_count;
    if(tab==DOCK_DOWNLOADS){
        unsigned count=view->lan_incoming?(view->notch_demo?1u:(unsigned)lan_receive_count()):0u;
        if(view->notch_demo&&count){unsigned m=view->notch_preview_cancelled|view->notch_preview_completed;count=3-!!(m&1)-!!(m&2)-!!(m&4);}
        return count+(d->transfer&&d->downloading);
    }
    return view->queue->active+view->queue->pending+(d->transfer&&!d->downloading);
}
static Rect badge_content_box(Rect box,int ink_w,int ink_h){
    if(ink_w<=0||ink_h<=0||box.w<=2||box.h<=2)return (Rect){0};
    int w=ink_w,h=ink_h;
    if(w>box.w-2){w=box.w-2;h=(ink_h*w+ink_w/2)/ink_w;}
    if(h>box.h-2){h=box.h-2;w=(ink_w*h+ink_h/2)/ink_h;}
    if(w<1)w=1;if(h<1)h=1;
    return (Rect){box.x+(box.w-w)/2,box.y+(box.h-h)/2,w,h};
}
static BadgeMask *notch_number_mask(const char *text){
    if(!body_font||!text[0]||strlen(text)>=sizeof(badge_masks[0].text))return NULL;
    for(unsigned i=0;i<BADGE_MASK_SLOTS;++i)
        if(badge_masks[i].font==body_font&&!strcmp(badge_masks[i].text,text))return &badge_masks[i];
    SDL_Surface *raw=TTF_RenderUTF8_Blended(body_font,text,(SDL_Color){255,255,255,255});
    if(!raw)return NULL;
    SDL_Surface *g=SDL_ConvertSurfaceFormat(raw,SDL_PIXELFORMAT_RGBA8888,0);SDL_FreeSurface(raw);
    if(!g)return NULL;
    int x0=g->w,y0=g->h,x1=-1,y1=-1;
    for(int y=0;y<g->h;++y){
        const uint32_t *row=(const uint32_t*)((const uint8_t*)g->pixels+y*g->pitch);
        for(int x=0;x<g->w;++x)if(row[x]&255){if(x<x0)x0=x;if(x>x1)x1=x;if(y<y0)y0=y;if(y>y1)y1=y;}
    }
    int w=x1-x0+1,h=y1-y0+1;BadgeMask *m=NULL;
    if(w>0&&h>0&&w<=BADGE_MASK_W&&h<=BADGE_MASK_H){
        m=&badge_masks[badge_mask_next++%BADGE_MASK_SLOTS];
        m->font=body_font;m->w=(uint8_t)w;m->h=(uint8_t)h;
        snprintf(m->text,sizeof(m->text),"%s",text);
        for(int y=0;y<h;++y){
            const uint32_t *row=(const uint32_t*)((const uint8_t*)g->pixels+(y+y0)*g->pitch);
            for(int x=0;x<w;++x)m->alpha[y*w+x]=(uint8_t)row[x+x0];
        }
    }
    SDL_FreeSurface(g);return m;
}
static void notch_badge_text(Rect box,uint32_t color,const char *text){
    BadgeMask *m=notch_number_mask(text);
    if(!m){
        centered_notch_label(box.x+box.w/2,box.x+1,box.x+box.w-1,box.y+(box.h-7)/2,1,color,text);return;
    }
    Rect r=badge_content_box(box,m->w,m->h);
    for(int y=0;y<r.h;++y){
        int yy=r.y+y;if(yy<sc_clip.y||yy>=sc_clip.y+sc_clip.h)continue;
        unsigned sy=(unsigned)y*m->h/r.h;
        for(int x=0;x<r.w;++x){
            int xx=r.x+x;if(xx<sc_clip.x||xx>=sc_clip.x+sc_clip.w)continue;
            unsigned a=m->alpha[sy*m->w+(unsigned)x*m->w/r.w];
            if(a){uint32_t *dst=&canvas[(size_t)yy*WIDTH+xx];*dst=a==255?color:over_text(*dst,color,a);}
        }
    }
}
static void notch_count_pill(Rect r,unsigned count,uint32_t fill){
    char n[16];snprintf(n,sizeof(n),"%u",count);
    pill(r,r.h/2,fill);notch_badge_text(r,ink,n);
}
static const UiConnection *notch_link(const UiView *view,const LanServer *peer){
    for(size_t n=0;n<view->connection_count;++n){
        const LanServer *c=&view->connections[n].device;
        if(c->port==peer->port&&!strcmp(c->host,peer->host))return &view->connections[n];
    }
    return NULL;
}
static PadColors notch_ticket_palette(bool active){
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    uint32_t paper=icon_mix(p->surface,p->panel,150);
    paper=icon_mix(paper,p->primary,active?65:32);
    if(!dark_mode)paper=icon_mix(paper,0x000000FF,18);
    return (PadColors){paper,icon_mix(p->outline,p->primary,105),p->text};
}
static int notch_header_goal=-1,notch_header_origin;
static OSTime notch_header_changed,notch_cells_changed;
static int notch_cell_goal=-1,notch_cell_origin;
static int notch_cell_width(int target,OSTime now){
    if(notch_cell_goal<0||(notch_options&NOTCH_REDUCE_MOTION)){notch_cell_goal=target;notch_cells_changed=0;return target;}
    unsigned t=notch_cells_changed?(unsigned)OSTicksToMilliseconds(now-notch_cells_changed):230;
    int w=notch_cell_goal;
    if(t<230){float v=(float)t/230.f-1.f;w=notch_cell_goal+(int)((notch_cell_goal-notch_cell_origin)*v*v*(2.1f*v+1.1f));}
    if(notch_cell_goal!=target){notch_cell_goal=target;notch_cell_origin=w;notch_cells_changed=now;}
    else if(t>=230)notch_cells_changed=0;
    return w;
}
static int notch_header_width(int target,OSTime now){
    if(notch_header_goal<0 || (notch_options&NOTCH_REDUCE_MOTION)){
        notch_header_goal=notch_header_origin=target;notch_header_changed=0;return target;
    }
    uint64_t ms=notch_header_changed?(uint64_t)OSTicksToMilliseconds(now-notch_header_changed):240;
    int width=notch_header_goal;
    if(ms<240){
        float t=ms/240.f-1.f;float k=t*t*(2.2f*t+1.2f)+1.f;
        width=notch_header_origin+(int)((notch_header_goal-notch_header_origin)*k);
    }
    if(target!=notch_header_goal){notch_header_origin=width;notch_header_goal=target;notch_header_changed=now;}
    else if(ms>=240)notch_header_changed=0;
    return width;
}
static void draw_notch_controls(const UiView *view)
{
    NotchTransfer transfer;
    const bool active=notch_header_transfer(view,&transfer);
    const unsigned waiting = (unsigned)view->queue->pending;
    unsigned alerts=view->offer_pending&&!view->offer_read;
    for(unsigned j=0;j<view->issue_count;++j)alerts+=!view->issues[j].read;
    char text[124];
    if(!(notch_options&NOTCH_HIDE)) {
    const size_t connected=(notch_options&NOTCH_NO_DEVICES)?0:view->link_count;
    const bool motion=active||waiting;
    unsigned members[5]={0},types=0;const LanServer *examples[5]={0};
    for(size_t i=0;i<connected;++i){unsigned k=notch_device_kind(view->links[i].type);if(!members[k]++)++types;examples[k]=&view->links[i];}
    int target=!connected?0:!motion?600:connected==1?206:52+38*(int)types;
    int width=notch_header_width(target,OSGetSystemTime());
    /* Never draw an old device block over a newly arrived transfer's controls. */
    if(!connected)width=0;else if(width<46)width=46;
    if(width>(motion?306:600))width=motion?306:600;
    int x=80;
    if(connected){
        pill((Rect){x,5,width,39},8,beige);
        action_icon(x+5,6,2,ICON_LAN,ink);fit_label(x+3,27,34,1,ink,cc_text(CC_TX_LAN_1243));
        int space=width-40;
        if(space<0)space=0;
        if(space>0 && space/(int)connected>=118){
            int col=notch_cell_width(space/(int)connected,OSGetSystemTime());
            for(size_t i=0;i<connected;++i){
                const LanServer *peer=&view->links[i];const UiConnection *link=notch_link(view,peer);
                int left=x+37+(int)i*col,avail=x+width-left-3;
                if(avail>col)avail=col;
                if(avail<35)break;
                device_icon(left,9,peer->type,ink,beige);
                fit_label(left+29,7,avail-32,2,ink,peer->name);
                unsigned bars=link?connection_bars(link):0;if(avail>=61)draw_connection_bars(left+30,39,bars);
                if(avail>65)fit_label(left+61,25,avail-64,1,ink,bars>=3?cc_text(CC_TX_STRONG_0469):bars==2?cc_text(CC_TX_MEDIUM_0595):bars==1?cc_text(CC_TX_WEAK_0380):cc_text(CC_TX_NOT_MEASURED_0953));
            }
        }else if(types&&space>0){
            int col=notch_cell_width(space/(int)types,OSGetSystemTime()),j=0;
            for(unsigned k=0;k<5;++k)if(members[k]){
                int left=x+36+j++*col;
                if(col<28||left+33>x+width)continue;
                device_icon(left,8,examples[k]->type,ink,beige);
                if(members[k]>1 && !(notch_options&NOTCH_NO_COUNTS))notch_count_pill((Rect){left+15,25,22,17},members[k],icon_mix(cream,accent,78));
            }
        }
        x+=width+4;
    }
    if(motion&&active){
        if(!(notch_options&NOTCH_NO_COUNTS)){
            const unsigned total=(unsigned)dock_count_for(view,DOCK_TRANSFERS),local=dock_local_backup_count(view);
            const unsigned nums[]={total>local?total-local:0,(unsigned)dock_count_for(view,DOCK_DOWNLOADS),local};
            for(unsigned i=0;i<3;++i)if(nums[i]){
                const int w=nums[i]>9?54:45;
                pill((Rect){x,7,w,35},8,icon_mix(beige,i==1?green:accent,38));
                action_icon(x+3,17,2,i==2?ICON_SD_BACKUP:i==1?ICON_TRAY:ICON_SEND,ink);
                snprintf(text,sizeof(text),"%u",nums[i]);notch_badge_text((Rect){x+22,7,w-24,35},ink,text);x+=w+3;
            }
        }
        int right=681;const bool pin=!(notch_options&NOTCH_NO_PIN);
        int usable=pin?notch_pin_header.x-4:right-4;
        pill((Rect){x,5,right-x,39},9,beige);
        const char *name=transfer.name&&*transfer.name?transfer.name:cc_text(CC_TX_TRANSFER_1033);
        const char *direction=transfer.paused?cc_text(CC_TX_PAUSED_0753):transfer.reconnecting?cc_text(CC_TX_RECONNECTING_0857):
            transfer.local_copy&&!transfer.waiting?cc_text(CC_TX_UP_SD_STAGE):
            transfer.percent<0?cc_text(CC_TX_QUEUED_0405):transfer.tab==DOCK_DOWNLOADS?cc_text(CC_TX_RECEIVING_0853):cc_text(CC_TX_SENDING_0413);
        if(transfer.reconnecting && !(notch_options&NOTCH_REDUCE_MOTION))
            add_motion((Rect){x+10,38,50,4},accent,MOTION_HANDSHAKE);
        int glyphw=transfer.cloud||transfer.local_copy?28:0;
        if(transfer.local_copy)sd_backup_cue((Rect){x+3,7,24,32},!transfer.paused&&!transfer.pause_requested&&!transfer.waiting,accent);
        else if(transfer.cloud)cloud_cue((Rect){x+3,7,24,32},transfer.tab==DOCK_DOWNLOADS,!transfer.paused&&!transfer.waiting,accent);
        fit_label(x+7+glyphw,7,usable-x-11-glyphw,2,ink,name);
        fit_label(x+7+glyphw,26,usable-x-66-glyphw,1,muted,direction);
        if(transfer.percent>=0){
            snprintf(text,sizeof(text),"%d%%",transfer.percent>100?100:transfer.percent);
            Rect pct={usable-52,24,52,17};pill(pct,7,cream);notch_badge_text(pct,ink,text);
        }
        if(pin)draw_pin(notch_pin_header,transfer.key==view->notch_pinned);
    }
    if(!connected && !motion)
        centered_notch_label(WIDTH/2,66,notch_bell.x-8,17,2,muted,cc_text(CC_TX_NO_ACTIVITY_YET_0935));
    }
    glossy_button_state(notch_bell,view->alerts_modal ||
        (alerts && !(notch_options&NOTCH_QUIET_BELL)));
    action_icon(notch_bell.x+7,notch_bell.y+9,2,ICON_BELL,ink);
    if (alerts) {
        if(alerts>9)snprintf(text,sizeof(text),"9+");
        else snprintf(text,sizeof(text),"%u",alerts);
        Rect badge={notch_bell.x+16,notch_bell.y-5,alerts>9?22:18,19};
        pill(badge,8,cream);
        pill((Rect){badge.x+1,badge.y+1,badge.w-2,badge.h-2},7,0x972F3AFF);
        notch_badge_text(badge,0xFFFFFFFF,text);
    }
    unsigned tabs[3];
    if(ui_dock_allows_expansion() && (view->queue_open || ui_dock_tabs(view,tabs))) {
        /* The horizontal counterpart of the ZL paper ticket. */
        const Rect r=notch_toggle;
        const PadColors ticket=notch_ticket_palette(view->queue_open);
        pill(r,9,ticket.outline);pill((Rect){r.x+1,r.y,r.w-2,r.h-1},8,ticket.surface);
        for(int x=r.x+7;x<r.x+r.w-5;x+=7)horizontal(x,r.y+2,4,icon_mix(ticket.surface,ticket.legend,106));
        int cx=r.x+r.w/2,cy=r.y+r.h/2;
        if(visible_pad_button(PAD_MINUS)){
            draw_pad_button(cx-pad_width(PAD_MINUS)/2,cy-14,PAD_MINUS,ticket);
            cy=r.y+r.h-6;
        }
        for(int i=-4;i<=4;i++)
            pill((Rect){cx+i,cy+(view->queue_open?-1:1)*(4-abs(i)),2,2},1,ticket.legend);
    }
}

static void draw_queue_detail(const UiView *view, const SendRow *row)
{
    char line[180];
    label(36, 95, 782, 3, ink, cc_text(CC_TX_TRANSFER_DETAILS_0367));
    semantic_status_card((Rect){36,139,782,240},row->state==SEND_FAILED||row->receiver_failed,false,cream);
    if(row->local_copy)sd_backup_cue((Rect){748,145,56,47},sd_backup_active(row),accent);
    label(53, 155, row->local_copy?681:741, 2, ink, row->game);
    char safe_device[100],private_ip[16];activity_peer_name(row->device,safe_device,sizeof(safe_device),private_ip);
    snprintf(line,sizeof(line),"%s",row->local_copy?cc_text(CC_TX_SD_CARD_1009):safe_device[0]?safe_device:cc_text(CC_TX_LAN_DEVICE_0423));
    label(53, 181, 741, 2, muted, line);
    /* Local ZIP packing has no measured percentage; only the durable
       completion is 100%. Keep real transfer percentages unchanged. */
    if(row->local_copy && row->state==PACKING)snprintf(line,sizeof(line),"%s",send_row_state(row));
    else if (row->batch) snprintf(line, sizeof(line), cc_text(CC_TX_S_ATTEMPT_U_U_0016), send_row_state(row), row->attempts, row->progress);
    else snprintf(line, sizeof(line), "%s", send_row_state(row));
    label(53, 207, 741, 2, ink, line);
    if(row->can_continue){char size[32];file_browser_size(size,sizeof(size),row->confirmed_bytes);
        snprintf(line,sizeof(line),cc_text(CC_TX_ACTIVITY_CHECKPOINT),size);label(53,231,741,2,muted,line);
    }else label(53, 231, 741, 2, muted, row->scope);
    char elapsed[32];history_elapsed(elapsed,row->elapsed_ms);
    snprintf(line,sizeof(line),"%s: %s",cc_text(CC_TX_DURATION_0342),elapsed);label(53,254,741,2,ink,line);
    char safe_error[220];activity_peer_name(row->error,safe_error,sizeof(safe_error),private_ip);
    const char *error = safe_error;
    for (unsigned y = 281; *error && y <= 349; y += 19) {
        size_t length = strlen(error);
        if (length > 57) {
            length = 57;
            while (length > 1 && error[length] != ' ') --length;
            if (length == 1) {
                length = 57;
                while (length && ((unsigned char)error[length] & 0xc0) == 0x80) --length;
            }
        }
        snprintf(line, sizeof(line), "%.*s", (int)length, error);
        label(53, y, 740, 2, ink, line);
        error += length;
        while (*error == ' ') ++error;
    }
    if (view->queue_notice[0]) label(36, 387, 782, 2, muted, cc_tr(view->queue_notice));
    shortcut_id(saved_button, CC_TX_B_BACK_0206);
    shortcut_id(host_button, CC_TX_ZL_SAVE_LOG_1154);
    if (row->can_retry) shortcut_id(search_button,row->can_continue?CC_TX_ACTIVITY_CONTINUE:CC_TX_X_RETRY_1113);
}

static void draw_drive_transfer(Rect row, const DriveView *drive)
{
    char text[164];
    action_icon(row.x + 12,row.y + 13,2,ICON_CLOUD,accent);
    snprintf(text,sizeof(text),"Google Drive · %.109s",drive->transfer_label);
    label(row.x+46,row.y+6,515,2,ink,text);
    if (drive->transfer) {
        if (drive->transfer_bytes) {
            char size[24];
            file_browser_size(size, sizeof(size), drive->transfer_bytes);
            snprintf(text,sizeof(text),"%u%% · %s",drive->percent,size);
        } else snprintf(text,sizeof(text),"Total %u%%",drive->percent);
        fit_label(row.x+568,row.y+6,177,2,ink,text);
        if (drive->item_index) {
            snprintf(text,sizeof(text),cc_text(CC_TX_FILE_U_U_U_95S_0181),drive->item_index,drive->item_count,
                     drive->item_percent,drive->item_name);
            label(row.x+46,row.y+25,510,2,muted,text);
        } else {
            label(row.x+46,row.y+26,510,2,muted,drive->downloading ? cc_text(CC_TX_RECEIVING_FILE_0855) : cc_text(CC_TX_UPLOADING_FILE_1000));
        }
    } else label(row.x+46,row.y+27,680,2,muted,drive->transfer_result);
}

static unsigned count_issues(const UiView *view, unsigned direction)
{
    unsigned count = 0;
    for (unsigned i = 0; i < view->issue_count; ++i)
        if (!direction || view->issues[i].direction == direction) ++count;
    return count;
}

static void issue_button(Rect area, const UiView *view, unsigned direction)
{
    char caption[35];
    snprintf(caption,sizeof(caption),cc_text(CC_TX_NOTIFICATIONS_U_0711),count_issues(view,direction));
    shortcut(area,caption);
}

static void draw_issue_actions_popup(const UiView *view){
    if(view->issue_actions) {
        const TransferIssue *i=&view->issue_action;
        card(issue_popup,accent,cream);
        fit_label(170,157,512,3,ink,i->title);
        fit_label(170,196,512,2,muted,i->message);
        if(i->media.path[0]) {
            char source_text[150];
            snprintf(source_text,sizeof(source_text),cc_text(CC_TX_SOURCE_100S_0732),i->media.origin[0]?i->media.origin:cc_text(CC_TX_NOT_RECORDED_0645));
            fit_label(170,235,512,2,ink,source_text);
            snprintf(source_text,sizeof(source_text),cc_text(CC_TX_CHANNEL_19S_0247),i->media.channel);
            fit_label(170,265,512,2,muted,source_text);
        } else if(i->retry_batch)fit_label(170,239,512,2,ink,cc_text(CC_TX_RETRIES_THE_SELECTED_TRANSFER_0872));
        else fit_label(170,239,512,2,muted,cc_text(CC_TX_NO_FILE_OR_TRANSFER_LINKED_TO_THE_ALER_0640));
        shortcut_id(issue_popup_close,CC_TX_B_BACK_0206);
        if(i->media.path[0] || i->retry_batch)
            shortcut_id(issue_popup_exec,i->media.path[0]?CC_TX_A_OPEN_FILE_0052:CC_TX_A_RETRY_0081);
    }
}

/* Same calm no-content card in the real inbox, simulator, and notification
 * history. No spinner or clickable shape for an empty list. */
static void draw_notice_empty(Rect area,bool filtered)
{
    card(area,border,cream);
    const int center=area.x+area.w/2,top=area.y+(area.h-126)/2;
    pill((Rect){center-32,top,64,64},20,icon_mix(cream,accent,38));
    action_icon(center-20,top+12,5,ICON_BELL,accent);
    centered_notch_label(center,area.x+18,area.x+area.w-18,top+77,3,ink,
        cc_text(filtered?CC_TX_NC_EMPTY_FILTER:CC_TX_NO_NOTIFICATIONS_0957));
    centered_notch_label(center,area.x+18,area.x+area.w-18,top+108,1,muted,
        cc_text(filtered?CC_TX_NC_EMPTY_FILTER_HINT:CC_TX_NC_EMPTY_HINT));
}

static void draw_issues(const UiView *view, bool dock)
{
    char info[125];
    const char *groups[] = {cc_text(CC_TX_ALL_1028),cc_text(CC_TX_RECEIVED_0850),cc_text(CC_TX_SENT_0412),cc_text(CC_TX_OTHERS_0733)};
    const uint32_t tones[] = {0x926443FF,0x477E71FF,0x5379A6FF,0x826394FF};
    for (unsigned i = 0; i < 4; ++i) {
        Rect badge = {36+(int)i*198,117,188,24};
        pill(badge,8,(!dock && view->issue_filter == i) ? beige : cream);
        pill((Rect){badge.x+8,badge.y+8,8,8},3,tones[i]);
        snprintf(info,sizeof(info),"%s · %u",groups[i],count_issues(view,i));
        fit_label(badge.x+22,badge.y+4,160,2,ink,info);
    }
    unsigned matches[ISSUE_LIMIT], count = 0;
    for (unsigned i = 0; i < view->issue_count; ++i)
        if (dock || !view->issue_filter || view->issues[i].direction == view->issue_filter) matches[count++] = i;
    size_t selected = dock ? view->alert_selected : view->issue_selected;
    if (count && selected >= count) selected = count-1;
    size_t first = count?sc_open(SC_ISSUES,(Rect){36,144,782,204},52,1,4,0,count,visible_start(selected)):0;
    for (size_t row = 0; row < (ROWS_SHOWN+sc_extra) && first+row < count; ++row) {
        const TransferIssue *issue = &view->issues[matches[first+row]];
        Rect box = sc_box(queue_row(row));
        if (count > ROWS_SHOWN) box.w -= 15;
        const bool failed=issue->notice_error||issue->notice_kind==NC_REMOTE_FILE_FAIL||
            issue->notice_kind==NC_RECEIVE_FAIL||issue->notice_kind==NC_SEND_FAIL||issue->notice_kind==NC_LINK||issue->notice_kind==NC_DRIVE;
        semantic_status_card(box,failed,first+row==selected,cream);
        uint32_t tone = failed?theme_error():tones[issue->direction];
        if (first+row == selected) {
            focus_line(box);
            add_motion((Rect){box.x+44,box.y+box.h-6,100,3},tone,MOTION_FOCUS);
        }
        pill((Rect){box.x+11,box.y+7,28,30},8,beige);
        action_icon(box.x+17,box.y+14,2,issue->direction == ISSUE_SENT ? ICON_SEND :
                    issue->direction == ISSUE_RECEIVED ? ICON_TRAY : ICON_BELL,tone);
        snprintf(info,sizeof(info),"%s · %.88s",issue->direction == ISSUE_SENT ? cc_text(CC_TX_UPLOAD_0418) :
                 issue->direction == ISSUE_RECEIVED ? cc_text(CC_TX_RECEPTION_0843) : cc_text(CC_TX_GENERAL_1219),issue->title);
        fit_label(76,box.y+5,box.w-54,2,ink,info);
        fit_label(76,box.y+25,box.w-54,2,muted,issue->message);
    }
    sc_close();
    if (count) {
        fit_label(36,365,782,2,ink,view->issues[matches[selected]].message);
        if(!view->notch_demo){
            shortcut_id(dock ? dismiss_notice : host_button,CC_TX_X_REMOVE_ALERT_1112);
            shortcut_id(dock?issue_dock_action_button:issue_action_button,CC_TX_A_ACTIONS_0056);
        }else fit_label(36,415,782,1,muted,cc_text(CC_TX_SAMPLE_ALERTS_DO_NOT_CHANGE_YOUR_HISTO_0197));
    } else {
        draw_notice_empty((Rect){36,157,782,188},!dock&&view->issue_filter&&view->issue_count);
    }
    if(!dock)shortcut_id(saved_button,CC_TX_B_BACK_0206);
    if (!dock) shortcut_id(search_button,CC_TX_DRIVE_DETAILS_0366);
    draw_issue_actions_popup(view);
}

static void draw_queue(const UiView *view)
{
    const QueueView *q = view->queue;
    if (view->queue_detail && view->queue_selected < q->count) {
        draw_queue_detail(view,&q->rows[view->queue_selected]);
        return;
    }
    const DriveView *drive = notch_drive(view);
    bool sent = view->sent_open && !view->queue_open;
    size_t live = ui_queue_live_rows(view), count = live + q->count;
    bool show_drive = live && (drive->transfer || drive->transfer_result[0]);
    size_t selected = count && view->queue_cursor >= count ? count - 1 : view->queue_cursor;
    size_t first = sc_open(SC_QUEUE,(Rect){36,150,764,TRANSFER_ROWS*59-4},59,1,TRANSFER_ROWS,0,count,transfer_start(selected,count));
    char text[164];
    label(36,sent ? 124 : 95,590,3,ink,sent ? cc_text(CC_TX_SENT_0412) : cc_text(CC_TX_SENDS_0422));
    snprintf(text,sizeof(text),cc_text(CC_TX_U_WAITING_U_IN_PROGRESS_U_DELIVERED_U_0031),
        (unsigned)q->pending,(unsigned)(q->active + (drive->transfer && !drive->downloading)),
        (unsigned)q->sent,(unsigned)q->failed);
    if (!sent) {
        label(36,124,605,2,muted,text);
        snprintf(text,sizeof(text),"Drive ↓ %u",drive->downloaded);
        label(670,124,128,2,muted,text);
    }
    if (!count) {
        empty_panel((Rect){36,155,782,150},MASK(pattern_lan),MASK(empty_queue),
                    sent ? cc_text(CC_TX_NO_SENDS_0949) : cc_text(CC_TX_NO_TRANSFERS_0977),
                    sent ? cc_text(CC_TX_YOUR_LAN_AND_GOOGLE_DRIVE_SENDS_APPEAR_0174) : cc_text(CC_TX_LAN_AND_DRIVE_TRANSFERS_AND_RECEPTIONS_0176));
    }
    for (size_t slot = 0; slot < (TRANSFER_ROWS+sc_extra) && first + slot < count; ++slot) {
        size_t index = first + slot;
        Rect row = sc_box(transfer_row(slot));
        const SendRow *item = index >= live ? &q->rows[index-live] : NULL;
        card(row,index == selected ? accent : border,item && sending(item->state) ? beige : cream);
        if (index == selected) focus_line(row);
        if (show_drive && index == 0) {
            draw_drive_transfer(row,drive);
        } else if (!item) {
            action_icon(row.x+12,row.y+12,2,ICON_LAN,accent);
            fit_label(row.x+46,row.y+8,510,2,ink,view->notch_demo?cc_text(CC_TX_SAMPLE_SCREENSHOT_PNG_1163):lan_incoming_name());
            unsigned progress = view->lan_receive_progress < 0 ? 0 : (unsigned)view->lan_receive_progress;
            snprintf(text,sizeof(text),cc_text(CC_TX_RECEIVING_U_0856),progress);
            label(row.x+568,row.y+8,177,2,ink,text);
        } else {
            device_icon(48,row.y+16,"wiiu",accent,cream);
            if(item->local_copy)sd_backup_cue((Rect){78,row.y+7,54,39},sd_backup_active(item),accent);
            else {
                action_icon(78,row.y+18,2,ICON_SEND,accent);
                device_icon(104,row.y+16,item->type,accent,cream);
            }
            fit_label(145,row.y+8,452,2,ink,item->game);
            if (item->bytes) {
                char size[24];
                file_browser_size(size, sizeof(size), item->bytes);
                snprintf(text,sizeof(text),"%.65s · %s",item->device,size);
            } else if(item->local_copy)snprintf(text,sizeof(text),"%s",cc_text(CC_TX_SD_CARD_1009));
            else snprintf(text,sizeof(text),"%.70s · %s",item->device,item->host[0] ? item->host : item->type);
            fit_label(145,row.y+29,452,2,muted,text);
            if (item->state == UPLOADING || item->state == RECONNECTING) snprintf(text,sizeof(text),"%s · %u%%",send_row_state(item),item->progress);
            else snprintf(text,sizeof(text),"%s",send_row_state(item));
            label(604,row.y+10,185,2,item->state == SENT ? green : ink,text);
            if (item->state == PACKING) activity_line(604,row.y+36,178);
        }
    }
    sc_close();
    if (count && selected >= live) {
        const SendRow *item = &q->rows[selected-live];
        shortcut_id(host_button,CC_TX_A_VIEW_DETAILS_0087);
        if (item->can_retry) shortcut_id(search_button,item->can_continue?CC_TX_ACTIVITY_CONTINUE:CC_TX_X_RETRY_1113);
        else if (item->state == QUEUED || sending(item->state)) shortcut_id(search_button,CC_TX_X_CANCEL_1104);
        if (view->queue_notice[0]) label(36,386,755,2,muted,cc_tr(view->queue_notice));
    }
    if (sent) issue_button(drive_extra,view,ISSUE_SENT);
    if(!view->queue_open)shortcut_id(saved_button,CC_TX_B_BACK_0206);
}

static bool link_known(const UiView *view, const LanServer *device)
{
    for (size_t i = 0; i < view->link_count; ++i)
        if (!strcmp(view->links[i].host, device->host) && view->links[i].port == device->port) return true;
    return false;
}

#ifdef CREAM_PERF
static void draw_perf(void)
{
    if (!perf_enabled() || capture) return;
    const PerfView *p = perf_view();
    char line[128];
    pill((Rect){418, 346, 400, 106}, 8, 0x2E231AFF);
    snprintf(line, sizeof(line), cc_text(CC_TX_U_FPS_AVERAGE_U_U_US_S_0021), p->fps, p->average, p->frame_us, renderer_name);
    label(430, 354, 374, 2, cream, line);
    snprintf(line, sizeof(line), cc_text(CC_TX_CPU_LOGIC_U_DRAWING_U_PRESENT_U_US_0238), p->logic_us, p->draw_us, p->present_us);
    label(430, 371, 374, 2, cream, line);
    snprintf(line, sizeof(line), "P95 %u · P99 %u us · >16.67 ms %u/%u", p->p95_us,p->p99_us,p->late,p->samples);
    label(430, 388, 374, 2, cream, line);
    snprintf(line, sizeof(line), cc_text(CC_TX_DRAW_UI_U_UI_TEXTURES_U_JOBS_U_1222), p->draws,p->textures,p->workers);
    label(430, 405, 374, 2, cream, line);
    for (int i = 0; i < 48; ++i) {
        unsigned bar = p->trace[i] / 1900;
        if (bar > 24) bar = 24;
        for (unsigned y = 0; y < bar; ++y)
            horizontal(431 + i * 7, 446 - y, 5, p->trace[i] > 16667 ? 0xE4AD6EFF : 0x97C19EFF);
    }
}
#endif

typedef struct { int cable, sweep; bool flash, failed, active; unsigned opacity; } LanMapPulse;
static LanMapPulse lan_map_pulse(const UiConnection *link, OSTime now)
{
    LanMapPulse pulse = { .cable = -1, .sweep = -1 };
    if (!link->probe_started || now < (OSTime)link->probe_started) return pulse;
    const OSTime start = (OSTime)link->probe_started, answered = (OSTime)link->probe_ended;
    const OSTime elapsed = now-start;
    // Match the prototype's 33% / 67% turns without showing a reply before the real result.
    const OSTime out = OSMillisecondsToTicks(PROBE_LEG_MS), hold = OSMillisecondsToTicks(PROBE_HOLD_MS);
    const OSTime early_return = start + out + hold, turn = answered > early_return ? answered : early_return;
    if (answered && now >= turn + out + OSMillisecondsToTicks(PROBE_TAIL_MS)) return pulse;
    pulse.active = true;pulse.opacity=255;
    if(answered&&now>=turn+out){
        OSTime tail=now-turn-out;
        pulse.opacity=255-(unsigned)(tail*255/OSMillisecondsToTicks(PROBE_TAIL_MS));
    }
    pulse.failed = answered && !link->probe_ok && now>=turn;
    if (elapsed < out) {
        int u=(int)(elapsed*1000/out);
        pulse.cable=(int)((int64_t)u*u*(3000-2*u)/1000000);
    }
    else if (!answered || now < turn) {
        pulse.cable = 1000;
        if (elapsed-out < OSMillisecondsToTicks(PROBE_HOLD_MS))
            pulse.sweep = (int)((elapsed-out)*1000/hold);
    } else if (link->probe_ok) {
        int u=now>=turn+out?1000:(int)((now-turn)*1000/out);
        pulse.cable = 1000-(int)((int64_t)u*u*(3000-2*u)/1000000);
        pulse.flash = now >= turn+out*9/10;
    }
    return pulse;
}
static bool lan_probe_repaint, lan_probe_scene_changed;
static bool gpu_paint_notch;
typedef enum { LAN_MOTION_NONE, LAN_MOTION_MAP, LAN_MOTION_ROW } LanMotionKind;
static struct {
    LanMotionKind kind;
    UiConnection link;
    size_t slot;
    Rect origin, target;
    bool scanning,hosting;
    OSTime arrivals[LAN_MAP_CARDS];
} lan_motion;
typedef struct {char host[16];unsigned short port;OSTime first,seen;} LanArrival;
static LanArrival lan_arrivals[LAN_MAX_SERVERS*4];
static OSTime lan_arrival_until;
static OSTime lan_arrival(const LanServer *peer,OSTime now)
{
    size_t slot=0;bool found=false;
    for(size_t i=0;i<sizeof(lan_arrivals)/sizeof(lan_arrivals[0]);++i){
        if(lan_arrivals[i].port==peer->port&&!strcmp(lan_arrivals[i].host,peer->host)){slot=i;found=true;break;}
        if(lan_arrivals[i].seen<lan_arrivals[slot].seen)slot=i;
    }
    LanArrival *a=&lan_arrivals[slot];
    if(!found || now-a->seen>OSSecondsToTicks(8)){
        memset(a,0,sizeof(*a));snprintf(a->host,sizeof(a->host),"%.15s",peer->host);
        a->port=peer->port;a->first=now;
    }
    a->seen=now;
    OSTime until=a->first+OSMillisecondsToTicks(440);
    if(until>now && until>lan_arrival_until)lan_arrival_until=until;
    return a->first;
}

static bool lan_gpu_motion(void)
{
#ifndef CREAM_PERF_BASELINE
    return renderer && gpu_paint_notch && !capture;
#else
    return false;
#endif
}

static void lan_packet_dot(int x, int y, int t, bool failed);
static void lan_draw_row_motion(const UiConnection *link, const LanMapPulse *pulse, Rect track)
{
    pill(track,1,border);
    if (lan_gpu_motion()) {
        lan_motion.kind=LAN_MOTION_ROW;
        lan_motion.link=*link;
        lan_motion.target=track;
    } else {
        lan_packet_dot(track.x+pulse->cable*(track.w-2)/1000,track.y+1,pulse->cable,pulse->failed);
    }
}

static int lan_probe_phase(const UiConnection *link, OSTime now)
{
    return lan_map_pulse(link, now).active ? 0 : -1;
}
static void lan_point(Rect root, Rect target, size_t slot, int t, int *x, int *y)
{
    const bool right = slot%2;
    int x1 = right ? root.x + root.w : root.x, x2 = right ? target.x : target.x + target.w;
    int y1 = root.y + root.h/2 + ((int)(slot/2)-1)*12, y2 = target.y + target.h/2;
    int ease = (int)((int64_t)t*t*(3000-2*t)/1000000);
    *x = x1 + (x2-x1)*t/1000;
    *y = y1 + (y2-y1)*ease/1000;
}
static void lan_wire_stroke(int x,int y,int to_x,int to_y,uint32_t tone)
{
    const int dx=abs(to_x-x),dy=-abs(to_y-y),step_x=x<to_x?1:-1,step_y=y<to_y?1:-1;
    int error=dx+dy;
    for(;;) {
        horizontal(x-1,y,3,tone);
        if(x==to_x && y==to_y)break;
        const int twice=2*error;
        if(twice>=dy){error+=dy;x+=step_x;}
        if(twice<=dx){error+=dx;y+=step_y;}
    }
}
/* Feathered continuous-radius ring on the GPU over the cached map; no
   rebuilding cards, text or the framebuffer between samples. */
static bool lan_gpu_ring(SDL_Renderer *out,const LanSearchWave *ring,uint32_t tone,float stroke){
    enum{STEPS=6,PER_CORNER=STEPS+1,N=4*PER_CORNER};
    static const float q[][2]={{1,0},{.965926f,.258819f},{.866025f,.5f},{.707107f,.707107f},{.5f,.866025f},{.258819f,.965926f},{0,1}};
    static int indices[N*18];static bool indexed;
    if(!indexed){
        unsigned at=0;
        for(int i=0;i<N;++i)for(int j=0;j<3;++j){
            int a=i*4+j,b=((i+1)%N)*4+j;
            indices[at++]=a;indices[at++]=b;indices[at++]=a+1;
            indices[at++]=a+1;indices[at++]=b;indices[at++]=b+1;
        }
        indexed=true;
    }
    SDL_Vertex v[N*4];
    float frac=ring->fraction/256.f,r=ring->radius+frac;
    float left=ring->bounds.x-frac,top=ring->bounds.y-frac;
    float right=ring->bounds.x+ring->bounds.w+frac,bottom=ring->bounds.y+ring->bounds.h+frac;
    const float corner[][2]={{right-r,top+r},{right-r,bottom-r},{left+r,bottom-r},{left+r,top+r}};
    const float layers[]={-stroke-.85f,-stroke+.2f,stroke-.2f,stroke+.85f};
    for(int c=0;c<4;++c)for(int i=0;i<PER_CORNER;++i){
        float x=q[i][0],y=q[i][1],nx=c==0?y:c==1?x:c==2?-y:-x,ny=c==0?-x:c==1?y:c==2?x:-y;
        for(int j=0;j<4;++j){
            float rr=r+layers[j];
            SDL_Vertex *p=&v[(c*PER_CORNER+i)*4+j];
            *p=(SDL_Vertex){.position={corner[c][0]+nx*rr,corner[c][1]+ny*rr},
                .color={(uint8_t)(tone>>24),(uint8_t)(tone>>16),(uint8_t)(tone>>8),(j==1||j==2)?(uint8_t)ring->opacity:0}};
        }
    }
    return SDL_RenderGeometry(out,NULL,v,N*4,indices,N*18)==0;
}
static unsigned lan_draw_waves(SDL_Renderer *output,Rect own,OSTime now,bool discovery)
{
    if(notch_options&NOTCH_REDUCE_MOTION)return 0;
    unsigned calls=0;
    /* Steady inner teal outline keeps server status legible throughout its
       cycle; scanning uses two brighter gold pulses, even while hosting. */
    const bool dark=dark_mode;
    const uint32_t flat=discovery?(dark?0xFFC45BFF:0xA3470CFF):(dark?0x53E9CAFF:0x087F72FF);
    for(unsigned wave=0;wave<2u;++wave) {
        const unsigned elapsed=(unsigned)OSTicksToMilliseconds(now);
        LanSearchWave ring=discovery?lan_search_wave(own,elapsed,wave):lan_server_wave(own,elapsed);
        if(!discovery&&wave==0)ring=(LanSearchWave){{own.x-2,own.y-2,own.w+4,own.h+4},180,14,0};
        if(!ring.opacity)continue;
        const Rect r=ring.bounds;
        int x=r.x,y=r.y,w=r.w-1,h=r.h-1,rad=ring.radius;
        int a=rad*3/10;
        SDL_Point points[]={
            {x+rad,y},{x+w-rad,y},{x+w-a,y+a},{x+w,y+rad},
            {x+w,y+h-rad},{x+w-a,y+h-a},{x+w-rad,y+h},
            {x+rad,y+h},{x+a,y+h-a},{x,y+h-rad},
            {x,y+rad},{x+a,y+a},{x+rad,y}
        };
        const uint32_t tone=icon_mix(cream,flat,ring.opacity);
        if(output) {
            if(lan_gpu_ring(output,&ring,flat,discovery?1.8f:1.35f)){++calls;continue;}
            SDL_SetRenderDrawColor(output,(tone>>24)&255,(tone>>16)&255,(tone>>8)&255,255);
            SDL_RenderDrawLines(output,points,sizeof(points)/sizeof(points[0]));
            ++calls;
        } else for(size_t i=1;i<sizeof(points)/sizeof(points[0]);++i)
            lan_wire_stroke(points[i-1].x,points[i-1].y,points[i].x,points[i].y,tone);
    }
    return calls;
}

static unsigned lan_draw_search_waves(SDL_Renderer *output,Rect own,OSTime now)
{return lan_draw_waves(output,own,now,true);}

static void lan_packet_dot(int x, int y, int t, bool failed)
{
    const unsigned peak = (unsigned)(t < 500 ? t : 1000-t);
    const int halo = 5 + (int)(peak*10/500), core = 3 + (int)(peak*5/500);
    pill((Rect){x-halo,y-halo,2*halo,2*halo},halo,failed ? 0xD3837868 : 0xF4A74D73);
    pill((Rect){x-core-1,y-core-1,2*core+2,2*core+2},core+1,0xFFF9EEFF);
    pill((Rect){x-core,y-core,2*core,2*core},core,failed ? 0xA44338FF : 0x8F4E15FF);
}
static void proto_image(Rect area,const uint32_t *art,unsigned side,uint32_t bg)
{
    for(int y=0;y<area.h;++y) {
        unsigned row=(unsigned)y*side/(unsigned)area.h;
        for(int x=0;x<area.w;++x) {
            uint32_t p=art[row*side+(unsigned)x*side/(unsigned)area.w];
            unsigned a=p&255;
            if(!a)continue;
            unsigned rr=((p>>24)*a+(bg>>24)*(255-a))/255;
            unsigned g=(((p>>16)&255)*a+((bg>>16)&255)*(255-a))/255;
            unsigned b=(((p>>8)&255)*a+((bg>>8)&255)*(255-a))/255;
            horizontal(area.x+x,area.y+y,1,(rr<<24)|(g<<16)|(b<<8)|255);
        }
    }
}

static void proto_glyph(Rect area,const uint32_t *art,unsigned side,uint32_t tone)
{
    for(int y=0;y<area.h;++y)for(int x=0;x<area.w;++x) {
        if(!side || area.w<=0 || area.h<=0)return;
        int u=((2*x+1)*(int)side*128/area.w)-128,v=((2*y+1)*(int)side*128/area.h)-128;
        if(u<0)u=0;if(v<0)v=0;
        if(u>((int)side-1)*256)u=((int)side-1)*256;
        if(v>((int)side-1)*256)v=((int)side-1)*256;
        const unsigned x0=(unsigned)u>>8,y0=(unsigned)v>>8,x1=x0+1<side?x0+1:x0,y1=y0+1<side?y0+1:y0;
        const unsigned fx=(unsigned)u&255,fy=(unsigned)v&255;
        const unsigned a0=(art[y0*side+x0]&255)*(256-fx)+(art[y0*side+x1]&255)*fx;
        const unsigned a1=(art[y1*side+x0]&255)*(256-fx)+(art[y1*side+x1]&255)*fx;
        unsigned alpha=(a0*(256-fy)+a1*fy+32768)>>16;
        const int sx=area.x+x,sy=area.y+y;
        if(alpha && sx>=0 && sy>=0 && sx<WIDTH && sy<HEIGHT) {
            uint32_t *pixel=&canvas[sy*WIDTH+sx];
            *pixel=alpha==255?tone:over_text(*pixel,tone,alpha);
        }
    }
}

static void draw_notch(const UiView *view)
{
    if(!(notch_options&NOTCH_HIDE))draw_notch_surface(false,0);
    draw_notch_controls(view);
}

/* One die-cut ticket and one hit rectangle, carried by the drawer while it moves. */
static void draw_rail_ticket(const UiView *v,Rect r,bool open){
    const uint32_t edge=icon_mix(ink,accent,115);
    /* Same paper as the rail: blend the left shoulder into the card instead
       of layering a second tinted handle over it. A perforated seam remains. */
    const uint32_t rail_fill=solid_style==MATERIAL_ENAMEL?beige:cream;
    const Rect face={r.x-6,r.y,r.w+6,r.h};
    const int radius=material_radius(face,solid_style,true);
    if(open){
        const Rect old=sc_clip;
        const int left=r.x>old.x?r.x:old.x;
        if(left<old.x+old.w){
            sc_clip=(Rect){left,old.y,old.x+old.w-left,old.h};
            /* Extend the hypothetical left side under the rail so its
             * rounded cap is never exposed on the join. Only the visible
             * outside half receives border/shadow. */
            Rect join={r.x-radius-5,r.y,r.w+radius+5,r.h};
            surface_shadow_profile(join,radius,false,dark_mode,solid_style);
            material_face(join,v->workspace_nav?accent:border,rail_fill,beige,solid_style,dark_mode,true,v->workspace_nav);
            sc_clip=old;
            const int rim=(solid_style==MATERIAL_AERO?2:solid_style==MATERIAL_ENAMEL?3:1)+(v->workspace_nav?1:0);
            for(int y=r.y+rim;y<r.y+r.h-rim;y++){
                /* Opaque bridge erases the rail's former exterior rim.
                 * Sample the real rail face so Aero's fill remains continuous. */
                const int source=r.x-rim-3;
                const int dy=y-r.y-rim,body_h=r.h-2*rim,edge=dy<body_h-1-dy?dy:body_h-1-dy;
                const int inner=radius>rim?radius-rim:0;
                const int trim=material_opaque_inset(inner,edge,solid_style);
                const int right=r.x+r.w-rim-trim;
                uint32_t paper=source>=0&&source<WIDTH?notch_under_pixel(source,y):rail_fill;
                int start=source>=0?source:r.x-rim;
                horizontal(start,y,right-start,paper);
            }
        }
    }else{
        surface_shadow_profile(face,radius,false,dark_mode,solid_style);
        material_face(face,border,rail_fill,cream,solid_style,dark_mode,true,false);
    }
    const unsigned clip=material_content_begin(face,solid_style,true,open,0);
    if(!open)for(int y=r.y+8;y<r.y+r.h-8;y+=7)
        pill((Rect){r.x+3,y,2,4},1,icon_mix(cream,muted,150));
    const int mid=r.x+r.w/2+1;
    for(int n=0;n<2;++n){
        const int cy=r.y+r.h/2+(n?34:-34);
        for(int i=-7;i<=7;++i){
            const int x=mid+(open?-1:1)*(7-abs(i));
            horizontal(x,cy+i,3,edge);
            hud_pixel(x-1,cy+i,edge,88);hud_pixel(x+3,cy+i,edge,88);
        }
    }
    const PadButton key=v->wiimote_control?PAD_PLUS:PAD_ZL;
    draw_pad_button(r.x+(r.w-pad_width(key))/2,r.y+r.h/2-11,key,pad_colors(open));
    material_content_end(clip);
}
#include "elastic_rail.h"
static NavMark nav_selection,nav_cursor;
static bool nav_cursor_owned;
static unsigned nav_dark_alpha(void){return dark_mode?82u:47u;}
static void nav_sync(const UiView *view,unsigned active,uint64_t ms,bool visible){
    bool reduced=(notch_options&NOTCH_REDUCE_MOTION)||!visible;
    nav_mark_update(&nav_selection,(int)active,ms,NAV_SELECTION_MS,reduced);
    bool focus=view->workspace_nav&&visible;
    if(focus)nav_mark_update(&nav_cursor,(int)view->workspace_cursor,ms,NAV_FOCUS_MS,reduced||!nav_cursor_owned);
    else nav_cursor.ready=false;
    nav_cursor_owned=focus;
}
static Rect nav_mark_rect(ElasticRail k,int slide){
    int top=(int)(k.top+.5f),bottom=(int)(k.bottom+.5f);
    const Rect row=proto_nav_row(0);return (Rect){row.x+slide,top,row.w,bottom-top};
}
static bool nav_pointer_owns_outline(const UiView *view){
    return view->controller_pointer.visible&&hover_id<=UI_NAV0&&hover_id>=UI_NAV0-7;
}
/* One material outline for CPU and GPU, matching the actual selected bezel.
 * This is cursor focus only; the darker animated mark remains the active page. */
static unsigned nav_outline(SDL_Renderer *out,Rect r){
    if(r.h<10)return 0;
    HcStroke strokes[4];const int count=hc_strokes(solid_style,0,0,strokes);
    const int radius=material_radius(r,solid_style,true);
    unsigned calls=0;
    for(int k=0;k<count;++k){
        HcPoint v[HC_POINTS];HcStroke stroke=strokes[k];
        const int n=hc_material_contour(r,radius,stroke.inset,solid_style==MATERIAL_ENAMEL,v);
        if(n<2)continue;
        uint32_t tone=hover_stroke_color(stroke);
        if(out){
            hover_gpu_shape(out,r,radius,solid_style==MATERIAL_ENAMEL,stroke);++calls;
        }else for(int i=1;i<n;++i)hud_line(NULL,v[i-1].x,v[i-1].y,v[i].x,v[i].y,tone,stroke.opacity);
    }
    return calls;
}
static void draw_workspace_rail(const UiView *view,unsigned active)
{
    const bool reuse=renderer && !compact_drawer && sc_frame_only && !capture && !view->workspace_nav && !view->notch_demo;
    if(reuse && sc_rail_ready && active==sc_rail_tab){
        for(int y=SC_RAIL_Y;y<HEIGHT;++y)memcpy(canvas+(size_t)y*WIDTH,
            sc_rail_pixels+(size_t)(y-SC_RAIL_Y)*SC_RAIL_W,SC_RAIL_W*sizeof(uint32_t));
        return;
    }
    sc_rail_ready=false;
    const int slide=compact_drawer?rail_motion.px-DRAWER_TRAVEL:0;
    const uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime());
    const bool retro=solid_style==MATERIAL_ENAMEL;
    const uint32_t rail_fill=retro?beige:cream;
    card((Rect){slide-13,70,175,408},view->workspace_nav?accent:border,rail_fill);
    /* GPU draws just one selected fill on the already painted neutral rail.
       Software and captures draw the same mark beneath the row ink. */
    if(!renderer||capture){
        if(!capture)nav_sync(view,active,ms,true);
        ElasticRail mark=capture?nav_mark_target((int)active):nav_mark_frame(&nav_selection,ms,NAV_SELECTION_MS);
        Rect r=nav_mark_rect(mark,slide);
        uint32_t fill=icon_mix(rail_fill,0x000000FF,nav_dark_alpha());
        const int radius=material_radius(r,solid_style,true);
        if(retro)retro_fill(r,radius,fill);else pill(r,radius,fill);
    }
    const char *names[]={cc_text(CC_TX_HOME_0516),cc_text(CC_TX_LAN_1243),cc_text(CC_TX_CLOUD_0713),cc_text(CC_TX_SAVED_GAMES_0481),cc_text(CC_TX_STORAGE_0157),cc_text(CC_TX_GALLERY_0471),cc_text(CC_TX_ACTIVITY_0139),cc_text(CC_TX_SETTINGS_0154)};
    for(unsigned i=0;i<8;++i) {
        Rect rect=proto_nav_row(i);rect.x+=slide;
        /* One optical centerline for all eight entries; SD is not a smaller text row. */
        const unsigned clip=material_content_begin(rect,solid_style,true,false,0);
        proto_glyph((Rect){rect.x+6,rect.y+(rect.h-23)/2,23,23},proto_icons[i],24,ink);
        const int tx=rect.x+34,tw=rect.w-41;
        if(!draw_font_mode(body_font,tx,rect.y,tw,rect.h,ink,names[i],false,true)){
            const int fs=strlen(names[i])*12u>(unsigned)tw?1:2;
            label(tx,rect.y+(rect.h-7*fs)/2,tw,fs,ink,names[i]);
        }
        material_content_end(clip);
    }
    if((!renderer||capture)&&view->workspace_nav&&!nav_pointer_owns_outline(view)){
        ElasticRail focus=capture?nav_mark_target((int)view->workspace_cursor):nav_mark_frame(&nav_cursor,ms,NAV_FOCUS_MS);
        nav_outline(NULL,nav_mark_rect(focus,slide));
    }
    if(!compact_drawer){
        Rect toggle=proto_nav_toggle;toggle.x+=slide;
        card(toggle,view->workspace_nav?accent:border,view->workspace_nav?beige:cream);
        const unsigned clip=material_content_begin(toggle,solid_style,false,view->workspace_nav,0);
        draw_pad_button(toggle.x+7,448,view->wiimote_control?PAD_PLUS:PAD_ZL,pad_colors(view->workspace_nav));
        fit_label(toggle.x+45,452,toggle.w-52,1,ink,cc_text(CC_TX_NAVIGATION_0625));
        material_content_end(clip);
    }
    if(compact_drawer){
        centered_notch_label(slide+81,slide+12,slide+150,454,1,muted,CREAM_UPDATE_VERSION);
        draw_rail_ticket(view,rail_tab(),true);
    }
    if(view->notch_demo)draw_sim_lock(view);
    if(reuse && !sc_no_rail){
        if(!sc_rail_pixels){sc_rail_pixels=malloc((HEIGHT-SC_RAIL_Y)*SC_RAIL_W*sizeof(uint32_t));sc_no_rail=!sc_rail_pixels;}
        if(sc_rail_pixels){
            for(int y=SC_RAIL_Y;y<HEIGHT;++y)memcpy(sc_rail_pixels+(size_t)(y-SC_RAIL_Y)*SC_RAIL_W,
                canvas+(size_t)y*WIDTH,SC_RAIL_W*sizeof(uint32_t));
            sc_rail_ready=true;sc_rail_tab=active;
        }
    }
}

static void draw_proto_shell(const UiView *view,unsigned active)
{
    if(!compact_drawer)draw_workspace_rail(view,active);
}
static void draw_closed_tab(const UiView *view)
{
    const int shell=drawer_shell(compact_drawer,view->notch_demo,ui_workspace_section(view)>=0,view->workspace_nav||rail_motion.px);
    if(shell==RAIL_HANDLE){
        draw_rail_ticket(view,drawer_grip,false);
    }
}

/* Small inset modules and connected dots follow the prototype's layered cards. */
static void node_trace(int x,int y,uint32_t base,uint32_t tone,bool live)
{
    uint32_t quiet=icon_mix(base,tone,97);
    for(int n=0;n<5;++n)pill((Rect){x+7+n*7,y+2,3,2},1,quiet);
    pill((Rect){x,y,6,6},3,live?tone:quiet);
    pill((Rect){x+43,y,6,6},3,live?tone:quiet);
}

static void node_badge(Rect r,const char *type,uint32_t surface,uint32_t tone)
{
    pill(r,10,icon_mix(surface,tone,96));
    pill((Rect){r.x+1,r.y+1,r.w-2,r.h-2},9,icon_mix(surface,tone,28));
    device_icon(r.x+(r.w-32)/2,r.y+(r.h-32)/2,type,ink,surface);
}

static void mark_device_pixels(bool map,const LanServer *device,Rect r,int top,int end);
/* Only disclose an operation when its recorded identity matches this peer.
 * Current receive rows have no port but carry sender, host and device type;
 * older receipts with missing/ambiguous identities remain in global History. */
typedef struct {char name[160];const char *status;bool sent,error;} LanDetailOp;
static size_t lan_detail_ops(const UiView *view,size_t pick,LanDetailOp *op)
{
    const LanServer *p=&view->lan_detail_peer;size_t n=0;
    if(!lan_detail_connection(view))return 0;
    for(size_t i=0;i<view->queue->count;++i){
        const SendRow *row=&view->queue->rows[i];
        if(row->local_copy||row->port!=p->port||strcmp(row->host,p->host)||strcmp(row->device,p->name)||strcmp(row->type,p->type))continue;
        if(op&&n==pick){snprintf(op->name,sizeof(op->name),"%s",row->game);op->sent=true;
            op->error=row->state==SEND_FAILED||row->receiver_failed;op->status=send_row_state(row);}
        ++n;
    }
    if(view->offer_pending&&!strcmp(view->offer.address,p->host)&&!strcmp(view->offer.device,p->name)){
        if(op&&n==pick){snprintf(op->name,sizeof(op->name),"%s",view->offer.file);op->sent=false;op->error=false;op->status=cc_text(CC_TX_WAITING_0406);}
        ++n;
    }
    for(size_t i=0;i<lan_receive_count();++i){LanReceiveInfo row;
        if(!lan_receive_at(i,&row)||strcmp(row.host,p->host)||strcmp(row.sender,p->name)||strcmp(row.type,p->type))continue;
        if(op&&n==pick){snprintf(op->name,sizeof(op->name),"%s",row.name);op->sent=false;
            op->error=false;op->status=cc_text(row.paused?CC_TX_PAUSED_0753:row.reconnecting?CC_TX_RECONNECTING_0857:row.deferred?CC_TX_WAITING_0406:CC_TX_RECEIVING_0853);}
        ++n;
    }
    return n;
}
size_t ui_lan_detail_ops_count(const UiView *view){return lan_detail_ops(view,0,NULL);}
static void draw_lan_detail(const UiView *view)
{
    const UiConnection *link=lan_detail_connection(view);
    const LanServer *peer=&view->lan_detail_peer;
    Rect r=pane_rect(compact_drawer,(Rect){168,94,672,330});
    const int x=r.x+18,w=r.w-36;
    card(r,border,cream);node_badge((Rect){x,r.y+18,52,54},peer->type,cream,accent);
    char name[100],ip[16],line[180];activity_peer_name(peer->name,name,sizeof(name),ip);
    fit_label(x+67,r.y+22,w-70,3,ink,name[0]?name:cc_text(CC_TX_LAN_DEVICE_0423));
    if(link)connection_detail(link,line,sizeof(line));
    else snprintf(line,sizeof(line),"%s",cc_text(CC_TX_LAN_DETAIL_NO_LINK));
    fit_label(x+67,r.y+53,w-70,2,link?ink:theme_error(),line);
    horizontal(x,r.y+87,w,border);
    const bool ip_open=!view->lan_private_ips&&peer->port==view->lan_peer_ip_port&&!strcmp(peer->host,view->lan_peer_ip_host);
    const OSTime now=OSGetSystemTime();
    const int measured=link?(link->live_measured?link->status_ms:notch_measured(link)?link->probe_ms:-1):-1;
    const unsigned bars=link&&measured>=0?connection_bars(link):0;
    const int col=(w-16)/3,metric_y=r.y+100;
    const char *titles[]={cc_text(CC_TX_LAN_DETAIL_PING),cc_text(CC_TX_LAN_DETAIL_SIGNAL),cc_text(CC_TX_LAN_DETAIL_CONNECTED)};
    char ping[36],quality[36],duration[36],when[32]="";
    if(measured>=0)snprintf(ping,sizeof(ping),"%d ms",measured);else snprintf(ping,sizeof(ping),"%s",cc_text(CC_TX_LAN_DETAIL_UNKNOWN));
    if(bars)snprintf(quality,sizeof(quality),"%u/4",bars);else snprintf(quality,sizeof(quality),"%s",cc_text(CC_TX_LAN_DETAIL_UNKNOWN));
    if(link&&link->connected_since&&(uint64_t)now>=link->connected_since){
        const uint64_t seconds=OSTicksToMilliseconds(now-(OSTime)link->connected_since)/1000;
        snprintf(duration,sizeof(duration),"%llu:%02u",(unsigned long long)(seconds/60),(unsigned)(seconds%60));
    }else snprintf(duration,sizeof(duration),"%s",cc_text(CC_TX_LAN_DETAIL_UNKNOWN));
    const char *values[]={ping,quality,duration};
    for(unsigned i=0;i<3;++i){
        const int cx=x+(int)i*(col+8);Rect metric={cx,metric_y,col,65};
        card(metric,border,beige);
        fit_label(cx+10,metric_y+9,col-20,1,muted,titles[i]);
        fit_label(cx+10,metric_y+30,col-(i==1?52:20),2,ink,values[i]);
        if(i==1)draw_connection_bars(cx+col-36,metric_y+50,bars);
    }
    /* Bars are an estimate from measured RTT, not fabricated radio RSSI. */
    fit_label(x,metric_y+70,w,1,muted,cc_text(CC_TX_QUALITY_ESTIMATED_FROM_LATENCY_0245));
    if(link&&link->last_seen&&(uint64_t)now>=link->last_seen){
        const uint64_t elapsed=OSTicksToMilliseconds(now-(OSTime)link->last_seen);
        history_elapsed(when,elapsed?elapsed:1);
    }
    snprintf(line,sizeof(line),cc_text(CC_TX_LAN_DETAIL_SEEN),when[0]?when:cc_text(CC_TX_NO_RECORDED_TIME_0976));
    fit_label(x,r.y+192,ip_open?w/2:w,1,muted,line);
    if(ip_open)fit_label(x+w/2,r.y+192,w/2,1,muted,peer->host);
    const size_t ops=ui_lan_detail_ops_count(view);
    size_t page=view->lan_detail_ops_page;if(ops&&2*page>=ops)page=(ops-1)/2;
    snprintf(line,sizeof(line),cc_text(CC_TX_LAN_DETAIL_OPS),(unsigned)ops);
    fit_label(x,r.y+213,w,2,ink,line);
    for(size_t i=0;i<2&&page*2+i<ops;++i){
        LanDetailOp op;if(lan_detail_ops(view,page*2+i,&op)<=page*2+i)continue;
        Rect row={x,r.y+238+(int)i*26,w,24};
        semantic_status_card(row,op.error,false,beige);
        action_icon(row.x+4,row.y+4,2,op.sent?ICON_SEND:ICON_TRAY,op.error?theme_error():accent);
        fit_label(row.x+25,row.y+5,row.w-170,1,ink,op.name);
        fit_label(row.x+row.w-139,row.y+5,130,1,op.error?theme_error():muted,op.status);
    }
    if(!ops)fit_label(x,r.y+251,w,1,muted,cc_text(CC_TX_LAN_DETAIL_NO_OPS));
    if(page)shortcut_id(lan_detail_prev(),CC_TX_L_1250);
    if((page+1)*2<ops)shortcut_id(lan_detail_next(),CC_TX_R_1251);
    if(ops>2){snprintf(line,sizeof(line),"%u / %u",(unsigned)(page+1),(unsigned)((ops+1)/2));
        fit_label(x,r.y+304,160,1,muted,line);}
    shortcut_id(lan_detail_back(),CC_TX_B_BACK_0208);
    if(link){
        shortcut_state_id(lan_detail_test(),CC_TX_LAN_DETAIL_PROBE,view->lan_detail_action==0);
        shortcut_state_id(lan_detail_drop(),CC_TX_LAN_DETAIL_DROP,view->lan_detail_action==1);
    }
}
static void draw_connections(const UiView *view)
{
    draw_proto_shell(view,1);
    draw_notch(view);
    if(view->lan_detail_open){draw_lan_detail(view);return;}
    label(pane_x(compact_drawer,168),71,compact_drawer?334:265,2,ink,cc_text(CC_TX_LAN_CONNECTION_0298));
    const bool local_ip=!view->lan_private_ips&&view->lan_show_ip;
    if(local_ip && view->own_ip && *view->own_ip)fit_label(pane_x(compact_drawer,413),73,compact_drawer?345:294,2,ink,view->own_ip);
    if(!view->lan_private_ips){
        Rect ip_badge=pane_rect(compact_drawer,proto_lan_show_ip);
        card(ip_badge,view->lan_action==6?accent:border,view->lan_action==6?beige:cream);
        fit_label(ip_badge.x+8,ip_badge.y+7,ip_badge.w-14,1,ink,local_ip?cc_text(CC_TX_HIDE_IP_0720):cc_text(CC_TX_IP_HIDDEN_0500));
    }
    Rect map=proto_lan_map;if(compact_drawer){map.x=48;map.w=792;}
    card(map,border,cream);
    for(int y=148;y<426;y+=12)for(int x=map.x+8;x<834;x+=12)pill((Rect){x,y,2,2},1,border);
    const size_t total=view->connection_count+view->count,first=lan_map_first(view->connection_selected);
    sc_lan_register(map,total,view->connection_selected,LAN_MAP_CARDS);
    Rect own=proto_lan_console;if(compact_drawer){own.x=354;own.w=177;}
    const OSTime now=OSGetSystemTime();
    LanMapPulse active = { .cable=-1, .sweep=-1 };
    unsigned active_slot=LAN_MAP_CARDS;
    const bool gpu_motion=lan_gpu_motion();
    for (size_t slot=0;slot<LAN_MAP_CARDS&&first+slot<total;++slot) {
        const size_t index=first+slot;
        const Rect target=lan_visible_card(slot);
        const UiConnection *link=index<view->connection_count ? &view->connections[index] : NULL;
        const LanMapPulse pulse=link ? lan_map_pulse(link,now) : (LanMapPulse){.cable=-1,.sweep=-1};
        if(pulse.active) { active=pulse; active_slot=slot; }
        const bool failed=link&&(pulse.failed||!strcmp(link->status,"Sin respuesta")||!strcmp(link->status,"Desconectado"));
        const uint32_t cable=failed?theme_error():pulse.active?theme_warning():
            link?icon_mix(border,accent,142):icon_mix(cream,accent,113);
        int px,py;lan_point(own,target,slot,0,&px,&py);
        for(int t=40;t<=1000;t+=40) {
            int x,y;lan_point(own,target,slot,t,&x,&y);
            if(!(failed&&t>=440&&t<=600) && (link || (t/40)%3))
                lan_wire_stroke(px,py,x,y,cable);
            px=x;py=y;
        }
    }
    {
        bool receiving=false,sending=false;
        for(size_t i=0;i<view->link_count;++i) {
            receiving|=view->links[i].client_only;
            sending|=!view->links[i].client_only;
        }
        const bool server=receiving || (!sending && view->hosting);
        const uint32_t tone=server?green:accent;
        const uint32_t fill=server?theme_fill(0xE3EFE5FF,green):cream;
        card(own,!gpu_motion && active.flash?0xF4A74DFF:tone,fill);
        pill((Rect){own.x+10,own.y+17,own.w-20,35},8,icon_mix(fill,tone,36));
        action_icon(own.x+18,own.y+27,2,ICON_LAN,ink);
        fit_label(own.x+42,own.y+30,own.w-48,1,ink,
            receiving&&sending?cc_text(CC_TX_SERVER_AND_CLIENT_0929):server?cc_text(CC_TX_LAN_SERVER_0927):sending?cc_text(CC_TX_LAN_CLIENT_0283):cc_text(CC_TX_WII_U_ON_LAN_1097));
        if((view->activity==UI_VERIFYING || view->activity==UI_RECONNECTING) && !(notch_options&NOTCH_REDUCE_MOTION))
            add_motion((Rect){own.x+22,own.y+own.h-45,own.w-44,5},tone,MOTION_HANDSHAKE);
        const int cx=own.x+own.w/2,y=own.y+55;
        pill((Rect){cx-40,y,80,70},15,icon_mix(fill,tone,42));
        /* Console and GamePad silhouette, distinct from the remote device badges. */
        pill((Rect){cx-25,y+12,50,12},4,tone);
        pill((Rect){cx-19,y+16,26,2},1,fill);
        pill((Rect){cx+15,y+16,3,3},1,fill);
        action_icon(cx-20,y+26,5,ICON_GAMEPAD,ink);
        fit_label(cx-26,y+79,85,3,ink,cc_text(CC_TX_WII_U_1217));
        node_trace(cx-24,y+110,fill,tone,view->link_count!=0);
    }
    for(size_t slot=0;slot<LAN_MAP_CARDS&&first+slot<total;++slot) {
        const size_t index=first+slot;
        const UiConnection *link=index<view->connection_count?&view->connections[index]:NULL;
        const LanServer *peer=link?&link->device:&view->devices[index-view->connection_count];
        const Rect target=lan_visible_card(slot);
        mark_device_pixels(true,peer,target,proto_lan_map.y+2,proto_lan_map.y+proto_lan_map.h-2);
        const bool selected=index==view->connection_selected&&!view->lan_action;
        const uint32_t fill=selected?beige:cream;
        const OSTime arrival=lan_arrival(peer,now);
        lan_motion.arrivals[slot]=arrival;
        const unsigned elapsed=(unsigned)OSTicksToMilliseconds(now-arrival);
        const uint32_t edge=(!(notch_options&NOTCH_REDUCE_MOTION)&&!gpu_motion&&elapsed<440)?
            icon_mix(selected?accent:border,accent,(440-elapsed)*180/440):selected?accent:border;
        card(target,edge,fill);
        if(selected)focus_line(target);
        if(!gpu_motion&&slot==active_slot&&active.sweep>=0) {
            const int n=active.sweep*(target.w-16)/1000;
            const int x=slot%2?target.x+8+n:target.x+target.w-8-n;
            const int left=x-16<target.x+2?target.x+2:x-16,right=x+16>target.x+target.w-2?target.x+target.w-2:x+16;
            if(right>left)pill((Rect){left,target.y+3,right-left,target.h-6},5,theme_fill(0xF8D58EFF,theme_warning()));
        }
        const unsigned bars=link?connection_bars(link):0;
        const uint32_t tone=bars>=3?green:bars==2?theme_warning():bars==1?theme_error():accent;
        node_badge((Rect){target.x+6,target.y+8,32,34},peer->type,fill,tone);
        fit_label(target.x+43,target.y+8,target.w-49,2,ink,peer->name);
        const bool ip_open=!view->lan_private_ips && peer->port==view->lan_peer_ip_port &&
            !strcmp(peer->host,view->lan_peer_ip_host);
        char status[90];
        if(link)connection_detail(link,status,sizeof(status));
        else snprintf(status,sizeof(status),"%s",connection_type(peer));
        fit_label(target.x+43,target.y+30,target.w-(link?77:51),1,ink,ip_open?peer->host:status);
        if(link)draw_link_strength(target.x+target.w-34,target.y+45,bars,slot==active_slot&&active.cable>=0);
        else if(!ip_open) fit_label(target.x+43,target.y+43,target.w-51,1,muted,cc_text(CC_TX_NOT_MEASURED_0953));
        Rect ip=lan_map_peer_ip(target),action=lan_map_action_for(target,view->lan_private_ips);
        pill((Rect){target.x+6,action.y-4,target.w-12,32},8,icon_mix(fill,tone,24));
        if(!view->lan_private_ips){
            card(ip,ip_open?accent:border,cream);
            fit_label(ip.x+5,ip.y+5,ip.w-10,1,ink,ip_open?cc_text(CC_TX_HIDE_IP_0720):cc_text(CC_TX_IP_HIDDEN_0500));
        }
        card(action,link?border:accent,cream);
        fit_label(action.x+9,action.y+5,action.w-14,1,ink,link?cc_text(CC_TX_NC_DISCONNECT):cc_text(CC_TX_LINK_1077));
    }
    if(gpu_motion) {
        lan_motion.kind=LAN_MOTION_MAP;
        lan_motion.origin=own;
        lan_motion.scanning=view->activity==UI_SCANNING;
        lan_motion.hosting=view->hosting;
        for(size_t slot=total>first?total-first:0;slot<LAN_MAP_CARDS;++slot)lan_motion.arrivals[slot]=0;
        lan_motion.slot=active_slot;
        if(active_slot<LAN_MAP_CARDS) {
            lan_motion.link=view->connections[first+active_slot];
            lan_motion.target=lan_visible_card(active_slot);
        }
    } else if(active_slot<LAN_MAP_CARDS&&active.cable>=0) {
        int x,y;lan_point(own,lan_visible_card(active_slot),active_slot,active.cable,&x,&y);
        lan_packet_dot(x,y,active.cable,active.failed);
    }
    {
        char peers[64];snprintf(peers,sizeof(peers),cc_text(CC_TX_LAN_FOUND_COUNT),(unsigned)total);
        const char *status=view->activity==UI_SCANNING?cc_text(CC_TX_FINDING_DEVICES_0228):total?peers:cc_text(CC_TX_NO_DEVICES_0947);
        Rect strip={own.x+6,own.y+own.h-34,own.w-12,27};pill(strip,8,beige);
        centered_notch_label(strip.x+strip.w/2,strip.x+4,strip.x+strip.w-4,strip.y+7,1,ink,status);
    }
    if(view->hosting && !gpu_motion)lan_draw_waves(NULL,own,now,false);
    if(view->activity==UI_SCANNING && !gpu_motion)lan_draw_search_waves(NULL,own,now);
    if(view->activity!=UI_SCANNING && view->lan_error_until>now && view->notice && *view->notice)
        if(!local_ip)fit_label(pane_x(compact_drawer,430),79,compact_drawer?294:265,1,muted,cc_tr(view->notice));
    shortcut_id(pane_rect(compact_drawer,proto_lan_back),CC_TX_B_BACK_0208);
    shortcut_state_id(pane_rect(compact_drawer,proto_lan_find),
        view->wiimote_control?(view->activity==UI_SCANNING?CC_TX_LAN_Y_CANCEL_SEARCH_3052:CC_TX_LAN_Y_SEARCH_3053):
        view->activity==UI_SCANNING?CC_TX_R_CANCEL_SEARCH_0834:CC_TX_R_FIND_DEVICES_0833,view->lan_action==1);
    shortcut_state_id(pane_rect(compact_drawer,proto_lan_ip),CC_TX_CONNECT_BY_IP_0295,view->lan_action==5);
    if(view->connection_count)shortcut_state_tinted(pane_rect(compact_drawer,proto_lan_probe_all),
        cc_source(CC_TX_X_TEST_ALL_1121),cc_text(CC_TX_X_TEST_ALL_1121),view->lan_action==2,
        dark_mode?0x77A9FFFF:0x245DA3FF);
    else {Rect disabled=pane_rect(compact_drawer,proto_lan_probe_all);card(disabled,border,background);
        centered_notch_label(disabled.x+disabled.w/2,disabled.x+5,disabled.x+disabled.w-5,disabled.y+(disabled.h-7)/2,1,muted,cc_text(CC_TX_LAN_NO_PROBE));}
    if(view->connection_selected<view->connection_count)
        shortcut_state_id(pane_rect(compact_drawer,proto_lan_drop),CC_TX_DROP_YES,view->lan_action==3);
    shortcut_state_id(pane_rect(compact_drawer,proto_lan_host),view->hosting||view->peer?CC_TX_L_STOP_SERVER_0530:CC_TX_L_START_SERVER_0531,view->lan_action==4);
}

static Rect gallery_fit(Rect outer, unsigned w, unsigned h)
{
    if (!w || !h) return (Rect){0,0,0,0};
    unsigned sw=(unsigned)outer.w, sh=(unsigned)((uint64_t)h*sw/w);
    if (sh>(unsigned)outer.h) {
        sh=(unsigned)outer.h;
        sw=(unsigned)((uint64_t)w*sh/h);
    }
    if (!sw) sw=1;
    if (!sh) sh=1;
    return (Rect){outer.x+(outer.w-(int)sw)/2, outer.y+(outer.h-(int)sh)/2, (int)sw,(int)sh};
}

static void gallery_picture(Rect bounds, const uint32_t *pixels, unsigned w, unsigned h)
{
    if (!pixels || !w || !h) return;
    Rect inner=gallery_fit(bounds,w,h);
    unsigned columns[WIDTH];
    for(int x=0;x<inner.w;++x)columns[x]=(unsigned)x*w/(unsigned)inner.w;
    for(int y=0;y<inner.h;++y) {
        if(inner.y+y<sc_clip.y||inner.y+y>=sc_clip.y+sc_clip.h)continue;
        const uint32_t *line=pixels+(unsigned)y*h/(unsigned)inner.h*w;
        if(inner.x<sc_clip.x||inner.x+inner.w>sc_clip.x+sc_clip.w){
            for(int x=0;x<inner.w;++x)horizontal(inner.x+x,inner.y+y,1,line[columns[x]]);
            continue;
        }
        uint32_t *out=canvas+(inner.y+y)*WIDTH+inner.x;
        if(!capture && (unsigned)inner.w==w)memcpy(out,line,w*sizeof(*line));
        else if(!capture)for(int x=0;x<inner.w;++x)out[x]=line[columns[x]];
        else for(int x=0;x<inner.w;++x)horizontal(inner.x+x,inner.y+y,1,line[columns[x]]);
    }
}

static void gallery_expand_icon(Rect area,bool smaller)
{
    shortcut_id(area,CC_TX_EMPTY);
    int x=area.x+area.w/2,y=area.y+area.h/2;
    int edge=smaller ? 4 : 8;
    int reach=smaller ? 8 : 4;
    for (int sx=-1;sx<=1;sx+=2) for (int sy=-1;sy<=1;sy+=2) {
        int x1=x+sx*edge,x2=x+sx*reach,y1=y+sy*edge,y2=y+sy*reach;
        pill((Rect){x1<x2?x1:x2,y1,5,2},0,ink);
        pill((Rect){x1,y1<y2?y1:y2,2,5},0,ink);
    }
}

static void gallery_shoulder(Rect r,PadButton button)
{
    card(r,border,cream);
    if(!visible_pad_button(button))draw_touch_chevron(r.x+r.w/2,r.y+r.h/2,button==PAD_R,ink);
    else draw_pad_button(r.x+(r.w-pad_width(button))/2,r.y+(r.h-22)/2,button,pad_colors(false));
}

/* Different media, identical viewport. A missing art asset is not a
   playback failure; only show a motion cue while its decode is pending. */
static Icon gallery_media_icon(const MediaItem *item)
{
    const char *mime=item?media_mime(item->name):"";
    return !strncmp(mime,"audio/",6)?ICON_SPEAKER:!strncmp(mime,"video/",6)?ICON_EMPTY_VIDEO:ICON_EMPTY_PHOTO;
}
static const char *gallery_loading_label(const MediaItem *item)
{
    const Icon icon=gallery_media_icon(item);
    return cc_text(icon==ICON_SPEAKER?CC_TX_LOADING_AUDIO_0264:
        icon==ICON_EMPTY_VIDEO?CC_TX_GALLERY_LOADING_VIDEO:CC_TX_LOADING_IMAGE_0268);
}
static void gallery_mini_placeholder(Rect area,const MediaItem *item,bool pending)
{
    const int cx=area.x+area.w/2,cy=area.y+area.h/2;
    const int scale=area.w>=130?3:2;
    const int size=scale*8+12;
    pill((Rect){cx-size/2,cy-size/2-(pending?3:0),size,size},10,icon_mix(cream,accent,37));
    action_icon(cx-scale*4,cy-scale*4-(pending?3:0),scale,gallery_media_icon(item),pending?accent:muted);
    if(pending){
        const Rect track={area.x+area.w/4,area.y+area.h-8,area.w/2,3};
        if(notch_options&NOTCH_REDUCE_MOTION)pill(track,1,border);
        else progress_bar(track,-1,accent);
    }
}
static void gallery_loading_placeholder(Rect area,const MediaItem *item,const char *message,
    bool pending,bool full,const uint32_t *poster,unsigned pw,unsigned ph)
{
    const uint32_t tone=pending?accent:theme_error();
    const int w=area.w<500?area.w-18:480,h=area.h<154?area.h-12:146;
    if(w<70||h<45){gallery_mini_placeholder(area,item,pending);return;}
    Rect panel={area.x+(area.w-w)/2,area.y+(area.h-h)/2,w,h};
    const int cx=panel.x+panel.w/2,icon_y=panel.y+13;
    card(panel,icon_mix(border,tone,54),icon_mix(cream,background,full?30:12));
    if(poster&&pw&&ph&&h>=120)gallery_picture((Rect){cx-68,icon_y,136,72},poster,pw,ph);
    else {
        const int scale=h>=105?4:3;
        const int size=scale*8+16;
        pill((Rect){cx-size/2,icon_y,size,size},12,icon_mix(cream,tone,pending?36:28));
        action_icon(cx-scale*4,icon_y+8,scale,pending?gallery_media_icon(item):ICON_INFO,tone);
        if(!pending)action_icon(cx+size/2-7,icon_y+size-14,2,gallery_media_icon(item),muted);
    }
    const int title_y=panel.y+panel.h-(pending?46:36);
    const char *text=message?message:gallery_loading_label(item);
    int width=0;
    const int text_size=h<100?1:2,available=panel.w-18;
    if(!body_font||TTF_SizeUTF8(body_font,text,&width,NULL)!=0)width=(int)strlen(text)*6*text_size;
    if(!pending&&width>available){
        /* Preserve concrete codec/resolution explanations in two lines; do
           not ellipsize a useful reason down to a generic error. */
        char first[160];snprintf(first,sizeof(first),"%s",text);
        char *split=NULL;
        for(char *q=first;*q;++q)if(*q==' '){
            const int bytes=(int)(q-first);*q=0;int measured=0;
            if(!body_font||TTF_SizeUTF8(body_font,first,&measured,NULL)!=0)measured=bytes*6*text_size;
            *q=' ';if(measured<=available)split=q;else break;
        }
        if(split){const size_t off=(size_t)(split-first)+1;*split=0;
            centered_notch_label(cx,panel.x+9,panel.x+panel.w-9,title_y-8,text_size,ink,first);
            centered_notch_label(cx,panel.x+9,panel.x+panel.w-9,title_y+10,text_size,ink,text+off);
        }else fit_label(panel.x+9,title_y,available,text_size,ink,text);
    }else centered_notch_label(cx,panel.x+9,panel.x+panel.w-9,title_y,text_size,ink,text);
    if(pending){
        Rect track={cx-72,panel.y+panel.h-17,144,4};
        if(notch_options&NOTCH_REDUCE_MOTION)pill(track,2,border);
        else progress_bar(track,-1,tone);
    }
}

static void draw_gallery_film(bool full)
{
    size_t selected=media_selected(),count=media_count();
    for(size_t slot=0;slot<3;++slot) {
        if((slot==0&&!selected)||(slot==2&&selected+1>=count))continue;
        const size_t index=slot==0?selected-1:slot==2?selected+1:selected;
        const Rect mini=gallery_capture_film(full,slot);
        unsigned w=0,h=0; const uint32_t *pix=media_thumbnail(index,&w,&h);
        if(!pix&&index==selected)pix=media_preview(&w,&h);
        if(!pix&&index==selected&&gallery_video())pix=video_frame(&w,&h);
        if(pix){
            const Rect inner=gallery_fit((Rect){mini.x+4,mini.y+4,mini.w-8,mini.h-8},w,h);
            card((Rect){inner.x-3,inner.y-3,inner.w+6,inner.h+6},slot==1?accent:border,slot==1?beige:cream);
            gallery_picture(inner,pix,w,h);
        } else {
            card(mini,slot==1?accent:border,slot==1?beige:cream);
            const MediaItem *item=media_item(index);
            gallery_mini_placeholder(mini,item,media_thumbnail_pending(index));
        }
    }
}

static void player_pause_glyph(int x,int y,uint32_t color)
{
    pill((Rect){x-5,y-7,4,14},2,color);
    pill((Rect){x+2,y-7,4,14},2,color);
}
static void player_skip_glyph(int x,int y,bool forward,uint32_t color)
{
    const int dir=forward?1:-1;
    for(int i=-6;i<=6;++i) {
        const int span=11-(i<0?-i:i)*11/7;
        horizontal(forward?x-7:x+7-span,y+i,span,color);
    }
    pill((Rect){x+(forward?5:-7),y-7,3,14},1,color);
}
static void draw_video_controls(bool full)
{
    const VideoLayout layout=gallery_video_layout(full);
    const VideoStatus status=video_status();
    const bool ready=status==VIDEO_PLAYING || status==VIDEO_PAUSED || status==VIDEO_END;
    const uint32_t rail=full?beige:cream,pale=ink,tone=accent,on_button=cream;
    card(layout.bar,border,rail);
    if(media_resume_busy()) {
        fit_label(layout.bar.x+20,layout.bar.y+9,layout.bar.w-40,2,muted,cc_text(CC_TX_READING_SAVED_POSITION_0571));
        return;
    }
    if(media_resume_pending() && ready) {
        char resume[64];
        const int ms=media_resume_position();
        snprintf(resume,sizeof(resume),cc_text(CC_TX_A_RESUME_D_02D_0067),ms/60000,(ms/1000)%60);
        shortcut_id((Rect){layout.bar.x+5,layout.bar.y+4,layout.bar.w/2-10,30},CC_TX_X_FROM_BEGINNING_1106);
        shortcut((Rect){layout.bar.x+layout.bar.w/2+5,layout.bar.y+4,layout.bar.w/2-10,30},resume);
        return;
    }
    pill(layout.toggle,14,ready?tone:icon_mix(rail,tone,26));
    const int mid=layout.toggle.x+layout.toggle.w/2,cy=layout.toggle.y+layout.toggle.h/2;
    if(status==VIDEO_PLAYING)player_pause_glyph(mid,cy,on_button);
    else action_icon(mid-8,cy-8,2,ICON_PLAY,ready?on_button:muted);
    if(ready) {
        pill(layout.back,13,icon_mix(rail,tone,44));
        pill(layout.forward,13,icon_mix(rail,tone,44));
        player_skip_glyph(layout.back.x+15,cy,false,pale);
        player_skip_glyph(layout.forward.x+83,cy,true,pale);
        fit_label(layout.back.x+28,cy-8,62,2,pale,cc_text(CC_TX_10S_1244));
        fit_label(layout.forward.x+9,cy-8,64,2,pale,cc_text(CC_TX_10S_1245));
    }
    int pos=video_position(),length=video_duration();
    if(pos<0)pos=0;
    char elapsed[16],total[16];
    snprintf(elapsed,sizeof(elapsed),"%d:%02d",pos/60000,(pos/1000)%60);
    if(length>0)snprintf(total,sizeof(total),"%d:%02d",length/60000,(length/1000)%60);
    else snprintf(total,sizeof(total),cc_text(CC_TX_SYMBOL_1260));
    const Rect track=gallery_video_progress_track(layout);
    fit_label(track.x,layout.bar.y+3,90,2,pale,elapsed);
    fit_label(track.x+track.w-80,layout.bar.y+3,80,2,pale,total);
    pill(track,2,icon_mix(rail,tone,61));
    bool overlay_progress=false;
#ifndef CREAM_PERF_BASELINE
    overlay_progress=gpu_clip_build && gpu_clip_picture.w && status==VIDEO_PLAYING;
#endif
    if(length>0 && !overlay_progress) {
        int w=pos>=length?track.w:(int)((int64_t)pos*track.w/length);
        if(w>0)pill((Rect){track.x,track.y,w,track.h},2,tone);
        pill((Rect){track.x+w-4,track.y-2,8,8},4,tone);
    }
}

static const char *video_caption(void)
{
    switch(video_status()) {
        case VIDEO_LOADING:return cc_text(CC_TX_OPENING_FILE_0118);
        case VIDEO_UNSUPPORTED:return cc_text(CC_TX_THIS_BUILD_DOES_NOT_INCLUDE_THE_PLAYER_0444);
        case VIDEO_RESOLUTION:return cc_text(CC_TX_EXCEEDS_VIDEO_LIMIT_TRY_A_720P_H_264_C_1005);
        case VIDEO_CODEC:return cc_text(CC_TX_CODEC_UNAVAILABLE_FOR_VIDEO_TRY_H_264_0340);
        case VIDEO_INVALID_FILE:return cc_text(CC_TX_COULD_NOT_READ_THE_FILE_FORMAT_0690);
        case VIDEO_ERROR:return cc_text(CC_TX_COULD_NOT_PLAY_THE_FILE_0698);
        default:return cc_text(CC_TX_PREPARING_PLAYBACK_0780);
    }
}

static void draw_clip_audio(Rect area,bool full,VideoStatus state)
{
    const uint32_t base=cream,tone=accent,text=ink;
    const int side=full?ALBUM_FULL:ALBUM_NORMAL;
    const int left=area.x+area.w/2-(full?285:230);
    const Rect slot={left,area.y+(area.h-side)/2,side,side};
    unsigned w=0,h=0;
    const uint32_t *image=audio_preview_art(full,&w,&h);
    const Rect art=gallery_album_raster_rect(slot,w,h);
    /* Frame follows the actual source geometry, including panoramic/portrait art. */
    pill((Rect){art.x-4,art.y-4,art.w+8,art.h+8},6,icon_mix(base,tone,45));
    if(image)album_blit(art,image,w,h);
    else {
        const int scale=full?8:6;
        action_icon(slot.x+side/2-scale*4,slot.y+side/2-scale*4,scale,ICON_SPEAKER,tone);
    }
    const int x=slot.x+slot.w+27,y=slot.y+side-23;
    const int column=full?300:246,span=full?90:56;
    unsigned levels[AUDIO_SPECTRUM_BARS]={0};
    if(state==VIDEO_PLAYING)audio_music_spectrum(levels);
    fit_label(x,slot.y+7,column,full?3:2,text,state==VIDEO_PAUSED?cc_text(CC_TX_PAUSED_0408):state==VIDEO_END?cc_text(CC_TX_AUDIO_FINISHED_0195):cc_text(CC_TX_PLAYING_AUDIO_0886));
    const MediaItem *item=media_item(media_selected());
    if(full && item)fit_label(x,slot.y+34,column,1,muted,item->name);
    pill((Rect){x-7,y-span-4,column+4,span+20},10,icon_mix(base,tone,20));
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i) {
        const int height=7+(int)(levels[i]>100?100:levels[i])*span/100;
        const uint32_t color=icon_mix(base,tone,103+i*18);
        pill((Rect){x+(int)i*(full?31:23),y-height+9,full?15:12,height},6,color);
    }
}

static bool clip_audio_ready(VideoStatus state)
{
    return state==VIDEO_PLAYING || state==VIDEO_PAUSED || state==VIDEO_END;
}

static bool defer_clip_picture(Rect area,unsigned w,unsigned h)
{
#ifndef CREAM_PERF_BASELINE
    if(gpu_clip_build && !capture && w && h) {
        gpu_clip_picture=area;
        return true;
    }
#else
    (void)area;(void)w;(void)h;
#endif
    return false;
}

static void gallery_capture_switch(const UiView *view)
{
    const unsigned mode=gallery_capture_mode(view);
    const char *titles[]={cc_text(CC_TX_TV_ONLY_0984),cc_text(CC_TX_GAMEPAD_ONLY_0983),cc_text(CC_TX_TV_GAMEPAD_1275),cc_text(CC_TX_TV_GAMEPAD_1275)};
    const bool combo=mode==GALLERY_TOGETHER || mode==GALLERY_DUAL;
    card(viewer_pair,accent,icon_mix(cream,accent,26));
    draw_pad_button(viewer_pair.x+6,viewer_pair.y+(viewer_pair.h-22)/2,PAD_DOWN,pad_colors(false));
    int x=viewer_pair.x+33;
    action_icon(x,viewer_pair.y+(viewer_pair.h-16)/2,2,mode==GALLERY_DRC?ICON_GAMEPAD:ICON_DESKTOP,accent);
    if(combo){action_icon(x+19,viewer_pair.y+(viewer_pair.h-16)/2,2,ICON_GAMEPAD,accent);x+=19;}
    const char *name=titles[mode<4?mode:0];
    if(!draw_font(body_font,x+20,viewer_pair.y,viewer_pair.x+viewer_pair.w-x-25,viewer_pair.h,ink,name,true))
        fit_label(x+20,viewer_pair.y+(viewer_pair.h-7)/2,viewer_pair.x+viewer_pair.w-x-25,1,ink,name);
}
static void gallery_viewer_symbol(Rect button,Icon icon,bool selected)
{
    shortcut_state_id(button,CC_TX_EMPTY,selected);
    action_icon(button.x+(button.w-16)/2,button.y+(button.h-16)/2,2,icon,ink);
}
static Rect gallery_capture_badge_rect(Rect pane,bool drc)
{
    const int wanted=drc?118:58,max=pane.w-10;
    const int w=wanted<max?wanted:max;
    return (Rect){drc?pane.x+pane.w-w-5:pane.x+5,pane.y+1,w,20};
}
static Rect gallery_capture_content(Rect area,unsigned w,unsigned h,bool show_icons,bool drc)
{
    if(show_icons) {
        const Rect picture=capture_fit(area,w,h),badge=gallery_capture_badge_rect(area,drc);
        /* A centered portrait or singleton has ample side margin. Do not
         * reserve vertical space unless the badge would cover real pixels. */
        if(badge.x<picture.x+picture.w && badge.x+badge.w>picture.x &&
           badge.y<picture.y+picture.h && badge.y+badge.h>picture.y){
            area.y+=22;area.h-=22;
        }
    }
    return area;
}
static void gallery_capture_badge(Rect pane,bool drc)
{
    Rect badge=gallery_capture_badge_rect(pane,drc);
    pill(badge,7,icon_mix(cream,accent,36));
    action_icon(badge.x+5,badge.y+(badge.h-16)/2,2,drc?ICON_GAMEPAD:ICON_DESKTOP,accent);
    if(badge.w>45){
        const char *name=drc?cc_text(CC_TX_GAMEPAD_1246):cc_text(CC_TX_TV_1247);
        if(!draw_font(body_font,badge.x+25,badge.y,badge.w-28,badge.h,ink,name,true))
            fit_label(badge.x+25,badge.y+(badge.h-7)/2,badge.w-28,1,ink,name);
    }
}
static void gallery_capture_pane(Rect pane,const uint32_t *pixels,unsigned w,unsigned h,
                                 bool drc,bool full,bool show_icons)
{
    const Rect area=gallery_capture_content(pane,w,h,show_icons,drc);
    const Rect picture=capture_fit(area,w,h);
    if(pixels)gallery_picture(picture,pixels,w,h);
    else gallery_loading_placeholder(picture,media_item(media_selected()),
        media_loading()?cc_text(CC_TX_LOADING_SCREENSHOT_0265):cc_text(CC_TX_SCREENSHOT_UNAVAILABLE_0261),
        media_loading(),full,NULL,0,0);
    if(show_icons)gallery_capture_badge(pane,drc);
}
static bool gallery_single_drc(void)
{
    const MediaItem *item=media_item(media_selected());
    return item && item->screen==MEDIA_SCREEN_DRC && !item->drc_path[0];
}
static void gallery_capture_picture(const UiView *view,Rect area)
{
    const bool paired=gallery_pair_ready(),full=view->gallery_full;
    const bool icons=!full || gallery_capture_chrome(view);
    const unsigned mode=gallery_capture_mode(view);
    unsigned tw=0,th=0,dw=0,dh=0;
    const uint32_t *tv=media_preview(&tw,&th);
    const uint32_t *drc=paired?media_drc_preview(&dw,&dh):NULL;
    if(paired && mode==GALLERY_TOGETHER) {
        Rect panes[2];capture_pair_layout(area,tw,th,dw,dh,true,panes);
        gallery_capture_pane(panes[0],tv,tw,th,false,full,icons);
        gallery_capture_pane(panes[1],drc,dw,dh,true,full,icons);
    } else if(paired && mode==GALLERY_DRC)gallery_capture_pane(area,drc,dw,dh,true,full,icons);
    else gallery_capture_pane(area,tv,tw,th,gallery_single_drc(),full,icons);
}
static void gallery_pair_tag(Rect r)
{
    pill(r,7,icon_mix(cream,accent,28));
    action_icon(r.x+5,r.y+(r.h-16)/2,2,ICON_DESKTOP,accent);
    action_icon(r.x+27,r.y+(r.h-16)/2,2,ICON_GAMEPAD,accent);
}
static void gallery_player_backdrop(void)
{
    /* Static theme geometry is part of the cached scene, never a per-frame
       blur/rescale over the video surface. Muted rails give letterbox areas depth. */
    const uint32_t low=icon_mix(background,accent,18),high=icon_mix(background,accent,32);
    pill((Rect){22,106,47,256},20,low);
    pill((Rect){785,106,47,256},20,low);
    pill((Rect){29,122,5,222},2,high);
    pill((Rect){820,122,5,222},2,high);
    pill((Rect){77,95,700,2},1,high);
}
static bool gallery_clip_picture(Rect area)
{
    unsigned w=0,h=0;
    if(!video_frame_dimensions(&w,&h))return false;
    if(!defer_clip_picture(area,w,h)) {
        const uint32_t *pixels=video_frame(&w,&h);
        if(!pixels)return false;
        gallery_picture(area,pixels,w,h);
    }
    return true;
}

static void gallery_metadata(char out[72],const MediaItem *item);
static void gallery_pair_metadata(char out[72],const MediaItem *item)
{
    if(!item->drc_path[0]){gallery_metadata(out,item);return;}
    const char *tv=media_mime(item->name),*drc=media_mime(item->drc_name);
    const char *tvfmt=strchr(tv,'/'),*drcfmt=strchr(drc,'/');
    tvfmt=tvfmt?tvfmt+1:tv;drcfmt=drcfmt?drcfmt+1:drc;
    const uint64_t total=UINT64_MAX-item->bytes<item->drc_bytes?UINT64_MAX:item->bytes+item->drc_bytes;
    char size[32];file_browser_size(size,sizeof(size),total);
    if(!strcmp(tvfmt,drcfmt))snprintf(out,72,"%s \302\267 %s",tvfmt,size);
    else snprintf(out,72,"%s + %s \302\267 %s",tvfmt,drcfmt,size);
}

static void draw_full_gallery(const UiView *view)
{
    const bool video=gallery_video();
    pill((Rect){0,DOCK_TOP,WIDTH,HEIGHT-DOCK_TOP},0,
         video?icon_mix(background,ink,25):0x151312FF);
    if(video)gallery_player_backdrop();
    const bool paired=!video && gallery_pair_ready();
    const Rect area=video?gallery_video_layout(true).picture:gallery_photo_area(view,paired);
    unsigned w=0,h=0;
    const uint32_t *pixels=video?NULL:media_preview(&w,&h);
    bool picture_ready=false;
    if(video)picture_ready=gallery_clip_picture(area);
    else if(gallery_is_capture()){gallery_capture_picture(view,area);picture_ready=true;}
    else if(pixels){gallery_picture(area,pixels,w,h);picture_ready=true;}
    if (!picture_ready) {
        const VideoStatus state=video_status();
        const MediaItem *item=media_item(media_selected());
        const bool sound=video && item && !strncmp(media_mime(item->name),"audio/",6);
        if(sound && clip_audio_ready(state))draw_clip_audio(area,true,state);
        else {
            const bool loading=video?state==VIDEO_LOADING||state==VIDEO_IDLE:media_loading();
            unsigned tw=0,th=0;
            const uint32_t *poster=loading?media_thumbnail(media_selected(),&tw,&th):NULL;
            gallery_loading_placeholder(area,item,loading?gallery_loading_label(item):
                video?video_caption():cc_text(CC_TX_PREVIEW_UNAVAILABLE_1084),loading,true,poster,tw,th);
        }
    }
    if (capture || OSGetSystemTime()<view->gallery_controls_until) {
        const MediaItem *item=media_item(media_selected());
        if (item) {
            pill((Rect){35,53,719,41},10,video?cream:0x28231FFF);
            char meta[72];const bool combo=paired && gallery_capture_mode(view)>=GALLERY_TOGETHER;
            MediaItem active;
            if(combo)gallery_pair_metadata(meta,item);
            else if(media_screen_file(media_selected(),paired&&gallery_capture_mode(view)==GALLERY_DRC,&active))gallery_metadata(meta,&active);
            else gallery_metadata(meta,item);
            if(!draw_font(body_font,52,53,477,41,video?ink:0xFFFFFFFF,(!combo&&paired&&gallery_capture_mode(view)==GALLERY_DRC)?item->drc_name:item->name,true))
                fit_label(52,66,477,2,video?ink:0xFFFFFFFF,(!combo&&paired&&gallery_capture_mode(view)==GALLERY_DRC)?item->drc_name:item->name);
            if(!draw_font(body_font,534,53,combo?160:209,41,video?muted:0xFFF3DEFF,meta,true))
                fit_label(534,66,combo?160:209,1,video?muted:0xFFF3DEFF,meta);
            if(combo)gallery_pair_tag((Rect){699,61,49,25});

        }
        gallery_expand_icon(gallery_min_button,true);
        if (media_selected()) gallery_shoulder(gallery_capture_arrow(gallery_full_l,true),render_wiimote?PAD_X:PAD_L);
        if (media_selected()+1<media_count()) gallery_shoulder(gallery_capture_arrow(gallery_full_r,true),render_wiimote?PAD_Y:PAD_R);
        shortcut_id(gallery_viewer_back(true),CC_TX_B_BACK_0206);
        draw_gallery_film(true);
        if(video)draw_video_controls(true);
        if(paired)gallery_capture_switch(view);
    }
}

typedef struct {
    int from,to,height,count,key;
    OSTime started;
} GalleryScroll;
static GalleryScroll gallery_scroll;
static int gallery_scroll_interpolated(OSTime now)
{
    if(!gallery_scroll.started || (notch_options&NOTCH_REDUCE_MOTION))return gallery_scroll.to;
    unsigned elapsed=(unsigned)OSTicksToMilliseconds(now-gallery_scroll.started);
    if(elapsed>=210)return gallery_scroll.to;
    const int left=210-(int)elapsed;
    return gallery_scroll.to+(gallery_scroll.from-gallery_scroll.to)*left*left/(210*210);
}
static void gallery_scroll_sync(int kind,int key)
{
    const ScZone *z=&sc_z[kind];
    if(!sc_scrollable(kind)){gallery_scroll.count=0;gallery_scroll.started=0;return;}
    const Rect thumb=sc_rail_thumb(kind,false);
    const int target=thumb.y,count=(int)z->count;
    if(sc_owner==kind){
        gallery_scroll=(GalleryScroll){target,target,thumb.h,count,key,0};
        return;
    }
    OSTime now=OSGetSystemTime();
    if(gallery_scroll.key!=key || gallery_scroll.count!=count || gallery_scroll.height!=thumb.h) {
        gallery_scroll=(GalleryScroll){target,target,thumb.h,count,key,0};
    } else if(target!=gallery_scroll.to) {
        gallery_scroll.from=gallery_scroll_interpolated(now);
        gallery_scroll.to=target;
        gallery_scroll.started=now;
    }
}
static bool gallery_scroll_visible(const UiView *view)
{
    return view && view->gallery && !view->media_detail && !view->media_info &&
        !view->resting && !view->queue_open && !view->offer_open &&
        !view->settings_open && !view->delete_dialog && media_count()>MEDIA_GRID_PAGE && gallery_scroll.count==(int)media_count();
}
static bool gallery_scroll_running(const UiView *view,OSTime now)
{
    return gallery_scroll_visible(view) && gallery_scroll.started &&
        !(notch_options&NOTCH_REDUCE_MOTION) &&
        now-gallery_scroll.started<=OSMillisecondsToTicks(230);
}

/* Standard labels only for exact source dimensions, either orientation.
 * Nonstandard aspects keep their real dimensions instead of a guessed tier. */
static void gallery_resolution_label(char out[32],unsigned w,unsigned h)
{
    const unsigned a=w>h?w:h,b=w>h?h:w;
    const char *standard=NULL;
    if(a==1280&&b==720)standard="HD";
    else if(a==1920&&b==1080)standard="Full HD";
    else if(a==2560&&b==1440)standard="QHD";
    else if(a==3840&&b==2160)standard="4K UHD";
    else if(a==4096&&b==2160)standard="4K DCI";
    else if(a==7680&&b==4320)standard="8K UHD";
    if(!w||!h)out[0]=0;
    else if(standard)snprintf(out,32,"%s",standard);
    else snprintf(out,32,"%ux%u",w,h);
}

static Rect gallery_badge_rect(Rect r,const char *info,bool resolution)
{
    int width=0;
    if(!body_font || TTF_SizeUTF8(body_font,info,&width,NULL)!=0)
        width=(int)strlen(info)*6;
    int total=width+10;
    const int limit=r.w-(resolution?38:14);
    if(total>limit)total=limit;
    return (Rect){resolution?r.x+r.w-total-7:r.x+7,
                  r.y+(resolution?6:54),total,20};
}

static void gallery_badge(size_t index,Rect r)
{
    unsigned duration,w,h;
    media_metadata(index,&duration,&w,&h);
    char info[32];
    if(duration) {
        snprintf(info,sizeof(info),"%u:%02u",duration/60000,(duration/1000)%60);
        const Rect t=gallery_badge_rect(r,info,false);
        pill(t,5,cream);
        if (!draw_font(body_font,t.x+5,t.y,t.w-10,t.h,ink,info,true))
            label(t.x+5,t.y+(t.h-7)/2,t.w-10,1,ink,info);
    }
    gallery_resolution_label(info,w,h);
    if(*info) {
        const Rect t=gallery_badge_rect(r,info,true);
        pill(t,5,cream);
        if (!draw_font(body_font,t.x+5,t.y,t.w-10,t.h,ink,info,true))
            label(t.x+5,t.y+(t.h-7)/2,t.w-10,1,ink,info);
    }
}
static void gallery_mark_badge(Rect r,bool marked,bool multi)
{
    if(!multi && !marked)return;
    Rect mark={r.x+6,r.y+6,24,24};
    pill(mark,12,marked?green:cream);
    if(marked)action_icon(mark.x+4,mark.y+4,2,ICON_CHECK,0xFFFFFFFF);
    else {pill((Rect){mark.x+4,mark.y+4,16,16},8,border);
          pill((Rect){mark.x+6,mark.y+6,12,12},6,cream);}
}
static void gallery_trash_button(Rect r)
{
    shortcut_id(r,CC_TX_EMPTY);
    action_icon(r.x+(r.w-24)/2,r.y+(r.h-24)/2,3,ICON_TRASH,ink);
}
static void gallery_filter_button(Rect r,const char *title,Icon icon,bool active,bool focused,MediaSource source,unsigned filter)
{
    glossy_button_state(r,active);
    size_t n=0;char count[16];
    if(media_menu_count(source,filter,&n))snprintf(count,sizeof(count),"%u",(unsigned)n);
    else snprintf(count,sizeof(count),"...");
    const int badge=25;
    pill((Rect){r.x+4,r.y+5,badge,r.h-10},6,icon_mix(cream,accent,active?66:32));
    int cw=0;
    if(!body_font || TTF_SizeUTF8(body_font,count,&cw,NULL)!=0)cw=(int)strlen(count)*6;
    const int cx=r.x+4+(badge-(cw<badge-2?cw:badge-2))/2;
    if(!draw_font_mode(body_font,cx,r.y,r.x+4+badge-1-cx,r.h,ink,count,false,true))
        fit_label(cx,r.y+(r.h-7)/2,r.x+4+badge-1-cx,1,ink,count);
    const int x=r.x+badge+6,width=r.w-badge-27;
    int tw=0;
    if(!body_font || TTF_SizeUTF8(body_font,title,&tw,NULL)!=0)tw=(int)strlen(title)*6;
    const int tx=x+(tw<width?(width-tw)/2:0);
    /* Preserve full names on the smaller classic rail without truncation. */
    if(!draw_font_mode(body_font,tx,r.y,x+width-tx,r.h,ink,title,false,true))
        fit_label(tx,r.y+(r.h-7)/2,x+width-tx,1,ink,title);
    action_icon(r.x+r.w-20,r.y+(r.h-16)/2,2,icon,accent);
    if(focused)pill((Rect){r.x+8,r.y+r.h-3,r.w-16,2},1,ink);
}
/* Restore the exact last visible grid row after a child viewer. A path and
   source/filter match are required; an invalid old bookmark never selects
   a different media object after an asynchronous rescan. */
typedef struct {int kind,key,px;size_t count;char top_path[600];bool valid,restore;} GalleryBookmark;
static GalleryBookmark gallery_bookmark;
static void gallery_capture_bookmark(const UiView *view,int kind)
{
    if(kind!=SC_GALLERY&&kind!=SC_RECEIVED)return;
    const ScZone *z=&sc_z[kind];
    if(sc_owner!=kind||!z->pitch||!z->count||!z->per)return;
    size_t first=(size_t)(sc_pos()/z->pitch)*z->per;
    const MediaItem *item=media_item(first);
    if(!item)return;
    gallery_bookmark=(GalleryBookmark){.kind=kind,.key=sc_context(view),.px=sc_pos(),.count=media_count(),.valid=true};
    snprintf(gallery_bookmark.top_path,sizeof(gallery_bookmark.top_path),"%s",item->path);
}
void ui_gallery_bookmark(const UiView *view)
{
    int kind=view->received_images?SC_RECEIVED:SC_GALLERY;
    if(sc_owner==kind)gallery_capture_bookmark(view,kind);
    else if(!gallery_bookmark.valid||gallery_bookmark.kind!=kind||
            gallery_bookmark.key!=sc_context(view)||gallery_bookmark.count!=media_count())
        gallery_bookmark.valid=false;
    gallery_bookmark.restore=false;
}
void ui_gallery_return(const UiView *view)
{
    (void)view;gallery_bookmark.restore=gallery_bookmark.valid;
}
static void gallery_apply_bookmark(const UiView *view,int kind,int pitch)
{
    if(!gallery_bookmark.restore)return;
    gallery_bookmark.restore=false;
    const size_t count=media_count();
    if(!gallery_bookmark.valid||gallery_bookmark.kind!=kind||gallery_bookmark.key!=sc_context(view)||
       gallery_bookmark.count!=count||count<=MEDIA_GRID_PAGE)return;
    size_t first=(size_t)(gallery_bookmark.px/pitch)*3;
    const MediaItem *item=media_item(first);
    if(!item||strcmp(item->path,gallery_bookmark.top_path))return;
    /* If L/R changed the selected image in the viewer, reveal it instead
       of restoring a viewport where focus would be hidden. */
    const size_t selected=media_selected();
    const size_t end=first+MEDIA_GRID_PAGE;
    int px=gallery_bookmark.px;
    if(selected<first||selected>=end)px=(int)(selected/3)*pitch;
    const size_t rows=(count+2)/3;
    sc_reset();sc_pan.limit=(float)((rows-2)*pitch);
    sc_owner=kind;sc_key=sc_context(view);sc_pan.p=ks_clamp(px,sc_pan.limit);
    sc_output_px=sc_pos();
}
static void draw_proto_gallery(const UiView *view)
{
    if(!sc_partial_rows){
    draw_proto_shell(view,5);
    draw_notch(view);
    const int left=compact_drawer?48:168;
    label(left,83,600,1,muted,cc_text(CC_TX_MEDIA_SCREENSHOTS_0589));
    label(left,102,620-left,3,ink,cc_text(CC_TX_GALLERY_0471));
    if(view->media_multi){
        char picked[64];snprintf(picked,sizeof(picked),cc_text(CC_TX_U_SELECTED_0036),(unsigned)media_mark_count());
        fit_label(630,104,200,2,accent,picked);
    }
    const char *filters[]={cc_text(CC_TX_ALL_1031),cc_text(CC_TX_IMAGES_0507),cc_text(CC_TX_VIDEOS_1094),cc_text(CC_TX_AUDIO_1290)};
    const Icon icons[]={ICON_TRAY,ICON_PHOTO,ICON_PLAY,ICON_SPEAKER};
    const MediaSource src=media_source();
    const unsigned filter=media_filter();
    for(unsigned i=0;i<MEDIA_FILTER_COUNT;++i)
        gallery_filter_button(proto_media_filter(i),filters[i],icons[i],
            i==filter && (i!=MEDIA_ANY || src==MEDIA_SOURCE_ALL),view->gallery_filter_nav && i==view->gallery_filter_cursor,
            i==MEDIA_ANY?MEDIA_SOURCE_ALL:src,i);
    gallery_filter_button(proto_media_filter(MEDIA_FILTER_COUNT),cc_text(CC_TX_RECEIVED_0850),ICON_TRAY,src==MEDIA_SOURCE_RECEIVED,view->gallery_filter_nav&&view->gallery_filter_cursor==MEDIA_FILTER_COUNT,MEDIA_SOURCE_RECEIVED,filter);
    gallery_filter_button(proto_media_filter(MEDIA_FILTER_COUNT+1),cc_text(CC_TX_SCREENSHOTS_0262),ICON_GAMEPAD,src==MEDIA_SOURCE_CAPTURES,view->gallery_filter_nav&&view->gallery_filter_cursor==MEDIA_FILTER_COUNT+1,MEDIA_SOURCE_CAPTURES,filter);
    }
    gallery_apply_bookmark(view,SC_GALLERY,120);
    const size_t first=sc_open(SC_GALLERY,(Rect){compact_drawer?48:167,164,compact_drawer?797:673,234},120,3,2,0,media_count(),media_first_visible()),count=media_count(),current=media_selected();
    media_hint_grid(first);
    for(unsigned slot=0;slot<(MEDIA_GRID_PAGE+sc_extra) && first+slot<count;++slot) {
        size_t index=first+slot;
        const MediaItem *item=media_item(index);
        if(!item)continue;
        Rect box=sc_box(proto_media_cell(slot));
        bool selected=index==current,marked=media_marked(index);
        if(!selected && sc_card_copy(box,index,marked?green:border,cream))continue;
        card(box,marked?green:selected?accent:border,selected?beige:cream);
        unsigned w=0,h=0;const uint32_t *art=media_thumbnail(index,&w,&h);
        if(art)gallery_picture((Rect){box.x+6,box.y+4,box.w-12,72},art,w,h);
        else gallery_mini_placeholder((Rect){box.x+6,box.y+4,box.w-12,72},item,media_thumbnail_pending(index));
        const char *mime=media_mime(item->name);
        const bool audio=!strncmp(mime,"audio/",6),movie=!strncmp(mime,"video/",6);
        pill((Rect){box.x+7,box.y+77,box.w-14,30},8,icon_mix(cream,accent,selected?33:13));
        action_icon(box.x+13,box.y+84,2,audio?ICON_SPEAKER:movie?ICON_PLAY:ICON_PHOTO,ink);
        const bool combo=item->drc_path[0]!=0;
        fit_label(box.x+37,box.y+86,box.w-(combo?94:51),1,ink,item->name);
        if(combo || item->screen!=MEDIA_SCREEN_NONE) {
            const int x=box.x+box.w-(combo?52:30);
            pill((Rect){x-3,box.y+82,combo?49:25,21},6,cream);
            action_icon(x,box.y+84,2,item->screen==MEDIA_SCREEN_DRC?ICON_GAMEPAD:ICON_DESKTOP,ink);
            if(combo)action_icon(x+22,box.y+84,2,ICON_GAMEPAD,ink);
        }
        if(audio || movie)gallery_badge(index,box);
        gallery_mark_badge(box,marked,view->media_multi);
        if(!selected && (art || !media_thumbnail_pending(index)))sc_card_store(box,index);
        if(selected && !(notch_options&NOTCH_REDUCE_MOTION))
            add_motion((Rect){box.x+18,box.y+box.h-4,box.w-36,2},accent,MOTION_FOCUS);
    }
    sc_close();
    gallery_scroll_sync(SC_GALLERY,10+(int)media_source()*MEDIA_FILTER_COUNT+(int)media_filter());
    if(sc_partial_rows)return;
    if(!count) {
        const bool clips=media_filter()==MEDIA_VIDEOS,photos=media_filter()==MEDIA_PHOTOS;
        Rect empty={compact_drawer?48:168,182,compact_drawer?792:670,198};
        card(empty,border,cream);
        pill((Rect){242,237,64,64},18,icon_mix(cream,accent,37));
        action_icon(250,245,6,clips?ICON_EMPTY_VIDEO:photos?ICON_EMPTY_PHOTO:ICON_EMPTY_MEDIA,ink);
        if(media_loading())progress_bar((Rect){328,316,285,5},-1,accent);
        label(328,246,465,3,ink,media_read_failed()?cc_text(CC_TX_COULD_NOT_READ_0688):media_loading()?cc_text(CC_TX_LOADING_GALLERY_0263):
              clips?cc_text(CC_TX_NO_VIDEOS_0643):photos?cc_text(CC_TX_NO_IMAGES_0634):cc_text(CC_TX_NO_MEDIA_0635));
        fit_label(328,286,440,2,muted,media_read_failed()?cc_text(CC_TX_REOPEN_GALLERY_1091):clips?cc_text(CC_TX_MP4_VIDEOS_APPEAR_HERE_0586):
                  photos?cc_text(CC_TX_PHOTOS_AND_SCREENSHOTS_APPEAR_HERE_0558):cc_text(CC_TX_MEDIA_FILES_WILL_APPEAR_HERE_0178));
    }
    shortcut_id(gallery_back_rect(),CC_TX_B_BACK_0208);
    if(current)shortcut_id(proto_media_prev,CC_TX_SYMBOL_1249);
    if(current+1<count)shortcut_id(proto_media_next,CC_TX_SYMBOL_1236);
    if(count && (!view->media_multi || media_mark_count())) {
        shortcut_id(gallery_send,CC_TX_X_SEND_1108);
        if(drive_view()->linked)shortcut_id(gallery_upload,CC_TX_Y_UPLOAD_1139);
        gallery_trash_button(gallery_trash);
        if(view->gallery_action_focus==GF_SEND)nav_outline(NULL,gallery_send);
        else if(view->gallery_action_focus==GF_UPLOAD&&drive_view()->linked)nav_outline(NULL,gallery_upload);
        else if(view->gallery_action_focus==GF_TRASH)nav_outline(NULL,gallery_trash);
    }
}

static void gallery_metadata(char out[72],const MediaItem *item)
{
    const char *mime=media_mime(item->name);
    const char *fmt=strchr(mime,'/');
    fmt=fmt?fmt+1:"archivo";
    char size[32];file_browser_size(size,sizeof(size),item->bytes);
    snprintf(out,72,"%s \302\267 %s",fmt,size);
}

static void viewer_field(int x,int y,int w,const char *name,const char *value)
{
    pill((Rect){x,y,w,60},10,icon_mix(cream,accent,20));
    fit_label(x+13,y+9,w-26,1,muted,name);
    fit_label(x+13,y+29,w-26,2,ink,value);
}

static void draw_gallery_viewer(const UiView *view,const MediaItem *item)
{
    const size_t selected=media_selected(),count=media_count();
    const bool player=gallery_video();
    const bool pair=item->drc_path[0]!=0;
    MediaItem visible;
    media_screen_file(selected,pair && gallery_capture_mode(view)==GALLERY_DRC,&visible);
    char meta[72];
    const bool combo=pair && gallery_capture_mode(view)>=GALLERY_TOGETHER;
    if(combo)gallery_pair_metadata(meta,item);else gallery_metadata(meta,&visible);
    Rect header=gallery_viewer_header(),info=gallery_viewer_info();
    card(header,border,cream);
    gallery_viewer_symbol(info,view->media_info?ICON_PHOTO:ICON_INFO,view->media_info||view->gallery_action_focus==GF_INFO);
    const int title_x=info.x+info.w+11,meta_x=552;
    if(!draw_font(body_font,title_x,header.y,meta_x-title_x-8,header.h,ink,visible.name,true))
        fit_label(title_x,header.y+(header.h-14)/2,meta_x-title_x-8,2,ink,visible.name);
    if(!draw_font(body_font,meta_x,header.y,combo?164:212,header.h,muted,meta,true))
        fit_label(meta_x,header.y+(header.h-7)/2,combo?164:212,1,muted,meta);
    if(combo)gallery_pair_tag((Rect){725,67,49,23});
    unsigned w=0,h=0;
    const uint32_t *pixels=player?NULL:media_preview(&w,&h);
    const bool capture_photo=!player && gallery_is_capture();
    unsigned dw,dh;
    const bool image_ready=pixels || (pair && media_drc_preview(&dw,&dh));
    if(!view->media_info && (player || image_ready)){
        gallery_expand_icon(gallery_max_button,false);
        if(view->gallery_action_focus==GF_FULL)nav_outline(NULL,gallery_max_button);
    }
    if(view->media_info) {
        char date[96]="No disponible";
        struct tm local;
        time_t clock=(time_t)visible.date;
        if(localtime_r(&clock,&local))strftime(date,sizeof(date),"%d/%m/%Y \302\267 %H:%M",&local);
        card(viewer_data,border,cream);
        fit_label(111,165,574,2,ink,cc_text(CC_TX_FILE_INFORMATION_0512));
        viewer_field(110,190,306,"FORMATO Y TAMA\303\221O",meta);
        viewer_field(430,190,314,"FECHA",date);
        viewer_field(110,255,306,"ORIGEN",item->capture?"Wii U":item->origin[0]?item->origin:"No registrado");
        viewer_field(430,255,314,"CANAL",item->capture?"Captura local":item->channel[0]?item->channel:"No registrado");
        if(player) {
            unsigned duration,source_w,source_h;
            char resolution[64]="No disponible",time[32]="No disponible";
            media_metadata(selected,&duration,&source_w,&source_h);
            if(source_w&&source_h)snprintf(resolution,sizeof(resolution),"%ux%u \302\267 %s",
                source_w,source_h,source_w>source_h?cc_text(CC_TX_LANDSCAPE_0495):source_w<source_h?cc_text(CC_TX_PORTRAIT_1068):cc_text(CC_TX_SQUARE_0329));
            const int playback_duration=video_duration();
            if(!duration&&playback_duration>0)duration=(unsigned)playback_duration;
            if(duration)snprintf(time,sizeof(time),"%u:%02u",duration/60000,(duration/1000)%60);
            if(strncmp(media_mime(item->name),"audio/",6))
                viewer_field(110,320,306,"RESOLUCI\303\223N ORIGINAL",resolution);
            viewer_field(430,320,314,"DURACI\303\223N",time);
        }
        shortcut_id(gallery_viewer_back(false),CC_TX_B_BACK_0206);
        return;
    }
    const Rect box=player?gallery_video_layout(false).picture:gallery_photo_area(view,pair);
    const Rect picture={box.x+5,box.y+5,box.w-10,box.h-10};
    const bool sound=player && !strncmp(media_mime(item->name),"audio/",6);
    if(!capture_photo && !sound){
        /* The photo's visible pixels determine its frame. Keep the shared
           viewport and aspect ratio; shrink only the surplus surrounding
           card. The live movie path and its fixed layout remain unchanged. */
        Rect frame=box;
        if(!player&&pixels&&w&&h){
            const Rect fitted=gallery_fit(picture,w,h);
            frame=(Rect){fitted.x-5,fitted.y-5,fitted.w+10,fitted.h+10};
        }
        card(frame,border,icon_mix(cream,background,28));
    }
    const VideoStatus state=video_status();
    if(capture_photo)gallery_capture_picture(view,box);
    else if(player && gallery_clip_picture(picture)){}
    else if(pixels)gallery_picture(picture,pixels,w,h);
    else if(sound && clip_audio_ready(state))draw_clip_audio(box,false,state);
    else {
        const bool pending=player?state==VIDEO_LOADING||state==VIDEO_IDLE:media_loading();
        unsigned tw=0,th=0;
        const uint32_t *poster=pending?media_thumbnail(selected,&tw,&th):NULL;
        gallery_loading_placeholder(box,item,pending?gallery_loading_label(item):
            player?video_caption():media_read_failed()?cc_text(CC_TX_COULD_NOT_PREPARE_READING_0696):cc_text(CC_TX_PREVIEW_UNAVAILABLE_1085),pending,false,poster,tw,th);
    }
    if(player){
        draw_video_controls(false);
        const VideoLayout vl=gallery_video_layout(false);
        if(view->gallery_action_focus==GF_REWIND)nav_outline(NULL,vl.back);
        else if(view->gallery_action_focus==GF_PLAY)nav_outline(NULL,vl.toggle);
        else if(view->gallery_action_focus==GF_FORWARD)nav_outline(NULL,vl.forward);
    }
    draw_gallery_film(false);
    if(selected)gallery_shoulder(gallery_capture_arrow(previous_button,false),PAD_L);
    if(selected+1<count)gallery_shoulder(gallery_capture_arrow(next_button,false),PAD_R);
    shortcut_id(gallery_viewer_back(false),CC_TX_B_CLOSE_0204);
    shortcut_id(viewer_send,CC_TX_X_SEND_1119);
    if(drive_view()->linked)shortcut_id(viewer_upload,CC_TX_Y_UPLOAD_1148);
    if(!media_folder_view())gallery_trash_button(viewer_delete);
    if(view->gallery_action_focus==GF_SEND)nav_outline(NULL,viewer_send);
    else if(view->gallery_action_focus==GF_UPLOAD&&drive_view()->linked)nav_outline(NULL,viewer_upload);
    else if(view->gallery_action_focus==GF_TRASH&&!media_folder_view())nav_outline(NULL,viewer_delete);
    if(pair)gallery_capture_switch(view);
}

static void draw_gallery(const UiView *view)
{
    if(proto_media_grid(view)){draw_proto_gallery(view);return;}
    const size_t count=media_count(),selected=media_selected();
    const MediaItem *item=media_item(selected);
    if(view->media_detail && item){draw_gallery_viewer(view,item);return;}
    const int left=compact_drawer?48:95;
    label(left,85,WIDTH-left-15,3,ink,view->received_images?cc_text(CC_TX_RECEIVED_MEDIA_0616):cc_text(CC_TX_GALLERY_0471));
    if(view->received_images)fit_label(left,126,WIDTH-left-15,1,muted,cc_text(CC_TX_OPEN_A_FILE_TO_VIEW_PLAY_OR_INSPECT_IT_0116));
    if(count) {
        gallery_apply_bookmark(view,SC_RECEIVED,115);
        size_t base=sc_open(SC_RECEIVED,(Rect){compact_drawer?48:94,158,compact_drawer?792:664,223},115,3,2,0,media_count(),media_first_visible());
        media_hint_grid(base);
        for(unsigned slot=0;slot<MEDIA_GRID_PAGE+sc_extra;++slot) {
            const size_t index=base+slot;
            const MediaItem *entry=media_item(index);
            if(!entry || index>=count)continue;
            const Rect r=sc_box(photo_card(slot));
            const bool active=selected==index,marked=media_marked(index);
            card(r,marked?green:active?accent:border,active?beige:cream);
            unsigned w=0,h=0;
            const uint32_t *img=media_thumbnail(index,&w,&h);
            if(img)gallery_picture((Rect){r.x+6,r.y+5,r.w-12,69},img,w,h);
            else gallery_mini_placeholder((Rect){r.x+6,r.y+5,r.w-12,69},entry,media_thumbnail_pending(index));
            if(media_playable(entry->name))gallery_badge(index,r);
            gallery_mark_badge(r,marked,view->media_multi);
            fit_label(r.x+13,r.y+83,r.w-26,1,ink,entry->name);
            if(active && !(notch_options&NOTCH_REDUCE_MOTION))
                add_motion((Rect){r.x+18,r.y+r.h-4,r.w-36,2},accent,MOTION_FOCUS);
        }
        sc_close();
        gallery_scroll_sync(SC_RECEIVED,1);
        if(selected)shortcut_id(gallery_arrow(previous_button,false),CC_TX_SYMBOL_1249);
        if(selected+1<count)shortcut_id(gallery_arrow(next_button,false),CC_TX_SYMBOL_1236);
        if(!view->media_multi || media_mark_count()) {
            shortcut_id(gallery_send,CC_TX_X_SEND_1108);
            if(drive_view()->linked)shortcut_id(gallery_upload,CC_TX_Y_UPLOAD_1139);
            gallery_trash_button(gallery_trash);
            if(view->gallery_action_focus==GF_SEND)nav_outline(NULL,gallery_send);
            else if(view->gallery_action_focus==GF_UPLOAD&&drive_view()->linked)nav_outline(NULL,gallery_upload);
            else if(view->gallery_action_focus==GF_TRASH)nav_outline(NULL,gallery_trash);
        }
    } else empty_panel((Rect){95,156,664,204},MASK(pattern_media),MASK(empty_received),
        media_read_failed()?cc_text(CC_TX_COULD_NOT_READ_0688):media_loading()?cc_text(CC_TX_LOADING_MEDIA_0270):cc_text(CC_TX_NO_RECEIVED_MEDIA_0955),
        cc_text(CC_TX_RECEIVED_IMAGES_VIDEOS_AND_TRACKS_APPE_0559));
    shortcut_id(gallery_received_back(),CC_TX_B_BACK_0206);
}

static void launcher_card(Rect rect, Icon icon, bool selected, const char *title, const char *line, const char *second)
{
    card(rect, selected ? accent : border, selected ? beige : cream);
    action_icon(rect.x + 18, rect.y + 17, 4, icon, accent);
    fit_label(rect.x + 66,rect.y + 18,rect.w - 82,3,ink,title);
    fit_label(rect.x + 66,rect.y + 50,rect.w - 82,2,muted,line);
    if (*second) fit_label(rect.x + 66,rect.y + 75,rect.w - 82,2,muted,second);
}

/* The address is not part of the card label. The reveal belongs to this
   receipt/operation, never to its current screen position. */
static uint64_t history_peer(const UiView *v,size_t ordinal,char name[100],char host[16]){
    const unsigned tab=v->activity_tab%HISTORY_TAB_COUNT;
    char scratch[100],explicit_ip[16]="";uint64_t tag=tab+1;const char *file=NULL,*raw="",*address="";
    ActivityReceipt r={0};LanReceiveInfo rx={0};
    if(tab==HISTORY_RECEIVED){
        ordinal=drive_activity_session_index(ordinal);
        if(!drive_activity_receipt(ordinal,&r))goto missing;
        raw=r.origin;file=r.key;tag^=(uint64_t)r.date<<3;
    }else{
        int kind=ui_history_pending_kind(v,ordinal);
        if(kind==HISTORY_OFFER){raw=v->offer.device;address=v->offer.address;file=v->offer.file;tag^=(uint64_t)v->offer.serial<<3;}
        else if(kind==HISTORY_CLOUD){snprintf(name,100,"Google Drive");host[0]=0;return 0;}
        else if(kind==HISTORY_INCOMING && lan_receive_at(ordinal-(v->offer_pending?1u:0u),&rx)){
            raw=rx.sender;address=rx.host;file=rx.name;tag^=rx.key<<3;
        }else{
            size_t i=ui_history_send_index(v,ordinal);
            if(i>=v->queue->count)goto missing;
            const SendRow *s=&v->queue->rows[i];
            if(s->local_copy){snprintf(name,100,"%s",cc_text(CC_TX_SD_CARD_1009));host[0]=0;return 0;}
            raw=s->device;address=s->host;file=s->game;
            tag^=(uint64_t)s->record_id<<3;tag^=(uint64_t)s->batch<<32;tag^=(uint64_t)s->target<<12;
        }
    }
    activity_peer_name(raw,name,100,host);
    if(*address){activity_peer_name(address,scratch,sizeof(scratch),explicit_ip);if(explicit_ip[0])memcpy(host,explicit_ip,16);}
    if(!name[0])snprintf(name,100,"%s",cc_text(CC_TX_LAN_DEVICE_0423));
    tag=activity_peer_hash(activity_peer_hash(activity_peer_hash(tag,raw),host),file);
    return host[0]?(tag?tag:1):0;
missing:
    snprintf(name,100,"%s",cc_text(CC_TX_UNKNOWN_SOURCE_0731));host[0]=0;return 0;
}
/* Filters use logical display ordinals only. All operations resolve back to
   the immutable queue snapshot/receipt, not the filtered list index. */
enum { ACT_ALL,ACT_ACTIVE,ACT_WAITING,ACT_PAUSED,ACT_DONE,ACT_ISSUE,ACT_STATES };
static CcTextId activity_state_title(unsigned state)
{
    const CcTextId names[]={CC_TX_ACTIVITY_ALL_STATES,CC_TX_ACTIVITY_FILTER_ACTIVE,CC_TX_ACTIVITY_FILTER_WAITING,
        CC_TX_ACTIVITY_FILTER_PAUSED,CC_TX_ACTIVITY_FILTER_DONE,CC_TX_ACTIVITY_FILTER_ERROR};
    return names[state%ACT_STATES];
}
static unsigned activity_row_state(const UiView *view,size_t raw)
{
    if(view->activity_tab==HISTORY_RECEIVED)return ACT_DONE;
    int kind=ui_history_pending_kind(view,raw);
    if(kind==HISTORY_OFFER)return ACT_WAITING;
    if(kind==HISTORY_INCOMING||kind==HISTORY_CLOUD)
        return ui_history_paused(view,raw)?ACT_PAUSED:ACT_ACTIVE;
    const size_t index=ui_history_send_index(view,raw);
    if(index>=view->queue->count)return ACT_ALL;
    const SendRow *row=&view->queue->rows[index];
    switch(row->state){
        case QUEUED:return row->paused||row->pause_requested?ACT_PAUSED:ACT_WAITING;
        case PACKING:case UPLOADING:case RECONNECTING:return row->paused||row->pause_requested?ACT_PAUSED:ACT_ACTIVE;
        case OFFERED:return row->receiver_failed?ACT_ISSUE:ACT_WAITING;
        case SENT:return ACT_DONE;
        default:return ACT_ISSUE;
    }
}
static bool activity_match(const UiView *view,size_t raw)
{
    if(view->activity_state_filter&&view->activity_state_filter!=activity_row_state(view,raw))return false;
    if(view->activity_device_filter[0]){
        char name[100],ip[16];history_peer(view,raw,name,ip);
        if(strcmp(name,view->activity_device_filter))return false;
    }
    return true;
}
bool ui_activity_filters_available(const UiView *view)
{
    /* Filtered zero is NOT the same as an empty underlying tab. */
    return ui_history_count(view)>0;
}
size_t ui_activity_count(const UiView *view)
{
    size_t count=ui_history_count(view);
    if(!view->activity_state_filter&&!view->activity_device_filter[0])return count;
    size_t filtered=0;for(size_t raw=0;raw<count;++raw)filtered+=activity_match(view,raw);
    return filtered;
}
size_t ui_activity_ordinal(const UiView *view,size_t filtered)
{
    const size_t count=ui_history_count(view);
    if(!view->activity_state_filter&&!view->activity_device_filter[0])return filtered<count?filtered:count;
    for(size_t raw=0;raw<count;++raw)if(activity_match(view,raw)){
        if(!filtered)return raw;--filtered;
    }
    return count;
}
void ui_activity_cycle_filter(UiView *view,bool state)
{
    if(!ui_activity_filters_available(view))return;
    if(state)view->activity_state_filter=(view->activity_state_filter+1)%ACT_STATES;
    else {
        char next[100]="";const size_t count=ui_history_count(view);
        for(size_t raw=0;raw<count;++raw){char name[100],ip[16];history_peer(view,raw,name,ip);
            if(strcmp(name,view->activity_device_filter)>0&&(!next[0]||strcmp(name,next)<0))
                snprintf(next,sizeof(next),"%s",name);
        }
        snprintf(view->activity_device_filter,sizeof(view->activity_device_filter),"%s",next);
    }
    view->activity_cursor=0;
}
bool ui_activity_continue_available(const UiView *view,size_t raw)
{
    if(raw>=ui_history_count(view)||view->activity_tab==HISTORY_RECEIVED)return false;
    const size_t i=ui_history_send_index(view,raw);
    return i<view->queue->count&&view->queue->rows[i].can_continue;
}
static bool history_ip_visible(const UiView *v,uint64_t key){
    if(!key || v->lan_private_ips)return false;
    for(unsigned i=0;i<12;++i)if(v->activity_ips[i]==key)return true;
    return false;
}
bool ui_history_toggle_ip(UiView *v,size_t ordinal){
    char name[100],host[16];uint64_t key=history_peer(v,ordinal,name,host);
    if(!key || v->lan_private_ips)return false;
    for(unsigned i=0;i<12;++i)if(v->activity_ips[i]==key){v->activity_ips[i]=0;return true;}
    v->activity_ips[(v->activity_ip_slot++)%12]=key;return true;
}
bool ui_activity_focus_available(const UiView *view,int focus)
{
    if(focus==0||focus==1)return ui_activity_filters_available(view);
    if(focus==2)return true; /* Archive never depends on current rows. */
    if(!ui_activity_count(view))return false;
    const size_t raw=ui_activity_ordinal(view,view->activity_cursor);
    if(focus==3)return view->activity_tab==HISTORY_SENT?ui_activity_continue_available(view,raw):
        ui_history_control_available(view,raw,ui_history_paused(view,raw)?TRANSFER_RESUME:TRANSFER_PAUSE);
    if(focus==4)return ui_history_control_available(view,raw,TRANSFER_PRIORITIZE);
    if(focus==5)return ui_history_control_available(view,raw,TRANSFER_CANCEL);
    return false;
}
int ui_activity_focus_hit(const UiView *view,int focus)
{
    if(!ui_activity_focus_available(view,focus))return UI_NONE;
    if(focus==2)return UI_HISTORY_ARCHIVE;
    if(focus==3)return view->activity_tab==HISTORY_SENT?UI_HISTORY_CONTINUE:UI_HISTORY_PAUSE;
    if(focus==4)return UI_HISTORY_PRIORITY;
    if(focus==5)return UI_HISTORY_CANCEL;
    return focus==1?UI_HISTORY_FILTER_STATE:UI_HISTORY_FILTER_DEVICE;
}
static void history_elapsed(char out[32],uint64_t elapsed_ms)
{
    if(!elapsed_ms){snprintf(out,32,cc_text(CC_TX_NO_RECORDED_TIME_0976));return;}
    if(elapsed_ms<1000){snprintf(out,32,"%u ms",(unsigned)elapsed_ms);return;}
    const uint64_t seconds=elapsed_ms/1000;
    snprintf(out,32,"%llu:%02u",(unsigned long long)(seconds/60),(unsigned)(seconds%60));
}
static void draw_activity(const UiView *view)
{
    if(view->movement_open){draw_movements(view);return;}
    draw_proto_shell(view,6);
    draw_notch(view);
    const char *tabs[]={cc_text(CC_TX_RECEIVED_0850),cc_text(CC_TX_SENT_0412),cc_text(CC_TX_PENDING_0757)};
    const char *blank[]={cc_text(CC_TX_NOTHING_RECEIVED_YET_0199),cc_text(CC_TX_NO_FINISHED_SENDS_YET_1030),cc_text(CC_TX_NO_PENDING_TRANSFERS_0639)};
    const char *hint[]={cc_text(CC_TX_ACCEPT_A_REQUEST_TO_VIEW_THE_FILE_HERE_0128),
        cc_text(CC_TX_COMPLETED_SENDS_APPEAR_HERE_0581),
        cc_text(CC_TX_REQUESTS_ACTIVE_UPLOADS_AND_DOWNLOADS_0563)};
    unsigned tab=view->activity_tab%HISTORY_TAB_COUNT;
    label(pane_x(compact_drawer,170),82,570,1,muted,cc_text(CC_TX_HISTORY_TRANSFERS_0490));
    label(pane_x(compact_drawer,169),101,272,3,ink,cc_text(CC_TX_ACTIVITY_0139));
    Rect filter_cards[]={history_device_filter,history_state_filter};
    const char *filter_names[]={view->activity_device_filter[0]?view->activity_device_filter:cc_text(CC_TX_ACTIVITY_ALL_DEVICES),cc_text(activity_state_title(view->activity_state_filter))};
    const bool filters_enabled=ui_activity_filters_available(view);
    for(unsigned f=0;f<2;++f){Rect r=filter_cards[f];bool focus=filters_enabled&&view->activity_filter_focus==(int)f;
        card(r,focus?accent:border,filters_enabled?(focus?beige:cream):background);
        fit_label(r.x+8,r.y+12,r.w-29,1,filters_enabled?ink:muted,filter_names[f]);
        if(filters_enabled)fit_label(r.x+r.w-18,r.y+12,16,1,accent,">");
    }

    shortcut_id(history_l,CC_TX_L_1250);shortcut_id(history_r,CC_TX_R_1251);
    for(unsigned i=0;i<HISTORY_TAB_COUNT;++i) {
        Rect r=history_tab_rect(i);
        const bool active=i==tab;
        card(r,active?accent:border,active?beige:cream);
        const bool loading=i==HISTORY_RECEIVED && (drive_view()->page!=DRIVE_RECEIVED || drive_view()->busy);
        const size_t n=history_tab_count(view,i);
        const int bw=loading?0:n>99?39:n>9?33:27;
        int titlew=0,titleh=0;if(!body_font||TTF_SizeUTF8(body_font,tabs[i],&titlew,&titleh)!=0){titlew=(int)strlen(tabs[i])*6;titleh=7;}
        int gap=bw?8:0,available=r.w-16-bw-gap;if(titlew>available)titlew=available;
        int group_x=r.x+(r.w-titlew-gap-bw)/2;
        cloud_top_label(group_x,r.y+(r.h-cloud_font_height(1))/2,titlew+2,1,active?accent:ink,tabs[i]);
        if(bw)notch_count_pill((Rect){group_x+titlew+gap,r.y+(r.h-22)/2,bw,22},(unsigned)n,active?cream:beige);
    }
    size_t count=ui_activity_count(view),selected=view->activity_cursor;
    if(count && selected>=count)selected=count-1;
    size_t first=sc_open(SC_HISTORY,(Rect){compact_drawer?48:168,177,compact_drawer?792:672,254},HISTORY_PITCH,1,HISTORY_VISIBLE,0,count,history_first(selected));
    const DriveView *drive=drive_view();
    for(size_t i=0;i<(size_t)(HISTORY_VISIBLE+sc_extra) && first+i<count;++i){
        size_t ordinal=ui_activity_ordinal(view,first+i);Rect box=sc_box(history_card_rect((unsigned)i));
        const bool focused=first+i==selected&&view->activity_filter_focus<0;
        const bool failed=activity_row_state(view,ordinal)==ACT_ISSUE;
        const uint32_t fill=failed?error_surface(focused?beige:cream,focused):focused?beige:cream;
        semantic_status_card(box,failed,focused,focused?beige:cream);
        char route[160],device[100],host[16],elapsed[32],detail[150],live_name[160],size[32],status[80]="",when[32]="";
        const uint64_t key=history_peer(view,ordinal,device,host);
        const char *file="",*scope="";int64_t date=0;uint64_t ms=0,bytes=0;
        unsigned pct=0;bool progress=false,sd_backup=false,sd_active=false;uint32_t tone=failed?theme_error():accent;Icon glyph=ICON_TRAY;
        const int kind=ui_history_pending_kind(view,ordinal);
        if(tab==HISTORY_RECEIVED){
            ordinal=drive_activity_session_index(ordinal);if(ordinal>=drive->count)continue;
            ActivityReceipt receipt={0};drive_activity_receipt(ordinal,&receipt);
            file=drive->files[ordinal];scope=drive->kinds[ordinal]==DRIVE_ZIP?cc_text(CC_TX_ZIP_BACKUP_0897):media_mime(file);
            snprintf(route,sizeof(route),"%s > Wii U",device);date=receipt.date;ms=receipt.elapsed_ms;
            snprintf(status,sizeof(status),"%s",cc_text(CC_TX_RECEIVED_0849));tone=green;
        }else if(kind==HISTORY_OFFER){
            file=view->offer.file;bytes=view->offer.bytes;scope=view->offer.save?cc_text(CC_TX_BACKUP_0896):media_mime(file);
            snprintf(route,sizeof(route),"%s > Wii U",device);snprintf(status,sizeof(status),"%s",cc_text(CC_TX_A_REVIEW_0098));
        }else if(kind==HISTORY_INCOMING || kind==HISTORY_CLOUD){
            bool cloud=kind==HISTORY_CLOUD,down=!cloud||drive->downloading;
            LanReceiveInfo receive={0};bool known=!cloud&&lan_receive_at(ordinal-(view->offer_pending?1u:0u),&receive);
            /* copy stack-backed received metadata before leaving this block */
            snprintf(live_name,sizeof(live_name),"%s",cloud?(drive->item_name[0]?drive->item_name:drive->transfer_label):known?receive.name:lan_incoming_name());
            file=live_name;scope=media_mime(file);glyph=cloud?ICON_CLOUD:ICON_TRAY;
            if(cloud)snprintf(route,sizeof(route),"%s",down?"Google Drive > Wii U":"Wii U > Google Drive");
            else snprintf(route,sizeof(route),"%s > Wii U",device);
            ms=cloud?drive->transfer_elapsed_ms:receive.elapsed_ms;bytes=cloud?drive->transfer_bytes:receive.bytes;
            progress=true;pct=cloud?drive->percent:receive.progress;
            snprintf(status,sizeof(status),"%s %u%%",ui_history_paused(view,ordinal)?cc_text(CC_TX_PAUSED_0408):down?cc_text(CC_TX_RECEIVING_0853):cc_text(CC_TX_UPLOADING_0999),pct);
        }else{
            const size_t index=ui_history_send_index(view,ordinal);if(index>=view->queue->count)continue;
            const SendRow *row=&view->queue->rows[index];file=row->game;scope=row->scope;
            sd_backup=row->local_copy;sd_active=sd_backup_active(row);glyph=ICON_SEND;
            bytes=row->bytes;ms=row->elapsed_ms;date=row->completed_at;snprintf(route,sizeof(route),"Wii U > %s",device);
            progress=row->state==UPLOADING||row->state==RECONNECTING||(row->progress&&row->state==QUEUED);
            if(row->can_continue&&row->bytes){pct=(unsigned)((100.0*row->confirmed_bytes)/row->bytes);progress=true;}
            else pct=row->progress;const char *state=ui_history_paused(view,ordinal)?cc_text(CC_TX_PAUSED_0408):send_row_state(row);
            if(progress)snprintf(status,sizeof(status),"%s %u%%",state,pct);else snprintf(status,sizeof(status),"%s",state);
            if(row->state==SENT)tone=green;
        }
        if(date>0){/* The stored send scope also serves the legacy queue and includes the date. */
            time_t t=(time_t)date;struct tm local;if(localtime_r(&t,&local))strftime(when,sizeof(when),"%d/%m %H:%M:%S",&local);
            if(tab==HISTORY_SENT){const char *sep=strstr(scope," · ");if(sep){snprintf(live_name,sizeof(live_name),"%.*s",(int)(sep-scope),scope);scope=live_name;}}
        }
        if(bytes)file_browser_size(size,sizeof(size),bytes);else snprintf(size,sizeof(size),"%s",tab==HISTORY_RECEIVED && drive->sizes[ordinal][0]?drive->sizes[ordinal]:cc_text(CC_TX_NO_RECORDED_SIZE_0975));
        history_elapsed(elapsed,ms);
        if(sd_backup)sd_backup_cue((Rect){box.x+8,box.y+8,38,41},sd_active,accent);
        else if(kind==HISTORY_CLOUD)cloud_cue((Rect){box.x+8,box.y+8,38,41},drive->downloading,!drive->transfer_paused,accent);
        else action_icon(box.x+13,box.y+13,3,glyph,accent);
        fit_label(box.x+58,box.y+8,box.w-233,2,ink,file);
        fit_label(box.x+58,box.y+33,when[0]?box.w-505:box.w-235,1,muted,route);
        snprintf(detail,sizeof(detail),"%s · %s%s%s",scope,size,when[0]?" · ":"",when);
        fit_label(box.x+58,box.y+56,216,1,muted,size);
        if(when[0])fit_label(box.x+box.w-441,box.y+33,267,1,muted,when);
        if(ms)snprintf(detail,sizeof(detail),"%s: %s",cc_text(CC_TX_DURATION_0342),elapsed);
        else snprintf(detail,sizeof(detail),"%s",elapsed);
        fit_label(box.x+231,box.y+56,160,1,ink,detail);
        fit_label(box.x+393,box.y+56,111,1,muted,scope);
        fit_label(box.x+box.w-162,box.y+10,151,1,tone,status);
        if(progress)progress_bar((Rect){box.x+box.w-162,box.y+26,150,4},pct,accent);
        if(key&&!view->lan_private_ips){
            bool shown=history_ip_visible(view,key);Rect eye=history_ip_rect(box);card(eye,border,shown?beige:cream);
            action_icon(eye.x+7,eye.y+8,2,shown?ICON_EYE_OFF:ICON_EYE,accent);
            fit_label(eye.x+30,eye.y+10,eye.w-34,1,ink,shown?host:cc_text(CC_TX_SHOW_IP_1046));
        }
    }
    sc_close();
    LanRecentEntry recent[LAN_RECENT_MAX];
    size_t peer_rows=0;
    const char *peer_label=NULL;
    if(view->peer&&!view->peer->client_only){
        peer_rows=lan_peer_recent(view->peer,recent);peer_label=view->peer->name;
    }
    if(!peer_rows)for(size_t i=0;i<view->connection_count&&!peer_rows;++i){
        const LanServer *remote=&view->connections[i].device;
        if(remote->client_only)continue;
        peer_rows=lan_peer_recent(remote,recent);peer_label=remote->name;
    }
    size_t remote_shown=0;
    const bool filtered=view->activity_state_filter||view->activity_device_filter[0];
    if(!filtered&&!count&&tab==HISTORY_PENDING&&peer_rows){
        for(size_t i=0;i<peer_rows&&remote_shown<3;++i) {
            if(strcmp(recent[i].state,"partial"))continue;
            Rect box=history_card_rect((unsigned)remote_shown++);
            card(box,border,cream);
            action_icon(box.x+12,box.y+11,3,ICON_SEND,accent);
            fit_label(box.x+51,box.y+5,box.w-244,2,ink,recent[i].name);
            char route[120];snprintf(route,sizeof(route),cc_text(CC_TX_S_REMOTE_LOG_0014),peer_label&&*peer_label?peer_label:cc_text(CC_TX_LAN_DEVICE_0423));
            fit_label(box.x+51,box.y+27,box.w-68,1,muted,route);
            if(recent[i].total){char status[64];snprintf(status,sizeof(status),cc_text(CC_TX_WAITING_U_0407),(unsigned)((double)recent[i].bytes*100.0/recent[i].total));
                fit_label(box.x+box.w-197,box.y+5,182,1,muted,status);}
        }
    }
    if(!count&&!remote_shown)empty_panel(history_control((Rect){168,182,671,194}),MASK(pattern_saves),MASK(empty_queue),
        tab==HISTORY_RECEIVED&&drive->busy?cc_text(CC_TX_LOADING_RECEIVED_FILES_0272):filtered?cc_text(CC_TX_ACTIVITY_FILTER_EMPTY):blank[tab],
        filtered?cc_text(CC_TX_ACTIVITY_FILTER_HELP):hint[tab]);
    if(peer_rows){ char remote[72];snprintf(remote,sizeof(remote),cc_text(CC_TX_LAN_RECORDS_U_0868),(unsigned)peer_rows);
        fit_label(pane_x(compact_drawer,440),82,400,1,muted,remote); }
    shortcut_id(history_back,CC_TX_B_BACK_0208);
    shortcut_state_id(history_archive,view->wiimote_control?CC_TX_ACT_REMOTE_ARCHIVE:CC_TX_ACT_ARCHIVE,view->activity_filter_focus==2);
    selected=ui_activity_ordinal(view,selected);
    if(tab==HISTORY_SENT&&count&&ui_activity_continue_available(view,selected))
        shortcut_state_id(history_pause,CC_TX_ACTIVITY_CONTINUE,view->activity_filter_focus==3);
    if(tab==HISTORY_PENDING&&count) {
        const bool paused=ui_history_paused(view,selected);
        if(ui_history_control_available(view,selected,paused?TRANSFER_RESUME:TRANSFER_PAUSE))
            shortcut_state_id(history_pause,paused?(ui_activity_continue_available(view,selected)?CC_TX_ACTIVITY_CONTINUE:CC_TX_X_RESUME_1123):CC_TX_X_PAUSE_1120,view->activity_filter_focus==3);
        if(ui_history_control_available(view,selected,TRANSFER_PRIORITIZE))
            shortcut_state_id(history_priority,view->wiimote_control?CC_TX_ACTIVITY_PRIORITY:CC_TX_Y_PRIORITIZE_1147,view->activity_filter_focus==4);
        if(ui_history_control_available(view,selected,TRANSFER_CANCEL))
            shortcut_state_id(history_cancel,CC_TX_ZR_CANCEL_1157,view->activity_filter_focus==5);
    }
}

static unsigned rest_mask_pixels(uint32_t *pixels,bool eye,unsigned value,uint32_t a,uint32_t b,uint32_t c)
{
    if(eye) {
        unsigned n=(value*(EYE_MASK_FRAMES-1)+127)/255;
        for(unsigned i=0;i<EYE_MASK_W*EYE_MASK_H;++i)
            pixels[i]=(a&0xffffff00u)|rest_eye_mask[n][i];
        return EYE_MASK_W;
    }
    const unsigned height=CUP_MASK_H;
    for(unsigned y=0;y<height;++y) {
        const unsigned fill=rest_cup_liquid_alpha(y,value);
        for(unsigned x=0;x<CUP_MASK_W;++x) {
            const unsigned shine=x>=10 && x<=14 && y<27 ? (x==12?54:27):6;
            const uint32_t glaze=icon_mix(b,0xffffffffu,shine);
            uint32_t coffee=icon_mix(c,a,(y>18?(y-18)*5:0));
            if(fill && fill<255)coffee=icon_mix(coffee,0xffe7beff,65);
            const uint32_t drink=icon_mix(glaze,coffee,fill);
            const unsigned i=y*CUP_MASK_W+x, edge=y<10?0:rest_cup_outline[i], inside=rest_cup_inside[i];
            const unsigned coverage=edge+inside;
            const uint32_t rim_color=y<9?icon_mix(a,c,114):
                y>32?icon_mix(a,c,63):icon_mix(a,b,y<13?48:11);
            const uint32_t color=coverage?icon_mix(rim_color,drink,inside*255/coverage):0;
            pixels[i]=(color&0xffffff00u)|(coverage>255?255:coverage);
        }
    }
    return CUP_MASK_W;
}

static void rest_glyph_draw(SDL_Renderer *out,bool eye,int x,int y,unsigned value,uint32_t a,uint32_t b,uint32_t c)
{
    uint32_t pixels[CUP_MASK_W*CUP_MASK_H];
    const unsigned w=eye?EYE_MASK_W:CUP_MASK_W,h=eye?EYE_MASK_H:CUP_MASK_H;
    const unsigned shown_w=eye?w:REST_CUP_SHOWN_W,shown_h=eye?h:REST_CUP_SHOWN_H;
    if(out) {
        RestGlyph *entry=&rest_glyphs[out==pad_renderer][eye];
        if(!entry->texture) {
            entry->texture=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,w,h);
            entry->key=UINT_MAX;
            if(!entry->texture)return;
            SDL_SetTextureBlendMode(entry->texture,SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(entry->texture,SDL_ScaleModeLinear);
        }
        if(entry->key!=value || entry->a!=a || entry->b!=b || entry->c!=c) {
            rest_mask_pixels(pixels,eye,value,a,b,c);
            if(SDL_UpdateTexture(entry->texture,NULL,pixels,(int)w*4)==0) {
                entry->key=value;entry->a=a;entry->b=b;entry->c=c;
            }
        }
        SDL_Rect box={x,y,(int)shown_w,(int)shown_h};
        SDL_RenderCopy(out,entry->texture,NULL,&box);
        return;
    }
    rest_mask_pixels(pixels,eye,value,a,b,c);
    for(unsigned dy=0;dy<shown_h;++dy)for(unsigned dx=0;dx<shown_w;++dx) {
        const unsigned row=(2*dy+1)*h/(2*shown_h), col=(2*dx+1)*w/(2*shown_w);
        const uint32_t pixel=pixels[row*w+col];const unsigned alpha=pixel&255;
        if(!alpha)continue;
        const int xx=x+(int)dx,yy=y+(int)dy;
        if(capture) {
            if(alpha>=128)horizontal(xx,yy,1,pixel|255u);
        } else if(xx>=0&&xx<WIDTH&&yy>=0&&yy<HEIGHT) {
            uint32_t *dst=canvas+yy*WIDTH+xx;
            *dst=alpha==255?pixel:over_text(*dst,pixel|255u,alpha);
        }
    }
}

/* Preserve the Welcome cup's full original silhouette at logical HUD
 * scale. Paint only the branded cup pixels, not its pale cloud backing. */
static Rect rest_brand_body(Rect r)
{
    return (Rect){r.x+(r.w-REST_CUP_SHOWN_W)/2,r.y+9,REST_CUP_SHOWN_W,22};
}
static void brand_cup_pixels(uint32_t *pixels,unsigned progress,uint32_t base,uint32_t liquid)
{
    for(unsigned y=0;y<BRAND_CUP_H;++y){
        const uint32_t color=icon_mix(base,liquid,brand_cup_fill(y,progress));
        for(unsigned x=0;x<BRAND_CUP_W;++x)
            pixels[y*BRAND_CUP_W+x]=(color&0xffffff00u)|brand_cup_alpha(rest_art,x,y);
    }
}
/* Box sampling retains thin original strokes/bean cutout in the software
 * fallback instead of dropping them at a nearest-neighbor downsample. */
static void brand_cup_cpu(const uint32_t *pixels,Rect dest)
{
    for(int y=0;y<dest.h;++y)for(int x=0;x<dest.w;++x){
        unsigned ar=0,ag=0,ab=0,alpha=0,n=0;
        for(unsigned sy=(unsigned)y*BRAND_CUP_H/dest.h;sy<(unsigned)(y+1)*BRAND_CUP_H/dest.h;++sy)
            for(unsigned sx=(unsigned)x*BRAND_CUP_W/dest.w;sx<(unsigned)(x+1)*BRAND_CUP_W/dest.w;++sx){
                const uint32_t v=pixels[sy*BRAND_CUP_W+sx];const unsigned a=v&255u;
                alpha+=a;ar+=(v>>24)*a;ag+=((v>>16)&255u)*a;ab+=((v>>8)&255u)*a;++n;
            }
        if(!alpha||!n)continue;
        const int xx=dest.x+x,yy=dest.y+y;
        if(xx<0||xx>=WIDTH||yy<0||yy>=HEIGHT)continue;
        const uint32_t c=(ar/alpha)<<24|(ag/alpha)<<16|(ab/alpha)<<8|255u;
        if(capture){if(alpha/n>=128)horizontal(xx,yy,1,c);}
        else canvas[yy*WIDTH+xx]=over_text(canvas[yy*WIDTH+xx],c,alpha/n);
    }
}
static bool rest_brand_cup_draw(SDL_Renderer *out,Rect r,unsigned progress,uint32_t base,uint32_t liquid)
{
    if(!rest_art)return false;
    const Rect dest=rest_brand_body(r);
    uint32_t pixels[BRAND_CUP_W*BRAND_CUP_H];
    if(!out){brand_cup_pixels(pixels,progress,base,liquid);brand_cup_cpu(pixels,dest);return true;}
    RestGlyph *entry=&rest_brand_cups[out==pad_renderer];
    if(!entry->texture){
        entry->texture=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,
            BRAND_CUP_W,BRAND_CUP_H);entry->key=UINT_MAX;
        if(!entry->texture)return false;
        SDL_SetTextureBlendMode(entry->texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(entry->texture,SDL_ScaleModeLinear);
    }
    if(entry->key!=progress||entry->a!=base||entry->b!=liquid){
        brand_cup_pixels(pixels,progress,base,liquid);
        if(SDL_UpdateTexture(entry->texture,NULL,pixels,BRAND_CUP_W*4)!=0)return false;
        entry->key=progress;entry->a=base;entry->b=liquid;
    }
    SDL_Rect target={dest.x,dest.y,dest.w,dest.h};
    return SDL_RenderCopy(out,entry->texture,NULL,&target)==0;
}
static void rest_cup_draw(SDL_Renderer *out,Rect r,unsigned progress,bool returning)
{
    uint32_t line=returning?0xfff4e6ff:ink;
    uint32_t hollow=returning?icon_mix(0x161319ff,accent,70):cream;
    uint32_t liquid=returning?icon_mix(accent,0xffdfb1ff,80):icon_mix(cream,accent,201);
    const unsigned amount=returning?100-progress:progress;
    if(!rest_brand_cup_draw(out,r,amount,icon_mix(line,accent,48),liquid))
        rest_glyph_draw(out,false,r.x+(r.w-REST_CUP_SHOWN_W)/2,r.y+1,amount,line,hollow,liquid);
}

/* One HUD serves the TV, GamePad and software renderer; no page paints a second cup. */
static void hud_pixel(int x,int y,uint32_t color,unsigned alpha)
{
    if(x<0 || x>=WIDTH || y<0 || y>=HEIGHT||!sc_point(x,y)||!alpha)return;
    if(capture){if(alpha>=96)horizontal(x,y,1,color);}
    else canvas[y*WIDTH+x]=alpha>=255?color:over_text(canvas[y*WIDTH+x],color,alpha);
}

static void hud_line(SDL_Renderer *out,int x,int y,int ex,int ey,uint32_t color,unsigned alpha)
{
    if(out) {
        SDL_SetRenderDrawColor(out,color>>24,color>>16,color>>8,(Uint8)alpha);
        SDL_RenderDrawLine(out,x,y,ex,ey);
        return;
    }
    int dx=abs(ex-x),dy=-abs(ey-y),sx=x<ex?1:-1,sy=y<ey?1:-1,err=dx+dy;
    for(;;){
        hud_pixel(x,y,color,alpha);
        if(x==ex&&y==ey)break;
        int e=err*2;
        if(e>=dy){err+=dy;x+=sx;}
        if(e<=dx){err+=dx;y+=sy;}
    }
}

#include "smooth_ring.h"
static void hud_ring_fraction(SDL_Renderer *out,int x,int y,int radius,unsigned fraction,uint32_t color,unsigned alpha)
{
    if(fraction>CC_RING_UNITS)fraction=CC_RING_UNITS;
    if(!fraction || !alpha || radius<=0)return;
    if(out){
        static bool failed[2],ready;
        static float cos72[73],sin72[73];
        unsigned slot=out==pad_renderer?1:0;
        if(!failed[slot]){
            if(!ready){for(unsigned i=0;i<=72;++i){
                const float angle=(float)i*6.283185307f/72.f;
                sin72[i]=sinf(angle);cos72[i]=-cosf(angle);
            }ready=true;}
            const unsigned count=cc_ring_vertices(fraction);
            SDL_Vertex vertices[73*4];int indices[72*18];int k=0;
            const float edge[]={-1.40f,-0.40f,0.40f,1.40f};
            const SDL_Color c={(Uint8)(color>>24),(Uint8)(color>>16),(Uint8)(color>>8),(Uint8)alpha};
            for(unsigned i=0;i<=count;++i)for(int j=0;j<4;++j){
                const float r=radius+edge[j];SDL_Color col=c;
                if(j==0 || j==3)col.a=0;
                float sx=sin72[i],sy=cos72[i];
                if(i==count&&fraction*CC_RING_STEPS%CC_RING_UNITS){
                    const float angle=(float)fraction*6.283185307f/CC_RING_UNITS;
                    sx=sinf(angle);sy=-cosf(angle);
                }
                vertices[i*4+(unsigned)j]=(SDL_Vertex){{x+sx*r,y+sy*r},col,{0,0}};
                if(i && j){
                    const int a=(int)((i-1)*4)+(j-1),b=a+4;
                    indices[k++]=a;indices[k++]=b;indices[k++]=b+1;
                    indices[k++]=a;indices[k++]=b+1;indices[k++]=a+1;
                }
            }
            if(SDL_RenderGeometry(out,NULL,vertices,(int)(count+1)*4,indices,k)==0)return;
            failed[slot]=true;
        }
    }
    if(out){
        /* Some old renderers do not implement untextured geometry. Quantize
           fringe alpha into four point batches instead of one draw per pixel. */
        SDL_Point points[1024];const unsigned levels=4;
        for(unsigned level=1;level<=levels;++level){
            int n=0;
            for(int dy=-radius-2;dy<=radius+2;++dy)for(int dx=-radius-2;dx<=radius+2;++dx){
                unsigned cover=cc_ring_coverage_fraction(dx,dy,radius,fraction);
                if(cover && (cover+63)/64==level && n<1024)
                    points[n++]=(SDL_Point){x+dx,y+dy};
            }
            if(n){SDL_SetRenderDrawColor(out,color>>24,color>>16,color>>8,(Uint8)(alpha*level/levels));
                SDL_RenderDrawPoints(out,points,n);}
        }
        return;
    }
    /* CPU/fallback keeps both antialiased edges and avoids polygon staircases. */
    for(int dy=-radius-2;dy<=radius+2;++dy)for(int dx=-radius-2;dx<=radius+2;++dx){
        unsigned cover=cc_ring_coverage_fraction(dx,dy,radius,fraction);
        if(cover)hud_line(out,x+dx,y+dy,x+dx,y+dy,color,alpha*cover/255);
    }
}
static void hud_ring(SDL_Renderer *out,int x,int y,int radius,unsigned segments,uint32_t color,unsigned alpha){
    if(segments>24)segments=24;
    hud_ring_fraction(out,x,y,radius,segments*100,color,alpha);
}
static void hud_soft_point(SDL_Renderer *out,int x,int y,uint32_t color,unsigned alpha,int radius)
{
    /* A rounded cap with a feathered edge, bounded to the stylus hot spot. */
    for(int row=-radius;row<=radius;++row){
        int span=radius;
        while(span && span*span+row*row>radius*radius)--span;
        hud_line(out,x-span-1,y+row,x-span-1,y+row,color,alpha/3);
        hud_line(out,x-span,y+row,x+span,y+row,color,alpha);
        hud_line(out,x+span+1,y+row,x+span+1,y+row,color,alpha/3);
    }
}

/* Three reusable masks per output keep a rounded trail and soft spotlight
 * to bounded texture copies; source pixels do not need rebuilding by theme. */
static SDL_Texture *hud_fx_mask(SDL_Renderer *out,unsigned kind)
{
    if(!out || kind>=3)return NULL;
    const unsigned slot=out==pad_renderer?1:0;
    SDL_Texture **cache=&pointer_fx_texture[slot][kind];
    if(*cache)return *cache;
    enum { SIDE=32 };
    uint32_t pixels[SIDE*SIDE];
    for(unsigned y=0;y<SIDE;++y)for(unsigned x=0;x<SIDE;++x) {
        const int dx=(int)x*2-(SIDE-1),dy=(int)y*2-(SIDE-1);
        const unsigned d2=kind==2?dy*dy:dx*dx+dy*dy;
        unsigned alpha=0;
        if(kind==0){
            if(d2<31*31){const unsigned remain=31*31-d2;alpha=remain*remain*255u/(31*31*31*31);}
        } else if(d2<=25*25)alpha=255;
        else if(d2<31*31)alpha=(31*31-d2)*255/(31*31-25*25);
        pixels[y*SIDE+x]=0xffffff00u|alpha;
    }
    SDL_Texture *tex=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STATIC,SIDE,SIDE);
    if(!tex)return NULL;
    if(SDL_UpdateTexture(tex,NULL,pixels,SIDE*4)!=0){SDL_DestroyTexture(tex);return NULL;}
    SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(tex,SDL_ScaleModeLinear);
    *cache=tex;return tex;
}
static void hud_fx_color(SDL_Texture *tex,uint32_t color,unsigned alpha)
{
    SDL_SetTextureColorMod(tex,color>>24,color>>16,color>>8);
    SDL_SetTextureAlphaMod(tex,(Uint8)(alpha>255?255:alpha));
}
static unsigned hud_round_stroke(SDL_Renderer *out,int ax,int ay,int bx,int by,uint32_t color,unsigned a,int radius)
{
    if(!a || radius<1)return 0;
    if(radius>8)radius=8;
    SDL_Texture *strip=hud_fx_mask(out,2),*cap=hud_fx_mask(out,1);
    if(strip && cap){
        const int dx=bx-ax,dy=by-ay;
        const int length=(int)(sqrt((double)dx*dx+(double)dy*dy)+0.5);
        hud_fx_color(strip,color,a);hud_fx_color(cap,color,a);
        if(length>0){
            SDL_Rect target={(ax+bx-length)/2,(ay+by)/2-radius,length,radius*2};
            if(SDL_RenderCopyEx(out,strip,NULL,&target,atan2((double)dy,(double)dx)*57.2957795130823,
                                NULL,SDL_FLIP_NONE)==0) {
                SDL_Rect begin={ax-radius,ay-radius,2*radius,2*radius};
                SDL_Rect end={bx-radius,by-radius,2*radius,2*radius};
                SDL_RenderCopy(out,cap,NULL,&begin);SDL_RenderCopy(out,cap,NULL,&end);return 3;
            }
        } else {
            SDL_Rect target={ax-radius,ay-radius,2*radius,2*radius};
            SDL_RenderCopy(out,cap,NULL,&target);return 1;
        }
    }
    /* Screens without the rotated texture path keep the same joined shape. */
    const bool across=abs(bx-ax)>=abs(by-ay);
    const int dx=across?0:1,dy=across?1:0;
    for(int k=-radius+1;k<radius;++k)
        hud_line(out,ax+k*dx,ay+k*dy,bx+k*dx,by+k*dy,color,a);
    hud_line(out,ax-radius*dx,ay-radius*dy,bx-radius*dx,by-radius*dy,color,a/2);
    hud_line(out,ax+radius*dx,ay+radius*dy,bx+radius*dx,by+radius*dy,color,a/2);
    hud_soft_point(out,ax,ay,color,a,radius-1);hud_soft_point(out,bx,by,color,a,radius-1);
    return 1;
}
static unsigned hud_spotlight(SDL_Renderer *out,int x,int y,uint32_t color,unsigned alpha,int radius)
{
    if(!alpha || radius<1)return 0;
    if(radius>36)radius=36;
    SDL_Texture *mask=hud_fx_mask(out,0);
    if(mask) {
        SDL_Rect dst={x-radius,y-radius,radius*2,radius*2};
        hud_fx_color(mask,color,alpha);SDL_RenderCopy(out,mask,NULL,&dst);return 1;
    }
    /* Rare fallback: bounded concentric soft rings, no new texture. */
    for(int r=radius;r>=2;r-=2) {
        const unsigned inner=(unsigned)(radius-r);
        hud_ring(out,x,y,r,24,color,alpha*inner/(unsigned)radius);
    }
    return 1;
}
static void draw_touch_fx(SDL_Renderer *out,const TouchFx *fx,uint64_t now)
{
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)!=0;
    if(!touch_fx_visual(fx,now,reduce))return;
    const uint32_t inked=icon_mix(ink,accent,115),glow=icon_mix(cream,accent,168);
    if(!reduce && control_prefs.touch_click && fx->has_press && !fx->dragged && now-fx->down_at<TOUCH_PULSE_MS) {
        const unsigned left=TOUCH_PULSE_MS-(unsigned)(now-fx->down_at);
        const unsigned opacity=input_effect_alpha(control_prefs.touch_click,
            left*left*175u/(TOUCH_PULSE_MS*TOUCH_PULSE_MS));
        const int radius=7+(int)(17*(TOUCH_PULSE_MS*TOUCH_PULSE_MS-left*left)/(TOUCH_PULSE_MS*TOUCH_PULSE_MS));
        hud_ring(out,fx->start_x,fx->start_y,radius-1,24,inked,opacity/2);
        hud_ring(out,fx->start_x,fx->start_y,radius,24,glow,opacity);
        if(dark_mode)hud_spotlight(out,fx->start_x,fx->start_y,icon_mix(0xffffffffu,accent,112),opacity/2,19);
    }
    if(!reduce && control_prefs.touch_trail && fx->dragged && fx->count) {
        const unsigned first=(fx->next+TOUCH_TRAIL_LIMIT-fx->count)%TOUCH_TRAIL_LIMIT;
        for(unsigned i=1;i<fx->count;++i) {
            const TouchPoint *a=&fx->trail[(first+i-1)%TOUCH_TRAIL_LIMIT],*b=&fx->trail[(first+i)%TOUCH_TRAIL_LIMIT];
            const unsigned age=(unsigned)(now-b->at);
            if(age>=TOUCH_TRAIL_MS || b->at-a->at>130 ||
               touch_fx_distance(b->x-a->x,b->y-a->y)>180)continue;
            const unsigned left=TOUCH_TRAIL_MS-age,opacity=input_effect_alpha(control_prefs.touch_trail,
                left*left*192/(TOUCH_TRAIL_MS*TOUCH_TRAIL_MS));
            hud_round_stroke(out,a->x,a->y,b->x,b->y,glow,opacity,2+(int)control_prefs.touch_trail);
        }
        const TouchPoint *tip=&fx->trail[(fx->next+TOUCH_TRAIL_LIMIT-1)%TOUCH_TRAIL_LIMIT];
        if(fx->accepted && now-tip->at<100 && touch_fx_distance(tip->x-fx->x,tip->y-fx->y)<90)
            hud_round_stroke(out,tip->x,tip->y,fx->x,fx->y,glow,
                input_effect_alpha(control_prefs.touch_trail,180),2+(int)control_prefs.touch_trail);
    }
    if(fx->accepted) {
        const uint64_t age=now-fx->down_at;
        const bool hold=!reduce && control_prefs.touch_hold && !fx->dragged && age>=80;
        const int radius=hold?4:3;
        const unsigned click_alpha=input_effect_alpha(control_prefs.touch_click,221);
        if(hold && dark_mode) {
            const unsigned grow=age>=700?700:(unsigned)age;
            hud_spotlight(out,fx->x,fx->y,icon_mix(0xffffffffu,accent,112),
                input_effect_alpha(control_prefs.touch_hold,80+grow*40/700),14+(int)(grow*14/700));
        }
        if(click_alpha&&!reduce){
            hud_ring(out,fx->x,fx->y,radius+2,24,inked,click_alpha*2/3);
            hud_soft_point(out,fx->x,fx->y,glow,click_alpha,radius);
        } else if(reduce && control_prefs.touch_click)hud_ring(out,fx->x,fx->y,5,24,inked,click_alpha);
        if(hold) {
            const unsigned steps=hold_progress_segments(age,hold_over_cup(fx->start_x,fx->start_y));
            const int r=13;
            hud_ring(out,fx->x,fx->y,r,24,inked,input_effect_alpha(control_prefs.touch_hold,112));
            hud_ring(out,fx->x,fx->y,r,steps,glow,input_effect_alpha(control_prefs.touch_hold,245));
            hud_ring(out,fx->x,fx->y,r+1,steps,glow,input_effect_alpha(control_prefs.touch_hold,145));
        }
    } else if(!reduce && control_prefs.touch_hold && fx->release_pulse && now-fx->released_at<TOUCH_RELEASE_MS) {
        const unsigned age=(unsigned)(now-fx->released_at);
        hud_ring(out,fx->x,fx->y,13+(int)(age*9/TOUCH_RELEASE_MS),24,glow,
                 input_effect_alpha(control_prefs.touch_hold,(TOUCH_RELEASE_MS-age)*133/TOUCH_RELEASE_MS));
    }
}
enum { STYLUS_BADGE_SIDE=44 };
static unsigned stylus_shape(int x,int y)
{
    const int dx=x-76,dy=y-76,q=dx*dx+dy*dy;
    if(q>71*71)return 0;
    if(q>65*65 || (q>=44*44 && q<=51*51) ||
       (abs(dx-dy)<=7 && abs(dx+dy)<=67))return 3;
    const int axis=dx-dy,cross=dx+dy;
    if(axis>=-51 && axis<=54 && abs(cross)<=11 && (axis>=-32 || abs(cross)<=(axis+51)*2/3))
        return axis>=35 && axis<=40?3:2;
    return 1;
}
static uint32_t stylus_badge_pixel(int x,int y,uint32_t fill,uint32_t fg,uint32_t mark)
{
    unsigned a=0,r=0,g=0,b=0;
    for(int j=0;j<4;++j)for(int i=0;i<4;++i) {
        const unsigned part=stylus_shape((x*4+i)*38/STYLUS_BADGE_SIDE,(y*4+j)*38/STYLUS_BADGE_SIDE);
        if(!part)continue;
        const uint32_t c=part==1?fill:part==2?fg:mark;
        ++a;r+=c>>24;g+=(c>>16)&255;b+=(c>>8)&255;
    }
    return a ? ((r/a)<<24)|((g/a)<<16)|((b/a)<<8)|(a*255/16) : 0;
}
static void draw_stylus_notice(SDL_Renderer *out)
{
    const Rect area={WIDTH-HUD_SIDE-HUD_EDGE,HUD_TOP,HUD_SIDE,HUD_SIDE};
    const uint32_t fg=ink,mark=theme_error(),fill=icon_mix(cream,mark,17);
    const unsigned slot=out && out==pad_renderer;
    if(!out) {
        for(int y=0;y<area.h;++y)for(int x=0;x<area.w;++x){
            const uint32_t pixel=stylus_badge_pixel(x,y,fill,fg,mark);
            if(pixel&255)hud_pixel(area.x+x,area.y+y,pixel|255u,pixel&255);
        }
        return;
    }
    if(stylus_notice[slot].surface && (stylus_notice[slot].fore!=fg || stylus_notice[slot].back!=fill || stylus_notice[slot].mark!=mark)) {
        SDL_DestroyTexture(stylus_notice[slot].surface);stylus_notice[slot].surface=NULL;
    }
    if(!stylus_notice[slot].surface) {
        SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,area.w,area.h,32,SDL_PIXELFORMAT_RGBA8888);
        if(!surface)return;
        for(int y=0;y<area.h;++y) {
            uint32_t *row=(uint32_t *)((uint8_t *)surface->pixels+y*surface->pitch);
            for(int x=0;x<area.w;++x)row[x]=stylus_badge_pixel(x,y,fill,fg,mark);
        }
        stylus_notice[slot].surface=SDL_CreateTextureFromSurface(out,surface);
        stylus_notice[slot].fore=fg;stylus_notice[slot].back=fill;stylus_notice[slot].mark=mark;
        SDL_FreeSurface(surface);
        if(stylus_notice[slot].surface)SDL_SetTextureBlendMode(stylus_notice[slot].surface,SDL_BLENDMODE_BLEND);
    }
    if(stylus_notice[slot].surface){SDL_Rect dst={area.x,area.y,area.w,area.h};SDL_RenderCopy(out,stylus_notice[slot].surface,NULL,&dst);}
}

enum { REST_PLUS_W=40,REST_PLUS_H=20 };
static unsigned rest_plus_shape(int x,int y,unsigned style)
{
    /* Wide soft capsule, 4x samples per pixel and a shaded lower lip. */
    const int dx=abs(x-80),dy=abs(y-40);
    const int px=dx>40?dx-40:0;
    if(px*px+dy*dy>37*37)return 0;
    if(style==3 && dy<=5 && dx<=21)return 3;
    if(!style && ((dx<=5 && dy<=21) || (dy<=5 && dx<=21)))return 3;
    if(style && style!=3 && dy<=14 && (dy<=3 || dy>=9)) {
        const int inset=style==2?(y<40?9:y>48?5:0):0;
        if(dx<=22-inset)return 3;
    }
    return y>68 || px*px+dy*dy>31*31?2:1;
}
static uint32_t rest_plus_pixel(int x,int y,unsigned style,uint32_t face,uint32_t edge,uint32_t legend)
{
    unsigned r=0,g=0,b=0,n=0;
    const uint32_t gloss=icon_mix(face,0xffffffffu,y<7?(unsigned)(7-y)*7:0);
    for(int sy=0;sy<4;++sy)for(int sx=0;sx<4;++sx) {
        const unsigned part=rest_plus_shape(x*4+sx,y*4+sy,style);
        if(!part)continue;
        const uint32_t c=part==1?gloss:part==2?edge:legend;
        ++n;r+=c>>24;g+=(c>>16)&255;b+=(c>>8)&255;
    }
    return n?((r/n)<<24)|((g/n)<<16)|((b/n)<<8)|(n*255/16):0;
}
static void draw_rest_key(SDL_Renderer *out,Rect area,bool resting,bool held,bool allowed,bool minus)
{
    const unsigned style=minus?3:render_wiimote?CONTROL_WIIU:ui_controller_style();
    const unsigned slot=(out && out==pad_renderer)+(minus?2:0);
    const uint32_t face=resting?icon_mix(0x26202aff,accent,82):held?icon_mix(cream,accent,80):cream;
    const uint32_t edge=resting?icon_mix(accent,0xddbb9aff,66):icon_mix(ink,accent,158);
    const uint32_t normal_legend=resting?0xfff0dcff:ink;
    const uint32_t legend=allowed?normal_legend:icon_mix(face,normal_legend,126);
    if(!out) {
        for(int y=0;y<area.h;++y)for(int x=0;x<area.w;++x) {
            uint32_t pixel=rest_plus_pixel((2*x+1)*REST_PLUS_W/(2*area.w),(2*y+1)*REST_PLUS_H/(2*area.h),style,face,edge,legend);
            if(pixel&255)hud_pixel(area.x+x,area.y+y,pixel|255u,pixel&255);
        }
        return;
    }
    if(!rest_plus[slot].surface) {
        rest_plus[slot].surface=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,
                                                   SDL_TEXTUREACCESS_STREAMING,REST_PLUS_W,REST_PLUS_H);
        rest_plus[slot].style=UINT_MAX;
        if(!rest_plus[slot].surface)return;
        SDL_SetTextureBlendMode(rest_plus[slot].surface,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(rest_plus[slot].surface,SDL_ScaleModeLinear);
    }
    if(rest_plus[slot].style!=style || rest_plus[slot].face!=face ||
       rest_plus[slot].edge!=edge || rest_plus[slot].legend!=legend) {
        uint32_t pixels[REST_PLUS_W*REST_PLUS_H];
        for(int y=0;y<REST_PLUS_H;++y)for(int x=0;x<REST_PLUS_W;++x)
            pixels[y*REST_PLUS_W+x]=rest_plus_pixel(x,y,style,face,edge,legend);
        if(SDL_UpdateTexture(rest_plus[slot].surface,NULL,pixels,REST_PLUS_W*4)!=0)return;
        rest_plus[slot].style=style;rest_plus[slot].face=face;
        rest_plus[slot].edge=edge;rest_plus[slot].legend=legend;
    }
    SDL_Rect target={area.x,area.y,area.w,area.h};
    SDL_RenderCopy(out,rest_plus[slot].surface,NULL,&target);
}

/* Cache the animated, antialiased silhouettes once. TV and DRC each
 * upload their own small atlas; frame selection and tint never decode,
 * upload or repaint a page. Software uses the exact same mask frame. */
static bool rest_brand_steam_cache(void)
{
    if(rest_brand_steam_masks)return true;
    if(!rest_art)return false;
    const size_t frame_size=BRAND_STEAM_W*BRAND_STEAM_H;
    uint8_t original[BRAND_STEAM_W*BRAND_STEAM_H];
    rest_brand_steam_masks=malloc(frame_size*BRAND_FLAME_TOTAL);
    if(!rest_brand_steam_masks)return false;
    for(unsigned y=0;y<BRAND_STEAM_H;++y)for(unsigned x=0;x<BRAND_STEAM_W;++x)
        original[y*BRAND_STEAM_W+x]=(uint8_t)brand_steam_alpha(rest_art,BRAND_ATLAS_FRAMES-1,x,y);
    for(unsigned frame=0;frame<BRAND_FLAME_TOTAL;++frame)
        for(unsigned y=0;y<BRAND_STEAM_H;++y)for(unsigned x=0;x<BRAND_STEAM_W;++x)
            rest_brand_steam_masks[frame*frame_size+y*BRAND_STEAM_W+x]=(uint8_t)brand_flame_alpha(original,frame,x,y);
    return true;
}
static bool rest_brand_steam(SDL_Renderer *out,Rect cup,unsigned fill,uint64_t ms,uint32_t tone)
{
    if(!rest_brand_steam_cache())return false;
    const unsigned frame=brand_steam_pose(ms,(notch_options&NOTCH_REDUCE_MOTION)!=0);
    const uint8_t *mask=rest_brand_steam_masks+(size_t)frame*BRAND_STEAM_W*BRAND_STEAM_H;
    const Rect body=rest_brand_body(cup);
    const Rect dest={body.x+(BRAND_STEAM_X-BRAND_CUP_X)*body.w/BRAND_CUP_W,
        cup.y,BRAND_STEAM_W*body.w/BRAND_CUP_W,11};
    const unsigned strength=150u+(fill>100u?100u:fill)*105u/100u;
    if(!out){
        for(int y=0;y<dest.h;++y)for(int x=0;x<dest.w;++x){
            unsigned sum=0,n=0;
            for(unsigned sy=(unsigned)y*BRAND_STEAM_H/dest.h;sy<(unsigned)(y+1)*BRAND_STEAM_H/dest.h;++sy)
                for(unsigned sx=(unsigned)x*BRAND_STEAM_W/dest.w;sx<(unsigned)(x+1)*BRAND_STEAM_W/dest.w;++sx){
                    sum+=mask[sy*BRAND_STEAM_W+sx];++n;
                }
            const unsigned a=n?sum*strength/(n*255u):0;
            if(a)hud_pixel(dest.x+x,dest.y+y,tone,a);
        }
        return true;
    }
    SDL_Texture **slot=&rest_brand_steam_layers[out==pad_renderer];
    if(!*slot){
        const unsigned tw=BRAND_FLAME_COLS*BRAND_STEAM_W,
            th=((BRAND_FLAME_TOTAL+BRAND_FLAME_COLS-1)/BRAND_FLAME_COLS)*BRAND_STEAM_H;
        uint32_t *pixels=calloc((size_t)tw*th,4);
        if(!pixels)return false;
        for(unsigned f=0;f<BRAND_FLAME_TOTAL;++f)
            for(unsigned y=0;y<BRAND_STEAM_H;++y)for(unsigned x=0;x<BRAND_STEAM_W;++x)
                pixels[(f/BRAND_FLAME_COLS*BRAND_STEAM_H+y)*tw+f%BRAND_FLAME_COLS*BRAND_STEAM_W+x]=
                    0xffffff00u|rest_brand_steam_masks[(f*BRAND_STEAM_H+y)*BRAND_STEAM_W+x];
        *slot=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STATIC,tw,th);
        if(*slot&&SDL_UpdateTexture(*slot,NULL,pixels,tw*4)!=0){SDL_DestroyTexture(*slot);*slot=NULL;}
        free(pixels);
        if(!*slot)return false;
        SDL_SetTextureBlendMode(*slot,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(*slot,SDL_ScaleModeLinear);
    }
    SDL_SetTextureColorMod(*slot,tone>>24,tone>>16,tone>>8);
    const SDL_Rect target={dest.x,dest.y,dest.w,dest.h};
    const SDL_Rect src={frame%BRAND_FLAME_COLS*BRAND_STEAM_W,
        frame/BRAND_FLAME_COLS*BRAND_STEAM_H,BRAND_STEAM_W,BRAND_STEAM_H};
    /* One mask per scan-out; no overlapping alphas that dim the flame
       at each old cross-fade midpoint. */
    SDL_SetTextureAlphaMod(*slot,(Uint8)strength);
    SDL_RenderCopy(out,*slot,&src,&target);
    return true;
}
static void rest_steam(SDL_Renderer *out,Rect cup,unsigned fill,uint64_t ms)
{
    if(!fill)return;
    const uint32_t tone=dark_mode?icon_mix(0xfff3e5ff,accent,32):icon_mix(ink,accent,106);
    if(rest_brand_steam(out,cup,fill,ms,tone))return;
    if(notch_options&NOTCH_REDUCE_MOTION)ms=0; /* Still steam follows the liquid level. */
    SDL_Texture *texture=NULL;
    if(out) {
        SDL_Texture **slot=&rest_steam_layers[out==pad_renderer];
        if(!*slot) {
            uint32_t pixels[REST_STEAM_W*REST_STEAM_H];
            for(unsigned y=0;y<REST_STEAM_H;++y)for(unsigned x=0;x<REST_STEAM_W;++x)
                pixels[y*REST_STEAM_W+x]=0xffffff00u|rest_steam_mask(x,y);
            *slot=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STATIC,REST_STEAM_W,REST_STEAM_H);
            if(*slot && SDL_UpdateTexture(*slot,NULL,pixels,REST_STEAM_W*4)!=0) {
                SDL_DestroyTexture(*slot);*slot=NULL;
            }
            if(*slot) {
                SDL_SetTextureBlendMode(*slot,SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(*slot,SDL_ScaleModeLinear);
            }
        }
        texture=*slot;if(!texture)return;
        SDL_SetTextureColorMod(texture,tone>>24,tone>>16,tone>>8);
    }
    for(unsigned lane=0;lane<REST_STEAM_LANES;++lane) {
        const RestSteamShape wave=rest_steam_shape(lane,fill,ms);
        if(!wave.alpha)continue;
        const SDL_Rect box={cup.x+wave.x,cup.y+wave.y,wave.w,wave.h};
        if(texture) {
            SDL_SetTextureAlphaMod(texture,(Uint8)wave.alpha);
            SDL_RenderCopy(out,texture,NULL,&box);
        } else for(int y=0;y<box.h;++y)for(int x=0;x<box.w;++x) {
            const unsigned a=rest_steam_mask((unsigned)x*REST_STEAM_W/box.w,(unsigned)y*REST_STEAM_H/box.h)*wave.alpha/255u;
            if(a)hud_pixel(box.x+x,box.y+y,tone,a);
        }
    }
}

static void clock_surface_label(SDL_Surface *dst,const char *text,int center_y,bool small)
{
    if(!text[0])return;
    TTF_Font *font=small?clock_small_font:clock_font;
    if(font) {
        const SDL_Color color={(Uint8)(ink>>24),(Uint8)(ink>>16),(Uint8)(ink>>8),255};
        SDL_Surface *raw=TTF_RenderUTF8_Blended(font,text,color);
        if(raw) {
            SDL_Rect at={(dst->w-raw->w)/2,center_y-raw->h/2,raw->w,raw->h};
            if(at.x>=0 && at.y>=0 && at.y+at.h<=dst->h) {
                SDL_BlitSurface(raw,NULL,dst,&at);
                SDL_FreeSurface(raw);
                return;
            }
            SDL_FreeSurface(raw);
        }
    }
    /* The bundled fallback bitmap font still makes the clock usable without TTF. */
    const int scale=small?CLOCK_RASTER_SCALE:2*CLOCK_RASTER_SCALE,w=(int)strlen(text)*6*scale-scale;
    int first=(dst->w-w)/2;
    for(const unsigned char *c=(const unsigned char*)text;*c;++c,first+=6*scale) {
        if(*c<32||*c>126)continue;
        for(int y=0;y<7;++y)for(int x=0;x<5;++x)if(glyphs[*c-32][y]&(16>>x)) {
            SDL_Rect pixel={first+x*scale,center_y-7*scale/2+y*scale,scale,scale};
            SDL_FillRect(dst,&pixel,SDL_MapRGBA(dst->format,ink>>24,ink>>16,ink>>8,255));
        }
    }
}

static void draw_clock_layer(SDL_Renderer *out,const UiView *view,OSTime now)
{
    if(view && (view->setup.active||view->update_layer))return;
    if(update_view()->phase==UPDATE_READY)return;
    char time[8],meridiem[3];
    if(!view || ((ui_update_sheet(view)||view->drop_plan||(view->alerts_modal&&!view->offer_open))&&!alerts_composing) || !status_clock_text(clock_mode,view->clock_hour,view->clock_minute,view->clock_valid,time,meridiem))return;
    /* The stylus warning owns this exact corner for two seconds. Do not obscure it. */
    if(touch_fx_warning(&view->touch_fx,OSTicksToMilliseconds(now)))return;
    if(!view->resting && view->gallery_full && now>=view->gallery_controls_until && !view->queue_open)return;
    const Rect area=corner_clock;
    if(!out) {
        card(area,border,cream);
        centered_notch_label(area.x+area.w/2,area.x+3,area.x+area.w-3,
            area.y+(meridiem[0]?4:14),2,ink,time);
        if(meridiem[0])centered_notch_label(area.x+area.w/2,area.x+3,area.x+area.w-3,area.y+23,1,ink,meridiem);
        return;
    }
    const unsigned slot=out==pad_renderer;
    const unsigned key=1+clock_mode*1440+view->clock_hour*60+view->clock_minute;
    if(clock_cache[slot].surface && (clock_cache[slot].key!=key || clock_cache[slot].foreground!=ink ||
       clock_cache[slot].background!=cream || clock_cache[slot].outline!=border || clock_cache[slot].material!=solid_style)) {
        SDL_DestroyTexture(clock_cache[slot].surface);
        clock_cache[slot].surface=NULL;
    }
    if(!clock_cache[slot].surface) {
        SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,area.w*CLOCK_RASTER_SCALE,area.h*CLOCK_RASTER_SCALE,32,SDL_PIXELFORMAT_RGBA8888);
        if(!surface)return;
        const bool stepped=solid_style==MATERIAL_ENAMEL;
        uint32_t edge=stepped?icon_mix(border,dark_mode?accent:0x141817FF,dark_mode?170:142):border;
        const uint32_t rim=SDL_MapRGBA(surface->format,edge>>24,edge>>16,edge>>8,255);
        const uint32_t fill=SDL_MapRGBA(surface->format,cream>>24,cream>>16,cream>>8,255);
        const int radius=(stepped?9:8)*CLOCK_RASTER_SCALE,stroke=(stepped?3:1)*CLOCK_RASTER_SCALE;
        for(int y=0;y<surface->h;++y) {
            uint32_t *row=(uint32_t *)((uint8_t *)surface->pixels+y*surface->pitch);
            for(int x=0;x<surface->w;++x) {
                /* Supersampled theme chip; renderer filters at output resolution. */
                const int dx=x<radius?radius-x:x>=surface->w-radius?x-(surface->w-radius-1):0;
                const int dy=y<radius?radius-y:y>=surface->h-radius?y-(surface->h-radius-1):0;
                const int d=dx*dx+dy*dy;
                if(stepped){
                    const int ey=y<surface->h-1-y?y:surface->h-1-y;
                    int inset=ey<radius?radius-(ey/(3*CLOCK_RASTER_SCALE))*(3*CLOCK_RASTER_SCALE):0;
                    int ie=ey-stroke,ir=radius-stroke;
                    int inner=ie<0?surface->w:ie<ir?ir-(ie/(3*CLOCK_RASTER_SCALE))*(3*CLOCK_RASTER_SCALE):0;
                    row[x]=(x<inset||x>=surface->w-inset)?0:
                           (x<stroke+inner||x>=surface->w-stroke-inner)?rim:fill;
                }else row[x]=d>radius*radius?0:
                    x<stroke||y<stroke||x>=surface->w-stroke||y>=surface->h-stroke||
                    d>(radius-stroke)*(radius-stroke)?rim:fill;
            }
        }
        clock_surface_label(surface,time,(meridiem[0]?12:22)*CLOCK_RASTER_SCALE,false);
        if(meridiem[0])clock_surface_label(surface,meridiem,32*CLOCK_RASTER_SCALE,true);
        clock_cache[slot].surface=SDL_CreateTextureFromSurface(out,surface);
        SDL_FreeSurface(surface);
        if(clock_cache[slot].surface) {
            SDL_SetTextureBlendMode(clock_cache[slot].surface,SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(clock_cache[slot].surface,SDL_ScaleModeLinear);
            clock_cache[slot].key=key;clock_cache[slot].foreground=ink;
            clock_cache[slot].background=cream;clock_cache[slot].outline=border;clock_cache[slot].material=solid_style;
        }
    }
    if(clock_cache[slot].surface) {
        SDL_Rect dest={area.x,area.y,area.w,area.h};
        SDL_RenderCopy(out,clock_cache[slot].surface,NULL,&dest);
    }
}

static void draw_rest_controls_layer(SDL_Renderer *out,const UiView *view,OSTime now)
{
    if(view && (view->setup.active||view->update_layer))return;
    if(update_view()->phase==UPDATE_READY)return;
    if(!view)return;
    if((ui_update_sheet(view)||view->online_plan_stage||view->rest_controller_menu||view->drop_plan||(compact_drawer&&view->workspace_nav)||(view->alerts_modal&&!view->offer_open))&&!alerts_composing)return;
    const uint64_t ms=OSTicksToMilliseconds(now);
    SDL_BlendMode blend=SDL_BLENDMODE_NONE;
    if(out){SDL_GetRenderDrawBlendMode(out,&blend);SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_BLEND);}
    const unsigned fill=view->rest_pour_started?
        ((view->resting==view->rest_pour_switched)?100u:0u):
        (view->resting?100-view->rest_progress:view->rest_progress);
    const unsigned cup_progress=view->resting?100-fill:fill;

    rest_cup_draw(out,rest_hold_button,cup_progress,view->resting);
    /* Empty/filling indicator stays clean; vapor is visible only once
       the Rest cup is full, never during the ordinary workspace. */
    if(view->resting && fill==100u)rest_steam(out,rest_hold_button,100u,ms);
    /* Subpixel angular endpoint, not a 24-step timer. The cup fill & audio
       still use the original three-second hold and percent. */
    if(view->rest_arc_progress)hud_ring_fraction(out,rest_hold_button.x+rest_hold_button.w/2,rest_hold_button.y+20,21,view->rest_arc_progress,accent,232);
    rest_gpu_progress=view->rest_progress;rest_gpu_arc=view->rest_arc_progress;
    Rect key=rest_plus_rect(rest_hold_button);
    const bool chord=view->wiimote_control;
    if(chord){
        key.w=20;
        key.x=rest_hold_button.x+(rest_hold_button.w-43)/2;
    }
    draw_rest_key(out,key,view->resting,view->rest_progress!=0,view->controller_kind<4,false);
    if(chord){
        int joint=key.x+key.w;
        hud_line(out,joint-1,key.y+key.h/2,joint+4,key.y+key.h/2,ink,240);
        key.x+=key.w+3;
        draw_rest_key(out,key,view->resting,view->rest_progress!=0,true,true);
    }
    if(view->notch_demo){
        if(out){SDL_SetRenderDrawColor(out,background>>24,background>>16,background>>8,142);
            SDL_Rect r={rest_hold_button.x,rest_hold_button.y,rest_hold_button.w,rest_hold_button.h};SDL_RenderFillRect(out,&r);}
        else dim_zone(rest_hold_button,background,142);
    }
    if(view->resting && !view->queue_open && !view->offer_open) {
        unsigned cover=rest_lid_coverage(view,now);
        rest_gpu_lid=cover;
        if(out)
            rest_glyph_draw(out,true,rest_lcd_button.x+(rest_lcd_button.w-EYE_MASK_W)/2,
                rest_lcd_button.y+(rest_lcd_button.h-EYE_MASK_H)/2,cover,0xfff4e6ff,0,0);
    }
    if(!capture) {
        hud_touch_visible=touch_fx_visual(&view->touch_fx,ms,(notch_options&NOTCH_REDUCE_MOTION)!=0);
        hud_warning_visible=touch_fx_warning(&view->touch_fx,ms);
        hud_x=view->touch_fx.x;hud_y=view->touch_fx.y;
        draw_touch_fx(out,&view->touch_fx,ms);
        if(hud_warning_visible)draw_stylus_notice(out);
    }
    if(out)SDL_SetRenderDrawBlendMode(out,blend);
}
/* Recolor the existing authentic cup/cloud mark by its luminance; retain
   the source alpha and internal cup detail rather than flattening its outline.
   Only this in-app rendering is themed; the WUHB/application icon is unchanged. */
static uint32_t home_mark_tone(const Palette *p,unsigned lum)
{
    const bool dark=(p->base>>24)<128;
    const uint32_t low=dark?p->base:icon_mix(p->text,p->primary,188);
    const uint32_t high=dark?icon_mix(p->primary,p->text,90):icon_mix(p->surface,p->primary,24);
    return icon_mix(low,high,lum);
}
static void draw_home_mark(Rect area,const Palette *p)
{
    enum { MARK_SIDE=72,SOURCE_SIDE=119 };
    static uint32_t mark[MARK_SIDE*MARK_SIDE];static const Palette *last;
    if(last!=p){
        for(unsigned y=0;y<MARK_SIDE;y++)for(unsigned x=0;x<MARK_SIDE;x++){
            unsigned alpha=0,sum=0;
            for(unsigned dy=1;dy<=3;dy+=2)for(unsigned dx=1;dx<=3;dx+=2){
                const unsigned xx=(4*x+dx)*SOURCE_SIDE/(4*MARK_SIDE),yy=(4*y+dy)*SOURCE_SIDE/(4*MARK_SIDE);
                uint32_t c=proto_logo[yy*SOURCE_SIDE+xx];unsigned a=c&255u;
                unsigned l=(54u*(c>>24)+183u*(c>>16&255u)+19u*(c>>8&255u)+128u)>>8;
                alpha+=a;sum+=a*l;
            }
            mark[y*MARK_SIDE+x]=alpha?(home_mark_tone(p,sum/alpha)&0xffffff00u)|((alpha+2)/4):0;
        }
        last=p;
    }
    for(int y=0;y<area.h;y++)for(int x=0;x<area.w;x++){
        const int px=area.x+x,py=area.y+y;
        if(px<0||py<0||px>=WIDTH||py>=HEIGHT||!sc_point(px,py))continue;
        uint32_t c=mark[(unsigned)y*MARK_SIDE/(unsigned)area.h*MARK_SIDE+(unsigned)x*MARK_SIDE/(unsigned)area.w];
        unsigned a=c&255u;if(!a)continue;
        uint32_t under=canvas[py*WIDTH+px];
        if(capture){const uint8_t *q=capture+(HEIGHT-1-py)*CAPTURE_STRIDE+px*3;
            under=(uint32_t)q[2]<<24|(uint32_t)q[1]<<16|(uint32_t)q[0]<<8|255;}
        horizontal(px,py,1,icon_mix(under,c|255u,a));
    }
}
/* Six quiet, semantically distinct graphic strips. Vector masks use the
   existing system icon renderer and only palette-relative colors. All
   artwork is contained by the tile's inset band; captions never overlap it. */
static void draw_home_illustration(unsigned id,const HomeTileSurface *skin,const Palette *p)
{
    const Rect r=skin->art,icon=skin->icon;
    const int cx=r.x+r.w/2,cy=r.y+r.h/2,L=cx-58,R=cx+58;
    const uint32_t main=p->primary,sub=p->secondary,trace=icon_mix(skin->band,p->primary,104);
    switch(id){
    case 0: /* LAN: phone, network hub and PC, connected by a real diagram. */
        horizontal(L+16,cy,cx-L-36,trace);horizontal(cx+20,cy,R-cx-36,trace);
        pill((Rect){cx-26,cy-2,4,4},2,main);pill((Rect){cx+22,cy-2,4,4},2,main);
        action_icon(L-12,cy-12,3,ICON_PHONE,sub);
        action_icon(icon.x,icon.y,4,ICON_NETWORK,main);
        action_icon(R-12,cy-12,3,ICON_DESKTOP,sub);
        break;
    case 1: /* Nube: data rising to and returning from the cloud. */
        for(int k=0;k<3;k++){pill((Rect){L+16+k*6,cy+5-k*3,3,3},1,trace);pill((Rect){R-18-k*6,cy+5-k*3,3,3},1,trace);}
        action_icon(L-12,cy-12,3,ICON_SEND,sub);
        action_icon(icon.x,icon.y,4,ICON_CLOUD,main);
        action_icon(R-12,cy-12,3,ICON_TRAY,sub);
        break;
    case 2: /* Guardados: profiles, games and save media. */
        pill((Rect){L-16,cy-15,31,30},8,icon_mix(skin->band,p->surface,110));
        pill((Rect){R-15,cy-15,30,30},8,icon_mix(skin->band,p->surface,110));
        action_icon(L-12,cy-12,3,ICON_ACCOUNTS,sub);
        action_icon(icon.x,icon.y,4,ICON_GAMEPAD,main);
        action_icon(R-12,cy-12,3,ICON_SAVE,sub);
        break;
    case 3: /* SD storage: stacked data blocks, native card and folder. */
        for(int j=0;j<3;j++){
            Rect stack={L-15,cy-12+j*9,30,6};
            pill(stack,3,j==1?main:trace);
            pill((Rect){stack.x+3,stack.y+2,2,2},1,skin->band);
        }
        action_icon(icon.x,icon.y,4,ICON_SD_BACKUP,main);
        action_icon(R-12,cy-12,3,ICON_FOLDER,sub);
        break;
    case 4: /* Activity: opposed transfers and small motion cues. */
        action_icon(L-12,cy-12,3,ICON_TRAY,sub);
        action_icon(icon.x,icon.y,4,ICON_REPEAT,main);
        action_icon(R-12,cy-12,3,ICON_SEND,sub);
        horizontal(L+15,cy-5,15,trace);horizontal(L+20,cy+5,10,trace);
        horizontal(R-30,cy-5,10,trace);horizontal(R-30,cy+5,15,trace);
        break;
    case 5: /* Settings: palette, gear and three stylized preference sliders. */
        action_icon(L-12,cy-12,3,ICON_PALETTE,sub);
        action_icon(icon.x,icon.y,4,ICON_GEAR,main);
        for(int j=0;j<3;j++){
            int y=cy-10+j*10;
            pill((Rect){R-15,y,30,3},1,trace);
            pill((Rect){R-14+(j*11)%24,y-2,7,7},3,main);
        }
        break;
    }
}
static void draw_launcher(const UiView *view)
{
    if(view->history){draw_activity(view);return;}
    draw_proto_shell(view,0);
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    const Rect hero_rect=home_hero_box(compact_drawer);
    const HomeHeroSurface hero=launcher_hero_surface(hero_rect,p);
    unsigned hero_clip=material_content_begin(hero_rect,solid_style,false,false,2);
    setup_copy(hero.kicker,1,p->primary,cc_text(CC_TX_WII_U_BACKUP_STATION_1095),false);
    setup_copy(hero.title,3,p->text,cc_text(CC_TX_YOUR_SAVES_SAFE_1034),false);
    setup_copy(hero.detail,1,p->secondary,cc_text(CC_TX_HOME_TAGLINE),false);
    draw_home_mark(hero.mark,p);material_content_end(hero_clip);
    const char *titles[]={cc_text(CC_TX_LAN_CONNECTION_0298),cc_text(CC_TX_CLOUD_0713),cc_text(CC_TX_SAVED_GAMES_0481),cc_text(CC_TX_STORAGE_0157),cc_text(CC_TX_ACTIVITY_0139),cc_text(CC_TX_SETTINGS_0154)};
    const char *details[]={cc_text(CC_TX_HOME_CONNECT),cc_text(CC_TX_HOME_DRIVE),cc_text(CC_TX_HOME_SAVES),
        cc_text(CC_TX_HOME_STORAGE),cc_text(CC_TX_HOME_ACTIVITY),cc_text(CC_TX_HOME_SETTINGS)};
    for(unsigned i=0;i<HOME_TILES;i++){
        const Rect tile=home_tile(i);
        const HomeTileSurface skin=launcher_tile_surface(tile,p,i==view->home_selected);
        unsigned tile_clip=material_content_begin(tile,solid_style,false,i==view->home_selected,2);
        draw_home_illustration(i,&skin,p);
        setup_copy(skin.title,3,p->text,titles[i],false);
        setup_copy(skin.detail,1,p->secondary,details[i],false);
        material_content_end(tile_clip);
    }
    draw_notch(view);
}

enum { STORAGE_REVEAL_MS=680 };
static void sd_skeleton_block(Rect area){
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    unsigned phase=(notch_options&NOTCH_REDUCE_MOTION)?0:(unsigned)(OSTicksToMilliseconds(OSGetSystemTime())*3/5);
    pill(area,6,appearance_skeleton(p,phase));
}
static void draw_sd_scan_progress(const BrowserView *files)
{
    static const CcTextId phases[]={
        [SD_SCAN_CAPACITY]=CC_TX_CAPACITY_AND_FREE_SPACE_0255,
        [SD_SCAN_MULTIMEDIA]=CC_TX_MEDIA_0615,[SD_SCAN_RECEIVED]=CC_TX_RECEIVED_0850,
        [SD_SCAN_BACKUPS]=CC_TX_BACKUPS_0899,[SD_SCAN_ACCOUNTS]=CC_TX_ACCOUNTS_0336,
        [SD_SCAN_CAPTURES]=CC_TX_SCREENSHOTS_0262,[SD_SCAN_APP]=CC_TX_CREAMCLOUD_DATA_0344,
        [SD_SCAN_TEMPORARY]=CC_TX_TEMPORARY_FILES_0190};
    const int x=pane_x(compact_drawer,168);
    const Rect meter={x,133,840-x,103};
    const unsigned phase=(unsigned)files->scan_phase;
    const char *state=files->scan_cancelling?cc_text(CC_TX_CANCELING_ANALYSIS_0249):
        phase==SD_SCAN_SAVE?cc_text(CC_TX_SAVING_RESULT_0484):cc_text(CC_TX_ACT_ANALYZING_SD);
    fit_label(meter.x+64,149,meter.w-82,3,ink,state);
    char line[120];
    const char *actual=phase>0&&phase<=SD_SCAN_STEPS?cc_text(phases[phase]):cc_text(CC_TX_READING_SD_0567);
    if(files->scan_items)snprintf(line,sizeof(line),"%s / %u %s",actual,files->scan_items,
        files->scan_items==1?cc_text(CC_TX_ENTRY_SCANNED_1170):cc_text(CC_TX_ENTRIES_SCANNED_1171));
    else snprintf(line,sizeof(line),"%s",actual);
    fit_label(meter.x+64,178,meter.w-82,1,muted,line);
    /* Three animated loading dots represent waiting, not percentages. */
    const unsigned pulse=(notch_options&NOTCH_REDUCE_MOTION)?0:(unsigned)(OSTicksToMilliseconds(OSGetSystemTime())%1800u);
    for(unsigned i=0;i<3;++i){
        unsigned t=(pulse+i*600)%1800,weight=t<=900?t:1800-t;
        pill((Rect){meter.x+64+(int)i*16,205,9,9},4,icon_mix(beige,accent,65+weight*190/900));
    }
}

static void draw_sd_overview(const UiView *view,const BrowserView *files)
{
    draw_proto_shell(view,4);
    draw_notch(view);
    label(pane_x(compact_drawer,169),83,580,1,muted,cc_text(CC_TX_SD_CARD_1009));
    label(pane_x(compact_drawer,168),102,500,3,ink,cc_text(CC_TX_STORAGE_0157));
    shortcut_state_id(pane_rect(compact_drawer,sd_proto_gallery),CC_TX_OPEN_GALLERY_0120,!view->workspace_nav&&view->storage_action==0);
    char cache_text[96],cache_size[26];
    if(view->cache.ready){
        file_browser_size(cache_size,sizeof(cache_size),view->cache.bytes[0]+view->cache.bytes[1]+view->cache.bytes[2]+view->media_cache_bytes);
        snprintf(cache_text,sizeof(cache_text),cc_text(CC_TX_STORAGE_REGENERABLE),cache_size);
    }else snprintf(cache_text,sizeof(cache_text),"%s",cc_text(view->cache_measuring_storage?CC_TX_STORAGE_MEASURE_CACHE:CC_TX_STORAGE_MANAGE_CACHE));
    shortcut_state(pane_rect(compact_drawer,sd_proto_cache),cache_text,!view->workspace_nav&&view->storage_action==4);
    Rect meter=sd_proto_meter;if(compact_drawer){meter.x=48;meter.w=792;}card(meter,border,cream);
    action_icon(meter.x+16,150,4,ICON_SAVE,accent);
    const unsigned kinds[]={FILE_EXTERNAL,FILE_APP,FILE_BACKUP,FILE_ONLINE,FILE_MULTIMEDIA,FILE_CAPTURE,FILE_RECEIVED};
    const uint32_t tones[]={0xA8A29BFF,0xC69261FF,0x624BC6FF,0x27918DFF,0x4789C9FF,0xC28445FF,0xDE6D60FF};
    const char *labels[]={cc_text(CC_TX_OTHER_DATA_0735),cc_text(CC_TX_CREAMCLOUD_DATA_0344),cc_text(CC_TX_BACKUPS_0899),cc_text(CC_TX_ACCOUNTS_0336),cc_text(CC_TX_MEDIA_0615),cc_text(CC_TX_SCREENSHOTS_0262),cc_text(CC_TX_RECEIVED_0850)};
    uint64_t used=files->free<=files->total?files->total-files->free:0;
    uint64_t app=0,amount[7]={0};
    for(unsigned i=1;i<7;++i) {
        uint64_t bytes=files->used[kinds[i]];
        amount[i]=bytes<used-app?bytes:used-app;
        app+=amount[i];
    }
    amount[0]=used-app;
    char total[28],free[28],local[28],line[110];
    if(!files->scanning && view->storage_reveal &&
       ((notch_options&NOTCH_REDUCE_MOTION)||OSGetSystemTime()-view->storage_reveal>=OSMillisecondsToTicks(STORAGE_REVEAL_MS)))
        storage_values_revealed=view->storage_reveal;
    if(files->scanning){draw_sd_scan_progress(files);}
    else if(files->total) {
        file_browser_size(total,sizeof(total),files->total);
        file_browser_size(free,sizeof(free),files->free);
        file_browser_size(local,sizeof(local),app);
        snprintf(line,sizeof(line),cc_text(CC_TX_S_ON_SD_0012),total);
        fit_label(meter.x+64,148,meter.w-80,3,ink,line);
        snprintf(line,sizeof(line),cc_text(CC_TX_S_OF_CREAMCLOUD_S_FREE_0011),local,free);
        fit_label(meter.x+64,176,meter.w-80,2,muted,line);
        Rect bar={meter.x+16,208,meter.w-33,13};
        const uint32_t base=theme_fill(0xE8DCC9FF,border);
        pill(bar,6,base);
        unsigned previous=0;
        uint64_t current=0;
        for(unsigned i=0;i<7;++i) {
            current+=amount[i];
            unsigned end=(unsigned)(current*(uint64_t)bar.w/files->total);
            if(end>previous)pill((Rect){bar.x+(int)previous,bar.y,(int)(end-previous),bar.h},0,tones[i]);
            previous=end;
        }
#ifndef CREAM_PERF_BASELINE
        if(view->storage_reveal && OSGetSystemTime()-view->storage_reveal < OSMillisecondsToTicks(STORAGE_REVEAL_MS)) {
            storage_reveal_start=view->storage_reveal;
            add_motion((Rect){bar.x,bar.y,(int)previous,bar.h},base,MOTION_STORAGE);
        }
#endif
    } else {
        fit_label(meter.x+64,151,meter.w-80,2,ink,files->scanning?cc_text(CC_TX_SCANNING_STORAGE_0861):
            files->loading?cc_text(CC_TX_LOOKING_FOR_SAVED_ANALYSIS_0227):
            *files->notice?files->notice:cc_text(CC_TX_CHOOSE_ANALYZE_SD_TO_MEASURE_THE_CARD_0396));
        if(files->loading && !files->scanning)activity_line(184,207,636);
    }
    for(unsigned i=0;i<7;++i) {
        Rect row=sd_proto_row(i);
        card(row,border,cream);
        pill((Rect){row.x+10,row.y+10,11,11},4,tones[i]);
        fit_label(row.x+33,row.y+8,row.w-136,2,ink,labels[i]);
        if(files->scanning){
            sd_skeleton_block((Rect){row.x+row.w-105,row.y+10,94,12});
        } else {
            file_browser_size(local,sizeof(local),amount[i]);
            /* Fade real figures in after a successful scan. The prior result
               remains intact on failure or cancellation. */
            unsigned blend=255;
            if(view->storage_reveal&&!(notch_options&NOTCH_REDUCE_MOTION)){
                uint64_t ms=OSTicksToMilliseconds(OSGetSystemTime()-view->storage_reveal);
                if(ms<STORAGE_REVEAL_MS){unsigned t=(unsigned)(ms*255/STORAGE_REVEAL_MS);blend=t*t*(765-2*t)/(255*255);}
            }
            fit_label(row.x+row.w-106,row.y+8,96,2,icon_mix(ink,muted,blend),files->total?local:cc_text(CC_TX_SYMBOL_1252));
        }
    }
    shortcut_state_id(pane_rect(compact_drawer,sd_proto_back),CC_TX_B_BACK_0208,!view->workspace_nav&&view->storage_action==1);
    shortcut_state_id(pane_rect(compact_drawer,sd_proto_files),CC_TX_R_FILES_0826,!view->workspace_nav&&view->storage_action==3);
    const char *scan_action=files->scan_cancelling?cc_text(CC_TX_CANCELING_0253):
        files->scan_phase==SD_SCAN_SAVE?cc_text(CC_TX_SAVING_0486):files->scanning?cc_text(CC_TX_Y_CANCEL_1130):
        files->loading?cc_text(CC_TX_READING_0572):cc_text(CC_TX_Y_ANALYZE_SD_1126);
    shortcut_state(pane_rect(compact_drawer,sd_proto_scan),scan_action,!view->workspace_nav&&view->storage_action==2);
    if(!files->scanning && files->total) {
        char when[32];
        if(files->notice[0])snprintf(line,sizeof(line),"%.105s",files->notice);
        else if(files->loading)snprintf(line,sizeof(line),cc_text(CC_TX_READING_SD_SHOWING_THE_LAST_RESULT_0569));
        else if(files->cache_failed)snprintf(line,sizeof(line),cc_text(CC_TX_MEASUREMENT_AVAILABLE_FOR_THIS_SESSION_0597));
        else if(cache_date(when,files->scanned_at))snprintf(line,sizeof(line),"%s: %s",
            files->cached?cc_text(CC_TX_LAST_SAVED_ANALYSIS_1206):cc_text(CC_TX_ANALYSIS_SAVED_0166),when);
        else snprintf(line,sizeof(line),cc_text(CC_TX_LAST_AVAILABLE_ANALYSIS_1205));
        fit_label(pane_x(compact_drawer,168),401,840-pane_x(compact_drawer,168),1,muted,line);
    }
}

typedef struct {bool valid,restore;int px;size_t count;unsigned revision;char path[768];} FilesBookmark;
static FilesBookmark files_bookmark;
void ui_files_bookmark(const UiView *view)
{
    const BrowserView *files=file_browser_view();
    files_bookmark=(FilesBookmark){.valid=true,.count=files->count,.revision=view->file_content_revision,
        .px=sc_owner==SC_FILES?sc_pos():(int)visible_start(view->files_selected)*42};
    snprintf(files_bookmark.path,sizeof(files_bookmark.path),"%s",files->path);
}
void ui_files_return(const UiView *view)
{
    (void)view;files_bookmark.restore=files_bookmark.valid;
}
static Icon file_type_icon(const BrowserEntry *entry)
{
    if(entry->folder)return ICON_FOLDER;
    const char *mime=media_mime(entry->name);
    if(!strncmp(mime,"image/",6))return ICON_PHOTO;
    if(!strncmp(mime,"video/",6))return ICON_EMPTY_VIDEO;
    if(!strncmp(mime,"audio/",6))return ICON_SPEAKER;
    if(!strcmp(mime,"application/zip"))return ICON_ZIP;
    if(!strncmp(mime,"text/",5))return ICON_TXT;
    return ICON_FILE;
}
static void draw_files(const UiView *view)
{
    const BrowserView *files = file_browser_view();
    if(view->file_storage){draw_sd_overview(view,files);return;}
    if (view->file_preview) {
        unsigned width, height;
        const uint32_t *pixels = media_preview(&width,&height);
        label(36,86,782,3,ink,cc_text(CC_TX_PREVIEW_1083));
        if (pixels && width && height) {
            // Full-size previews may exceed this 854x480 canvas.
            const Rect bounds={36,118,782,270};
            card(bounds,border,cream);
            gallery_picture((Rect){bounds.x+8,bounds.y+8,bounds.w-16,bounds.h-16},pixels,width,height);
        } else label(36,147,782,2,muted,media_loading() ? cc_text(CC_TX_LOADING_IMAGE_0269) : cc_text(CC_TX_COULD_NOT_OPEN_IMAGE_0656));
        shortcut_id(saved_button,CC_TX_B_BACK_0206);
        return;
    }
    static const uint32_t colors[] = {0x9B9690FF,0x377E7AFF,0x5879B1FF,0xB4793FFF,0x8466A0FF,0x57814CFF,0xA1574CFF};
    char text[180], left[22], right[22];
    label(36,85,570,3,ink,view->file_storage ? cc_text(CC_TX_SD_CARD_STORAGE_0158) : cc_text(CC_TX_SD_CARD_FILES_0187));
    fit_label(557,91,260,2,muted,files->path[0] ? files->path : cc_text(CC_TX_SYMBOL_1253));
    card((Rect){36,115,782,101},accent,cream);
    uint64_t used = files->free <= files->total ? files->total-files->free : 0;
    uint64_t counted = 0;
    for (unsigned i = FILE_MULTIMEDIA; i < FILE_KIND_COUNT; ++i) counted += files->used[i];
    if (files->total && files->free <= files->total) {
        file_browser_size(left,sizeof(left),files->free);
        label(55,126,320,3,ink,left);
        label(55,155,310,2,muted,cc_text(CC_TX_AVAILABLE_SPACE_0433));
        file_browser_size(left,sizeof(left),used);
        file_browser_size(right,sizeof(right),files->total);
        snprintf(text,sizeof(text),cc_text(CC_TX_S_USED_OF_S_0013),left,right);
        fit_label(416,130,380,2,ink,text);
        Rect bar = {55,183,744,18};
        const uint32_t free_color=theme_fill(0xE8DCC9FF,border);
        pill(bar,8,free_color);
        uint64_t cumulative = 0;
        int previous = 0;
        for (unsigned i = FILE_MULTIMEDIA; i <= FILE_KIND_COUNT; ++i) {
            unsigned kind = i == FILE_KIND_COUNT ? FILE_EXTERNAL : i;
            uint64_t bytes = kind == FILE_EXTERNAL ? (used > counted ? used-counted : 0) : files->used[kind];
            cumulative += bytes > used-cumulative ? used-cumulative : bytes;
            int end = (int)(cumulative * bar.w/files->total);
            if (end > previous) {
                pill((Rect){bar.x+previous,bar.y,end-previous,bar.h},0,colors[kind]);
                previous = end;
            }
        }
#ifndef CREAM_PERF_BASELINE
        if (view->storage_reveal && OSGetSystemTime()-view->storage_reveal < OSMillisecondsToTicks(STORAGE_REVEAL_MS)) {
            storage_reveal_start = view->storage_reveal;
            add_motion((Rect){bar.x,bar.y,previous,bar.h},free_color,MOTION_STORAGE);
        }
#endif
    } else {
        label(55,130,710,2,muted,files->loading ? cc_text(CC_TX_READING_SD_CARD_0312) : cc_text(CC_TX_OPEN_THE_BREAKDOWN_TO_VIEW_SD_CARD_CAP_0112));
        if (files->loading) activity_line(55,190,744);
    }
    size_t selected = files->count && view->files_selected >= files->count ? files->count-1 : view->files_selected;
    if(files_bookmark.restore){
        files_bookmark.restore=false;
        if(files_bookmark.valid&&files->count==files_bookmark.count&&files->count>4&&
           view->file_content_revision==files_bookmark.revision&&!strcmp(files->path,files_bookmark.path)){
            sc_reset();sc_pan.limit=(float)(files->count-4)*42;
            sc_owner=SC_FILES;sc_key=sc_context(view);sc_pan.p=ks_clamp(files_bookmark.px,sc_pan.limit);
            sc_output_px=sc_pos();
        }
    }
    size_t first = sc_open(SC_FILES,(Rect){36,223,765,164},42,1,4,0,files->count,visible_start(selected));
    for (size_t i = 0; i < (ROWS_SHOWN+sc_extra) && first+i < files->count; ++i) {
        const BrowserEntry *item = &files->entries[first+i];
        Rect row = sc_box((Rect){36,223+(int)i*42,765,38});
        bool focus = !view->file_storage_focus && first+i == selected;
        uint32_t tone = colors[item->kind];
        card(row,focus ? tone : border,item->kind == FILE_EXTERNAL ? theme_fill(0xE6E3DEFF,border) : cream);
        if (focus) focus_line(row);
        action_icon(49,row.y+7,3,file_type_icon(item),item->kind==FILE_EXTERNAL?muted:tone);
        const char *name = item->name;
        if (item->kind == FILE_MULTIMEDIA) {
            size_t digest = strspn(name,"0123456789abcdef");
            if ((digest == 64 || digest == 16) && name[digest] == '_') name += digest+1;
        }
        label(88,row.y+10,555,2,ink,name);
        const uint64_t entry_size=file_browser_entry_size(item);
        if (item->folder && !entry_size) snprintf(left,sizeof(left),cc_text(CC_TX_FOLDER_0274));
        else file_browser_size(left,sizeof(left),entry_size);
        label(664,row.y+10,130,2,muted,left);
    }
    sc_close();
    if (files->loading && !files->scanning) {
        label(36,227,782,2,muted,cc_text(CC_TX_READING_FILES_0570));
        activity_line(36,254,781);
    } else if (!files->count && !files->notice[0] && !files->scanning){
        card((Rect){36,223,782,164},border,cream);
        pill((Rect){403,246,48,48},14,icon_mix(cream,accent,35));
        action_icon(415,258,3,ICON_FOLDER,accent);
        centered_notch_label(427,64,790,311,2,muted,cc_text(CC_TX_FILES_EMPTY));
    }
    const char *notice=files->scanning?cc_text(CC_TX_ANALYZING_SD_OPEN_THE_BREAKDOWN_TO_CHE_0163):
        view->file_notice[0]?view->file_notice:files->notice;
    if (*notice) fit_label(36,390,782,2,muted,notice);
    shortcut_id(saved_button,CC_TX_B_BACK_0206);
    if (!files->loading && files->count) {
        const BrowserEntry *item = &files->entries[selected];
        if(file_browser_entry_openable(item)) shortcut_id(host_button,CC_TX_A_OPEN_0051);
        if (item->removable) shortcut_id(search_button,CC_TX_X_DELETE_1107);
    }
    if (view->file_delete && files->count) {
        card((Rect){111,151,632,201},accent,cream);
        label(134,181,578,3,ink,cc_text(CC_TX_DELETE_FROM_SD_CARD_1193));
        label(134,224,578,2,muted,files->entries[selected].name);
        shortcut_id(saved_button,CC_TX_B_CANCEL_0202);
        shortcut_id(search_button,CC_TX_A_DELETE_0074);
    }
}

static void draw_received_overlay(const UiView *view, const DriveView *drive)
{
    shortcut_id(saved_button,CC_TX_B_CANCEL_0202);
    if (view->received_picker) {
        uint32_t ids[12];
        char names[12][64];
        size_t count = saves_accounts(ids,names);
        card((Rect){35,121,783,265},border,cream);
        label(54,139,725,3,ink,cc_text(CC_TX_CHOOSE_DESTINATION_ACCOUNT_0393));
        char chain[210];const char *sender=drive->profile<drive->backup.count?drive->backup.profiles[drive->profile].name:"SD";
        snprintf(chain,sizeof(chain),cc_text(CC_TX_RESTORE_SOURCE),sender);
        fit_label(54,174,365,2,accent,chain);
        fit_label(425,174,354,2,muted,drive->backup.title);
        fit_label(54,353,720,1,muted,cc_text(CC_TX_SELECT_THE_LOCAL_ACCOUNT_THAT_WILL_REC_0922));
        if (count) for (unsigned slot = 0; slot < 3; ++slot) {
            if (slot != 1 && count <= 2 && slot == 0) continue;
            if (slot != 1 && count == 1) continue;
            size_t index = (view->received_user+count+slot-1)%count;
            Rect rect = recipient_card(slot);
            card(rect,slot == 1 ? accent : border,slot == 1 ? theme_fill(0xE6C5A4FF,accent) : beige);
            small_picture(rect.x+75,rect.y+9,48,saves_account_picture(ids[index],names[index]),ICON_INFO);
            fit_label(rect.x+14,rect.y+62,170,2,ink,names[index]);
            char account[20];snprintf(account,sizeof(account),"%08x",ids[index]);
            fit_label(rect.x+14,rect.y+82,170,1,accent,account);
            unsigned minutes;
            char time[55];
            if (saves_play_minutes(drive->backup.title_id,ids[index],&minutes))
                snprintf(time,sizeof(time),"%u h %u min",minutes/60,minutes%60);
            else snprintf(time,sizeof(time),cc_text(CC_TX_NO_RECORDED_HOURS_0951));
            label(rect.x+14,rect.y+94,170,2,muted,time);
        }
        if (count > 1) { direction_button(previous_button,false); direction_button(next_button,true); }
        if (count) shortcut_id(search_button,CC_TX_A_CONTINUE_0066);
    } else {
        unsigned elapsed = (unsigned)OSTicksToMilliseconds(OSGetSystemTime()-view->received_start);
        int offset = elapsed >= 200 ? 0 : (int)(200-elapsed)*300/200;
        /* The action list and its touch targets stay in place. Use the left
           half for the actual source/game, never a guessed console account. */
        card((Rect){40,125,434,258},border,cream);
        const SaveItem *source_game=saves_game_by_title(drive->backup.title_id);
        small_picture(59,149,48,source_game&&source_game->has_icon?source_game->pixels:NULL,ICON_SAVE);
        fit_label(124,151,326,3,ink,drive->backup.title);
        const char *source=drive->profile<drive->backup.count?drive->backup.profiles[drive->profile].name:"SD";
        char summary[180];snprintf(summary,sizeof(summary),cc_text(CC_TX_RESTORE_SOURCE),source);
        fit_label(60,222,389,2,ink,summary);
        fit_label(60,258,389,2,muted,cc_text(CC_TX_SELECT_THE_LOCAL_ACCOUNT_THAT_WILL_REC_0922));
        fit_label(60,325,389,1,muted,cc_text(CC_TX_IT_WILL_BE_VERIFIED_AND_A_PREVIOUS_COP_0921));
        card((Rect){498+offset,125,320,258},accent,cream);
        label(515+offset,144,280,3,ink,view->received_more ? cc_text(CC_TX_MORE_OPTIONS_0618) : cc_text(CC_TX_BACKUP_ACTIONS_0127));
        const char *actions[] = {cc_text(CC_TX_CHOOSE_DESTINATION_ACCOUNT_0393),cc_text(CC_TX_RESTORE_MATCHING_PROFILES_0902),cc_text(CC_TX_SEND_VIA_LAN_0415),cc_text(CC_TX_UPLOAD_TO_CLOUD_1004)};
        const char *more[] = {cc_text(CC_TX_UPDATE_SLOT_0147),cc_text(CC_TX_EXPORT_ZIP_0459),drive->usb ? cc_text(CC_TX_DESTINATION_USB_0364) : cc_text(CC_TX_DESTINATION_CONSOLE_0365),cc_text(CC_TX_REMOVE_LOCAL_COPY_0822)};
        for (unsigned i = 0; i < 2; ++i) {
            Rect arrow = received_arrows[i];
            arrow.x += offset;
            direction_button(arrow,i!=0);
        }
        label(636+offset,398,70,2,muted,view->received_more ? cc_text(CC_TX_2_2_1254) : cc_text(CC_TX_1_2_1255));
        for (unsigned i = 0; i < 4; ++i) {
            Rect rect = received_button(i);
            rect.x += offset;
            if(view->received_more && i==3 && drive->sd_source)
                shortcut_state(rect,cc_text(CC_TX_RESTORE_ORIGINAL_SD),false);
            else shortcut_state(rect,view->received_more ? more[i] : actions[i],view->received_choice == i);
        }
    }
}

static int cloud_measure(const char *text,int size)
{
    TTF_Font *font=size==3?title_font:body_font;
    int width=0;
    if(font && !TTF_SizeUTF8(font,text,&width,NULL))return width;
    for(;*text;++text)if(((unsigned char)*text&0xc0)!=0x80)width+=6*size;
    return width;
}
static int cloud_font_height(int size)
{
    TTF_Font *font=size==3?title_font:body_font;
    return font?TTF_FontHeight(font):7*size;
}
static void cloud_top_label(int x,int top,int width,int size,uint32_t color,const char *text)
{
    label(x,top+(cloud_font_height(size)-7*size)/2,width,size,color,text);
}

/* Wrap at measured pixel widths. Prefer a word boundary; only split a word if it will not fit. */
static size_t cloud_line(char line[192],const char *text,int width,int size)
{
    size_t cuts[192]={0},n=0,end=0;
    while(text[end] && text[end]!='\n') {
        size_t next=end+1;
        while(((unsigned char)text[next]&0xc0)==0x80)++next;
        if(next>=192)break;
        cuts[++n]=next;end=next;
    }
    if(!n){*line=0;return text[0]=='\n';}
    size_t lo=1,hi=n;
    while(lo<hi) {
        size_t mid=(lo+hi+1)/2;
        memcpy(line,text,cuts[mid]);line[cuts[mid]]=0;
        if(cloud_measure(line,size)<=width)lo=mid;
        else hi=mid-1;
    }
    size_t take=cuts[lo],visible=take;
    if(text[take] && text[take]!='\n' && text[take]!=' ') {
        size_t space=take;
        while(space && text[space]!=' ')--space;
        if(space)take=visible=space;
    }
    while(visible&&text[visible-1]==' ')--visible;
    memcpy(line,text,visible);line[visible]=0;
    while(text[take]==' ')++take;
    if(text[take]=='\n')++take;
    return take;
}

static int cloud_wrap(int x,int y,int width,int size,uint32_t color,const char *text,int max_lines)
{
    const int height=cloud_font_height(size)+2;
    int lines=0;
    while(*text && lines<max_lines) {
        char line[192];
        size_t take=cloud_line(line,text,width,size);
        if(!take)break;
        cloud_top_label(x,y+height*lines,width,size,color,line);
        text+=take;++lines;
    }
    return height*lines;
}

static int cloud_center_wrap(int center,int y,int width,int size,uint32_t color,const char *text,int max_lines)
{
    const int step=cloud_font_height(size)+2;int line_no=0;
    while(*text&&line_no<max_lines){char line[192];size_t n=cloud_line(line,text,width,size);if(!n)break;
        int measured=cloud_measure(line,size);cloud_top_label(center-measured/2,y+step*line_no,measured+2,size,color,line);
        text+=n;++line_no;}
    return step*line_no;
}
static int cloud_field(int x,int y,int width,const char *name,const char *value,const char *fallback,int rows)
{
    cloud_top_label(x,y,width,1,muted,name);
    const int top=y+cloud_font_height(1)+3;
    return top+cloud_wrap(x,top,width,2,ink,*value?value:fallback,rows);
}

static int cloud_fact(int x,int y,int width,const char *name,const char *value,const char *fallback,int rows)
{
    const int name_width=100;
    cloud_top_label(x,y,name_width-5,1,muted,name);
    return y+cloud_wrap(x+name_width,y,width-name_width,1,ink,*value?value:fallback,rows);
}

static const char *cloud_short_date(const char *iso,char short_date[32])
{
    return drive_cloud_local_stamp(iso,true,short_date)?short_date:"";
}
static const char *cloud_full_date(const char *iso,char date[32])
{
    return drive_cloud_local_stamp(iso,false,date)?date:"";
}

static void cloud_action(Rect rect,const char *text)
{
    if(text[0]=='B' && text[1]==' '){shortcut(rect,text);return;}
    PadButton keys[2];const char *caption;
    char join;
    size_t n=shortcut_buttons(text,keys,&caption,&join);
    if(!n)caption=text;
    else if(render_wiimote)n=input_remote_shortcut(keys,n,join);
    const int label_width=cloud_measure(caption,2),badge_width=n?pad_width(keys[0])+(caption[0]?7:0):0;
    const int total=label_width+badge_width;
    Icon icon=shortcut_icon(text);
    if(rect.w<total+29)icon=ICON_NONE;
    int left=rect.x+(rect.w-total-(icon?22:0))/2;
    if(left<rect.x+3)left=rect.x+3;
    const int text_x=left+(icon?22:0);
    glossy_button_state(rect,false);
    if(icon)action_icon(left,rect.y+(rect.h-16)/2,2,icon,accent);
    if(n) {
        draw_pad_button(text_x,rect.y+(rect.h-22)/2,keys[0],pad_colors(false));
        cloud_top_label(text_x+badge_width,rect.y+(rect.h-cloud_font_height(2))/2,
                        rect.x+rect.w-text_x-badge_width-3,2,ink,caption);
    } else cloud_top_label(text_x,rect.y+(rect.h-cloud_font_height(2))/2,
                           rect.x+rect.w-text_x-3,2,ink,caption);
}

/* Validated and filtered once on the worker, no resize or I/O during paint. */
static void draw_cloud_mii_picture(const uint8_t *rgba,int x,int y,int side,uint32_t background) {
    if(!rgba)return;
    for(int row=0;row<side;++row)for(int col=0;col<side;++col) {
        const uint8_t *p=rgba+((size_t)row*side+col)*4;
        if(!p[3])continue;
        uint32_t color=((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|255;
        horizontal(x+col,y+row,1,icon_mix(background,color,p[3]));
    }
}
static void draw_cloud_overview(const DriveView *d,size_t i)
{
    const int x=606,width=224;
    int y=194;
    const uint8_t *avatar=drive_cloud_mii(i,44);const bool bundle=!avatar&&drive_cloud_account_pack(i);
    const int image=avatar||bundle?44:0;
    if(image){if(avatar)draw_cloud_mii_picture(avatar,x+width-image,y,image,cream);else action_icon(x+width-image,y,5,ICON_ACCOUNT_PACK,accent);}
    /* Keep a dedicated action row and reserve room for every fact. */
    const int step=cloud_font_height(1)+2;
    int name_lines=(cloud_inspect.y-y-7)/step-6;
    if(name_lines<1)name_lines=1;
    if(name_lines>3)name_lines=3;
    if(image&&name_lines>2)name_lines=2;
    int name_height=cloud_wrap(x,y,width-(image?image+8:0),2,ink,d->files[i],name_lines);
    y+=(name_height>image?name_height:image)+6;
    horizontal(x,y-3,width,border);
    y=cloud_fact(x,y,width,drive_cloud_size_caption(i,false),drive_cloud_size_value(i),cc_text(CC_TX_UNAVAILABLE_0629),1);
    y=cloud_fact(x,y,width,cc_text(CC_TX_SOURCE_0729),d->uploaded_from[i],cc_text(CC_TX_NOT_RECORDED_0645),2);
    char date[32];
    y=cloud_fact(x,y,width,cc_text(CC_TX_UPLOAD_0996),cloud_short_date(d->uploaded_utc[i],date),cc_text(CC_TX_NOT_RECORDED_0644),1);
    y=cloud_fact(x,y,width,cc_text(CC_TX_EDITED_0381),cloud_short_date(d->modified_utc[i],date),cc_text(CC_TX_NOT_RECORDED_0644),1);
    cloud_fact(x,y,width,cc_text(CC_TX_UPDATED_0143),cloud_short_date(d->updated_utc[i],date),cc_text(CC_TX_NOT_RECORDED_0644),1);
}
static void cloud_panel(Rect r,bool active)
{
    card(r,active?accent:border,cream);
    pill((Rect){r.x+4,r.y+4,r.w-8,29},8,icon_mix(cream,accent,active?44:23));
    pill((Rect){r.x+8,r.y+35,r.w-16,1},0,icon_mix(cream,accent,active?104:51));
    if(active)pill((Rect){r.x+2,r.y+10,3,15},1,accent);
}

static void cloud_clock_text(CloudCivil c,bool valid,char out[16])
{
    char time[8],period[3];
    if(!status_clock_text(clock_mode==CLOCK_12H?CLOCK_12H:CLOCK_24H,(unsigned)c.hour,(unsigned)c.minute,valid,time,period)){
        snprintf(out,16,"--:--");return;}
    snprintf(out,16,"%s%s%s",time,*period?" ":"",period);
}
static void draw_cloud_zone_controls(const UiView *view,int y)
{
    CloudZonePreference pref=drive_timezone();char zone[100];drive_timezone_label(pref,cc_language_mode(),zone,sizeof(zone));
    static const CcTextId titles[]={CC_TX_CLOUD_TZ_TITLE,CC_TX_CLOUD_TZ_MINUS15,CC_TX_CLOUD_TZ_PLUS15};
    static const PadButton buttons[]={PAD_X,PAD_LEFT,PAD_RIGHT};
    for(unsigned i=0;i<3;i++){
        Rect r=cloud_zone_rect(i,y);card(r,border,cream);
        draw_pad_button(r.x+7,r.y+17,buttons[i],pad_colors(false));
        int left=r.x+35,w=r.w-42;
        if(!i){fit_label(left,r.y+7,w,1,muted,cc_text(titles[i]));fit_label(left,r.y+31,w,2,ink,zone);}
        else centered_notch_label(left+w/2,left,left+w,r.y+21,1,ink,cc_text(titles[i]));
    }
    /* Vertical two clocks, side-by-side text only within each row. Fixed/region
       values come from UTC plus actual DST rules, never guessed from a local date. */
    Rect first=cloud_zone_rect(0,y),last=cloud_zone_rect(2,y);int width=last.x+last.w-first.x;
    CloudZoneComparison clocks=drive_timezone_comparison(pref);
    char local[16],selected[16],diff[24];
    cloud_clock_text(clocks.console,clocks.console_valid,local);
    cloud_clock_text(clocks.selected,clocks.selected_valid,selected);
    if(clocks.difference_valid){char offset[10];cloud_offset_text(clocks.difference_minutes,offset);snprintf(diff,sizeof(diff),"%s",offset);}
    else snprintf(diff,sizeof(diff),"--:--");
    const char *names[]={cc_text(CC_TX_CLOUD_TZ_CLOCK_CONSOLE),cc_text(CC_TX_CLOUD_TZ_CLOCK_ZONE),cc_text(CC_TX_CLOUD_TZ_DIFFERENCE)};
    const char *values[]={local,selected,diff};
    const int step=cloud_font_height(1)+3;
    for(int row=0;row<3;row++){
        int top=y+62+row*step;fit_label(first.x+8,top,width-118,1,muted,names[row]);
        int value_width=cloud_measure(values[row],1);
        cloud_top_label(last.x+last.w-8-value_width,top,value_width+4,1,row==2?accent:ink,values[row]);
    }
    fit_label(first.x,y+62+3*step,width,1,muted,view->cloud_timezone_unsaved?cc_text(CC_TX_APPLIED_FOR_THIS_SESSION_ONLY_COULD_NO_0172):drive_timezone_hint());
}
static void cloud_empty_state(Rect box,Icon icon,const char *title,const char *detail)
{
    int center=box.x+box.w/2,y=box.y+box.h/2-51;
    action_icon(center-20,y,5,icon,accent);
    centered_notch_label(center,box.x+8,box.x+box.w-8,y+47,2,ink,title);
    centered_notch_label(center,box.x+8,box.x+box.w-8,y+76,1,muted,detail);
}

/* The deletion receipt owns its progress pixels, never the global motion
 * array (which also paints the notch and underlying library). */
static bool cloud_trash_visible(const UiView *view)
{
    return view->cloud&&view->cloud_progress==2&&!view->queue_open&&!view->settings_open&&
        !view->alerts_modal&&!view->offer_open&&!view->drop_plan&&!view->delete_dialog&&
        !view->resting&&!view->workspace_nav&&!view->drive_rename_open&&!view->upload_prompt_step;
}
static void draw_cloud_progress(const UiView *view,const DriveView *d)
{
    draw_proto_shell(view,2);
    draw_notch(view);
    bool trash=view->cloud_progress==2;
    Rect panel=pane_rect(compact_drawer,trash?cloud_trash_panel:cloud_progress_panel);
    card(panel,border,cream);
    int center=panel.x+panel.w/2;
    bool active=trash?d->trash_state==CLOUD_TRASH_RUNNING:d->transfer;
    bool success=trash?d->trash_state==CLOUD_TRASH_OK:!active&&d->transfer_outcome==2;
    const char *caption=trash?cc_text(active?(d->trash_checking?CC_TX_TRASH_CHECKING:CC_TX_CLOUD_TRASH_ACTIVE):success?CC_TX_CLOUD_TRASH_OK:CC_TX_CLOUD_TRASH_ERROR):
        cc_text(active?d->transfer_cancelling?CC_TX_CLOUD_CANCEL_ACTIVE:d->transfer_bytes?CC_TX_CLOUD_UPLOADING:CC_TX_CLOUD_PREPARING:
        success?CC_TX_CLOUD_DONE:CC_TX_CLOUD_RESULT);
    if(trash) {
        const uint32_t tone=active?accent:success?green:theme_error();
        pill((Rect){center-36,panel.y+15,72,72},28,icon_mix(cream,tone,53));
        action_icon(center-20,panel.y+31,5,active?ICON_TRASH:success?ICON_CHECK:ICON_INFO,tone);
        /* Empty track: motion is composited after the actual scene is ready. */
        pill((Rect){center-124,panel.y+176,248,8},4,icon_mix(cream,tone,28));
    }else cloud_cue((Rect){center-20,panel.y+27,40,57},false,active&&!d->transfer_cancelling,accent);
    centered_notch_label(center,panel.x+18,panel.x+panel.w-18,panel.y+97,3,ink,caption);
    centered_notch_label(center,panel.x+18,panel.x+panel.w-18,panel.y+138,2,muted,
        trash?d->trash_name:(d->item_name[0]?d->item_name:d->transfer_label));
    if(trash){
        if(!active){
            if(!success){
                char stat[100];const char *phase=drive_trash_phase_label();
                if(d->trash_http>0)snprintf(stat,sizeof(stat),"%s / HTTP %ld",phase,d->trash_http);
                else if(d->trash_transport)snprintf(stat,sizeof(stat),"%s / CURL %d",phase,d->trash_transport);
                else snprintf(stat,sizeof(stat),"%s / %s",phase,cc_text(CC_TX_TRASH_NO_HTTP));
                centered_notch_label(center,panel.x+18,panel.x+panel.w-18,panel.y+193,1,theme_error(),stat);
                const char *reply=drive_trash_reply_label();char safe[116];
                const char *status=*d->trash_status&&strcmp(reply,d->trash_status)?d->trash_status:"";
                snprintf(safe,sizeof(safe),"%s%s%s",reply,*status&&*reply?" / ":"",status);
                int next=panel.y+209;
                if(*safe)next+=cloud_center_wrap(center,next,panel.w-48,1,muted,safe,1);
                const char *message=drive_trash_message_label();
                if(*message)next+=cloud_center_wrap(center,next,panel.w-48,1,muted,message,1);
                cloud_center_wrap(center,next+2,panel.w-48,1,ink,drive_trash_result_message(),2);
            }else cloud_center_wrap(center,panel.y+195,panel.w-48,1,muted,drive_trash_result_message(),2);
        }else centered_notch_label(center,panel.x+18,panel.x+panel.w-18,panel.y+199,1,muted,
            cc_text(d->trash_checking?CC_TX_TRASH_CHECKING:CC_TX_TRASH_WAIT_CONFIRM));
    }
    if(!trash && active && !d->transfer_cancelling){
        if(d->transfer_bytes){
            char size[48],stat[96];file_browser_size(size,sizeof(size),d->transfer_bytes);
            snprintf(stat,sizeof(stat),"%u%%  /  %s",d->percent,size);
            progress_bar((Rect){panel.x+66,panel.y+176,panel.w-132,8},d->percent,accent);
            centered_notch_label(center,panel.x+24,panel.x+panel.w-24,panel.y+192,1,muted,stat);
        }else skeleton_block((Rect){panel.x+66,panel.y+179,panel.w-132,10});
    }else if(!trash && !active)centered_notch_label(center,panel.x+18,panel.x+panel.w-18,panel.y+183,2,success?green:muted,cc_tr(d->transfer_result));
    centered_notch_label(center,panel.x+18,panel.x+panel.w-18,panel.y+(trash&&!active&&!success?305:238),1,muted,
        cc_text(trash?(active?CC_TX_TRASH_KEEP_RUNNING:CC_TX_TRASH_DONE_HINT):
                active?CC_TX_CLOUD_KEEP_RUNNING:CC_TX_CLOUD_PROGRESS_EXIT));
    cloud_action(pane_rect(compact_drawer,cloud_back),cc_text(trash&&!active?CC_TX_ONLINE_DONE_ACTION:CC_TX_B_BACK_0208));
    if(!trash&&active&&!d->transfer_cancelling)cloud_action(pane_rect(compact_drawer,cloud_progress_cancel),cc_text(CC_TX_CLOUD_CANCEL_BUTTON));
}

static void cloud_skeleton_block(Rect area)
{
    const uint32_t tone=appearance_skeleton(appearance_material_palette(current_theme,dark_mode,solid_style),0);
    pill(area,6,tone);
#ifndef CREAM_PERF_BASELINE
    if(renderer&&!capture&&!(notch_options&NOTCH_REDUCE_MOTION)&&cloud_skeleton_count<CLOUD_SKELETON_LIMIT)
        cloud_skeletons[cloud_skeleton_count++]=area;
#endif
}
static void draw_cloud_library(const UiView *view,const DriveView *d)
{
    draw_proto_shell(view,2);
    draw_notch(view);
    const int x=pane_x(compact_drawer,168),w=840-x;
    label(x+1,82,482-x-12,1,muted,cc_text(CC_TX_GOOGLE_DRIVE_1256));
    label(x,101,482-x-12,3,ink,view->cloud_inspect?cc_text(CC_TX_FULL_DETAILS_0369):cc_text(CC_TX_CLOUD_0713));
    if(view->cloud_account_open){
        const DriveProfile *profile=drive_profile();
        Rect panel={x,139,w,281};card(panel,border,cream);
        if(profile)draw_drive_face(profile,x+22,164,64,beige,accent);
        fit_label(x+102,163,w-120,3,ink,profile&&profile->name[0]?profile->name:cc_text(CC_TX_GOOGLE_DRIVE_1256));
        fit_label(x+102,199,w-120,1,muted,cc_text(d->list_error||d->auth_error?CC_TX_OFFLINE_0940:CC_TX_SETUP_30));
        if(view->cloud_account_confirm){
            label(x+22,254,w-44,2,ink,cc_text(CC_TX_ACT_ACCOUNT_DETAILS));
            cloud_wrap(x+22,288,w-44,2,muted,cc_text(CC_TX_ACT_CHANGE_CONFIRM),4);
        }else draw_cloud_zone_controls(view,244);
        shortcut_id(cloud_profile_back(),CC_TX_B_BACK_0208);
        if(!d->busy&&!d->transfer)shortcut_id(cloud_profile_change,view->cloud_account_confirm?CC_TX_ACT_CHANGE_ACCEPT:CC_TX_ACT_CHANGE_ACCOUNT);
        return;
    }
    draw_drive_account_card((Rect){482,80,357,47},d->list_error||d->auth_error,true);
    if(!view->workspace_nav&&view->cloud_column==CLOUD_FOCUS_PROFILE)focus_line(cloud_profile_rect());
    const char *locations[] = {cc_text(CC_TX_SAVES_0748),cc_text(CC_TX_MEDIA_0615),cc_text(CC_TX_ACCOUNTS_0336),cc_text(1800)};
    const Icon icons[] = {ICON_SAVE,ICON_PHOTO,ICON_INFO,ICON_INFO};
    const bool loading=drive_cloud_loading()||cloud_waiting_workspace(view,d);
    const unsigned requested=drive_cloud_library();
    const unsigned section=requested<DRIVE_LIB_COUNT?requested:DRIVE_LIB_SAVES;
    if(!loading && view->cloud_inspect && d->count && d->selected<d->count) {
        size_t i=d->selected;
        const int left=x+14,right=x+w/2+10,col=w/2-24;
        card((Rect){x,137,w,295},border,cream);
        const int step=cloud_font_height(2)+2,row=2*step+5;
        int name_lines=(432-151-9-(3*step+8)-row-(3*step+1))/step;
        if(name_lines<1)name_lines=1;
        if(name_lines>5)name_lines=5;
        const uint8_t *avatar=drive_cloud_mii(i,76);
        bool bundle=drive_cloud_account_pack(i);
        if(avatar)draw_cloud_mii_picture(avatar,x+w-14-76,151,76,cream);
        else if(bundle)action_icon(x+w-14-55,162,6,ICON_ACCOUNT_PACK,accent);
        if((avatar||bundle)&&name_lines>3)name_lines=3;
        int y=151+cloud_wrap(left,151,avatar||bundle?w-112:w-32,2,ink,d->files[i],name_lines)+9;
        if((avatar||bundle)&&y<235)y=235;
        int a=cloud_field(left,y,col,drive_cloud_size_caption(i,true),drive_cloud_size_value(i),cc_text(CC_TX_UNAVAILABLE_0629),1);
        int b=cloud_field(right,y,col,cc_text(CC_TX_SOURCE_DEVICE_0373),d->uploaded_from[i],cc_text(CC_TX_NOT_RECORDED_0645),2);
        y=(a>b?a:b)+8;
        char date[32];
        cloud_field(left,y,col,d->drive_created[i]?cc_text(CC_TX_CLOUD_UPLOAD_DRIVE_LOCAL):cc_text(CC_TX_CLOUD_UPLOAD_ORIGINAL_LOCAL),
                    cloud_full_date(d->uploaded_utc[i],date),cc_text(CC_TX_NOT_RECORDED_0644),1);
        cloud_field(right,y,col,cc_text(CC_TX_CLOUD_LAST_EDITED_LOCAL),cloud_full_date(d->modified_utc[i],date),cc_text(CC_TX_NOT_RECORDED_0644),1);
        y+=row;
        a=cloud_field(left,y,col,cc_text(CC_TX_CLOUD_UPDATE_LOCAL),cloud_full_date(d->updated_utc[i],date),cc_text(CC_TX_NOT_RECORDED_0644),1);
        b=cloud_field(right,y,col,cc_text(CC_TX_DEVICE_THAT_UPDATED_0374),d->updated_from[i],cc_text(CC_TX_NOT_RECORDED_0645),2);
        const int note_y=(a>b?a:b)+7;
        if(note_y+cloud_font_height(1)<422) {
            if(d->size_state[i]==CC_SIZE_PARTIAL)
                cloud_wrap(left,note_y,w-32,1,muted,cc_text(CC_TX_CLOUD_SIZE_PARTIAL_NOTE),1);
            else if(d->listed_contents[i]) {
                char summary[126];
                snprintf(summary,sizeof(summary),cc_text(CC_TX_LAST_LISTING_U_ITEMS_U_BACKUPS_1207),
                         d->contents_count[i],d->slot_count[i]);
                cloud_wrap(left,note_y,w-32,1,muted,summary,1);
            } else if(d->size_directory[i]&&d->size_state[i]==CC_SIZE_KNOWN)
                cloud_wrap(left,note_y,w-32,1,muted,cc_text(CC_TX_CLOUD_SIZE_SCOPE_NOTE),1);
            else if(d->kinds[i]==DRIVE_FOLDER)
                cloud_wrap(left,note_y,w-32,1,muted,cc_text(CC_TX_OPEN_FOLDER_TO_SEE_ITS_CONTENTS_AND_SL_0115),1);
            else if(d->details[i][0])cloud_wrap(left,note_y,w-32,1,muted,d->details[i],1);
        }
        cloud_action(pane_rect(compact_drawer,cloud_inspect_back),cc_text(CC_TX_B_BACK_0208));
        if(!d->list_error && !d->auth_error && !d->busy && d->kinds[i]!=DRIVE_FILE) {
            const bool folder=d->kinds[i]==DRIVE_FOLDER || d->kinds[i]==DRIVE_SAVE_FOLDER;
            cloud_action(pane_rect(compact_drawer,cloud_inspect_action),folder?cc_text(CC_TX_A_VIEW_CONTENTS_0099):cc_text(CC_TX_A_DOWNLOAD_0095));
            if(d->kinds[i]==DRIVE_SAVE_FOLDER)cloud_action(pane_rect(compact_drawer,cloud_inspect_download),cc_text(CC_TX_X_DOWNLOAD_1118));
        }
        if(d->list_error)label(626,452,208,1,muted,cc_text(CC_TX_OFFLINE_READ_ONLY_0987));
        return;
    }
    char info[214];
    const char *folder=!loading&&d->page==DRIVE_CLOUD?d->folder:"";
    snprintf(info,sizeof(info),"CreamCloud / %s%s%.110s",locations[section],folder[0]?" / ":"",folder);
    fit_label(x+2,130,w-8,1,muted,info);
    const unsigned focus=view->workspace_nav?~0u:view->cloud_column;
    cloud_panel((Rect){compact_drawer?48:167,154,compact_drawer?128:112,280},focus==CLOUD_FOCUS_LOCATIONS);
    fit_label(x+7,167,compact_drawer?114:98,1,ink,cc_text(CC_TX_LOCATIONS_1038));
    for (unsigned i=0;i<DRIVE_LIB_COUNT;++i) {
        Rect row=cloud_location_tab(i);
        const bool pending=focus==CLOUD_FOCUS_LOCATIONS && i==view->cloud_location;
        shortcut_state(row,locations[i],i==section || pending);
        if(pending)pill((Rect){row.x+12,row.y+row.h-5,row.w-24,2},1,ink);
    }
    Rect files_panel=cloud_library_files;if(compact_drawer){files_panel.x=180;files_panel.w=410;}cloud_panel(files_panel,focus==CLOUD_FOCUS_FILES);
    snprintf(info,sizeof(info),cc_text(CC_TX_U_ITEMS_0029),(unsigned)d->count);
    if(d->more_files)snprintf(info,sizeof(info),"%u+",(unsigned)d->count);
    int count_width=loading?82:cloud_measure(info,1)+8;
    if(count_width>files_panel.w/2)count_width=files_panel.w/2;
    label(files_panel.x+8,164,files_panel.w-count_width-24,2,ink,cc_text(CC_TX_FILES_0186));
    if (!loading) fit_label(files_panel.x+files_panel.w-count_width-8,165,count_width,1,muted,info);
    else cloud_skeleton_block((Rect){files_panel.x+files_panel.w-83,165,70,9});
    if (loading) {
        for (size_t i=0;i<ROWS_SHOWN;++i) {
            Rect row=cloud_library_row(i);
            card(row,border,cream);
            cloud_skeleton_block((Rect){row.x+9,row.y+10,28,28});
            cloud_skeleton_block((Rect){row.x+49,row.y+10,row.w-80,11});
            cloud_skeleton_block((Rect){row.x+49,row.y+28,row.w/2,7});
        }
    } else if (!d->count) {
        const bool accounts=section==DRIVE_LIB_ACCOUNTS;
        Rect empty={files_panel.x+8,198,files_panel.w-16,224};
        if(d->list_error)cloud_empty_state(empty,ICON_INFO,cc_text(CC_TX_COULD_NOT_LOAD_0660),cc_text(CC_TX_PRESS_X_TO_RETRY_0811));
        else cloud_empty_state(empty,accounts?ICON_MII:section==DRIVE_LIB_MEDIA?ICON_EMPTY_MEDIA:section==DRIVE_LIB_DEBUG?ICON_INFO:ICON_FOLDER,
            cc_text(accounts?CC_TX_NO_BACKED_UP_ACCOUNTS_0943:CC_TX_NO_FILES_0936),
            cc_text(accounts?CC_TX_UPLOAD_AN_ACCOUNT_FROM_SAVED_GAMES_0995:CC_TX_YOUR_FILES_WILL_APPEAR_HERE_0177));
    } else {
        size_t first=sc_open(SC_CLOUD,(Rect){compact_drawer?187:292,198,compact_drawer?396:291,224},56,1,4,0,d->count,visible_start(d->selected));
        for (size_t row=0;row<(ROWS_SHOWN+sc_extra) && first+row<d->count;++row) {
            size_t i=first+row;
            Rect area=sc_box(cloud_library_row(row));
            bool folder=d->kinds[i]==DRIVE_FOLDER || d->kinds[i]==DRIVE_SAVE_FOLDER;
            card(area,i==d->selected?accent:border,i==d->selected?beige:cream);
            const uint8_t *avatar=drive_cloud_mii(i,40);
            if(avatar)draw_cloud_mii_picture(avatar,area.x+6,area.y+4,40,i==d->selected?beige:cream);
            else if(drive_cloud_account_pack(i))action_icon(area.x+8,area.y+5,4,ICON_ACCOUNT_PACK,accent);
            else if (folder) {
                pill((Rect){area.x+10,area.y+10,15,8},3,accent);
                pill((Rect){area.x+10,area.y+15,26,17},3,accent);
            } else action_icon(area.x+11,area.y+12,2,icons[section],accent);
            fit_label(area.x+54,area.y+9,area.w-63,2,ink,d->files[i]);
            char row_meta[216],row_date[32];
            const char *stamp=cloud_short_date(d->uploaded_utc[i],row_date);
            snprintf(row_meta,sizeof(row_meta),"%s%s%s%s · %.90s",
                d->size_state[i]==CC_SIZE_PARTIAL?"≥ ":"",drive_cloud_size_value(i),
                *stamp?" · ":"",stamp,cc_tr(d->details[i]));
            fit_label(area.x+54,area.y+29,area.w-63,1,muted,row_meta);
        }
    sc_close();
    }
    cloud_panel(cloud_library_details,focus==CLOUD_FOCUS_DETAILS);
    cloud_top_label(606,160,175,2,ink,cc_text(CC_TX_DETAILS_0368));

    if (loading) {
        cloud_skeleton_block((Rect){714,202,44,44});
        cloud_skeleton_block((Rect){606,263,186,13});
        cloud_skeleton_block((Rect){606,290,151,9});
    } else if (d->count && d->selected < d->count) {
        draw_cloud_overview(d,d->selected);
        if(!d->busy && !d->transfer)cloud_action(cloud_inspect,cc_text(CC_TX_ZR_VIEW_DETAILS_1159));
    } else if(d->transfer)cloud_wrap(606,188,220,1,ink,d->transfer_label,3);
    else cloud_empty_state((Rect){602,184,223,228},ICON_INFO,cc_text(CC_TX_SELECT_A_FILE_0923),"");
    cloud_action(pane_rect(compact_drawer,cloud_back),cc_text(CC_TX_B_BACK_0208));
    if (d->busy || d->transfer) {
        if(!d->transfer)fit_label(244,450,590,1,muted,loading?
            cc_text(CC_TX_LOADING_GOOGLE_DRIVE_CONTENTS_0266):cc_tr(d->status));
        return;
    }
    if(d->list_error || d->auth_error) {
        fit_label(pane_x(compact_drawer,244),451,470,1,theme_warning(),cc_text(d->auth_error?CC_TX_CLOUD_AUTH_ACTION:CC_TX_CLOUD_RETRY_HINT));
    }
    if (d->count && d->selected < d->count && !d->list_error && !d->auth_error && !drive_cloud_loading()) {
        const unsigned kind=d->kinds[d->selected];
        if (kind==DRIVE_FOLDER || kind==DRIVE_SAVE_FOLDER || kind==DRIVE_MEDIA || kind==DRIVE_ZIP)
            cloud_action(pane_rect(compact_drawer,cloud_primary),kind==DRIVE_FOLDER || kind==DRIVE_SAVE_FOLDER?cc_text(CC_TX_A_OPEN_FOLDER_0092):cc_text(CC_TX_A_DOWNLOAD_0095));
        if (!drive_cloud_media() && drive_name_available())cloud_action(pane_rect(compact_drawer,cloud_rename),cc_text(CC_TX_NAME_0042));
        if (drive_trash_available())cloud_action(pane_rect(compact_drawer,cloud_delete),cc_text(CC_TX_Y_DELETE_1142));
    }
    cloud_action(pane_rect(compact_drawer,cloud_refresh),cc_text(d->list_error||d->auth_error?CC_TX_CLOUD_RETRY:CC_TX_X_REFRESH_1117));
}

static const struct { CcTextId kind,text; int key; } rest_hints[]={
    {CC_TX_TIP_0237,CC_TX_VIEW_TRANSFERS_AND_ALERTS_WITHOUT_LEAV_1053,PAD_MINUS},
    {CC_TX_FUN_FACT_0341,CC_TX_THE_GAMEPAD_AND_TV_CAN_DISPLAY_DIFFERE_0385,-1},
    {CC_TX_JOKE_BREAK_0736,CC_TX_WHAT_S_COFFEE_ON_A_LAN_IT_CONNECTS_TO_1195,-1},
    {CC_TX_TIP_0237,CC_TX_PAUSE_OR_RESUME_MUSIC_WITHOUT_LEAVING_0752,PAD_X},
    {CC_TX_FUN_FACT_0341,CC_TX_A_LOCAL_NETWORK_CONNECTS_YOUR_DEVICES_1040,-1},
    {CC_TX_JOKE_BREAK_0736,CC_TX_THE_WII_U_NEVER_SLEEPS_IT_SAVES_WITH_I_0538,-1},
    {CC_TX_TIP_0237,CC_TX_OPEN_VOLUME_PRESS_TWICE_TO_MUTE_0113,PAD_A},
    {CC_TX_TIP_0237,CC_TX_WITH_VOLUME_OPEN_USE_LEFT_OR_RIGHT_0290,PAD_LEFT},
    {CC_TX_TIP_0237,CC_TX_THE_JUKEBOX_PLAYS_SD_TRACKS_WITHOUT_IM_0551,PAD_B},
    {CC_TX_TIP_0237,CC_TX_IN_THE_JUKEBOX_RETURN_TO_THE_LIBRARY_W_0409,PAD_ZR},
    {CC_TX_TIP_0237,CC_TX_YOU_CAN_OPEN_THE_NOTCH_EVEN_WITH_THE_G_0802,PAD_MINUS},
    {CC_TX_TIP_0237,CC_TX_WII_REMOTE_POINT_AND_PRESS_A_USE_TO_OP_1096,-1},
    {CC_TX_FUN_FACT_0341,CC_TX_THUMBNAILS_ARE_CACHED_FOR_FASTER_LOADI_0560,-1},
    {CC_TX_TIP_0237,CC_TX_ENABLE_REPEAT_TO_HEAR_THE_SAME_TRACK_A_0136,PAD_ZR},
    {CC_TX_TIP_0237,CC_TX_NEXT_TRACK_USE_THE_OTHER_SHOULDER_BUTT_0772,PAD_R},
    {CC_TX_TIP_0237,CC_TX_LCD_CHORD_WAKE,-1},
    {CC_TX_FUN_FACT_0341,CC_TX_IMPORTED_MUSIC_STAYS_IN_CREAMCLOUD_EVE_0545,-1},
    {CC_TX_JOKE_BREAK_0736,CC_TX_MY_EMERGENCY_BACKUP_IS_A_DOUBLE_ESPRES_0601,-1}
};

static void rest_phase(uint64_t elapsed,bool reduce,unsigned *frame,unsigned *hint)
{
    const unsigned frame_count=REST_ART_COLS*REST_ART_ROWS;
    unsigned n=(unsigned)(elapsed%REST_HINT_MS)/REST_ART_FRAME_MS;
    *frame=reduce||n>=frame_count?frame_count-1:n;
    *hint=(unsigned)(elapsed/REST_HINT_MS)%(sizeof(rest_hints)/sizeof(rest_hints[0]));
}

static void rest_center(int y,int max,int size,uint32_t color,const char *text)
{
    int width=(int)strlen(text)*6*size;
    TTF_Font *font=size==3?title_font:body_font;
    if(font)TTF_SizeUTF8(font,text,&width,NULL);
    if(width>max)width=max;
    fit_label((WIDTH-width)/2,y,width,size,color,text);
}

static void rest_sprite(unsigned frame,int x,int y)
{
    if(!rest_art)return;
    const unsigned stride=REST_ART_COLS*REST_ART_SIDE*4;
    const uint8_t *src=rest_art+(size_t)(frame/REST_ART_COLS*REST_ART_SIDE)*stride+
        frame%REST_ART_COLS*REST_ART_SIDE*4;
    for(int j=0;j<REST_ART_SIDE;++j,src+=stride) {
        uint32_t *dst=canvas+(y+j)*WIDTH+x;
        for(int i=0;i<REST_ART_SIDE;++i) {
            const uint8_t *pixel=src+4*i;
            const unsigned alpha=pixel[3];
            if(alpha) {
                const uint32_t color=(uint32_t)pixel[0]<<24|(uint32_t)pixel[1]<<16|(uint32_t)pixel[2]<<8|255u;
                if(capture) {
                    if(alpha>=128)horizontal(x+i,y+j,1,color);
                } else dst[i]=alpha==255?color:over_text(dst[i],color,alpha);
            }
        }
    }
}

static void draw_rest_lcd_control(const UiView *view,uint32_t base,uint32_t halo,uint32_t light)
{
    if(view->queue_open)return;
    const unsigned cover=rest_lid_coverage(view,OSGetSystemTime());
    if(!capture)rest_last_lid=cover;
    const Rect r=rest_lcd_button;
    const uint32_t rim=view->gamepad_control?halo:icon_mix(base,halo,97);
    pill(r,13,rim);
    pill((Rect){r.x+1,r.y+1,r.w-2,r.h-2},12,base);
    if(!renderer || capture)
        rest_glyph_draw(NULL,true,r.x+(r.w-EYE_MASK_W)/2,r.y+(r.h-EYE_MASK_H)/2,cover,light,0,0);
    if(view->wiimote_control){
        fit_label(773,93,76,1,light,cc_text(CC_TX_GAMEPAD_ONLY_0983));
    }else{
    const int left=pad_width(PAD_L3),right=pad_width(PAD_R3),legend_w=left+right+8;
    const int x=r.x+r.w-legend_w;
    const PadColors colors=pad_colors(false);
    draw_pad_button_as(x,r.y+r.h+3,PAD_L3,colors,ui_controller_style());
    fit_label(x+left,r.y+r.h+5,8,1,light,"+");
    draw_pad_button_as(x+left+8,r.y+r.h+3,PAD_R3,colors,ui_controller_style());
    }
    if(view->rest_display.phase==REST_DISPLAY_ASLEEP && !view->rest_display.wake_hint_until_ms)
        fit_label(460,94,290,1,light,cc_text(CC_TX_LCD_CHORD_WAKE));
}

static void rest_hint_button(int y,PadButton key,CcTextId id,uint32_t light)
{
    const char *text=cc_text(id);
    if(key!=PAD_Y && !visible_pad_button(key)) {
        const char *tip=key==PAD_R?cc_text(CC_TX_TAP_NEXT_OR_PREVIOUS_TO_CHANGE_TRACKS_1025):
            (id==CC_TX_IN_THE_JUKEBOX_RETURN_TO_THE_LIBRARY_W_0409 || id==CC_TX_THE_JUKEBOX_PLAYS_SD_TRACKS_WITHOUT_IM_0551)?cc_text(CC_TX_TAP_RETURN_TO_LIBRARY_IN_THE_JUKEBOX_1026):
            cc_text(CC_TX_TAP_REPEAT_TO_HEAR_THE_SAME_TRACK_AGAI_1027);
        rest_center(y+3,610,2,light,tip);return;
    }
    const bool both=key==PAD_LEFT;
    const int badge=pad_width(key)+(both?pad_width(PAD_RIGHT)+5:0);
    int measured=(int)strlen(text)*10;
    if(body_font)TTF_SizeUTF8(body_font,text,&measured,NULL);
    if(measured>608-badge-10)measured=608-badge-10;
    const int x=(WIDTH-(badge+10+measured))/2;
    if(key==PAD_Y)draw_pad_button_as(x,y,key,pad_colors(false),CONTROL_WIIU);
    else draw_pad_button(x,y,key,pad_colors(false));
    if(both)draw_pad_button(x+pad_width(key)+5,y,PAD_RIGHT,pad_colors(false));
    /* Tips sit on a dark surface in both app themes. */
    fit_label(x+badge+10,y+3,measured+2,2,light,text);
}

static void player_repeat_glyph(int x,int y,uint32_t tone)
{
    action_icon(x-12,y-12,3,ICON_REPEAT,tone);
}
static void rest_player_button(Rect r,PadButton key,const char *caption,bool active)
{
    card(r,active?accent:border,active?beige:cream);
    const bool badge=visible_pad_button(key);
    if(badge)draw_pad_button(r.x+8,r.y+8,key,pad_colors(active));
    const int pad=badge?pad_width(key)+18:9, left=r.x+pad;
    const int cx=(left+r.x+r.w)/2-1,cy=r.y+r.h/2;
    if(key==PAD_L || key==PAD_R) {
        player_skip_glyph(cx,cy,key==PAD_R,ink);
    } else if(key==PAD_X) {
        if(audio_paused_music())action_icon(cx-8,cy-8,2,ICON_PLAY,ink);
        else player_pause_glyph(cx,cy,ink);
    } else if(key==PAD_A) {
        action_icon(left+12,cy-8,2,ICON_SPEAKER,ink);
        if(badge)fit_label(left-3,cy-6,17,1,accent,"2x");
        char vol[12];snprintf(vol,sizeof(vol),"%d%%",audio_level(0));
        fit_label(left+34,cy-7,r.x+r.w-left-37,1,ink,active?cc_text(CC_TX_0_1258):vol);
        if(active)for(int i=-7;i<=7;++i)horizontal(left+20+i,cy+i,2,accent);
    } else if(key==PAD_ZR) {
        const uint32_t tone=active?accent:ink;
        player_repeat_glyph(cx,cy,tone);
        if(active)pill((Rect){r.x+r.w-9,r.y+5,4,4},2,accent);
    } else if(key==PAD_B) {
        action_icon(left+1,cy-8,2,ICON_SPEAKER,ink);
        fit_label(left+22,cy-7,r.x+r.w-left-24,1,ink,cc_text(CC_TX_JUKEBOX_0907));
    }
    (void)caption;
}

static void draw_rockola(const UiView *view)
{
    card(rockola_frame,icon_mix(border,accent,90),cream);
    pill((Rect){50,82,754,52},12,icon_mix(cream,accent,29));
    action_icon(64,96,3,ICON_SPEAKER,accent);
    fit_label(102,86,480,3,ink,cc_text(CC_TX_JUKEBOX_0907));
    char tally[26];snprintf(tally,sizeof(tally),"%u",(unsigned)audio_rockola_count());
    pill((Rect){689,93,100,28},10,beige);
    fit_label(701,99,74,2,accent,tally);
    const char *folder=audio_picker_folder();
    fit_label(102,114,580,1,muted,*folder?folder:cc_text(CC_TX_SD_UNAVAILABLE_0913));
    size_t count=audio_rockola_count(), first=sc_open(SC_ROCKOLA,(Rect){52,147,750,UI_ROCKOLA_ROWS*49-6},49,1,UI_ROCKOLA_ROWS,0,count,ui_rockola_first(view->rest_rockola_cursor,count));
    for(size_t i=0;i<UI_ROCKOLA_ROWS+sc_extra && first+i<count;++i){
        size_t index=first+i;Rect row=sc_box(rockola_row(i));bool focus=index==view->rest_rockola_cursor;
        MusicPickerKind kind=audio_rockola_kind(index);
        bool system=audio_rockola_is_builtin(index),directory=kind==MUSIC_PICK_FOLDER;
        unsigned flags=audio_rockola_flags(index);
        bool favorite=(flags&AUDIO_ROCKOLA_FAVORITE)!=0,excluded=(flags&AUDIO_ROCKOLA_EXCLUDED)!=0;
        card(row,focus?accent:border,focus?beige:background);
        int start=row.x+12;
        if(system||directory){pill((Rect){row.x+6,row.y+5,34,row.h-10},8,icon_mix(cream,accent,excluded?20:46));
            if(directory)action_icon(row.x+15,row.y+13,2,ICON_FOLDER,accent);
            else if(!rest_brand_cup_draw(NULL,(Rect){row.x+7,row.y+6,32,32},100,ink,accent))action_icon(row.x+15,row.y+13,2,ICON_SPEAKER,accent);
            start=row.x+49;
        }
        fit_label(start,row.y+10,directory?row.x+row.w-140-start:row.x+row.w-343-start,2,excluded?muted:ink,audio_rockola_name(index));
        if(directory)fit_label(row.x+row.w-116,row.y+14,100,1,muted,cc_text(CC_TX_FOLDER_0274));
        else{
            Rect tag={row.x+row.w-335,row.y+8,80,27};
            pill(tag,8,icon_mix(cream,accent,system?31:17));
            fit_label(tag.x+8,tag.y+7,tag.w-16,1,muted,system?cc_text(CC_TX_SYSTEM_0980):cc_text(music_picker_kind_text(kind)));
            Rect fav=rockola_favorite(row),excl=rockola_exclude(row);
            card(fav,favorite?accent:border,favorite?icon_mix(cream,accent,36):cream);
            draw_favorite_star(fav.x+7,fav.y+6);
            fit_label(fav.x+29,fav.y+10,fav.w-33,1,favorite?accent:muted,favorite?cc_text(CC_TX_ROCKOLA_FAVORITE):cc_text(CC_TX_ROCKOLA_MARK));
            card(excl,excluded?accent:border,excluded?icon_mix(cream,accent,36):cream);
            action_icon(excl.x+6,excl.y+8,2,excluded?ICON_CHECK:ICON_STOP,excluded?accent:muted);
            fit_label(excl.x+25,excl.y+10,excl.w-29,1,ink,excluded?cc_text(CC_TX_INCLUDE_0509):cc_text(CC_TX_EXCLUDE_0455));
        }
    }
    sc_close();
    if(!count)fit_label(68,186,724,2,muted,cc_text(CC_TX_NO_COMPATIBLE_TRACKS_0638));
    if(audio_picker_busy()){
        if(audio_picker_scanning())fit_label(56,392,734,1,muted,cc_text(CC_TX_READING_SD_FOLDER_0568));
        progress_bar((Rect){56,409,738,5},-1,accent);
    }else fit_label(56,400,734,1,muted,view->rest_music_notice[0]?view->rest_music_notice:cc_text(CC_TX_X_FAVORITE_Y_EXCLUDE_INCLUDE_A_PLAY_1110));
    shortcut_id(rockola_back,audio_picker_busy()?CC_TX_B_CANCEL_0207:CC_TX_B_BACK_0208);
    if(!audio_picker_busy()){
        if(audio_picker_has_parent())shortcut_id(rockola_parent,CC_TX_L_PARENT_FOLDER_0529);
        shortcut_id(rockola_library,CC_TX_ZR_RETURN_TO_LIBRARY_1160);
    }
}
static void draw_rest_order(const UiView *view)
{
    int dy=rest_order_offset(view,OSTicksToMilliseconds(OSGetSystemTime()),(notch_options&NOTCH_REDUCE_MOTION)!=0);
    Rect panel=rest_order_panel;panel.y+=dy;card(panel,accent,cream);
    fit_label(panel.x+17,panel.y+9,panel.w-116,2,ink,cc_text(CC_TX_MUSIC_ORDER_TITLE));
    const int keys=pad_width(PAD_A)+pad_width(PAD_B)+6;
    draw_pad_button(panel.x+panel.w-14-keys,panel.y+7,PAD_A,pad_colors(false));
    draw_pad_button(panel.x+panel.w-14-pad_width(PAD_B),panel.y+7,PAD_B,pad_colors(false));
    for(unsigned i=0;i<MUSIC_ORDER_COUNT;++i){
        Rect row=rest_order_row(i,dy);bool focus=i==view->rest_order_selected,current=i==(unsigned)audio_music_order();
        card(row,focus?accent:border,focus?beige:background);
        music_order_icon(row.x+23,row.y+18,(MusicOrder)i,focus?accent:ink);
        fit_label(row.x+49,row.y+10,row.w-85,2,ink,music_order_label((MusicOrder)i));
        if(current)action_icon(row.x+row.w-27,row.y+10,2,ICON_CHECK,accent);
    }
}
static const char *rest_controller_name(unsigned kind)
{
    switch(kind){case 1:return cc_text(CC_TX_WII_REMOTE_1283);case 2:return cc_text(CC_TX_WII_U_PRO_CONTROLLER_1284);
        case 3:return cc_text(CC_TX_CLASSIC_CONTROLLER_0591);default:return cc_text(CC_TX_CONTROLLER_0590);}
}
static void draw_rest_controllers(const UiView *view)
{
    dim_zone((Rect){0,0,WIDTH,HEIGHT},background,132);
    card(rest_controller_panel,accent,cream);
    fit_label(194,112,466,3,ink,cc_text(CC_TX_POWER_MANAGEMENT));
    fit_label(194,136,466,1,muted,cc_text(CC_TX_REST_CONTROLLER_HINT));
    for(unsigned i=0;i<5;++i){
        Rect row=rest_controller_row(i);bool enabled=!i||(view->rest_controller_mask&(1u<<(i-1)));
        bool focus=view->rest_controller_cursor==i&&enabled;
        card(row,focus?accent:border,focus?beige:background);
        if(!i){
            fit_label(row.x+12,row.y+6,345,2,ink,cc_text(CC_TX_REST_AUTO_DISCONNECT));
            fit_label(row.x+12,row.y+24,345,1,muted,cc_text(CC_TX_REST_AUTO_DISCONNECT_HINT));
            setting_switch((Rect){row.x+row.w-66,row.y+6,52,28},appearance_material_palette(current_theme,dark_mode,solid_style),view->rest_disconnect_on_sleep,true);
        }else {
            char name[120];snprintf(name,sizeof name,"%u · %s",i,enabled?rest_controller_name(view->rest_controller_kinds[i-1]):cc_text(CC_TX_REST_CONTROLLER_UNCONNECTED));
            action_icon(row.x+10,row.y+12,2,ICON_GAMEPAD,enabled?accent:muted);
            fit_label(row.x+37,row.y+11,row.w-180,2,enabled?ink:muted,name);
            if(enabled)fit_label(row.x+row.w-143,row.y+11,128,1,muted,cc_text(CC_TX_REST_DISCONNECT));
        }
    }
    shortcut_id(rest_controller_back,CC_TX_B_BACK_0208);
    if(view->settings_notice[0])fit_label(327,391,330,1,muted,cc_tr(view->settings_notice));
    if(view->rest_disconnect_target){
        card((Rect){195,208,464,171},accent,cream);
        fit_label(215,223,424,3,ink,cc_text(CC_TX_REST_DISCONNECT_ASK));
        fit_label(215,259,424,1,muted,cc_text(CC_TX_REST_DISCONNECT_HINT));
        char name[120];snprintf(name,sizeof name,"%u · %s",view->rest_disconnect_target,rest_controller_name(view->rest_controller_kinds[view->rest_disconnect_target-1]));
        fit_label(215,281,424,2,accent,name);
        shortcut_id(rest_disconnect_no,CC_TX_B_CANCEL_0207);
        card(rest_disconnect_yes,accent,beige);
        fit_label(rest_disconnect_yes.x+12,rest_disconnect_yes.y+12,rest_disconnect_yes.w-24,1,ink,cc_text(CC_TX_REST_DISCONNECT));
    }
}
static void draw_rest_volume(const UiView *view)
{
    card(rest_volume_panel,accent,cream);
    card(rest_volume_down,border,beige);card(rest_volume_up,border,beige);
    draw_pad_button(rest_volume_down.x+(rest_volume_down.w-pad_width(PAD_LEFT))/2,rest_volume_down.y+6,PAD_LEFT,pad_colors(false));
    draw_pad_button(rest_volume_up.x+(rest_volume_up.w-pad_width(PAD_RIGHT))/2,rest_volume_up.y+6,PAD_RIGHT,pad_colors(false));
    const int vol=audio_level(0);
    draw_audio_slider(rest_volume_track,(unsigned)vol,true,accent);
    char msg[88];snprintf(msg,sizeof(msg),cc_text(CC_TX_VOLUME_D_S_1086),vol,audio_music_silenced()?cc_text(CC_TX_MUTED_1189):"");
    fit_label(264,286,334,2,ink,msg);
    draw_direction_caption(264,325,334,PAD_LEFT,PAD_RIGHT,cc_text(CC_TX_ADJUST_A_2_MUTE_0153),muted);
}

static void music_time_text(char text[24],uint32_t ms){unsigned sec=ms/1000u;snprintf(text,24,"%u:%02u",sec/60,sec%60);}
static void draw_rest_seek(const UiView *view){
    uint32_t pos=0,duration=0;if(!audio_music_timeline(&pos,&duration)||audio_loop_music())return;
    if(view->audio_slider_active==5)pos=(uint32_t)((uint64_t)duration*view->rest_seek_preview/100u);
    card(rest_seek_panel,accent,cream);char a[24],b[24],text[74];music_time_text(a,pos);music_time_text(b,duration);
    snprintf(text,sizeof text,"%s / %s",a,b);fit_label(rest_seek_panel.x+17,rest_seek_panel.y+8,220,2,ink,text);
    fit_label(rest_seek_panel.x+235,rest_seek_panel.y+8,267,1,muted,cc_text(CC_TX_MUSIC_SEEK));
    draw_audio_slider(rest_seek_track,(unsigned)((uint64_t)pos*100u/duration),true,accent);
    draw_direction_caption(rest_seek_panel.x+17,rest_seek_panel.y+51,rest_seek_panel.w-34,PAD_LEFT,PAD_RIGHT,cc_text(CC_TX_MUSIC_SEEK_HINT),muted);
}
static void draw_rest_battery(const UiView *view)
{
    if(!view->resting || view->queue_open || view->offer_open)return;
    const unsigned kind=view->controller_kind<4?view->controller_kind:4;
    const char *names[]={cc_text(CC_TX_WII_U_GAMEPAD_1282),cc_text(CC_TX_WII_REMOTE_1283),cc_text(CC_TX_WII_U_PRO_CONTROLLER_1284),cc_text(CC_TX_CLASSIC_CONTROLLER_0591),cc_text(CC_TX_CONTROLLER_0590)};
    const int charge=status_battery_segments(view->controller_battery,view->controller_battery_max,view->controller_battery_valid);

    const Rect r=rest_battery_badge;
    card(r,border,cream);
    // Wii Remote silhouette uses a tall rounded handle with D-pad; horizontal pads remain distinct.
    if(kind==1) {
        /* Upright Wii Remote: beveled shell, power lamp, actual cross,
           colored A, speaker perforations, two lower buttons and a player LED. */
        const int x=r.x+8,y=r.y+2;
        pill((Rect){x,y,16,31},4,ink);
        pill((Rect){x+1,y+1,14,29},3,cream);
        pill((Rect){x+3,y+3,3,2},1,theme_error());
        pill((Rect){x+6,y+5,3,7},1,ink);
        pill((Rect){x+4,y+7,7,3},1,ink);
        pill((Rect){x+5,y+13,5,5},2,accent);
        for(int i=0;i<3;++i)pill((Rect){x+4+3*i,y+19,1,2},0,muted);
        pill((Rect){x+5,y+22,3,3},1,ink);pill((Rect){x+9,y+22,3,3},1,ink);
        pill((Rect){x+4,y+27,3,2},1,accent);
    } else if(kind==2 || kind==3) {
        pill((Rect){r.x+6,r.y+10,24,17},7,ink);
        pill((Rect){r.x+9,r.y+15,8,3},1,cream);
        pill((Rect){r.x+12,r.y+12,3,9},1,cream);
        pill((Rect){r.x+22,r.y+15,4,4},2,cream);
    } else action_icon(r.x+5,r.y+8,2,kind==0?ICON_GAMEPAD:ICON_INFO,ink);
    fit_label(r.x+33,r.y+9,162,2,ink,names[kind]);
    const Rect cell={r.x+200,r.y+9,37,18};
    pill(cell,3,muted);
    pill((Rect){cell.x+2,cell.y+2,cell.w-4,cell.h-4},1,cream);
    pill((Rect){cell.x+cell.w,cell.y+5,3,6},1,muted);
    if(charge>=0)for(int i=0;i<4;++i) {
        const uint32_t shade=i<charge?(charge==1?theme_error():green):beige;
        pill((Rect){cell.x+4+i*7,cell.y+4,6,10},2,shade);
    } else fit_label(cell.x+10,cell.y+2,12,1,muted,cc_text(CC_TX_SYMBOL_1262));
    if(view->controller_charging){
        /* Keep the lightning within the battery, contrasting with the fill. */
        pill((Rect){cell.x+2,cell.y+2,cell.w-4,cell.h-4},1,icon_mix(cream,green,42));
        static const uint8_t bolt[12]={0x18,0x18,0x30,0x38,0x70,0x7e,0x3c,0x18,0x30,0x20,0x40,0x40};
        for(unsigned i=0;i<12;++i)for(unsigned j=0;j<7;++j)
            if(bolt[i]&(0x40u>>j))horizontal(cell.x+15+(int)j,cell.y+3+(int)i,1,ink);
    }
    /* Status only; controller management is in Settings. */
}

static void draw_rest(const UiView *view)
{
    const uint32_t night=icon_mix(0x161319FF,accent,46),glow=icon_mix(night,accent,70);
    const uint32_t light=icon_mix(0xFFF9EDFF,cream,32);
    for(int y=0;y<HEIGHT;++y) {
        const int distance=abs(y-187);
        const unsigned amount=distance>=256?0u:256u-(unsigned)distance;
        horizontal(0,y,WIDTH,icon_mix(night,glow,amount*amount/257));
    }
    draw_rest_lcd_control(view,night,glow,light);
    draw_rest_battery(view);
    unsigned frame,hint;
    rest_phase((uint64_t)OSTicksToMilliseconds(OSGetSystemTime()-view->rest_started),
         !rest_art || (notch_options&NOTCH_REDUCE_MOTION),&frame,&hint);
    if(!capture){rest_last_frame=frame;rest_last_hint=hint;}
    if(rest_art)rest_sprite(frame,(WIDTH-REST_ART_SIDE)/2,59);
    else {
        pill((Rect){376,104,102,102},51,glow);
        action_icon(398,127,6,ICON_CLOUD,light);
    }
    rest_center(222,720,3,light,cc_text(CC_TX_REST_MODE_0606));
    rest_center(250,742,2,light,cc_text(CC_TX_CREAMCLOUD_CONTINUES_WORKING_IN_THE_BA_0326));

    pill((Rect){104,276,646,69},16,night);
    pill((Rect){104,273,646,69},16,icon_mix(glow,accent,82));
    pill((Rect){105,274,644,67},15,icon_mix(night,accent,65));
    pill((Rect){121,284,4,14},2,icon_mix(light,accent,110));
    fit_label(135,283,474,1,light,cc_text(rest_hints[hint].kind));
    char sequence[16];
    const unsigned tips=(unsigned)(sizeof(rest_hints)/sizeof(rest_hints[0]));
    snprintf(sequence,sizeof(sequence),"%02u / %02u",hint+1,tips);
    fit_label(663,283,76,1,light,sequence);
    if(rest_hints[hint].key>=0)rest_hint_button(306,(PadButton)rest_hints[hint].key,rest_hints[hint].text,light);
    else rest_center(309,610,2,light,cc_text(rest_hints[hint].text));
    const int lane=150,start=(WIDTH-lane)/2;
    for(unsigned i=0;i<tips;++i) {
        const int x=start+(int)i*lane/(int)tips;
        const int width=start+(int)(i+1)*lane/(int)tips-x-3;
        pill((Rect){x,346,width,4},2,i==hint?light:glow);
    }

    const char *song=audio_current();
    const bool silent=audio_music_silenced(),loop=audio_loop_music(),output=audio_music_output_available(),has_music=audio_has_tracks() && output;
    pill((Rect){rest_player.x,rest_player.y+3,rest_player.w,rest_player.h},13,night);
    card(rest_player,icon_mix(border,accent,80),cream);
    pill((Rect){rest_player.x+7,rest_player.y+6,rest_player.w-14,45},9,icon_mix(cream,accent,17));
    pill((Rect){rest_player.x+18,rest_player.y+52,rest_player.w-36,1},0,border);
    draw_music_identity(rest_music_art);
    fit_label(133,367,318,1,muted,view->rest_music_notice[0]?cc_tr(view->rest_music_notice):audio_rockola_active()?(audio_rockola_builtin_active()?cc_text(CC_TX_JUKEBOX_SYSTEM_0909):cc_text(CC_TX_JUKEBOX_SD_0908)):cc_text(CC_TX_BACKGROUND_MUSIC_0622));
    uint32_t song_at=0,song_duration=0;const bool timeline=!loop&&audio_music_timeline(&song_at,&song_duration);
    fit_label(133,385,timeline?411:653,2,ink,song && *song?song:
        has_music?cc_text(CC_TX_NO_TRACK_SELECTED_0960):cc_text(CC_TX_LIBRARY_EMPTY_OPEN_THE_JUKEBOX_0214));
    pill((Rect){568,361,216,23},10,icon_mix(cream,accent,35));
    pill((Rect){579,369,7,7},3,silent || audio_paused_music()?muted:accent);
    fit_label(594,365,182,1,ink,!output?cc_text(CC_TX_AUDIO_UNAVAILABLE_0193):!has_music?cc_text(CC_TX_NO_TRACKS_0961):silent?cc_text(CC_TX_MUTED_0933):audio_paused_music()?cc_text(CC_TX_PAUSED_0408):audio_music_read_waiting()?cc_text(CC_TX_RETRYING_SD_0870):audio_music_buffering()?cc_text(CC_TX_REFILLING_AUDIO_0842):cc_text(CC_TX_PLAYING_MUSIC_0888));
    if(!renderer&&!audio_paused_music()&&!silent&&has_music){
        unsigned lv[AUDIO_SPECTRUM_BARS];audio_music_spectrum(lv);
        for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i){int h=2+(int)lv[i]*10/100;if(h>12)h=12;pill((Rect){462+(int)i*10,377-h,7,h},2,accent);}
    }
    if(timeline){
        char remain[24],time[64];music_time_text(remain,song_at<song_duration?song_duration-song_at:0);
        snprintf(time,sizeof time,"-%s",remain);
        pill(rest_seek_summary,8,icon_mix(cream,accent,25));
        fit_label(rest_seek_summary.x+12,rest_seek_summary.y+5,70,1,ink,time);
        if(visible_pad_button(PAD_Y)&&!view->wiimote_control)draw_pad_button(rest_seek_summary.x+80,rest_seek_summary.y+2,PAD_Y,pad_colors(false));
        progress_bar((Rect){rest_seek_summary.x+120,rest_seek_summary.y+9,116,6},(int)((uint64_t)song_at*100u/song_duration),accent);
    }
    if(has_music) {
        rest_player_button(rest_music_prev,PAD_L,NULL,false);
        rest_player_button(rest_music_play,PAD_X,NULL,false);
        rest_player_button(rest_music_next,PAD_R,NULL,false);
        rest_player_button(rest_music_mute,PAD_A,NULL,silent);
        rest_player_button(rest_music_loop,PAD_ZR,NULL,loop);
        card(rest_music_order,border,view->rest_order_phase?beige:cream);
        const PadButton order_key=view->wiimote_control?PAD_Y:PAD_ZL;
        const int badge=visible_pad_button(order_key)?pad_width(order_key)+7:0;
        music_order_glyph(rest_music_order.x+20,rest_music_order.y+20,accent);
        fit_label(rest_music_order.x+37,rest_music_order.y+12,rest_music_order.w-43-badge,1,ink,music_order_caption());
        if(badge)draw_pad_button(rest_music_order.x+rest_music_order.w-badge,rest_music_order.y+9,order_key,pad_colors(false));
    } else {
        const Rect controls={55,414,589,40};
        card(controls,border,icon_mix(cream,border,49));
        action_icon(83,424,2,ICON_SPEAKER,muted);
        fit_label(111,425,516,1,muted,!output?cc_text(CC_TX_AUDIO_UNAVAILABLE_RESTART_CREAMCLOUD_0194):cc_text(CC_TX_LIBRARY_EMPTY_OPEN_THE_JUKEBOX_TO_LIST_0215));
    }
    rest_player_button(rest_music_rockola,PAD_B,NULL,view->rest_rockola);
    if(view->rest_volume_open && has_music && !view->rest_rockola)draw_rest_volume(view);
    if(view->rest_seek_open && has_music && !view->rest_rockola)draw_rest_seek(view);
    if(view->rest_rockola)draw_rockola(view);
    else if(audio_picker_busy())progress_bar((Rect){55,463,743,4},-1,accent);
    if(view->rest_order_phase)draw_rest_order(view);
}

static void draw_page(const UiView *view)
{
    if(!view->save_panel)save_blur_ready=false;
#ifndef CREAM_PERF_BASELINE
    if (!capture) motion_count = 0;
#endif
    if(view->resting && !view->offer_open) {
        draw_rest(view);
        draw_notch(view);
        return;
    }
    const DriveView *drive=drive_view();
    char text[144];
    draw_app_wallpaper(appearance_material_palette(current_theme,dark_mode,solid_style),solid_style,current_wallpaper,false);
    /* Direct route: the updater owns its header/notch. Avoid painting the
       notch twice and going through the generic settings frame on entry. */
    if(view->settings_open && !view->cache_page && !view->queue_open && !view->offer_open &&
       view->settings_page==UI_UPDATE_PAGE){draw_update_settings(view);return;}
    draw_notch(view);
    if (view->offer_open) {
        card((Rect){81, 90, 692, 300}, accent, cream);
        label(115, 108, 624, 3, ink, view->offer.save ? cc_text(CC_TX_RECEIVE_THIS_WII_U_SAVE_1196) : cc_text(CC_TX_RECEIVE_THIS_FILE_1197));
        snprintf(text, sizeof(text), "%.75s · %s", view->offer.device, view->offer.address);
        label(115, 147, 624, 2, muted, text);
        char size[24];
        if (view->offer.bytes) {
            file_browser_size(size, sizeof(size), view->offer.bytes);
            snprintf(text, sizeof(text), "%.115s · %s", view->offer.file, size);
            fit_label(115, 172, 624, 2, ink, text);
        } else fit_label(115, 172, 624, 2, ink, view->offer.file);
        const char *actions[] = {cc_text(CC_TX_ACCEPT_ONCE_0132), cc_text(CC_TX_ACCEPT_THIS_SESSION_0129), cc_text(CC_TX_ALWAYS_ACCEPT_0130), cc_text(CC_TX_CANCEL_0254)};
        for (size_t i = 0; i < 4; ++i) {
            Rect row = offer_row(i);
            if (i == view->offer_selected) pill(row,12,theme_fill(0xEAD9C8FF,accent));
            action_icon(row.x + 10, row.y + 9, 2, i == 3 ? ICON_STOP : ICON_CHECK, accent);
            label(row.x + 38, row.y + 11, row.w - 52, 2, ink, actions[i]);
        }
        return;
    }
    if (view->settings_open && !view->queue_open) {
        draw_settings(view);
        return;
    }


    if (view->home || view->history) { draw_launcher(view); return; }
    if (view->files_open) { draw_files(view); return; }
    if(view->cloud && view->cloud_progress && !view->drive_rename_open) {
        draw_cloud_progress(view,drive);
        return;
    }
    if(cloud_waiting_workspace(view,drive)){
        draw_cloud_library(view,drive);
        return;
    }
    if(view->cloud && view->cloud_workspace && drive->page!=DRIVE_CLOUD && !drive->detail) {
        draw_proto_shell(view,2);
        label(169,82,500,1,muted,cc_text(CC_TX_GOOGLE_DRIVE_1256));
        label(169,102,500,3,ink,cc_text(CC_TX_CLOUD_0713));
        card((Rect){168,151,672,243},border,cream);
        action_icon(484,201,5,ICON_CLOUD,accent);
        cloud_wrap(212,258,592,2,ink,drive->busy?cc_text(CC_TX_OPENING_CLOUD_0117):cc_text(CC_TX_WAITING_FOR_THE_CLOUD_LIBRARY_0441),2);
        cloud_action(pane_rect(compact_drawer,cloud_back),cc_text(CC_TX_B_BACK_0208));
        return;
    }
    int inbox_tab=ui_received_tab(view);
    if (inbox_tab>=0) {
        shortcut_id(received_previous,CC_TX_L_1250);
        shortcut_id(received_next,CC_TX_R_1251);
        char incident_tab[48];
        snprintf(incident_tab,sizeof(incident_tab),cc_text(CC_TX_NOTIFICATIONS_U_0711),view->issue_count);
        const char *tabs[]={cc_text(CC_TX_RECEIVED_0850),cc_text(CC_TX_SENT_0412),incident_tab};
        for (int i=0;i<3;++i) shortcut_state(received_tabs[i],tabs[i],i==inbox_tab);
    }
    if (view->sent_open) { draw_queue(view); return; }
    if (view->issues_open) { draw_issues(view,false); return; }
    if(view->cloud && !view->drive_rename_open && cloud_empty_layout(drive)) {
        draw_proto_shell(view,2);
        draw_notch(view);
        label(169,82,500,1,muted,cc_text(CC_TX_GOOGLE_DRIVE_1256));
        label(169,102,500,3,ink,cc_text(CC_TX_CLOUD_0713));
        card((Rect){compact_drawer?48:168,151,compact_drawer?792:672,270},border,cream);
        action_icon(320,160,4,ICON_CLOUD,accent);
        label(368,166,408,2,ink,cc_text(CC_TX_LINK_GOOGLE_DRIVE_1072));
        fit_label(368,189,448,1,muted,cc_text(CC_TX_ACCESS_YOUR_SAVES_ACCOUNTS_AND_MEDIA_0122));
        shortcut_id(cloud_link,CC_TX_A_LINK_DRIVE_0100);
        draw_cloud_zone_controls(view,260);
        shortcut_id(pane_rect(compact_drawer,cloud_back),CC_TX_B_BACK_0208);
        return;
    }
    if (view->cloud && !view->drive_rename_open && cloud_library_layout(drive)) {
        draw_cloud_library(view,drive);
        return;
    }
    if (inbox_tab<0 && !view->target && !view->connections_open && !view->saved && !view->gallery &&
        view->transfer.page == TRANSFER_NONE && !view->drive_rename_open) {
        bool ready = view->cloud ? (drive_view()->linked || drive_view()->page == DRIVE_RECEIVED) && !drive_view()->detail && !drive_view()->pending : view->link_count != 0;
        if (ready && view->cloud && drive_view()->page == DRIVE_CLOUD && !drive_view()->slot_source) {
            const char *tabs[] = {cc_text(CC_TX_SAVES_0748), cc_text(CC_TX_GALLERY_0471), cc_text(CC_TX_ACCOUNTS_0336)};
            shortcut_id(received_previous,CC_TX_SYMBOL_1263);
            shortcut_id(received_next,CC_TX_SYMBOL_1264);
            for (unsigned i = 0; i < sizeof(received_tabs)/sizeof(received_tabs[0]); ++i)
                shortcut_state(received_tabs[i],tabs[i],i == drive_cloud_library());
        } else if (ready) {
            bool library = view->cloud && drive_view()->page == DRIVE_CLOUD;
            shortcut_state_id(context_saves,library ? CC_TX_L_R_SAVES_0533 : CC_TX_L_SAVED_GAMES_0526,library && drive_cloud_library() == DRIVE_LIB_SAVES);
            shortcut_state(context_gallery,view->cloud && drive_view()->page == DRIVE_RECEIVED ? cc_text(CC_TX_R_IMAGES_0831) : library ? cc_text(CC_TX_GALLERY_0471) : view->cloud ? cc_text(CC_TX_R_GALLERY_0830) : cc_text(CC_TX_Y_GALLERY_1134),library && drive_cloud_media());
        }
        if (!view->cloud) shortcut_id(context_home,CC_TX_HOME_0516);
    }
    if (view->saved || view->transfer.page != TRANSFER_NONE) {
        if (view->transfer.page != TRANSFER_NONE) draw_transfer(view);
        else draw_saves(view);
        return;
    }

    if (view->gallery) {
        if(view->media_detail && view->gallery_full)draw_full_gallery(view);else draw_gallery(view);
        return;
    }

    if (view->connections_open && !view->target) { if(view->lan_ip_open)draw_search(view);else draw_connections(view); return; }
    if (view->cloud) {
        if (view->drive_rename_open) { draw_search(view); return; }
        const DriveView *d = drive_view();
        Rect drive_panel=d->detail ? (Rect){36,133,782,242} : (Rect){36,128,782,266};
        card(drive_panel,border,cream);
        if (!d->pending && !d->detail) {
            ThemeMask pattern=d->page==DRIVE_CLOUD ? (drive_cloud_media() ? MASK(pattern_media) : MASK(pattern_drive)) : MASK(pattern_saves);
            container_pattern(pattern,drive_panel,cream);
        }
        const char *pages[] = {cc_text(CC_TX_ZIP_ON_SD_1151), cc_text(CC_TX_GOOGLE_DRIVE_1285), cc_text(CC_TX_RECEIVED_0850), cc_text(CC_TX_NOTIFICATIONS_0710), cc_text(CC_TX_VERSION_HISTORY_0494)};
        if (d->detail) {
            const SaveItem *game = saves_game_by_title(d->backup.title_id);
            small_picture(54, 143, 46, game && game->has_icon ? game->pixels : NULL, ICON_SAVE);
            fit_label(111, 145, 620, 3, ink, d->backup.title);
            char profiles[48];
            snprintf(profiles,sizeof(profiles),"%u %s",(unsigned)d->backup.count,
                     d->backup.count == 1 ? cc_text(CC_TX_PROFILE_1179) : cc_text(CC_TX_PROFILES_1180));
            label(111, 170, 220, 2, muted, profiles);
            if(d->review){
                fit_label(330,170,449,2,accent,d->storage_summary);
                fit_label(54,191,732,1,muted,cc_text(CC_TX_RESTORE_PATH_HINT));
            }
        } else {
            label(54, 143, drive_name_available() || drive_can_browse_save() ? 240 : 535, 3, ink,
                  d->pending ? cc_text(CC_TX_LINK_GOOGLE_DRIVE_1078) :
                  d->page == DRIVE_CLOUD && d->linked ? (d->folder[0] ? d->folder : drive_cloud_library() == DRIVE_LIB_ACCOUNTS ? cc_text(CC_TX_ACCOUNTS_ON_DRIVE_0338) :
                      drive_cloud_media() ? cc_text(CC_TX_DRIVE_GALLERY_0472) : cc_text(CC_TX_CLOUD_SAVE_0480)) : pages[d->page]);
        }
        if (d->page == DRIVE_CLOUD && !d->detail && !d->slot_source && !d->folder[0])
            shortcut_id(drive_extra, CC_TX_SD_SAVES_0749);
        if (drive_can_browse_save()) shortcut_id(drive_contents, CC_TX_ZL_VIEW_FILES_1152);
        if (d->page == DRIVE_RECEIVED && !d->detail && view->offer_pending) {
            shortcut_id(offer_review,CC_TX_Y_REVIEW_REQUEST_1138);
            char pending[180];
            snprintf(pending,sizeof(pending),cc_text(CC_TX_PENDING_65S_85S_0756),view->offer.device,view->offer.file);
            label(54,185,732,2,accent,pending);
        }
        if (d->page == DRIVE_INCIDENTS && d->count && !d->busy && !d->review) {
            const char *detail = d->restore.message[0] && !d->selected ? d->restore.message : d->details[d->selected];
            label(54,185,732,2,muted,detail);
        } else if (d->page == DRIVE_RECEIVED && !d->detail && d->transfer && !d->downloading && !view->offer_pending) {
            char transfer[150];
            snprintf(transfer,sizeof(transfer),"Drive · %.104s · %u%% total",d->transfer_label,d->percent);
            label(54,185,740,2,ink,transfer);
            progress_bar((Rect){54,207,740,4},d->percent,accent);
        } else if (drive_cloud_loading()) {
            label(54,185,550,2,muted,cc_text(CC_TX_LOADING_GOOGLE_DRIVE_CONTENTS_0266));
            activity_line(54,211,745);
        } else if (!d->detail && d->page == DRIVE_CLOUD && d->folder[0]) {
            label(54,187,741,2,muted,cc_tr(d->status));
        } else if (!(d->page == DRIVE_RECEIVED && !d->detail && view->offer_pending))
            fit_label(54, d->detail ? 206 : 185, 732, 2, muted, cc_tr(d->status));
        if (d->restoring) {
            // The progress panel replaces the selectable profile list.
        } else if (d->pending) {
            /* Polling the account link is activity, not a Wi-Fi measurement. */
            draw_link_strength(585,249,0,!d->auth_error);
            label(54, 240, 525, 2, ink, d->url);
            label(54, 275, 525, 3, accent, d->code);
            label(54, 311, 525, 2, muted, cc_text(CC_TX_SCAN_THE_QR_OR_OPEN_THE_LINK_AND_ENTER_0428));
            int size = d->qr[0] ? qrcodegen_getSize(d->qr) : 0;
            if (size) {
                int scale = 150 / (size + 8);
                int width = (size + 8) * scale;
                pill((Rect){632, 212, width, width}, 0, 0xFFFFFFFF);
                for (int row = 0; row < size; ++row) {
                    for (int col = 0; col < size; ++col) {
                        if (qrcodegen_getModule(d->qr, col, row))
                            pill((Rect){632 + (col+4)*scale, 212 + (row+4)*scale, scale, scale}, 0, 0x000000FF);
                    }
                }
            }
        } else if (d->detail) {
            const size_t count=d->review?d->restore_destinations:d->backup.count;
            const size_t cursor=d->review?d->review_cursor:d->profile;
            const unsigned rows=d->review?2:3,step=d->review?64:48;
            size_t first=sc_open(SC_DRIVE_DETAIL,(Rect){54,230,742,138},step,1,rows,0,count,cursor>=rows?cursor-rows+1:0);
            for(size_t i=first;i<count && i<first+rows+sc_extra;++i){
                Rect entry=sc_box((Rect){54,230+(int)(i-first)*step,742,step-6});
                card(entry,i==cursor?accent:border,i==cursor?beige:cream);
                if(d->review){
                    action_icon(65,entry.y+11,2,ICON_SAVE,muted);
                    action_icon(412,entry.y+11,2,ICON_WIIU_CONSOLE,accent);
                    fit_label(92,entry.y+5,293,2,ink,d->review_rows[i].from);
                    fit_label(443,entry.y+5,340,2,ink,d->review_rows[i].to);
                    char id[44],size[32],meta[90];
                    snprintf(id,sizeof(id),"SD / %08x",d->review_rows[i].source);
                    fit_label(92,entry.y+23,293,1,muted,id);
                    file_browser_size(size,sizeof(size),d->review_rows[i].source_bytes);
                    snprintf(meta,sizeof(meta),"%s / ZIP: %s",size,d->review_rows[i].source_date[0]?d->review_rows[i].source_date:cc_text(CC_TX_UP_NO_DATA));
                    fit_label(92,entry.y+39,293,1,ink,meta);
                    snprintf(id,sizeof(id),"%s / %08x",d->usb?"USB":cc_text(CC_TX_CONSOLE_0309),d->review_rows[i].target);
                    fit_label(443,entry.y+23,340,1,muted,id);
                    if(d->review_rows[i].destination_known)file_browser_size(size,sizeof(size),d->review_rows[i].destination_bytes);
                    else snprintf(size,sizeof(size),"%s",cc_text(CC_TX_UP_NO_DATA));
                    snprintf(meta,sizeof(meta),"%s / %s",size,d->review_rows[i].destination_date[0]?d->review_rows[i].destination_date:cc_text(CC_TX_UP_NO_DATA));
                    fit_label(443,entry.y+39,340,1,ink,meta);
                }else{
                    const uint32_t *face=saves_account_picture(d->backup.profiles[i].id,d->backup.profiles[i].name);
                    small_picture(62,entry.y+4,34,face,ICON_INFO);
                    fit_label(104,entry.y+7,676,2,ink,d->backup.profiles[i].name);
                    char map[130];snprintf(map,sizeof(map),"%s%s",d->include[i]?cc_text(CC_TX_DESTINATION_0363):cc_text(CC_TX_SKIP_0725),
                        d->target_labels[i][0]?d->target_labels[i]:cc_text(CC_TX_NO_DESTINATION_0945));
                    fit_label(104,entry.y+25,676,1,muted,map);
                }
            }
    sc_close();
        } else {
            size_t first = sc_open(SC_DRIVE,(Rect){54,DRIVE_LIST_TOP,742,DRIVE_LIST_STEP*4-3},DRIVE_LIST_STEP,1,4,0,d->count,visible_start(d->selected));
            for (size_t i = first; i < d->count && i < first + (ROWS_SHOWN+sc_extra); ++i) {
                Rect entry = sc_box((Rect){54, DRIVE_LIST_TOP + (int)(i-first)*DRIVE_LIST_STEP, 742, DRIVE_LIST_HEIGHT});
                card(entry, i == d->selected ? accent : border, i == d->selected ? beige : cream);
                const SaveItem *game = (d->page == DRIVE_CLOUD || d->page==DRIVE_HISTORY) ? saves_game_by_title(d->title_ids[i]) : NULL;
                bool folder=d->page==DRIVE_CLOUD && (d->kinds[i]==DRIVE_FOLDER || d->kinds[i]==DRIVE_SAVE_FOLDER);
                if (d->page==DRIVE_INCIDENTS) {
                    action_icon(64,entry.y+8,3,ICON_BELL,accent);
                    if (i==d->selected) focus_line(entry);
                } else if (folder) {
                    pill((Rect){65,entry.y+8,16,9},3,accent);
                    pill((Rect){65,entry.y+14,33,19},4,accent);
                } else small_picture(65,entry.y+4,32,game && game->has_icon ? game->pixels : NULL,
                                      d->kinds[i]==DRIVE_MEDIA && (d->page==DRIVE_CLOUD || d->page==DRIVE_RECEIVED) ? ICON_PHOTO : ICON_SAVE);
                fit_label(116,entry.y+(d->details[i][0] ? 6 : 16),660,2,ink,d->files[i]);
                if (d->details[i][0]) fit_label(116, entry.y + 23, 660, d->page==DRIVE_HISTORY?1:2, muted, d->details[i]);
            }
    sc_close();
            if (!d->count && !drive_cloud_loading()) {
                if (d->busy) {
                    label(54,245,730,2,muted,cc_text(CC_TX_LOADING_0273));
                    skeleton_block((Rect){54,273,580,20});
                } else if (d->page==DRIVE_CLOUD && d->linked && d->list_error) {
                    empty_panel((Rect){54,216,746,129},MASK(pattern_drive),MASK(empty_drive),
                                cc_text(CC_TX_COULD_NOT_LOAD_DRIVE_0661), cc_text(CC_TX_PRESS_X_OR_TAP_REFRESH_TO_TRY_AGAIN_0810));
                } else if (d->page==DRIVE_CLOUD) {
                    bool media=drive_cloud_media(), accounts=drive_cloud_library() == DRIVE_LIB_ACCOUNTS;
                    empty_panel((Rect){54,216,746,129},media ? MASK(pattern_media) : MASK(pattern_drive),
                                !d->linked ? MASK(empty_drive) : media ? MASK(empty_media_drive) : MASK(empty_saves_drive),
                                !d->linked ? cc_text(CC_TX_DRIVE_NOT_LINKED_0377) : media ? cc_text(CC_TX_NO_MEDIA_0954) :
                                accounts ? cc_text(CC_TX_NO_ACCOUNT_BACKUPS_0967) : cc_text(CC_TX_NO_CLOUD_SAVES_0950),
                                !d->linked ? cc_text(CC_TX_LINK_YOUR_ACCOUNT_TO_ACCESS_DRIVE_1073) :
                                media ? cc_text(CC_TX_IMAGES_AND_SCREENSHOTS_YOU_UPLOAD_WILL_0175) :
                                accounts ? cc_text(CC_TX_UPLOAD_A_BACKUP_FROM_SD_SAVES_ACCOUNTS_0993) : cc_text(CC_TX_UPLOAD_A_BACKUP_TO_CREATE_A_SLOT_0994));
                } else {
                    bool received=d->page==DRIVE_RECEIVED;
                    bool incidents=d->page==DRIVE_INCIDENTS;
                    empty_panel((Rect){54,216,746,129},MASK(pattern_saves),
                                received ? MASK(empty_received) : incidents ? MASK(empty_alerts) : MASK(empty_saves_local),
                                received ? cc_text(CC_TX_NO_RECEIVED_FILES_0937) : incidents ? cc_text(CC_TX_NO_NOTIFICATIONS_0957) : cc_text(CC_TX_NO_SD_BACKUPS_0968),
                                received ? cc_text(CC_TX_LAN_AND_DRIVE_BACKUPS_AND_FILES_APPEAR_0173) : incidents ? cc_text(CC_TX_EMPTY) : cc_text(CC_TX_CREATE_ONE_IN_SAVED_GAMES_0803));
                }
            }
        }
        if (d->detail) {
            if (view->received_actions || view->received_picker) draw_received_overlay(view,d);
            else {
                shortcut_id(saved_button,d->review ? CC_TX_B_CANCEL_0202 : CC_TX_B_BACK_0206);
                if (!d->busy && d->backup.count)
                    shortcut(search_button,d->review ? cc_text(CC_TX_A_RESTORE_0083) : cc_text(CC_TX_A_ACTIONS_0056));
            }
        } else if (!d->pending) {
            shortcut_id(saved_button,CC_TX_B_BACK_0206);
            const char *actions[] = {cc_text(CC_TX_A_UPLOAD_ZIP_0086), cc_text(CC_TX_A_DOWNLOAD_0070), cc_text(CC_TX_A_OPEN_0051), cc_text(CC_TX_A_RETRY_0081), cc_text(CC_TX_A_VIEW_VERSION_0088)};
            if (d->page < DRIVE_RECEIVED && !d->linked) shortcut_id(drive_primary, CC_TX_A_LINK_0090);
            else if (d->count && !d->busy && d->page == DRIVE_CLOUD && d->kinds[d->selected] == DRIVE_FOLDER)
                shortcut_id(drive_primary, CC_TX_A_OPEN_FOLDER_0053);
            else if (d->count && !d->busy && d->page == DRIVE_CLOUD && d->kinds[d->selected] == DRIVE_MEDIA)
                shortcut_id(drive_primary, CC_TX_A_DOWNLOAD_0070);
            else if (d->count && !d->busy && d->page == DRIVE_CLOUD && d->kinds[d->selected] == DRIVE_SAVE_FOLDER)
                shortcut_id(drive_primary, CC_TX_A_OPEN_BACKUP_0055);
            else if (d->count && !(d->page == DRIVE_CLOUD && (d->kinds[d->selected] == DRIVE_FILE || d->kinds[d->selected] == DRIVE_MEDIA || d->kinds[d->selected] == DRIVE_SAVE_FOLDER))) shortcut(drive_primary, d->slot_source ?
                d->slot_review ? cc_text(CC_TX_A_KEEP_OTHERS_0065) : cc_text(CC_TX_A_CHOOSE_SLOT_0073) :
                d->page == DRIVE_INCIDENTS && d->restore.pending && d->selected == 0 ? cc_text(CC_TX_A_RECOVER_0080) : actions[d->page]);
            if (d->page == DRIVE_LOCAL) shortcut_id(host_button, CC_TX_DRIVE_VIEWS_1212);
            if (!d->busy && d->page!=DRIVE_INCIDENTS && !(d->page == DRIVE_CLOUD && drive_cloud_media())) shortcut_id(search_button, CC_TX_X_REFRESH_1099);
            if (d->slot_review) shortcut_id(drive_storage_button, CC_TX_ZL_REPLACE_1156);
            else if (d->page == DRIVE_LOCAL && d->linked && d->count && !d->busy)
                shortcut_id(drive_storage_button, CC_TX_ZL_UPDATE_SLOT_1153);
            if (drive_name_available()) {
                if (!drive_cloud_media()) shortcut_id(drive_storage_button, CC_TX_RENAME_0879);
                shortcut_id(drive_remove, CC_TX_Y_DELETE_1132);
            }
            if (d->page == DRIVE_RECEIVED) issue_button(drive_extra,view,ISSUE_RECEIVED);
            if (d->page == DRIVE_INCIDENTS) {
                if (d->count) {
                    shortcut_id(drive_extra,CC_TX_Y_CANCEL_1130);
                    shortcut_id(search_button,CC_TX_X_SAVE_LOG_1111);
                }
            } else if (d->linked && d->page == DRIVE_LOCAL) shortcut_id(drive_extra, CC_TX_UNLINK_1214);
        } else {
            shortcut_id(saved_button, CC_TX_B_BACK_0206);
            shortcut_id(host_button, CC_TX_CANCEL_1213);
        }
    } else {
        if (view->target) {
            uint32_t state_color = view->verification == 1 ? green : view->verification == 2 ? theme_error() : accent;
            card((Rect){36, 145, 782, 205}, state_color, cream);
            label(56, 164, 730, 3, ink, view->verification == 1 ? cc_text(CC_TX_VERIFICATION_COMPLETE_1056) :
                  view->verification == 2 ? cc_text(CC_TX_TEST_INCOMPLETE_0547) : cc_text(CC_TX_VERIFYING_CONNECTION_1059));
            device_icon(122, 225, "wiiu_app", accent, cream);
            device_icon(690, 225, view->target->type, accent, cream);
            pill((Rect){171,234,505,4},2,view->verification == 1 ? green : border);
            if (!view->verification) {
                const char *phase[] = {cc_text(CC_TX_WAITING_FOR_PING_RESPONSE_0230), cc_text(CC_TX_VERIFYING_SHA_256_PACKAGE_1060), cc_text(CC_TX_CONFIRMING_MUTUAL_LINK_0304)};
                label(245,199,400,2,muted,phase[view->verification_phase]);
            }
            if (!view->verification && !(notch_options&NOTCH_REDUCE_MOTION)) {
            add_motion((Rect){390,257,70,4},accent,MOTION_HANDSHAKE);
            unsigned phase = view->animation_ms % 1600;
            int progress = (int)((phase % 800) * 502 / 800);
#ifndef CREAM_PERF_BASELINE
            if (!add_motion((Rect){171, 231, 511, 9}, accent, MOTION_PACKET_OUT))
#endif
                if (phase < 800) pill((Rect){171 + progress, 231, 9, 9}, 4, accent);
#ifndef CREAM_PERF_BASELINE
            if (!add_motion((Rect){163, 242, 511, 9}, green, MOTION_PACKET_BACK))
#endif
                if (phase >= 800) pill((Rect){665 - progress, 242, 9, 9}, 4, green);
            } else if(view->verification) pill((Rect){349, 220, 151, 29}, 14, state_color);
            if (view->verification) label(371, 227, 119, 2, cream, view->verification == 1 ? cc_text(CC_TX_SHA_256_OK_1265) : cc_text(CC_TX_REVIEW_LINK_0905));
            label(106, 270, 180, 2, ink, cc_text(CC_TX_WII_U_1217));
            label(106, 294, 180, 2, muted, cc_text(CC_TX_THIS_DEVICE_0449));
            label(474, 270, 310, 2, ink, view->target->name);
            label(474, 294, 265, 2, muted, view->lan_private_ips?cc_text(CC_TX_IP_HIDDEN_0500):view->target->host);
            const UiConnection *measured=notch_link(view,view->target);
            draw_link_strength(757,303,view->verification==1 && measured?connection_bars(measured):0,!view->verification);
            if (view->verification_message[0]) label(36, 376, 782, 2, muted, cc_tr(view->verification_message));
            shortcut_id(saved_button, view->verification ? CC_TX_B_BACK_0206 : CC_TX_B_CANCEL_0202);
            return;
        } else {
            label(36, 148, 278, 2, ink, cc_text(CC_TX_NEARBY_DEVICES_0375));
            if (view->own_ip[0]) {
                snprintf(text, sizeof(text), "Wii U · %s:%u", view->own_ip, LAN_DEFAULT_PORT);
                label(537, 148, 281, 2, muted, text);
            }
            size_t first = sc_open(SC_DEVICES,(Rect){36,188,782,180},46,1,4,0,view->count,visible_start(view->selected));
            for (size_t row = 0; row < (ROWS_SHOWN+sc_extra) && first + row < view->count; ++row) {
                size_t index = first + row;
                const LanServer *device = &view->devices[index];
                Rect rect = sc_box(device_row(row));
                bool selected = index == view->selected;
                uint32_t fill = selected ? theme_fill(0xF0E0D0FF,accent) : cream;
                card(rect, selected ? accent : border, fill);
                if (selected) focus_line(rect);
                device_icon(50, rect.y + 9, device->type, accent, fill);
                label(100, rect.y + 12, 435, 2, ink, device->name);
                if (link_known(view, device)) label(540, rect.y + 12, 112, 2, green, cc_text(CC_TX_CONNECTED_0292));
                label(660, rect.y + 12, 145, 2, muted, device->host);
            }
    sc_close();
            if (!view->count) {
                empty_panel((Rect){36,188,782,146},MASK(pattern_lan),MASK(empty_lan),
                            view->activity==UI_SCANNING ? cc_text(CC_TX_SEARCHING_FOR_DEVICES_0226) : cc_text(CC_TX_NO_DEVICES_0947),
                            cc_text(CC_TX_OPEN_CREAM_CLOUD_ON_ANDROID_OR_WINDOWS_0111));
            }
        }

        if (view->notice && *view->notice) label(36, 382, 782, 2, muted, cc_tr(view->notice));
        if (view->activity == UI_SCANNING && !view->target)
            activity_line(641, 396, 177);
        if (active(view))
            shortcut_id(stop_button, CC_TX_STOP_CONNECTION_0043);
        else
            shortcut_id(host_button, CC_TX_ZL_START_SERVER_1155);
        shortcut_id(lan_connections, CC_TX_R_CONNECTIONS_0827);
        if (!view->target) shortcut_id(search_button, view->activity == UI_SCANNING ? CC_TX_X_CANCEL_1104 : CC_TX_X_FIND_LAN_1102);
    }
}

static void pointer_os_pixel(OSScreenID screen,uint32_t *work,unsigned stride,int x,int y,uint32_t color,unsigned a)
{
    if(x<0 || x>=WIDTH || y<0 || y>=HEIGHT || !a)return;
    const bool tv=screen==SCREEN_TV;
    const int left=tv?x*4/3+71:x,right=tv?(x+1)*4/3+71:x+1;
    const int top=tv?y*4/3+40:y,bottom=tv?(y+1)*4/3+40:y+1;
    for(int py=top;py<bottom;++py)for(int px=left;px<right;++px) {
        if(work) {
            uint32_t *pixel=&work[(size_t)py*stride+px];
            *pixel=icon_mix(*pixel,color,a);
        } else OSScreenPutPixelEx(screen,px,py,icon_mix(canvas[y*WIDTH+x],color,a));
    }
}

static void pointer_os_ring(OSScreenID screen,uint32_t *work,unsigned stride,int x,int y,int r,uint32_t color,unsigned a)
{
    for(int dy=-r-2;dy<=r+2;++dy)for(int dx=-r-2;dx<=r+2;++dx) {
        const unsigned cover=cc_ring_coverage(dx,dy,r,24);
        if(cover)pointer_os_pixel(screen,work,stride,x+dx,y+dy,color,a*cover/255);
    }
}
static void pointer_os_arc(OSScreenID screen,uint32_t *work,unsigned stride,int x,int y,int r,
                           unsigned segments,uint32_t color,unsigned alpha)
{
    for(int dy=-r-2;dy<=r+2;++dy)for(int dx=-r-2;dx<=r+2;++dx){
        const unsigned cover=cc_ring_coverage(dx,dy,r,segments);
        if(cover)pointer_os_pixel(screen,work,stride,x+dx,y+dy,color,alpha*cover/255);
    }
}
static void pointer_os_trail(OSScreenID screen,uint32_t *work,unsigned stride,int ax,int ay,int bx,int by,
                             uint32_t color,unsigned alpha,int radius)
{
    unsigned n=wii_fx_distance(ax,ay,bx,by);
    if(!n)n=1;if(n>160)n=160;
    for(unsigned j=0;j<=n;++j) {
        const int x=ax+(bx-ax)*(int)j/(int)n,y=ay+(by-ay)*(int)j/(int)n;
        /* Software fallback uses clipped small rounded joins. */
        for(int k=-radius;k<=radius;++k){
            const bool across=abs(bx-ax)>=abs(by-ay);
            pointer_os_pixel(screen,work,stride,x+(across?0:k),y+(across?k:0),color,
                abs(k)==radius?alpha/2:alpha);
        }
    }
}
static void draw_pointer_os(OSScreenID screen,const UiView *view,uint32_t *work,unsigned stride)
{
    const WiiPointerCursor cursor=view?view->controller_pointer:(WiiPointerCursor){0};
    const bool tv=screen==SCREEN_TV;
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)!=0;
    if(tv) {
        hover_dirty=false;pointer_presented=cursor;
        wii_fx_update(&pointer_fx,cursor,now);
        pointer_fx_live_presented=!reduce && pointer_pending_animation(&pointer_fx,now);
    }
    if(!cursor.visible || (!tv && view->rest_display.phase!=REST_DISPLAY_LIVE))return;
    hover_phase_painted=hc_effect_phase(solid_style,control_prefs.hover,hover_started,now,reduce);
    if(hover_id!=UI_NONE && hover_box.w>=5 && hover_box.h>=5){
        HcStroke strokes[4];const int count=hc_hover_strokes(solid_style,control_prefs.hover,hover_phase_painted,strokes);
        for(int k=0;k<count;k++){
            HcStroke stroke=strokes[k];
            HcPoint pts[HC_POINTS];int n=hc_material_contour(hover_box,hover_radius,stroke.inset,hover_stepped,pts);
            const uint32_t tone=hover_stroke_color(stroke);
            for(int i=1;i<n;i++){
                if(!hover_stepped){
                    int ax=pts[i-1].x,ay=pts[i-1].y,bx=pts[i].x,by=pts[i].y;
                    const bool steep=abs(by-ay)>abs(bx-ax);
                    int major=steep?ay:ax,end=steep?by:bx,minor=steep?ax:ay,last=steep?bx:by;
                    int steps=abs(end-major),dir=end>=major?1:-1;
                    if(!steps)continue;
                    for(int j=0;j<steps;j++){
                        int q=minor*256+(last-minor)*256*j/steps,narrow=q>>8;
                        unsigned frac=(unsigned)q&255u;
                        for(int f=0;f<2;f++){
                            int px=steep?narrow+f:major+j*dir,py=steep?major+j*dir:narrow+f;
                            unsigned a=stroke.opacity*(f?frac:256-frac)/256;
                            if(px>=hover_clip.x&&px<hover_clip.x+hover_clip.w&&py>=hover_clip.y&&py<hover_clip.y+hover_clip.h)
                                pointer_os_pixel(screen,work,stride,px,py,tone,a);
                        }
                    }
                    continue;
                }
                int x=pts[i-1].x,y=pts[i-1].y,endx=pts[i].x,endy=pts[i].y;
                int dx=abs(endx-x),sx=x<endx?1:-1,dy=-abs(endy-y),sy=y<endy?1:-1,e=dx+dy;
                while(x!=endx||y!=endy){
                    if(x>=hover_clip.x&&x<hover_clip.x+hover_clip.w&&y>=hover_clip.y&&y<hover_clip.y+hover_clip.h)
                        pointer_os_pixel(screen,work,stride,x,y,tone,stroke.opacity);
                    int e2=2*e;if(e2>=dy){e+=dy;x+=sx;}if(e2<=dx){e+=dx;y+=sy;}
                }
            }
        }
    }
    const uint32_t glow=icon_mix(cream,accent,168);
    if(!reduce) {
        const unsigned size=input_pointer_scale(control_prefs.pointer_size);
        if(control_prefs.pointer_trail && pointer_fx.count>1) {
            const unsigned first=(pointer_fx.next+WII_FX_TRAIL-pointer_fx.count)%WII_FX_TRAIL;
            for(unsigned i=1;i<pointer_fx.count;++i) {
                const WiiFxPoint *a=&pointer_fx.points[(first+i-1)%WII_FX_TRAIL];
                const WiiFxPoint *b=&pointer_fx.points[(first+i)%WII_FX_TRAIL];
                const uint64_t age=now-b->at;
                if(age>=WII_FX_TRAIL_MS)continue;
                int ax,ay,bx,by;trail_palm_offset(a,size,&ax,&ay);trail_palm_offset(b,size,&bx,&by);
                pointer_os_trail(screen,work,stride,a->x+ax,a->y+ay,b->x+bx,b->y+by,glow,
                    input_effect_alpha(control_prefs.pointer_trail,(WII_FX_TRAIL_MS-(unsigned)age)*150/WII_FX_TRAIL_MS),3);
            }
        }
        if(pointer_fx.have_press && now-pointer_fx.pressed_at<WII_FX_CLICK_MS) {
            const unsigned age=(unsigned)(now-pointer_fx.pressed_at);
            pointer_os_ring(screen,work,stride,pointer_fx.press_x,pointer_fx.press_y,
                6+(int)(age*21/WII_FX_CLICK_MS),glow,(WII_FX_CLICK_MS-age)*205/WII_FX_CLICK_MS);
        }
        if(pointer_fx.held && pointer_fx.have_press && now-pointer_fx.pressed_at>=80){
            pointer_os_ring(screen,work,stride,cursor.x,cursor.y,14,hand_ink(),95);
            pointer_os_arc(screen,work,stride,cursor.x,cursor.y,14,
                hold_progress_segments(now-pointer_fx.pressed_at,pointer_hold_target_ms(&pointer_fx)==3000),glow,220);
            if(dark_mode && control_prefs.pointer_light) {
                int px,py;pose_palm_offset(cursor.grabbing,pointer_scale(now,reduce),&px,&py);
                const unsigned grow=(now-pointer_fx.pressed_at)>700?700:(unsigned)(now-pointer_fx.pressed_at);
                const int r=12+(int)(grow*8/700);
                for(int yy=-r;yy<=r;++yy)for(int xx=-r;xx<=r;++xx){
                    const int d=xx*xx+yy*yy;
                    if(d<r*r)pointer_os_pixel(screen,work,stride,cursor.x+px+xx,cursor.y+py+yy,glow,
                        input_effect_alpha(control_prefs.pointer_light,(unsigned)(r*r-d)*65/(unsigned)(r*r)));
                }
            }
        }
        if(pointer_fx.have_release && now-pointer_fx.released_at<WII_FX_RELEASE_MS)
            pointer_os_ring(screen,work,stride,cursor.x,cursor.y,14+(int)((now-pointer_fx.released_at)*8/WII_FX_RELEASE_MS),
                glow,(WII_FX_RELEASE_MS-(unsigned)(now-pointer_fx.released_at))*176/WII_FX_RELEASE_MS);
    }
    const unsigned scale=pointer_scale(now,reduce),tw=cursor.grabbing?grip_width():pointer_texture_width(),th=cursor.grabbing?grip_height():pointer_texture_height();
    int w,h,tx,ty,px,py;pointer_metrics(&w,&h,&tx,&ty,&px,&py);
    if(cursor.grabbing)grip_metrics(&w,&h,&tx,&ty);
    w=w*(int)scale/100;h=h*(int)scale/100;
    for(int dy=0;dy<h;++dy)for(int dx=0;dx<w;++dx) {
        const int x=cursor.x-tx*(int)scale/100+dx,y=cursor.y-ty*(int)scale/100+dy;
        if(x<0 || x>=WIDTH || y<0 || y>=HEIGHT)continue;
        const unsigned ix=(unsigned)dx*tw/(unsigned)w,iy=(unsigned)dy*th/(unsigned)h;
        const uint32_t p=cursor.grabbing?grip_pixel(ix,iy):pointer_tex_pixel(ix,iy);
        pointer_os_pixel(screen,work,stride,x,y,p,p&255u);
    }
}

static void present(OSScreenID screen,const UiView *view)
{
    const bool tv = screen == SCREEN_TV;
    const unsigned lid=tv?0:rest_lid_coverage(view,OSGetSystemTime())*HEIGHT/510u;
    const uint32_t lid_color=0x100D17FF;
    const unsigned stride = tv ? 1280 : 896;
    const unsigned height = tv ? 720 : HEIGHT;
    const unsigned frame_bytes = stride * height * sizeof(uint32_t);
    const uint32_t marker = 0x12A9B5FF;
    uint32_t *work = NULL;
    unsigned buffer_index = 0;
    // Let OSScreen identify its current work buffer, including after HOME/resume.
    if (frame_sizes[screen] == frame_bytes * 2) {
        uint32_t *first = frames[screen];
        uint32_t *second = first + stride * height;
        OSScreenPutPixelEx(screen, 0, 0, marker);
        const uint32_t mask = 0xffffff00u;
        bool first_marked = (*first & mask) == (marker & mask);
        bool second_marked = (*second & mask) == (marker & mask);
        if (first_marked != second_marked) {
            buffer_index = second_marked;
            work = second_marked ? second : first;
        }
    }
    if (work) {
        if (tv) {
            uint32_t row[WIDTH * 4 / 3];
            if (!tv_initialized[buffer_index]) {
                for (size_t i = 0; i < stride * height; ++i) work[i] = background;
                tv_initialized[buffer_index] = true;
            }
            *work = background;
            for (unsigned y = 0; y < HEIGHT; ++y) {
                unsigned width = WIDTH * 4 / 3;
                for (unsigned x = 0; x < width; ++x) row[x] = canvas[y * WIDTH + x * 3 / 4];
                for (unsigned dy = y * 4 / 3; dy < (y + 1) * 4 / 3; ++dy)
                    memcpy(work + (dy + 40) * stride + 71, row, sizeof(row));
            }
        } else {
            for (unsigned y = 0; y < HEIGHT; ++y) {
                if(lid && (y<lid || y>=HEIGHT-lid)) {
                    uint32_t *row=work+y*stride;
                    for(unsigned x=0;x<WIDTH;++x)row[x]=lid_color;
                } else memcpy(work+y*stride,canvas+y*WIDTH,WIDTH*sizeof(uint32_t));
            }
        }
        draw_pointer_os(screen,view,work,stride);
        DCFlushRange(work, frame_bytes);
    } else {
        OSScreenClearBufferEx(screen, background);
        for (unsigned y = 0; y < HEIGHT; ++y) {
            for (unsigned x = 0; x < WIDTH; ++x) {
                const uint32_t color=lid && (y<lid || y>=HEIGHT-lid)?lid_color:canvas[y*WIDTH+x];
                if (color == background) continue;
                if (!tv) OSScreenPutPixelEx(screen, x, y, color);
                else for (unsigned dy = y * 4 / 3; dy < (y + 1) * 4 / 3; ++dy)
                    for (unsigned dx = x * 4 / 3; dx < (x + 1) * 4 / 3; ++dx)
                        OSScreenPutPixelEx(screen, dx + 71, dy + 40, color);
            }
        }
        draw_pointer_os(screen,view,NULL,stride);
        DCFlushRange(frames[screen], frame_sizes[screen]);
    }
    OSScreenFlipBuffersEx(screen);
}

void ui_exit_screen(bool finalizing,bool restarting)
{
    if(!ProcUIInForeground())return;
    sc_close();
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};
    for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,background);
    card((Rect){117,118,620,244},accent,cream);
    pill((Rect){397,137,60,60},20,icon_mix(cream,accent,48));
    action_icon(412,153,4,ICON_WIIU_CONSOLE,accent);
    centered_notch_label(WIDTH/2,140,714,213,3,ink,cc_text(restarting?CC_TX_UP_RESTARTING:CC_TX_EXIT_RETURNING));
    centered_notch_label(WIDTH/2,140,714,257,2,muted,cc_text(finalizing?CC_TX_EXIT_FINALIZING:CC_TX_EXIT_SAVING));
    pill((Rect){205,291,444,2},1,border);
    centered_notch_label(WIDTH/2,140,714,315,1,muted,cc_text(CC_TX_EXIT_WAIT));
    if(renderer){
        update_scene();
        clear_output(renderer);SDL_RenderCopy(renderer,texture,NULL,NULL);SDL_RenderPresent(renderer);
        if(pad_renderer){
            clear_output(pad_renderer);SDL_RenderCopy(pad_renderer,pad_texture,NULL,NULL);SDL_RenderPresent(pad_renderer);
        }
    }else{
        UiView neutral={0};
        if(frames[SCREEN_DRC])present(SCREEN_DRC,&neutral);
        if(frames[SCREEN_TV])present(SCREEN_TV,&neutral);
    }
}

static void draw_downloads(const UiView *view)
{
    const DriveView *drive = notch_drive(view);
    unsigned count = 0;
    const bool drive_download = drive->downloading && (drive->transfer || drive->transfer_result[0]);
    label(36,96,500,3,ink,cc_text(CC_TX_DOWNLOADS_0358));
    if (view->lan_incoming) {
        Rect row = transfer_row(count++);
        card(row,accent,beige);
        action_icon(row.x+12,row.y+12,2,ICON_TRAY,accent);
        fit_label(row.x+45,row.y+8,506,2,ink,view->notch_demo?cc_text(CC_TX_SAMPLE_SCREENSHOT_PNG_1163):lan_incoming_name());
        char info[35];
        if (view->lan_receive_progress >= 0) snprintf(info,sizeof(info),cc_text(CC_TX_RECEIVING_D_0854),view->lan_receive_progress);
        else snprintf(info,sizeof(info),cc_text(CC_TX_RECEIVING_0853));
        label(row.x+576,row.y+8,165,2,muted,info);
    }
    if (drive_download) {
        Rect row = transfer_row(count++);
        card(row,accent,beige);
        draw_drive_transfer(row,drive);
    }
    if (!count) empty_panel((Rect){36,155,782,174},MASK(pattern_lan),MASK(empty_queue),
                     cc_text(CC_TX_NO_ACTIVE_DOWNLOADS_0944),cc_text(CC_TX_LAN_AND_DRIVE_RECEPTIONS_APPEAR_HERE_0562));
}

static unsigned dock_summary_height(const UiView *view)
{
    unsigned tabs[3];
    unsigned n=ui_dock_tabs(view,tabs);
    if(!n)return 150;
    size_t count=dock_count_for(view,view->dock_tab);
    if(count>DOCK_SUMMARY_ROWS)count=DOCK_SUMMARY_ROWS;
    return 94+(unsigned)(count?count:1)*52;

}

static void draw_dock_more(Rect r,bool detailed)
{
    const char *text=cc_text(detailed?CC_TX_VIEW_FEWER_DETAILS_1048:CC_TX_VIEW_MORE_DETAILS_1049);
    const PadColors ticket=notch_ticket_palette(detailed);
    const uint32_t paper=ticket.surface,edge=ticket.outline;
    pill(r,10,edge);pill((Rect){r.x+1,r.y+1,r.w-2,r.h-2},9,paper);
    for(int x=r.x+8;x<r.x+r.w-7;x+=7)horizontal(x,r.y+2,4,icon_mix(paper,ticket.legend,106));
    const bool show_zr=visible_pad_button(PAD_ZR);
    int badge=show_zr?pad_width(PAD_ZR)+7:0,width=cloud_measure(text,1);
    if(width>r.w-badge-41)width=r.w-badge-41;
    const int x=r.x+(r.w-badge-width-17)/2;
    if(show_zr)draw_pad_button(x,r.y+(r.h-22)/2+1,PAD_ZR,ticket);
    cloud_top_label(x+badge,r.y+(r.h-cloud_font_height(1))/2+1,width+1,1,ticket.legend,text);
    const int cx=x+badge+width+14,cy=r.y+r.h/2;
    pill((Rect){cx-10,cy-10,20,20},7,icon_mix(paper,edge,105));
    const uint32_t glyph=ticket.legend;
    for(int i=-4;i<=4;i++)
        pill((Rect){cx+i,cy-3+(detailed?-1:1)*(3-abs(i)),2,2},1,glyph);
    /* No grip bars: the paired chevron and paper seam carry the affordance. */
}
static void dock_footer(const UiView *view,unsigned n,Rect more,bool detailed){
    int y=more.y+3;
    horizontal(43,more.y-4,765,border);
    /* Neutral four-way cross; none of its arms is active. */
    pill((Rect){50,y+2,9,22},2,ink);pill((Rect){43,y+9,23,8},2,ink);
    fit_label(72,y+5,118,1,muted,cc_text(CC_TX_NAVIGATION_0625));
    draw_pad_button(192,y,PAD_A,pad_colors(false));fit_label(220,y+5,104,1,muted,cc_text(CC_TX_CHOOSE_0392));
    if(n>1&&!(detailed&&view->dock_tab==DOCK_LINKS)&&visible_pad_button(PAD_L)&&visible_pad_button(PAD_R)){
        draw_pad_button(600,y,PAD_L,pad_colors(false));draw_pad_button(640,y,PAD_R,pad_colors(false));
        fit_label(680,y+5,126,1,muted,cc_text(CC_TX_NAVIGATION_0625));
    }
    if(n)draw_dock_more(more,detailed);
    (void)view;
}
typedef struct {uint64_t key;Rect visible;} DockVisibleTransfer;
typedef struct {unsigned count;DockVisibleTransfer row[8];} DockTransferPixels;
static DockTransferPixels dock_pixels;
enum { EXIT_LINKS=1,EXIT_MAP,EXIT_UPLOADS,EXIT_DOWNLOADS };
static unsigned dock_pixels_scope;
static Rect fitted_device_card(Rect r,bool allow_ip,int *name_width,int *metric_x){
    /* Reserve exactly one tap target for IP and one telemetry block. The name
       gets the rest rather than a fixed 400 px even when privacy hides IP. */
    int right=r.x+r.w-(allow_ip?126:15);
    *metric_x=right-171;*name_width=*metric_x-r.x-67;
    return (Rect){r.x+10,r.y+49,r.w-20,r.h-57};
}
static uint64_t device_motion_key(const LanServer *p){
    uint64_t h=UINT64_C(14695981039346656037);
    for(const char *s=p->host;*s;++s)h=(h^(unsigned char)*s)*UINT64_C(1099511628211);
    h=(h^(unsigned)p->port)*UINT64_C(1099511628211);return h?h:1;
}
static void dock_mark_pixels(uint64_t key,Rect rect,int top,int end){
    if(!gpu_paint_notch||capture||!key||dock_pixels.count>=8)return;
    int bottom=rect.y+rect.h;
    if(rect.y<top)rect.y=top;if(bottom>end)bottom=end;
    if(bottom<=rect.y)return;rect.h=bottom-rect.y;
    dock_pixels.row[dock_pixels.count++]=(DockVisibleTransfer){key,rect};
}
static void mark_device_pixels(bool map,const LanServer *p,Rect r,int top,int end){
    if(dock_pixels_scope!=(map?EXIT_MAP:EXIT_LINKS))return;
    dock_mark_pixels(device_motion_key(p),r,top,end);
}
/* Compare the old/new actually drawn stable IDs rather than cursor positions,
   so a temporary scroll or a priority resort is not an item removal. */
static bool dock_missing_area(const DockTransferPixels *old,const DockTransferPixels *now,Rect *out){
    bool any=false;
    for(unsigned i=0;i<old->count;i++){
        bool retained=false;
        for(unsigned j=0;j<now->count;j++)if(old->row[i].key==now->row[j].key){retained=true;break;}
        if(retained)continue;
        Rect r=old->row[i].visible;
        if(!any){*out=r;any=true;continue;}
        int bottom=out->y+out->h;if(r.y+r.h>bottom)bottom=r.y+r.h;
        if(r.y<out->y)out->y=r.y;out->h=bottom-out->y;
    }
    return any;
}
static void draw_dock_summary(const UiView *view)
{
    char label_text[130];
    unsigned tabs[3],n=ui_dock_tabs(view,tabs);
    if(!n) {
        const Rect empty={88,61,678,91};
        pill(empty,10,icon_mix(cream,background,52));
        for(int x=empty.x+10;x<empty.x+empty.w-10;x+=8){
            horizontal(x,empty.y,4,border);
            horizontal(x,empty.y+empty.h-1,4,border);
        }
        for(int y=empty.y+9;y<empty.y+empty.h-8;y+=8){
            pill((Rect){empty.x,y,1,4},0,border);
            pill((Rect){empty.x+empty.w-1,y,1,4},0,border);
        }
        centered_notch_label(empty.x+empty.w/2,empty.x+12,empty.x+empty.w-12,90,2,ink,cc_text(CC_TX_NO_ACTIVITY_YET_0935));
        centered_notch_label(empty.x+empty.w/2,empty.x+12,empty.x+empty.w-12,118,1,muted,cc_text(CC_TX_YOUR_CONNECTIONS_AND_TRANSFERS_APPEAR_0179));
        dock_footer(view,0,dock_summary_footer(dock_summary_height(view)),false);
        return;
    }
    if(view->dock_tab==DOCK_LINKS) {
        size_t first=sc_open(SC_DOCK_SUM,(Rect){38,104,774,151},52,1,3,0,view->connection_count,dock_summary_first(view->dock_peer));
        for(unsigned row=0;row<(DOCK_SUMMARY_ROWS+sc_extra) && first+row<view->connection_count;++row) {
            const UiConnection *link=&view->connections[first+row];
            Rect area=sc_box(dock_summary_row(row));
            mark_device_pixels(false,&link->device,area,104,dock_summary_footer(dock_summary_height(view)).y-5);
            const bool selected=first+row==view->dock_peer;
            card(area,selected?accent:border,selected?beige:cream);
            const uint32_t fill=selected?beige:cream;
            node_badge((Rect){area.x+7,area.y+5,38,38},link->device.type,fill,accent);
            pill((Rect){area.x+408,area.y+6,area.w-416,36},8,icon_mix(fill,accent,24));
            fit_label(area.x+53,area.y+6,353,2,ink,link->device.name);
            snprintf(label_text,sizeof(label_text),"%s · %s",connection_type(&link->device),
                cc_text(link->device.client_only?CC_TX_LAN_CLIENT_0283:CC_TX_LAN_SERVER_0927));
            fit_label(area.x+53,area.y+27,348,1,muted,label_text);
            const LanMapPulse pulse=lan_map_pulse(link,OSGetSystemTime());
            draw_link_strength(area.x+420,area.y+33,connection_bars(link),pulse.active&&pulse.cable>=0);
            connection_detail(link,label_text,sizeof(label_text));fit_label(area.x+454,area.y+15,244,1,ink,label_text);
            if(pulse.active && pulse.cable>=0)lan_draw_row_motion(link,&pulse,(Rect){area.x+58,area.y+42,135,2});
        }
    sc_close();
    } else {
        size_t head=sc_open(SC_DOCK_SUM,(Rect){38,104,774,151},52,1,3,0,dock_count_for(view,view->dock_tab),dock_summary_first(view->dock_transfer));
        for(unsigned row=0;row<DOCK_SUMMARY_ROWS+sc_extra;++row) {
            NotchTransfer item;
            if(!notch_transfer_at(view,view->dock_tab,head+row,&item))break;
            Rect area=sc_box(dock_summary_row(row));
            dock_mark_pixels(item.key,area,104,dock_summary_footer(dock_summary_height(view)).y-5);
            const bool fixed=item.key==view->notch_pinned;
            card(area,fixed||head+row==view->dock_transfer?accent:border,cream);
            if(item.local_copy)sd_backup_cue((Rect){area.x+7,area.y+3,25,35},!item.paused&&!item.pause_requested&&!item.waiting,accent);
            else if(item.cloud)cloud_cue((Rect){area.x+7,area.y+3,25,35},item.tab==DOCK_DOWNLOADS,!item.paused&&!item.waiting,accent);
            else action_icon(area.x+10,area.y+7,2,item.tab==DOCK_DOWNLOADS?ICON_TRAY:ICON_SEND,accent);
            fit_label(area.x+39,area.y+4,area.w-142,2,ink,item.name);
            const char *verb=item.paused?cc_text(CC_TX_PAUSED_0753):item.waiting?cc_text(CC_TX_QUEUED_0405):item.reconnecting?cc_text(CC_TX_RECONNECTING_0857):
                item.local_copy?cc_text(CC_TX_UP_SD_STAGE):item.tab==DOCK_DOWNLOADS?cc_text(CC_TX_RECEIVING_0853):item.percent<0?cc_text(CC_TX_QUEUED_0405):cc_text(CC_TX_UPLOADING_0999);
            if(item.percent>=0)snprintf(label_text,sizeof(label_text),"%s · %d%%",verb,item.percent>100?100:item.percent);
            else snprintf(label_text,sizeof(label_text),"%s",verb);
            fit_label(area.x+39,area.y+27,area.w-120,1,muted,label_text);
            if(!(notch_options&NOTCH_NO_PIN))draw_pin(notch_row_pin(area),fixed);
        }
        sc_close();
    }
    dock_footer(view,n,dock_summary_footer(dock_summary_height(view)),false);
}

static const UiView *notch_preview_view(const UiView *view)
{
    if(!view || view->setup.active || !view->settings_open || view->settings_page!=UI_NOTCH_PREVIEW_PAGE || view->notch_demo || view->offer_open)return view;
    static UiView demo;
    static QueueView simulated_queue;
    static LanServer peers[3];
    unsigned scenario=view->notch_preview_scenario%NOTCH_PREVIEW_SCENARIOS;
    unsigned level=view->notch_preview_level%3;
    const OSTime now=OSGetSystemTime();
    const uint64_t elapsed=view->notch_preview_started&&now>=view->notch_preview_started?
        OSTicksToMilliseconds(now-view->notch_preview_started):0;
    /* Cache simulated view snapshots; only geometry/input changes or a
       quarter-second tick need rebuild. GPU morph frames reuse textures. */
    static uint64_t stamp;
    const uint64_t signature=((uint64_t)scenario<<56)^((uint64_t)level<<54)^((uint64_t)view->notch_preview_tab<<52)^
        ((uint64_t)view->notch_preview_peer<<48)^((uint64_t)view->notch_preview_transfer<<40)^
        ((uint64_t)view->notch_preview_paused<<24)^((uint64_t)view->notch_preview_cancelled<<16)^view->notch_preview_priority;
    const uint64_t key=signature^view->notch_preview_changed^view->notch_preview_started^
        ((uint64_t)view->notch_preview_ips<<32)^((uint64_t)view->notch_preview_disconnected<<36)^(elapsed/250)^view->notch_preview_probe^((uint64_t)view->preview_halted<<60);
    if(stamp!=key||!demo.notch_demo) {
        memset(&demo,0,sizeof(demo));
        memset(&simulated_queue,0,sizeof(simulated_queue));
        stamp=key;
    }
    /* Input/HUD and selected control state must stay current each frame. */
    demo.notch_demo=true;demo.queue=&simulated_queue;
    demo.settings_open=true;demo.settings_page=UI_NOTCH_PREVIEW_PAGE;
    demo.drop_plan=view->drop_plan;demo.alerts_modal=view->alerts_modal;demo.alerts_cursor=view->alerts_cursor;
    demo.inbox=view->inbox;demo.inbox_demo=view->inbox_demo;demo.inbox_probe_peer=view->inbox_probe_peer;
    memcpy(demo.demo_alert_outcome,view->demo_alert_outcome,sizeof(demo.demo_alert_outcome));
    demo.settings_selected=view->settings_selected;
    demo.notch_preview_scenario=scenario;demo.notch_preview_level=level;demo.preview_halted=view->preview_halted;
    demo.notch_preview_pinned=view->notch_preview_pinned;
    demo.lan_private_ips=view->lan_private_ips;demo.own_ip="192.0.2.10";
    demo.queue_open=level>0 && ui_dock_allows_expansion();
    demo.dock_details=level==2;
    demo.dock_tab=view->notch_preview_tab;
    demo.dock_focus=-1;
    demo.dock_peer=view->notch_preview_peer;
    demo.dock_transfer=view->notch_preview_transfer;
    demo.dock_transfer_focus=view->notch_preview_focus;
    demo.dock_slide_direction=view->notch_preview_direction;
    demo.dock_link_focus=view->notch_preview_focus;
    demo.preview_queue=view->preview_queue;demo.notch_preview_completed=view->notch_preview_completed;
    demo.notch_preview_paused=view->notch_preview_paused;
    demo.notch_preview_cancelled=view->notch_preview_cancelled;
    demo.notch_preview_priority=view->notch_preview_priority;
    demo.notch_preview_started=view->notch_preview_started;
    memcpy(demo.notch_preview_pause_tick,view->notch_preview_pause_tick,sizeof(demo.notch_preview_pause_tick));
    memcpy(demo.notch_preview_pause_total,view->notch_preview_pause_total,sizeof(demo.notch_preview_pause_total));
    demo.wiimote_control=view->wiimote_control;
    demo.gamepad_control=view->gamepad_control;
    /* Preserve real input/clock HUD; synthetic transfer state never gets into main. */
    demo.touch_fx=view->touch_fx;
    demo.controller_kind=view->controller_kind;
    demo.controller_battery=view->controller_battery;
    demo.controller_battery_max=view->controller_battery_max;
    demo.controller_battery_valid=view->controller_battery_valid;
    demo.controller_charging=view->controller_charging;
    demo.controller_pointer=view->controller_pointer;
    demo.clock_hour=view->clock_hour;demo.clock_minute=view->clock_minute;
    demo.clock_valid=view->clock_valid;
    demo.rest_progress=view->rest_progress;demo.rest_arc_progress=view->rest_arc_progress;
    demo.rest_display=view->rest_display;
    if(scenario==1||scenario==4){
        peers[0]=(LanServer){.type="windows",.port=8765,.host="192.0.2.1"};
        peers[1]=(LanServer){.type="android",.port=8765,.host="192.0.2.2"};
        snprintf(peers[0].name,sizeof(peers[0].name),"%s",cc_text(CC_TX_SAMPLE_PC_0737));
        snprintf(peers[1].name,sizeof(peers[1].name),"%s",cc_text(CC_TX_SAMPLE_PHONE_0620));
        peers[2]=(LanServer){.type="windows",.port=8765,.host="192.0.2.3"};
        snprintf(peers[2].name,sizeof(peers[2].name),"%s 2",cc_text(CC_TX_SAMPLE_PC_0737));
        demo.links=peers;demo.link_count=demo.connection_count=0;
        memset(demo.dock_peer_ips,0,sizeof(demo.dock_peer_ips));
        for(size_t i=0;i<preview_peer_total(scenario);++i){
            unsigned id=preview_peer_id(scenario,view->notch_preview_disconnected,i);
            if(id==PREVIEW_PEER_LIMIT)break;
            if(i!=id)peers[i]=peers[id];
            ++demo.link_count;++demo.connection_count;
            demo.connections[i]=(UiConnection){.device=peers[i]};
            demo.connections[i].status="Conectado";
            demo.connections[i].probe_ok=true;
            demo.connections[i].probe_ended=now;
            demo.connections[i].probe_ms=id?88:17;
            if(view->notch_preview_ips&(1u<<id)){
                snprintf(demo.dock_peer_ips[i].host,sizeof(demo.dock_peer_ips[i].host),"%s",peers[i].host);
                demo.dock_peer_ips[i].port=peers[i].port;
            }
            if(id==view->notch_preview_probe_peer && view->notch_preview_probe &&
               now-view->notch_preview_probe<OSMillisecondsToTicks(PROBE_LEG_MS*2+PROBE_HOLD_MS+PROBE_TAIL_MS)){
                demo.connections[i].probe_started=view->notch_preview_probe;
                /* Synthetic acknowledgement is timed, not inferred from selection.
                   The same outbound/return renderer used by real peers plays both legs. */
                OSTime acknowledged=view->notch_preview_probe+OSMillisecondsToTicks(700);
                demo.connections[i].probe_ended=now>=acknowledged?(uint64_t)acknowledged:0;
                demo.connections[i].status="Probando.";
            }
        }
        if(demo.dock_peer>=demo.connection_count)demo.dock_peer=demo.connection_count?demo.connection_count-1:0;
    }
    if(scenario==2||scenario==4){
        const char *titles[]={cc_text(CC_TX_MARIO_KART_8_ZIP_1281),cc_text(CC_TX_SAMPLE_PROFILE_ZIP_0759),cc_text(CC_TX_DRC_SCREENSHOT_PNG_0256)};
        const char *types[]={cc_text(CC_TX_SAVE_0746),cc_text(CC_TX_ACCOUNT_0331),cc_text(CC_TX_IMAGE_0505)};
        const char *targets[]={cc_text(CC_TX_SAMPLE_PC_0737),cc_text(CC_TX_SAMPLE_PHONE_0620),cc_text(CC_TX_SAMPLE_PC_0737)};
        simulated_queue.count=simulated_queue.active=simulated_queue.pending=0;
        for(unsigned n=0;n<3;++n){
            unsigned idx=preview_order_at(&view->preview_queue,3,n,view->notch_preview_completed|view->notch_preview_cancelled,view->notch_preview_paused);
            if(idx>=6)break;
            unsigned bit=1u<<idx,i=idx-3;
            SendRow *q=&simulated_queue.rows[simulated_queue.count++];
            *q=(SendRow){.batch=1,.target=i,.state=!n&&!(view->notch_preview_paused&bit)?UPLOADING:QUEUED,.can_pause=true,
                .progress=(unsigned)(view->preview_queue.elapsed[idx]*100/preview_duration(idx)),
                .bytes=UINT64_C(5242880)*(i+1),.elapsed_ms=view->preview_queue.elapsed[idx],
                .paused=!!(view->notch_preview_paused&bit),.priority=!!(view->notch_preview_priority&bit)};
            snprintf(q->game,sizeof(q->game),"%s",titles[i]);snprintf(q->scope,sizeof(q->scope),"%s",types[i]);
            snprintf(q->device,sizeof(q->device),"%s",scenario==4&&i==2?"Google Drive":targets[i]);
            if(q->state==QUEUED)++simulated_queue.pending;else ++simulated_queue.active;
        }
    }
    if(scenario==3||scenario==4){
        unsigned hidden=view->notch_preview_completed|view->notch_preview_cancelled;
        demo.lan_incoming=(hidden&7u)!=7u;
        unsigned i=preview_order_at(&view->preview_queue,0,0,hidden,view->notch_preview_paused);
        demo.lan_receive_progress=i<3?(int)(view->preview_queue.elapsed[i]*100/preview_duration(i)):0;
    }
    /* Every sample has a direction and concrete device/file or error context.
       No network requests, file reads or mutations of the real notification list. */
    static const struct {unsigned direction; CcTextId title,detail;} samples[SAMPLE_NOTICE_KINDS]={
        {ISSUE_RECEIVED,CC_TX_INCOMING_REQUEST_0981,CC_TX_NOTICE_IN_DESC},
        {ISSUE_SENT,CC_TX_NOTICE_OUT_WAIT,CC_TX_NOTICE_OUT_DESC},
        {ISSUE_RECEIVED,CC_TX_NOTICE_IN_DONE,CC_TX_NOTICE_IN_OK_DETAIL},
        {ISSUE_SENT,CC_TX_NOTICE_OUT_DONE,CC_TX_NOTICE_OUT_OK_DETAIL},
        {ISSUE_SENT,CC_TX_NOTICE_OUT_ERR,CC_TX_NOTICE_OUT_ERR_DETAIL},
        {ISSUE_RECEIVED,CC_TX_NOTICE_IN_ERR,CC_TX_NOTICE_IN_ERR_DETAIL},
        {ISSUE_SENT,CC_TX_NOTICE_DRIVE_ERR,CC_TX_NOTICE_DRIVE_ERR_DETAIL},
        {ISSUE_GENERAL,CC_TX_NOTICE_LAN_ERR,CC_TX_NOTICE_LAN_ERR_DETAIL}
    };
    demo.issue_count=0;
    for(unsigned row=0;row<SAMPLE_NOTICE_KINDS;++row){
        int id=preview_notice_at(scenario,row);if(id<0)break;
        unsigned bit=1u<<id;
        if(!preview_notice_visible((unsigned)id,view->inbox_demo.deleted|view->inbox_demo.retried,
            demo.demo_alert_outcome,(view->notch_preview_disconnected&1u)!=0))continue;
        TransferIssue *i=&demo.issues[demo.issue_count++];i->direction=samples[id].direction;
        static const unsigned kinds[]={NC_IN,NC_OUT,NC_INFO,NC_INFO,NC_SEND_FAIL,NC_RECEIVE_FAIL,NC_DRIVE,NC_LINK};
        i->notice_cloud=id==SAMPLE_ERROR_DRIVE;i->notice_error=id>=SAMPLE_ERROR_OUT&&!(view->inbox_demo.retried&bit);
        if(id==SAMPLE_ERROR_LAN)snprintf(i->notice_peer.type,sizeof(i->notice_peer.type),"windows");
        i->serial=(unsigned)id+1;i->chosen=!!(view->inbox_demo.selected&bit);i->read=!!(view->inbox_demo.read&bit);
        i->notice_kind=kinds[id];
        CcTextId detail=samples[id].detail;
        snprintf(i->title,sizeof(i->title),"%s",cc_text(samples[id].title));
        snprintf(i->message,sizeof(i->message),"%s",cc_text(detail));
    }
    /* Transfer successes and cancellations stay in Activity, never the inbox. */
    unsigned tabs[3],n=ui_dock_tabs(&demo,tabs);
    bool current=false;
    for(unsigned i=0;i<n;++i)current|=tabs[i]==demo.dock_tab;
    if(!current && demo.dock_tab!=DOCK_ALERTS)demo.dock_tab=n?tabs[0]:DOCK_LINKS;
    NotchTransfer item;
    demo.notch_pinned=view->notch_preview_pinned_key;
    if(view->notch_preview_pinned&&!demo.notch_pinned&&notch_header_transfer(&demo,&item))demo.notch_pinned=item.key;
    return &demo;
}
enum { NC_DEMO_TERMINAL=9 }; /* sample serials: fixture id+1, then queue id+9 */
const UiView *ui_inbox_model(const UiView *v){return notch_preview_view(v);}
NoticeRow ui_inbox_row(const UiView *m,unsigned i){
    NoticeRow row={0};
    if(m->offer_pending){
        if(!i)return (NoticeRow){(UINT64_C(1)<<32)|m->offer.serial,NC_IN,m->offer_read,m->offer_chosen,true};
        --i;
    }
    if(i>=m->issue_count)return row;
    const TransferIssue *e=&m->issues[i];
    row=(NoticeRow){e->serial,e->notice_kind,e->read,e->chosen,nc_pending(e->notice_kind)};
    if(!m->notch_demo&&e->notice_kind==NC_OUT){
        row.pending=false;
        if(m->queue)for(size_t j=0;j<m->queue->count;++j){
            const SendRow *q=&m->queue->rows[j];
            if(q->batch==e->retry_batch&&q->target==e->retry_target&&q->attempts==e->queue_attempt&&q->state==OFFERED){row.pending=true;break;}
        }
        if(!row.pending)row.kind=NC_INFO;
    }
    return row;
}
unsigned ui_alert_item_count(const UiView *view){
    const UiView *model=notch_preview_view(view);
    return model->issue_count+(model->offer_pending?1u:0u);
}
unsigned ui_notch_preview_step(const UiView *view,int direction){
    const UiView *demo=notch_preview_view(view);
    return ui_dock_step(demo,demo->dock_tab,direction);
}
int ui_preview_peer_move(const UiView *view,int focus,int dx,int dy){return ui_dock_link_move(notch_preview_view(view),focus,dx,dy);}
int ui_preview_peer_action(const UiView *view,int focus){return ui_dock_link_action(notch_preview_view(view),focus);}
size_t ui_notch_preview_peer_count(const UiView *view){return notch_preview_view(view)->connection_count;}
size_t ui_notch_preview_transfer_count(const UiView *view){return ui_dock_transfer_count(notch_preview_view(view));}
int ui_notch_preview_transfer_action(const UiView *view,int focus){return ui_dock_transfer_action(notch_preview_view(view),focus);}
unsigned ui_notch_preview_transfer_bit(const UiView *view){
    NotchTransfer item;const UiView *demo=notch_preview_view(view);
    if(!notch_transfer_at(demo,demo->dock_tab,demo->dock_transfer,&item))return 0;
    return 1u<<(item.tab==DOCK_DOWNLOADS?(unsigned)(item.key&3):(unsigned)item.target+3u);
}
uint64_t ui_notch_preview_transfer_key(const UiView *view,bool header){
    NotchTransfer item;const UiView *demo=notch_preview_view(view);
    return (header?notch_header_transfer(demo,&item):notch_transfer_at(demo,demo->dock_tab,demo->dock_transfer,&item))?item.key:0;
}
static void draw_notch_preview(const UiView *view)
{
#include "workspace_begin.inc"
    const char *names[]={cc_text(CC_TX_NO_ACTIVITY_0934),cc_text(CC_TX_LAN_DEVICES_0427),cc_text(CC_TX_SEND_IN_PROGRESS_0419),cc_text(CC_TX_DOWNLOAD_IN_PROGRESS_0351),cc_text(CC_TX_COMBINED_ACTIVITY_0140)};
    const char *labels[]={cc_text(CC_TX_SHOW_NOTCH_0611),cc_text(CC_TX_ALLOW_EXPANSION_0764),cc_text(CC_TX_HIGHLIGHT_ALERTS_0891),cc_text(CC_TX_SHOW_DEVICES_0610),
        cc_text(CC_TX_COUNT_UPLOADS_AND_DOWNLOADS_0313),cc_text(CC_TX_SHOW_PINNED_TRANSFER_0612),cc_text(CC_TX_REDUCE_MOTION_0866),cc_text(CC_TX_RESET_NOTCH_0900)};
    draw_proto_shell(view,7);
    draw_notch(view);
    label(169,84,669,1,muted,cc_text(CC_TX_SETTINGS_NOTCH_SIMULATION_0108));
    static const CcTextId notes[]={CC_TX_TRY_IDLE,CC_TX_TRY_PEERS,CC_TX_TRY_UPLOAD,CC_TX_TRY_DOWNLOAD,CC_TX_TRY_BOTH};
    unsigned which=view->notch_preview_scenario%NOTCH_PREVIEW_SCENARIOS;
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    Rect stage={180,101,642,70};
    card((Rect){168,101,672,279},border,cream); /* simulation context plus its options in one panel */
    pill((Rect){stage.x+12,stage.y+11,42,43},10,beige);
    action_icon(stage.x+22,stage.y+20,3,which==0?ICON_INFO:which==1?ICON_LAN:which==2?ICON_SEND:which==3?ICON_TRAY:ICON_NETWORK,accent);
    fit_label(stage.x+66,stage.y+6,stage.w-77,3,ink,names[which]);
    cloud_wrap(stage.x+66,stage.y+36,stage.w-77,1,muted,cc_text(notes[which]),2);
    settings_panel_heading(pane_x(pane_wide,180),172,pane_x(pane_wide,822)-pane_x(pane_wide,180),p,cc_text(CC_TX_CONTROLS_GENERAL));
    for(unsigned i=0;i<8;++i)notch_option_panel_row(demo_option(i),p,view->settings_selected==i,i,labels[i]);
    shortcut_id(demo_prev,CC_TX_L_PREVIOUS_0528);
    shortcut_id(demo_next,CC_TX_R_NEXT_0836);
    shortcut(demo_play,names[view->notch_preview_scenario%NOTCH_PREVIEW_SCENARIOS]);
    shortcut_id(demo_back,CC_TX_B_BACK_0208);
    shortcut_id(demo_tab_prev,CC_TX_OPEN_1215);
    if(which>=2)shortcut_id(demo_tab_next,view->preview_halted?CC_TX_X_RESUME_1123:CC_TX_X_PAUSE_1120);
    NotchTransfer item;
    if(notch_header_transfer(view,&item))shortcut_state_id(demo_pin,view->notch_preview_pinned?CC_TX_Y_UNPIN_1143:CC_TX_Y_PIN_1144,view->notch_preview_pinned);
#include "workspace_end.inc"
}

enum { NOTCH_MOTION_MS=260, NOTCH_REGION_X=20, NOTCH_REGION_W=814, NOTCH_REGION_H=HEIGHT-DOCK_TOP };
static OSTime notch_motion_started,gpu_notch_started,gpu_dock_tab_started;
static int gpu_dock_tab_direction;
static OSTime gpu_dock_exit_started,gpu_lan_close_exit_started;
static Rect gpu_dock_exit_source;
static DockTransferPixels exit_ghosts,exit_survivors_from,exit_survivors_to;
static bool exit_map_animation;static int exit_clip_bottom;

static int gpu_notch_goal,gpu_notch_from,gpu_notch_back_extent;
static bool gpu_notch_pending_redraw;
static unsigned transition_local;
static bool workspace_body_hit_blocked(int x,int y)
{
#ifndef CREAM_PERF_BASELINE
    if(!renderer||!transition_start)return false;
    /* Keep the contextual Previous/Next and layer switches responsive;
       individual animated action rows do not accept stale hit tests. */
    if(transition_local==2){
        for(unsigned i=0;i<4;++i){Rect r=pane_rect(compact_drawer,proto_action_row(i));if(contains(r,x,y))return true;}
        return false;
    }
    return (transition_local==3||transition_local==4||transition_local==CLOUD_ENTRANCE_TRANSITION)&&
        x>=workspace_transition_zone.x&&x<workspace_transition_zone.x+workspace_transition_zone.w&&
        y>=workspace_transition_zone.y&&y<workspace_transition_zone.y+workspace_transition_zone.h;
#else
    (void)x;(void)y;return false;
#endif
}

static int notch_motion_from,notch_motion_to;
static bool notch_motion_repaint;
static uint32_t *notch_underlay,*notch_previous;

static int notch_height_at(int from,int to,unsigned elapsed)
{
    if(elapsed>=NOTCH_MOTION_MS)return to;
    /* Smoothstep, with equal acceleration and deceleration. Both directions
       stay visible through the middle of the drawer instead of snapping
       almost all of the distance during the first few frames. */
    const int64_t t=elapsed,d=NOTCH_MOTION_MS;
    return from+(int)((int64_t)(to-from)*t*t*(3*d-2*t)/(d*d*d));
}
static int notch_morph_height(OSTime now)
{
    if(!notch_motion_started)return notch_motion_to;
    return notch_height_at(notch_motion_from,notch_motion_to,
        (unsigned)OSTicksToMilliseconds(now-notch_motion_started));
}

static int notch_visible_extent(void){
    const OSTime now=OSGetSystemTime();
    if(gpu_notch_started && now-gpu_notch_started<OSMillisecondsToTicks(NOTCH_MOTION_MS))
        return notch_height_at(gpu_notch_from,gpu_notch_goal,(unsigned)OSTicksToMilliseconds(now-gpu_notch_started));
    if(notch_motion_started && now-notch_motion_started<OSMillisecondsToTicks(NOTCH_MOTION_MS))return notch_morph_height(now);
    return -1;
}

static void draw_dock_transfers(const UiView *view){
    size_t count=ui_dock_transfer_count(view);
    size_t selected=count&&view->dock_transfer>=count?count-1:view->dock_transfer;
    size_t first=sc_open(SC_DOCK_TX,(Rect){38,104,774,300},153,1,2,0,count,dock_transfer_first(selected));
    for(unsigned row=0;row<(DOCK_TRANSFER_ROWS+sc_extra)&&first+row<count;++row){
        NotchTransfer item;
        if(!notch_transfer_at(view,view->dock_tab,first+row,&item))break;
        Rect r=sc_box(dock_transfer_row(row));
        bool focus=first+row==selected;
        uint32_t fill=focus?beige:cream;
        dock_mark_pixels(item.key,r,104,dock_detail_footer(view).y-5);
        card(r,focus?accent:border,fill);
        const char *device=item.tab==DOCK_DOWNLOADS?item.source:item.destination;
        const char *device_type=device&&(strstr(device,"Móvil")||strstr(device,"phone"))?"android":device&&strstr(device,"Drive")?"drive":"windows";
        for(size_t i=0;i<view->connection_count;++i)
            if(device&&!strcmp(device,view->connections[i].device.name))device_type=view->connections[i].device.type;
        if(item.local_copy)sd_backup_cue((Rect){r.x+9,r.y+9,38,39},!item.paused&&!item.pause_requested&&!item.waiting,accent);
        else if(item.cloud)cloud_cue((Rect){r.x+9,r.y+9,38,39},item.tab==DOCK_DOWNLOADS,!item.paused&&!item.waiting,accent);
        else node_badge((Rect){r.x+9,r.y+11,38,38},device_type,fill,accent);
        fit_label(r.x+55,r.y+6,r.w-70,2,ink,item.name);
        fit_label(r.x+55,r.y+26,r.w-70,1,muted,device?device:"");
        int pct=item.percent<0?-1:item.percent>100?100:item.percent;
        Rect track={r.x+55,r.y+52,r.w-179,6};
        pill(track,3,icon_mix(fill,muted,58));
        if(pct>0)pill((Rect){track.x,track.y,track.w*pct/100,track.h},3,accent);
        char meta[256],size[32],speed[48],elapsed[32];
        if(pct>=0)snprintf(meta,sizeof(meta),"%d%%",pct);else snprintf(meta,sizeof(meta),"%s",cc_text(CC_TX_SYMBOL_1252));
        notch_badge_text((Rect){track.x+track.w+3,track.y-9,64,24},ink,meta);
        if(!(notch_options&NOTCH_NO_PIN))draw_pin(dock_transfer_button(r,3),item.key==view->notch_pinned);
        snprintf(meta,sizeof(meta),cc_text(CC_TX_SOURCE_100S_0732),item.source&&*item.source?item.source:cc_text(CC_TX_UNKNOWN_SOURCE_0730));
        fit_label(r.x+12,r.y+68,353,1,ink,meta);
        snprintf(meta,sizeof(meta),"%s%s",cc_text(CC_TX_DESTINATION_0363),item.destination&&*item.destination?item.destination:cc_text(CC_TX_UNKNOWN_DESTINATION_0362));
        fit_label(r.x+375,r.y+68,385,1,ink,meta);
        const char *state=item.paused?cc_text(CC_TX_PAUSED_0753):item.pause_requested?cc_text(CC_TX_PAUSING_0754):item.reconnecting?cc_text(CC_TX_RECONNECTING_0857):
            item.waiting?cc_text(CC_TX_QUEUED_0405):item.local_copy?cc_text(CC_TX_UP_SD_STAGE):item.packing?cc_text(CC_TX_PREPARING_ZIP_0779):item.tab==DOCK_DOWNLOADS?cc_text(CC_TX_RECEIVING_0853):cc_text(CC_TX_SENDING_0413);
        if(item.bytes)file_browser_size(size,sizeof(size),item.bytes);else snprintf(size,sizeof(size),"%s",cc_text(CC_TX_SIZE_1016));
        if(item.elapsed)snprintf(elapsed,sizeof(elapsed),"%llu:%02llu",(unsigned long long)(item.elapsed/60000),(unsigned long long)(item.elapsed/1000%60));else snprintf(elapsed,sizeof(elapsed),"%s",cc_text(CC_TX_TIME_1022));
        if(item.bytes&&item.elapsed&&pct>=0){
            double rate=(double)item.bytes*pct*10.0/item.elapsed;
            char rate_text[32];file_browser_size(rate_text,sizeof(rate_text),(rate>=(double)UINT64_MAX?UINT64_MAX:(uint64_t)rate));
            snprintf(speed,sizeof(speed),"~%s/s",rate_text);
        }else snprintf(speed,sizeof(speed),"%s",cc_text(CC_TX_SYMBOL_1252));
        unsigned source=(unsigned)(item.key>>60);
        snprintf(meta,sizeof(meta),"%s  /  %s  /  %s",item.local_copy?"SD":item.cloud||source==2||source==3?"Google Drive":"LAN",item.type&&*item.type?item.type:cc_text(CC_TX_FILE_0180),size);
        fit_label(r.x+12,r.y+90,355,1,muted,meta);
        snprintf(meta,sizeof(meta),"%s  /  %s  /  %s",state,elapsed,speed);fit_label(r.x+375,r.y+90,381,1,muted,meta);
        if(focus){
            const char *titles[]={item.paused||item.pause_requested?cc_text(CC_TX_RESUME_0841):cc_text(CC_TX_PAUSE_0755),cc_text(CC_TX_CANCEL_0254),item.priority?cc_text(CC_TX_HIGH_PRIORITY_0784):cc_text(CC_TX_PRIORITIZE_0785)};
            for(unsigned a=0;a<3;++a)if(ui_dock_transfer_action(view,(int)a)!=UI_NONE)shortcut_state(dock_transfer_button(r,a),titles[a],view->dock_transfer_focus==(int)a);
            if(view->dock_transfer_focus==3){Rect p=dock_transfer_button(r,3);horizontal(p.x+4,p.y+p.h-2,p.w-8,accent);}
        }else if(item.priority)fit_label(r.x+12,r.y+117,250,1,accent,cc_text(CC_TX_HIGH_PRIORITY_0783));
    }
    sc_close();
    if(!count)empty_panel((Rect){36,155,782,174},MASK(pattern_lan),MASK(empty_queue),cc_text(CC_TX_NO_ACTIVE_TRANSFERS_0978),cc_text(CC_TX_FILES_WILL_APPEAR_HERE_0578));
}
static void draw_dock_panel(const UiView *view)
{
    if(!capture) lan_motion.kind=LAN_MOTION_NONE;
#ifndef CREAM_PERF_BASELINE
    if (!capture && !sc_partial_rows) motion_count = 0;
#endif
    const bool detailed=view->dock_details || view->dock_tab==DOCK_ALERTS;
    unsigned tabs[3],n=0;
    if(!sc_partial_rows){
    draw_notch_surface(detailed,detailed?dock_detail_extent(view):(int)dock_summary_height(view));
    n=ui_dock_tabs(view,tabs);
    if(view->dock_tab!=DOCK_ALERTS) {
        const unsigned local=dock_local_backup_count(view);
        const char *titles[]={cc_text(CC_TX_DEVICES_0426),
            cc_text(local&&local==dock_count_for(view,DOCK_TRANSFERS)?CC_TX_BACKUPS_0899:CC_TX_SENDS_0422),
            cc_text(CC_TX_DOWNLOADS_0358),cc_text(CC_TX_ALERTS_0196)};
        if(n>1){shortcut_id(dock_shoulder(n,false),CC_TX_L_1250);shortcut_id(dock_shoulder(n,true),CC_TX_R_1251);}
        for(unsigned i=0;i<n;++i) {
            Rect tab=dock_live_tab(i,n);
            bool hot=tabs[i]==view->dock_tab || view->dock_focus==(int)tabs[i];
            glossy_button_state(tab,hot);
            const int reserve=(notch_options&NOTCH_NO_COUNTS)?0:31;
            centered_notch_label(tab.x+(tab.w-reserve)/2,tab.x+4,tab.x+tab.w-reserve-3,tab.y+(tab.h-14)/2,2,ink,titles[tabs[i]]);
            if(!(notch_options&NOTCH_NO_COUNTS))notch_count_pill((Rect){tab.x+tab.w-32,tab.y+9,27,20},(unsigned)dock_count_for(view,tabs[i]),hot?cream:beige);
            if(view->dock_focus==(int)tabs[i])pill((Rect){tab.x+12,tab.y+tab.h-6,tab.w-24,2},1,ink);
        }
    }
    draw_notch_controls(view);
    }
    if(!detailed) {draw_dock_summary(view);return;}
    if (view->dock_tab == DOCK_LINKS) {
        char info[180];
        const size_t count=view->connection_count;
        size_t selected=count&&view->dock_peer>=count?count-1:view->dock_peer,first=sc_open(SC_DOCK_PEER,(Rect){37,106,775,257},132,1,2,0,count,dock_peer_first(selected));
        for(unsigned row=0;row<(DOCK_DETAIL_PEERS+sc_extra)&&first+row<count;++row){
            size_t index=first+row;const bool focus=index==selected;
            const UiConnection *link=&view->connections[index];
            Rect rect=sc_box(dock_peer_card(row,count));
            mark_device_pixels(false,&link->device,rect,106,363);
            int name_width,metric_x;Rect stage=fitted_device_card(rect,!view->lan_private_ips,&name_width,&metric_x);
            uint32_t fill=focus?beige:cream;card(rect,focus?accent:border,fill);
            node_badge((Rect){rect.x+10,rect.y+7,40,39},link->device.type,fill,accent);
            fit_label(rect.x+59,rect.y+6,name_width,2,ink,link->device.name);
            const bool ip_visible=ui_dock_peer_ip((UiView*)view,index,false);
            snprintf(info,sizeof(info),"%s  /  %s%s%s",connection_type(&link->device),
                cc_text(link->device.client_only?CC_TX_LAN_CLIENT_0283:CC_TX_LAN_SERVER_0927),
                ip_visible?"  /  ":"",ip_visible?link->device.host:"");
            fit_label(rect.x+59,rect.y+29,name_width,1,muted,info);
            if(!view->lan_private_ips)
                shortcut_state_id(dock_peer_ip_button(rect),ip_visible?CC_TX_HIDE_0719:CC_TX_SHOW_IP_1046,focus&&view->dock_link_focus==DOCK_PEER_IP);
            pill(stage,8,icon_mix(fill,accent,23));
            const LanMapPulse pulse=lan_map_pulse(link,OSGetSystemTime());
            const bool running=pulse.active&&pulse.cable>=0;
            const unsigned bars=connection_bars(link);
            const uint32_t wire=running?theme_warning():bars>=3?green:bars==2?theme_warning():bars?theme_error():muted;
            int cy=stage.y+(stage.h-36)/2;
            action_icon(stage.x+9,cy+5,3,ICON_WIIU_CONSOLE,ink);
            Rect test_box=dock_card_action(rect,DOCK_PEER_TEST);
            int wire_w=test_box.x-stage.x-39-56;
            Rect track={stage.x+38,cy+18,wire_w>248?248:wire_w,3};pill(track,1,wire);
            if(running)lan_draw_row_motion(link,&pulse,track);
            device_icon(track.x+track.w+10,cy+2,link->device.type,ink,fill);
            if(running)fit_label(track.x+8,cy-1,track.w-14,1,muted,cc_text(CC_TX_TESTING_0788));
            /* A pulse cannot manufacture telemetry; only shared LAN data supplies signal and RTT. */
            draw_link_strength(metric_x,rect.y+32,bars,running);
            connection_detail(link,info,sizeof(info));fit_label(metric_x+32,rect.y+15,137,1,ink,info);
            shortcut_state_id(dock_card_action(rect,DOCK_PEER_TEST),CC_TX_A_TEST_CONNECTION_0077,focus&&view->dock_link_focus==DOCK_PEER_TEST);
            if(ui_dock_link_action(view,DOCK_PEER_DROP)!=UI_NONE)shortcut_state_id(dock_card_action(rect,DOCK_PEER_DROP),CC_TX_X_DISCONNECT_DEVICE_1105,focus&&view->dock_link_focus==DOCK_PEER_DROP);
        }
    sc_close();
        if(sc_partial_rows)return;
        if(!count)empty_panel((Rect){36,129,782,155},MASK(pattern_lan),MASK(empty_lan),cc_text(CC_TX_NO_CONNECTED_DEVICES_0948),cc_text(CC_TX_DEVICES_IN_THIS_SESSION_APPEAR_HERE_0580));
        if(ui_dock_link_action(view,DOCK_SESSION_CLOSE)!=UI_NONE)shortcut_state_id(dock_link_button(DOCK_SESSION_CLOSE),CC_TX_LAN_CLOSE_SHORT_3050,view->dock_link_focus==DOCK_SESSION_CLOSE);
        if(!view->notch_demo && view->hosting)shortcut_state_id(dock_link_button(DOCK_SESSION_STOP),CC_TX_STOP_SERVER_0168,view->dock_link_focus==DOCK_SESSION_STOP);
    } else if (view->dock_tab == DOCK_ALERTS) {
        draw_issues(view,true);
    } else if(dock_transfer_tab(view->dock_tab))draw_dock_transfers(view);
    else draw_queue(view);
    if (view->offer_pending && view->dock_tab == DOCK_ALERTS) {
        label(36,91,500,2,ink,cc_text(CC_TX_INCOMING_REQUEST_0981));
        shortcut_id(dock_offer,CC_TX_A_REVIEW_REQUEST_0084);
    }
    if (!sc_partial_rows && view->dock_tab!=DOCK_ALERTS && !view->queue_detail)dock_footer(view,n,dock_detail_footer(view),true);
    if (view->dock_close_confirm) {
        char caption[92];
        if(view->dock_stop_confirm)
            snprintf(caption,sizeof(caption),cc_text(CC_TX_THE_WII_U_WILL_NO_LONGER_ACCEPT_INCOMI_0537));
        else snprintf(caption,sizeof(caption),cc_text(CC_TX_U_LAN_CONNECTIONS_WILL_CLOSE_0917),(unsigned)view->connection_count);
        card((Rect){123,158,608,195},accent,cream);
        label(153,182,540,2,ink,view->dock_stop_confirm?cc_text(CC_TX_STOP_THE_LAN_SERVER_1191):cc_text(CC_TX_CLOSE_ALL_LAN_CONNECTIONS_1192));
        fit_label(153,223,536,2,muted,caption);
        shortcut_id(delete_cancel,CC_TX_B_CANCEL_0202);
        shortcut_id(delete_accept,view->dock_stop_confirm?CC_TX_A_STOP_0058:CC_TX_A_CLOSE_ALL_0063);
    }
}

static int notch_goal(const UiView *view)
{
    if(!view || !view->queue_open || view->offer_open)return 0;
    return view->dock_details||view->dock_tab==DOCK_ALERTS?dock_detail_extent(view):(int)dock_summary_height(view);
}
static void blur_backdrop(uint32_t **pixels,bool *ready,unsigned shade);
static void dim_zone(Rect r,uint32_t tone,unsigned alpha);

static void notch_backdrop_sync(const UiView *view)
{
    static unsigned revision;
    static int section=-2;
    static bool expanded;
    const int now_section=ui_workspace_section(view);
    const bool detailed=view->dock_details || view->dock_tab==DOCK_ALERTS;
    if(capture || revision!=appearance_rev || section!=now_section || detailed!=expanded)
        notch_backdrop_ready=false;
    revision=appearance_rev;section=now_section;expanded=detailed;
}
static void draw_notch_backdrop(const UiView *view)
{
    notch_backdrop_sync(view);
    const bool detailed=view->dock_details || view->dock_tab==DOCK_ALERTS;
    /* The shading is baked into the same cached last blur pass. Changing
       levels costs one filter, never a 410k-pixel dim on each scroll frame. */
    blur_backdrop(&notch_backdrop,&notch_backdrop_ready,detailed?148u:220u);
    if(capture)notch_backdrop_ready=false;
}

static void render_notch_overlay(const UiView *view)
{
    const bool opened=view->queue_open;
    const int goal=notch_goal(view);
    static UiView under;
    const OSTime now=OSGetSystemTime();
    if(gpu_paint_notch && !capture) {
        notch_motion_to=goal;notch_motion_started=0;
        const bool reuse=sc_frame_only && opened && !view->resting && !view->offer_open &&
            (sc_owner==SC_DOCK_SUM || sc_owner==SC_DOCK_PEER || sc_owner==SC_DOCK_TX);
        notch_backdrop_sync(view);
        if(opened && notch_backdrop_ready && !reuse){
            if(notch_backdrop)memcpy(canvas,notch_backdrop,sizeof(canvas));
            draw_dock_panel(view);
            return;
        }
        if(reuse && sc_under_ready && dock_under){
            memcpy(canvas,dock_under,sizeof(canvas));
#ifndef CREAM_PERF_BASELINE
            motion_count=0;
#endif
        }else{
            under=*view;under.queue_open=false;draw_page(&under);sc_under_ready=false;
            if(reuse){
                if(!dock_under)dock_under=malloc(sizeof(canvas));
                if(dock_under){memcpy(dock_under,canvas,sizeof(canvas));sc_under_ready=true;dock_under_valid=false;}
            }
        }
        if(opened){
            draw_notch_backdrop(view);
#ifndef CREAM_PERF_BASELINE
            motion_count=0;
#endif
            lan_motion.kind=LAN_MOTION_NONE;draw_dock_panel(view);
        }
        else notch_backdrop_ready=false;
        return;
    }
    if(!capture && (notch_options&NOTCH_REDUCE_MOTION)){
        notch_motion_to=goal;notch_motion_started=0;
    }
    bool started_now=false;
    if(!capture && goal!=notch_motion_to) {
        if(!notch_previous)notch_previous=malloc((size_t)NOTCH_REGION_W*NOTCH_REGION_H*sizeof(uint32_t));
        if(!notch_underlay)notch_underlay=malloc((size_t)NOTCH_REGION_W*NOTCH_REGION_H*sizeof(uint32_t));
        if(notch_previous)for(int y=0;y<NOTCH_REGION_H;++y)
            memcpy(notch_previous+(size_t)y*NOTCH_REGION_W,
              canvas+(size_t)(DOCK_TOP+y)*WIDTH+NOTCH_REGION_X,NOTCH_REGION_W*sizeof(uint32_t));
        notch_motion_from=notch_morph_height(now);
        notch_motion_to=goal;
        notch_motion_started=notch_previous&&notch_underlay?now:0;
        started_now=notch_motion_started!=0;
    }
    if(opened) {
        under=*view;under.queue_open=false;
        draw_page(&under);
        draw_notch_backdrop(view);
#ifndef CREAM_PERF_BASELINE
        motion_count=0;
#endif
        lan_motion.kind=LAN_MOTION_NONE;
    } else {
        notch_backdrop_ready=false;
        draw_page(view);
    }
    if(capture || !notch_motion_started) {
        if(opened)draw_dock_panel(view);
        return;
    }
    if(now-notch_motion_started>=OSMillisecondsToTicks(NOTCH_MOTION_MS)) {
        notch_motion_started=0;
        if(opened)draw_dock_panel(view);
        return;
    }
    const int height=notch_morph_height(now);
    /* Store the actual backdrop beneath a short expanding lip. No control
       or predetermined full-width footer may peek through its silhouette. */
    if(height>0&&height<48)for(int y=0;y<height;++y)
        memcpy(notch_underlay+(size_t)y*NOTCH_REGION_W,
            canvas+(size_t)(DOCK_TOP+y)*WIDTH+NOTCH_REGION_X,NOTCH_REGION_W*sizeof(uint32_t));
    if(goal>=notch_motion_from) {
        for(int y=height;y<goal;++y)memcpy(notch_underlay+(size_t)y*NOTCH_REGION_W,
             canvas+(size_t)(DOCK_TOP+y)*WIDTH+NOTCH_REGION_X,NOTCH_REGION_W*sizeof(uint32_t));
        if(opened)draw_dock_panel(view);
        if(height>=48 && height<goal){
            for(int y=0;y<48;++y)memmove(canvas+(size_t)(DOCK_TOP+height-48+y)*WIDTH+NOTCH_REGION_X,
                canvas+(size_t)(DOCK_TOP+goal-48+y)*WIDTH+NOTCH_REGION_X,NOTCH_REGION_W*sizeof(uint32_t));
        }
        for(int y=height;y<goal;++y)memcpy(canvas+(size_t)(DOCK_TOP+y)*WIDTH+NOTCH_REGION_X,
             notch_underlay+(size_t)y*NOTCH_REGION_W,NOTCH_REGION_W*sizeof(uint32_t));
    } else {
        if(opened)draw_dock_panel(view);
        const int floor=goal>=48?goal-48:goal;
        for(int y=floor;y<height;++y)memcpy(canvas+(size_t)(DOCK_TOP+y)*WIDTH+NOTCH_REGION_X,
             notch_previous+(size_t)y*NOTCH_REGION_W,NOTCH_REGION_W*sizeof(uint32_t));
        if(height>=48 && notch_motion_from>=48 && height<notch_motion_from){
            for(int y=0;y<48;++y)memcpy(canvas+(size_t)(DOCK_TOP+height-48+y)*WIDTH+NOTCH_REGION_X,
                notch_previous+(size_t)(notch_motion_from-48+y)*NOTCH_REGION_W,NOTCH_REGION_W*sizeof(uint32_t));
        }
    }
    if(height>0&&height<48){
        for(int y=0;y<height;++y)memcpy(canvas+(size_t)(DOCK_TOP+y)*WIDTH+NOTCH_REGION_X,
            notch_underlay+(size_t)y*NOTCH_REGION_W,NOTCH_REGION_W*sizeof(uint32_t));
        const bool retro=solid_style==MATERIAL_ENAMEL;
        draw_notch_rows(DOCK_TOP+height,DOCK_TOP,retro,notch_face_tone(retro),notch_rim_tone(retro));
    }
    if(started_now)notch_motion_started=OSGetSystemTime();
}

static void draw_dock(const UiView *view)
{
    render_notch_overlay(view);
}

static int dock_offset(OSTime now)
{
    if (!dock_started) return dock_target ? 0 : DOCK_TRAVEL;
    unsigned elapsed = (unsigned)OSTicksToMilliseconds(now-dock_started);
    if (elapsed >= DOCK_DURATION) return dock_to;
    int remaining = DOCK_DURATION-(int)elapsed;
    return dock_to + (dock_from-dock_to)*remaining*remaining/(DOCK_DURATION*DOCK_DURATION);
}

static void draw_scene(const UiView *view)
{
    if (capture) {
        if (view->queue_open && !view->offer_open) draw_dock(view);
        else draw_page(view);
        return;
    }
    OSTime now = OSGetSystemTime();
    if(!view->offer_open && (view->queue_open || notch_motion_to || notch_motion_started)) {
        dock_target=view->queue_open;dock_started=0;
        render_notch_overlay(view);
        return;
    }
    if (dock_target != view->queue_open) {
        dock_from = dock_offset(now);
        dock_target = view->queue_open;
        dock_to = dock_target ? 0 : DOCK_TRAVEL;
        dock_started = now;
        dock_under_valid = false;
        dock_panel_valid = false;
        if (dock_target && have_frame && !view->offer_open) {
            if (!dock_under) dock_under = malloc(sizeof(canvas));
            if (dock_under) {
                memcpy(dock_under,canvas,sizeof(canvas));
                dock_under_valid = true;
            }
        }
        transition_start = 0;
    }
    int offset = dock_offset(now);
    if (dock_started && now-dock_started >= (OSTime)OSMillisecondsToTicks(DOCK_DURATION)) dock_started = 0;
    if (view->offer_open || offset >= DOCK_TRAVEL) {
        draw_page(view);
        return;
    }
    if (!offset) {
        draw_dock(view);
        return;
    }
    if (!dock_under) dock_under = malloc(sizeof(canvas));
    if (!dock_panel) dock_panel = malloc(sizeof(canvas));
    if (!dock_under || !dock_panel) {
        if (dock_target) draw_dock(view);
        else draw_page(view);
        return;
    }
    if (!dock_under_valid) {
        draw_page(view);
        memcpy(dock_under,canvas,sizeof(canvas));
        dock_under_valid = true;
    }
    if (!dock_panel_valid) {
        draw_dock(view);
        memcpy(dock_panel,canvas,sizeof(canvas));
        dock_panel_valid = true;
    } else memcpy(canvas,dock_panel,sizeof(canvas));
    size_t visible = (size_t)(DOCK_TRAVEL-offset)*WIDTH;
    memmove(canvas+DOCK_TOP*WIDTH,canvas+(DOCK_TOP+offset)*WIDTH,visible*sizeof(uint32_t));
    memcpy(canvas+DOCK_TOP*WIDTH+visible,dock_under+DOCK_TOP*WIDTH+visible,
           (size_t)offset*WIDTH*sizeof(uint32_t));
#ifndef CREAM_PERF_BASELINE
    motion_count = 0;
#endif
}

static void dim_zone(Rect r,uint32_t tone,unsigned alpha){
    for(int y=r.y;y<r.y+r.h;++y)for(int x=r.x;x<r.x+r.w;++x){
        if((unsigned)x>=WIDTH||(unsigned)y>=HEIGHT)continue;
        if(capture){uint8_t *q=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;
            unsigned c=over_text(((unsigned)q[2]<<24)|(q[1]<<16)|(q[0]<<8)|255,tone,alpha);
            q[0]=c>>8;q[1]=c>>16;q[2]=c>>24;
        }else{uint32_t *q=canvas+y*WIDTH+x;*q=over_text(*q,tone,alpha);}
    }
}
/* The veil fills the entire rail, not just its selected entry. Draw all
   wrapped lines with the actual font metrics; no ellipses or tiny inset card. */
static void draw_sim_lock(const UiView *view){
    if(!view->notch_demo||compact_drawer)return;
    const Rect rail={0,70,162,HEIGHT-70};
    const uint32_t scrim=icon_mix(0x101018ff,accent,38),white=0xfffaf3ff;
    dim_zone(rail,scrim,232);
    const int cx=rail.w/2,width=rail.w-18,fs=2,step=cloud_font_height(fs)+3;
    const char *copy=cc_text(CC_TX_SIM_MENU_LOCKED),*p=copy;
    char line[192];unsigned rows=0;
    while(*p){size_t n=cloud_line(line,p,width,fs);if(!n)break;p+=n;++rows;}
    const int top=rail.y+(rail.h-64-(int)rows*step)/2;
    pill((Rect){cx-17,top,34,42},16,white);
    pill((Rect){cx-12,top+5,24,33},12,scrim);
    pill((Rect){cx-23,top+19,46,31},7,icon_mix(white,accent,54));
    pill((Rect){cx-3,top+27,6,13},3,scrim);
    p=copy;
    for(unsigned i=0;*p&&i<rows;++i){
        size_t n=cloud_line(line,p,width,fs);if(!n)break;
        const int lw=cloud_measure(line,fs);
        cloud_top_label(cx-lw/2,top+64+(int)i*step,width,fs,white,line);
        p+=n;
    }
}
static void blur_backdrop(uint32_t **pixels,bool *ready,unsigned shade){
    if(!(*pixels))(*pixels)=malloc(sizeof(canvas));
    if(!(*pixels)){dim_zone((Rect){0,0,WIDTH,HEIGHT},0x000000ff,255-shade);return;}
    if(!(*ready)){
        if(capture)for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x){
            const uint8_t *p=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;
            canvas[y*WIDTH+x]=((unsigned)p[2]<<24)|(p[1]<<16)|(p[0]<<8)|255;
        }
        /* As in the save dialog, take one smooth, full-resolution backdrop
           per opening. The old sparse kernel produced visible grid ghosts. */
        cc_blur_pass(canvas,WIDTH,(*pixels),WIDTH,WIDTH,HEIGHT,0,256);
        cc_blur_pass((*pixels),WIDTH,canvas,WIDTH,WIDTH,HEIGHT,0,256);
        cc_blur_pass(canvas,WIDTH,(*pixels),WIDTH,WIDTH,HEIGHT,1,256);
        cc_blur_pass((*pixels),WIDTH,canvas,WIDTH,WIDTH,HEIGHT,1,shade);
        memcpy((*pixels),canvas,sizeof(canvas));(*ready)=true;
    }else memcpy(canvas,(*pixels),sizeof(canvas));
    if(capture)for(int y=0;y<HEIGHT;++y){uint8_t *q=capture+(HEIGHT-1-y)*CAPTURE_STRIDE;
        for(int x=0;x<WIDTH;++x){uint32_t c=(*pixels)[y*WIDTH+x];*q++=c>>8;*q++=c>>16;*q++=c>>24;}}
}
static void alerts_blur_level(unsigned shade){blur_backdrop(&alerts_backdrop,&alerts_backdrop_ready,shade);}
static void alerts_blur(void){alerts_blur_level(148);}
#include "now_playing_ui.inc"
static CcTextId inbox_action_label(unsigned a){
    static const CcTextId ids[]={CC_TX_NC_ACCEPT_ONCE,CC_TX_NC_DENY,CC_TX_NC_WITHDRAW,CC_TX_NC_RETRY,CC_TX_NC_CONNECT,CC_TX_NC_PROBE,CC_TX_NC_DISCONNECT,CC_TX_NC_OPEN_FILE,CC_TX_NC_NO_ACTIONS};return ids[a];
}
#include "notice_visual.h"
static void notice_symbol(int x,int y,unsigned type,uint32_t tone){
    static uint8_t mask[NV_COUNT][36*36];static bool ready[NV_COUNT];
    const unsigned size=notice_symbol_size(type);
    if(!ready[type]){
        for(unsigned b=0;b<size;++b)for(unsigned a=0;a<size;++a)mask[type][b*size+a]=(uint8_t)notice_coverage(type,a,b);
        ready[type]=true;
    }
    for(unsigned b=0;b<size;++b){int yy=y+(int)b;if(yy<sc_clip.y||yy>=sc_clip.y+sc_clip.h)continue;
        for(unsigned a=0;a<size;++a){int xx=x+(int)a;unsigned alpha=mask[type][b*size+a];
            if(!alpha||xx<sc_clip.x||xx>=sc_clip.x+sc_clip.w)continue;
            horizontal(xx,yy,1,alpha==255?tone:icon_mix(notch_under_pixel(xx,yy),tone,alpha));
        }
    }
}
static Icon notice_event_icon(const TransferIssue *e,NoticeRow row){
    if(!e)return ICON_TRAY;
    if(e->notice_cloud||row.kind==NC_DRIVE)return ICON_CLOUD;
    if(row.kind==NC_LINK){
        const char *t=e->notice_peer.type;
        if(!strncmp(t,"android",7)||!strncmp(t,"ios",3))return ICON_PHONE;
        if(!strncmp(t,"windows",7)||!strncmp(t,"mac",3)||!strncmp(t,"linux",5))return ICON_DESKTOP;
        return ICON_NETWORK;
    }
    if(row.kind==NC_SEND_FAIL||e->direction==ISSUE_SENT)return ICON_SEND;
    if(row.kind==NC_RECEIVE_FAIL||e->direction==ISSUE_RECEIVED)return ICON_TRAY;
    return ICON_BELL;
}
static void notice_button_label(Rect b,CcTextId id,bool enabled){
    const char *text=cc_text(id);const int w=b.w-16;
    /* Use the entire localized label, never the list-title ellipsis. A custom
       font wider than the reserved space can still show the complete word. */
    int content=cloud_measure(text,1);
    int left=b.x+8+(content<w?(w-content)/2:0);
    if(!draw_font_mode(body_font,left,b.y,w,b.h,enabled?ink:muted,text,false,true))
        label(left,b.y+(b.h-7)/2,w,1,enabled?ink:muted,text);
}
static const Rect notice_probe_track={237,228,370,5};
static void draw_notice_probe(const UiView *view){
    const NoticeProbe *p=&view->inbox.probe;const LanServer *peer=&view->inbox_probe_peer;
    const bool working=nc_probe_active(p),measured=p->state==NPR_OK&&p->rtt>=0;
    const uint32_t tone=p->state==NPR_ERR?theme_error():p->state==NPR_OK?green:accent;
    fit_label(181,141,491,2,ink,cc_text(inbox_action_label(NA_TEST)));
    if(p->sim)fit_label(181,165,489,1,muted,cc_text(CC_TX_SAMPLE_ALERTS_DO_NOT_CHANGE_YOUR_HISTO_0197));
    fit_label(182,187,489,2,ink,*peer->name?peer->name:cc_text(CC_TX_DEVICE_0372));
    action_icon(193,215,3,ICON_WIIU_CONSOLE,ink);
    device_icon(623,212,peer->type,ink,cream);
    pill(notice_probe_track,2,icon_mix(cream,tone,70));
    if(working && !(notch_options&NOTCH_REDUCE_MOTION)){
        /* Ongoing work is a pulse, never a guessed percentage or strength. */
        if(!add_motion(notice_probe_track,tone,MOTION_HANDSHAKE)){
            unsigned phase=(unsigned)OSTicksToMilliseconds(OSGetSystemTime())%1350u;
            int x=notice_probe_track.x+(int)(phase<=675?phase:1350-phase)*(notice_probe_track.w-13)/675;
            pill((Rect){x,notice_probe_track.y-1,13,7},3,tone);
        }
    }
    CcTextId state=p->state==NPR_WAIT?CC_TX_WAITING_0406:p->state==NPR_RUN?CC_TX_MEASURING_RESPONSE_0602:
        p->state==NPR_OK?CC_TX_MEASUREMENT_COMPLETE_0596:CC_TX_NO_RESPONSE_0969;
    fit_label(183,252,335,2,tone,cc_text(state));
    if(measured){
        char latency[32];snprintf(latency,sizeof(latency),"%d ms",p->rtt);
        fit_label(525,253,103,2,ink,latency);
        /* Same RTT-based quality categories as LAN, not radio RSSI. */
        UiConnection sample={.live_measured=true,.status_ms=p->rtt};
        draw_connection_bars(638,268,connection_bars(&sample));
        fit_label(184,279,483,1,muted,cc_text(CC_TX_QUALITY_ESTIMATED_FROM_LATENCY_0245));
    }else fit_label(184,279,483,1,muted,cc_text(CC_TX_NO_LATENCY_MEASUREMENT_YET_0200));
    shortcut_id((Rect){177,305,500,33},CC_TX_B_BACK_0206);
}
static void draw_alerts_modal(const UiView *view){
    card(alerts_panel,accent,cream);
    action_icon(57,52,3,ICON_BELL,accent);
    fit_label(94,54,400,3,ink,cc_text(CC_TX_NOTIFICATIONS_0710));
    unsigned n=view->issue_count+(view->offer_pending?1:0), at=n&&view->alerts_cursor>=n?n-1:view->alerts_cursor;
    unsigned selected=0,unread=0,erasable=0;NoticeRow target={0};
    memset(painted_notices,0,sizeof(painted_notices));
    memset(painted_row_buttons,0,sizeof(painted_row_buttons));painted_option_buttons=0;
    painted_alerts_empty=n==0;
    for(unsigned j=0;j<n;++j){NoticeRow row=ui_inbox_row(view,j);
        painted_notices[j]=row.id;selected+=row.selected;erasable+=row.selected&&row.kind!=NC_IN;unread+=!row.read;
        if(row.id==view->inbox.target)target=row;
    }
    char count[100];snprintf(count,sizeof(count),cc_text(CC_TX_NC_COUNTS),unread,selected);fit_label(508,60,280,2,muted,count);
    const size_t first=n?sc_open(SC_ALERTS,alerts_clip,ALERT_PITCH,1,ALERT_VIEWS,0,n,alerts_first(at)):0;
    for(unsigned i=0;i<(ALERT_VIEWS+sc_extra)&&first+i<n;++i){
        const unsigned k=(unsigned)first+i;NoticeRow row=ui_inbox_row(view,k);
        const bool offer=view->offer_pending&&k==0;
        const TransferIssue *e=offer?NULL:&view->issues[k-(view->offer_pending?1u:0u)];
        Rect r=sc_box(alerts_row(i));
        bool erasing=view->inbox.exit_ms&&nc_marked(row.id,view->inbox.delete_ids,view->inbox.delete_count);
        unsigned fade=erasing?view->inbox.exit_frame:0;
        /* Slide + soft wipe; keep the modal footer and header outside the mask. */
        Rect saved_clip=sc_clip;
        if(erasing){sc_clip=alerts_clip;r.x+=(int)(fade*fade*22/10000);}
        unsigned mask=erasing?0:nc_row_buttons(row,inbox_row_capabilities(view,row,k));painted_row_buttons[k]=mask;
        bool focus=k==at&&!view->inbox.footer;unsigned focus_col=(mask&(1u<<view->inbox.col))?view->inbox.col:NC_READ;
        bool error=e&&(e->notice_error||row.kind==NC_REMOTE_FILE_FAIL||row.kind==NC_RECEIVE_FAIL||row.kind==NC_SEND_FAIL||row.kind==NC_LINK||row.kind==NC_DRIVE);
        semantic_status_card(r,error,focus,row.selected?beige:cream);
        Rect tile={r.x+51,r.y+8,47,47};pill(tile,10,error?error_surface(cream,focus):beige);
        action_icon(tile.x+8,tile.y+7,4,notice_event_icon(e,row),error?theme_error():accent);
        if(error){
            Rect alert={tile.x+28,tile.y+28,22,22};pill(alert,8,cream);
            notice_symbol(alert.x+1,alert.y+1,NV_WARNING,ink);
        }
        fit_label(r.x+107,r.y+10,369,2,row.read?muted:ink,offer?view->offer.device:cc_tr(e->title));
        cloud_wrap(r.x+107,r.y+27,369,1,muted,offer?view->offer.file:cc_tr(e->message),2);
        const char *state=cc_text(row.read?CC_TX_NC_IS_READ:CC_TX_NC_IS_UNREAD);
        notice_symbol(r.x+54,r.y+68,row.read?NV_OPEN:NV_CLOSED,row.read?muted:accent);
        cloud_top_label(r.x+80,r.y+68,111,1,row.read?muted:ink,state);
        if(row.pending){
            notice_symbol(r.x+200,r.y+68,NV_WAIT,accent);
            cloud_top_label(r.x+226,r.y+68,227,1,ink,cc_text(CC_TX_NC_IS_PENDING));
        }
        for(unsigned c=0;c<NC_COLUMNS;++c){
            if(!(mask&(1u<<c)))continue;
            Rect b=alert_btn(r,c);bool on=focus&&focus_col==c;
            card(b,on?accent:border,on?beige:cream);
            if(c==NC_CHOOSE){if(row.selected)action_icon(b.x+(b.w-24)/2,b.y+(b.h-24)/2,3,ICON_CHECK,accent);
                else card((Rect){b.x+(b.w-19)/2,b.y+(b.h-19)/2,19,19},muted,cream);}
            else if(c==NC_DELETE){int side=(int)notice_symbol_size(NV_BIN);notice_symbol(b.x+(b.w-side)/2,b.y+(b.h-side)/2,NV_BIN,row.kind==NC_IN?border:ink);}
            else notice_button_label(b,c==NC_MENU?CC_TX_NC_OPTIONS:row.read?CC_TX_NC_UNREAD:CC_TX_NC_READ,true);
        }
        if(erasing){
            Rect visible=r;int y0=visible.y<alerts_clip.y?alerts_clip.y:visible.y;
            int y1=visible.y+visible.h<alerts_clip.y+alerts_clip.h?visible.y+visible.h:alerts_clip.y+alerts_clip.h;
            visible.y=y0;visible.h=y1-y0;visible.w=alerts_clip.x+alerts_clip.w-visible.x;
            if(visible.h>0&&visible.w>0)dim_zone(visible,cream,(int)(fade*235/100));
            sc_clip=saved_clip;
        }
    }
    sc_close();
    if(!n)draw_notice_empty((Rect){61,96,732,260},false);
    if(view->inbox.feedback)fit_label(61,371,730,1,muted,cc_text((CcTextId)view->inbox.feedback));
    const CcTextId foot[]={CC_TX_B_CLOSE_0204,n&&selected==n?CC_TX_NC_NONE:CC_TX_NC_ALL,CC_TX_NC_BULK_READ,CC_TX_NC_BULK_DELETE};
    painted_foot_buttons=nc_footer_buttons(n,selected,erasable);
    for(unsigned c=0;c<4;++c){
        if(!n&&c!=NC_BACK)continue;
        Rect b=alert_foot_for(!n,c);bool enabled=(painted_foot_buttons&(1u<<c))!=0;
        const bool focused=!n||(view->inbox.footer&&view->inbox.foot_col==c);
        card(b,focused?accent:border,enabled?beige:cream);
        if(!n)notice_button_label(b,foot[c],true);
        else fit_label(b.x+8,b.y+10,b.w-16,2,enabled?ink:muted,cc_text(foot[c]));
    }
    /* A probe belongs to its live test, even if the corresponding alert
       disappears. Other popup types require a surviving notification. */
    if(view->inbox.popup&&(n||view->inbox.popup==NP_PROBE)){
        dim_zone(alerts_panel,0x000000ff,105);card(notice_popup,accent,cream);
        if(view->inbox.popup==NP_PROBE){draw_notice_probe(view);return;}
        CcTextId heading=view->inbox.popup==NP_ACTIONS?CC_TX_NC_OPTIONS:view->inbox.popup==NP_DELETE?CC_TX_NC_CONFIRM_DELETE:CC_TX_NC_CONFIRM_DROP;
        fit_label(181,143,492,2,ink,cc_text(heading));
        if(view->inbox.popup==NP_ACTIONS){unsigned actions[3],len=nc_actions(target.kind,actions);
            painted_option_buttons=target.id?nc_option_buttons(target.kind,view->inbox.available):0;
            for(unsigned j=0;j<len;++j){Rect b=notice_option(j);bool enabled=(view->inbox.available&(1u<<actions[j]))!=0;
                card(b,view->inbox.menu_index==j?accent:border,enabled?beige:cream);
                fit_label(b.x+8,b.y+8,b.w-16,2,enabled?ink:muted,cc_text(inbox_action_label(actions[j])));}
            if((!view->inbox.available&&target.kind!=NC_INFO)||view->inbox.feedback)fit_label(181,290,490,1,muted,cc_text(view->inbox.feedback?(CcTextId)view->inbox.feedback:CC_TX_NC_UNAVAILABLE));
            shortcut_id((Rect){177,305,500,33},CC_TX_B_BACK_0206);
        }else{
            fit_label(181,192,490,1,muted,cc_text(view->inbox.popup==NP_DELETE?CC_TX_NC_DELETE_HELP:CC_TX_NC_DROP_HELP));
            shortcut_state_id(notice_option(1),CC_TX_NC_KEEP,!view->inbox.yes);
            shortcut_state_id(notice_option(2),view->inbox.popup==NP_DELETE?CC_TX_NC_DELETE:CC_TX_NC_DISCONNECT,view->inbox.yes);
        }
    }
}
static void draw_drop(const PeerDropPlan *p){
    static const CcTextId kinds[]={CC_TX_DROP_QUEUE,CC_TX_DROP_SEND,CC_TX_DROP_OFFER,CC_TX_DROP_RECEIVE,CC_TX_DROP_LEGACY,CC_TX_DROP_APPROVAL,CC_TX_DROP_NO_CHECKPOINT};
    card((Rect){76,43,702,399},accent,cream);
    fit_label(98,57,656,3,ink,cc_text(p->peers_n>1?CC_TX_DROP_MANY:CC_TX_DROP_TITLE));
    if(p->peers_n==1)fit_label(98,93,652,2,accent,p->peers[0].name[0]?p->peers[0].name:cc_text(CC_TX_DEVICE_0372));
    else {
        /* Include device identities even when no transfers are affected. */
        char names[512]={0};size_t used=0;
        for(size_t i=0;i<p->peers_n && used<sizeof(names)-1;++i){
            int n=snprintf(names+used,sizeof(names)-used,"%s%s",i?"  /  ":"",
                p->peers[i].name[0]?p->peers[i].name:cc_text(CC_TX_DEVICE_0372));
            if(n<0 || (size_t)n>=sizeof(names)-used)break;
            used+=(size_t)n;
        }
        fit_label(98,93,652,2,accent,names);
    }
    cloud_wrap(99,120,650,1,muted,cc_text(p->ambiguous?CC_TX_DROP_SCOPE:p->changed?CC_TX_DROP_CHANGED:CC_TX_DROP_WARN),2);
    char count[96];if(p->count>DROP_VISIBLE)snprintf(count,sizeof(count),"%s: %u–%u / %u",cc_text(CC_TX_DROP_REVIEW),(unsigned)p->first+1,
        (unsigned)(p->first+DROP_VISIBLE<p->count?p->first+DROP_VISIBLE:p->count),(unsigned)p->count);
    else snprintf(count,sizeof(count),"%s: %u",cc_text(CC_TX_DROP_REVIEW),(unsigned)p->count);
    fit_label(99,154,520,2,ink,count);
    if(p->count>DROP_VISIBLE){shortcut(drop_prev_box,"↑");shortcut(drop_next_box,"↓");}
    static const CcTextId phases[]={CC_TX_EMPTY,CC_TX_QUEUED_0405,CC_TX_PREPARING_ZIP_0779,CC_TX_PAUSING_0754,CC_TX_PAUSED_0753,CC_TX_RECONNECTING_0857};
    for(size_t j=0;j<DROP_VISIBLE&&p->first+j<p->count;++j){
        const DropOperation *o=&p->ops[p->first+j];int y=184+(int)j*74;
        Rect row={96,y,662,65};card(row,border,beige);
        fit_label(110,y+6,632,2,ink,o->name);
        fit_label(110,y+29,347,1,muted,p->peers[o->peer].name);
        CcTextId state=o->phase==DP_NORMAL?kinds[o->kind-DROP_QUEUE]:phases[o->phase];
        fit_label(110,y+46,347,1,accent,cc_text(state));
        char time[32];history_elapsed(time,o->elapsed_ms);
        fit_label(477,y+7,263,1,muted,time);
        if(o->percent>=0)snprintf(count,sizeof(count),"%d%%",o->percent);
        else snprintf(count,sizeof(count),"%s",cc_text(CC_TX_SYMBOL_1252));
        fit_label(697,y+36,51,1,ink,count);
        Rect track={477,y+41,205,5};pill(track,2,border);
        if(o->percent>0){track.w=(track.w*o->percent+99)/100;pill(track,2,accent);}
    }
    if(!p->count)fit_label(100,208,644,2,muted,cc_text(CC_TX_DROP_NONE));
    cloud_wrap(99,332,651,1,muted,cc_text(CC_TX_DROP_OFFSET),2);
    cloud_wrap(99,354,651,1,muted,cc_text(CC_TX_DROP_START),2);
    shortcut_state_id(drop_no_box,CC_TX_DROP_KEEP,!p->yes);shortcut_state_id(drop_yes_box,CC_TX_DROP_YES,p->yes);
}
static void draw_detected_update(const UiView *v){
    const UpdateView *u=update_view();
    card((Rect){52,22,750,438},border,cream);
    draw_update_offer_animated_icon();
    fit_label(131,39,633,1,accent,cc_text(CC_TX_UP_CHANNEL));
    fit_label(131,61,633,3,ink,cc_text(CC_TX_UP_NEW_TITLE));
    update_version_pair((Rect){75,99,704,65},u->version,true,false);
    const Rect package={75,172,704,48};
    card(package,border,cream);
    const bool sized=u->expected_bytes>0;int filename_w=sized?496:675;
    fit_label(89,177,filename_w,1,muted,cc_text(CC_TX_FILE_0180));
    fit_label(89,201,filename_w,1,ink,*u->filename?u->filename:cc_text(CC_TX_UP_NO_DATA));
    if(sized){
        char size[32];file_browser_size(size,sizeof(size),u->expected_bytes);
        fit_label(604,177,161,1,muted,cc_text(CC_TX_SIZE_1011));
        fit_label(604,201,161,1,ink,size);
    }
    const Rect notes=up_action_rect(UPDATE_LAYER_OFFER,4);
    const bool have_notes=update_has_selected_notes(u);
    card(notes,v->update_choice==4&&have_notes?accent:border,icon_mix(cream,accent,16));
    if(v->update_choice==4&&have_notes)focus_line(notes);
    action_icon(94,249,3,ICON_INFO,have_notes?accent:muted);
    fit_label(135,239,602,2,have_notes?ink:muted,cc_text(CC_TX_UP_NEW_NOTES));
    if(have_notes){
        const PadButton key=v->wiimote_control?PAD_Y:PAD_R;
        draw_pad_button(135,264,key,pad_colors(false));
        fit_label(135+pad_width(key)+8,269,560,1,muted,cc_text(CC_TX_UP_OPEN_NOTES));
    }else fit_label(135,269,602,1,muted,cc_text(CC_TX_UP_NO_NOTES));
    if(have_notes)draw_touch_chevron(750,262,true,accent);
    if(v->update_save_error)fit_label(90,320,674,1,ink,cc_text(CC_TX_UP_SAVE_ERROR));
    else fit_label(90,320,674,1,muted,cc_text(CC_TX_UP_INSTALL_LATER));
    const CcTextId ids[]={CC_TX_UP_OPEN,CC_TX_UP_LATER,CC_TX_UP_SKIP,CC_TX_UP_DISABLE};
    const Icon glyphs[]={ICON_TRAY,ICON_BACK,ICON_STOP,ICON_GEAR};
    for(unsigned i=0;i<4;i++){
        const Rect r=up_action_rect(UPDATE_LAYER_OFFER,i);const bool focused=v->update_choice==i;
        card(r,focused?accent:border,i==0?icon_mix(cream,accent,30):cream);
        if(focused)focus_line(r);
        action_icon(r.x+12,r.y+13,2,glyphs[i],i==0?accent:muted);
        fit_label(r.x+38,r.y+15,r.w-49,2,ink,cc_text(ids[i]));
    }
}
static void draw_up_layer(const UiView *v){
    const CcUpdatePolicy *p=update_policy();
    for(int y=0;y<HEIGHT;y++)horizontal(0,y,WIDTH,background);
    card((Rect){24,20,806,439},accent,cream);
    pill((Rect){48,43,48,48},14,icon_mix(cream,accent,48));
    action_icon(61,55,3,ICON_UPDATE,accent);
    fit_label(112,40,690,1,accent,cc_text(CC_TX_UP_CHANNEL));
    fit_label(112,60,690,3,ink,cc_text(v->update_layer==UPDATE_LAYER_RECOVERY?CC_TX_RECOVERY_CONFIRM:CC_TX_UP_DIAG_TITLE));
    if(v->update_layer==UPDATE_LAYER_RECOVERY){
        cloud_wrap(50,117,754,2,ink,cc_text(CC_TX_RECOVERY_DETAILS),5);
        shortcut_state_id(up_action_rect(v->update_layer,2),CC_TX_B_CANCEL_0202,v->update_choice==2);
        shortcut_state_id(up_action_rect(v->update_layer,3),CC_TX_RECOVERY_CONFIRM,v->update_choice==3);
    }else{
        char when[38]={0};
        if(p->checked>0){time_t stamp=(time_t)p->checked;struct tm tm;
            if(localtime_r(&stamp,&tm))strftime(when,sizeof(when),"%Y-%m-%d %H:%M",&tm);}
        const Palette *theme=appearance_material_palette(current_theme,dark_mode,solid_style);
        const char *items[]={CREAM_UPDATE_VERSION,when[0]?when:cc_text(CC_TX_UP_NO_DATA),
            p->skipped[0]?p->skipped:cc_text(CC_TX_UP_NO_DATA),p->failure[0]?p->failure:cc_text(CC_TX_UP_NO_DATA)};
        const CcTextId heads[]={CC_TX_UP_INSTALLED,CC_TX_UP_CHECKED,CC_TX_UP_SKIPPED,CC_TX_UP_LAST_ERROR};
        settings_panel_heading(48,96,758,theme,cc_text(CC_TX_UP_STATE_GROUP));
        for(unsigned i=0;i<4;i++){
            Rect r={48+(int)(i%2)*384,140+(int)(i/2)*40,374,40};
            settings_panel_row(r,theme,false,true); /* telemetry, never a target */
            setup_copy((Rect){r.x+12,r.y,r.w-24,19},1,muted,cc_text(heads[i]),false);
            setup_copy((Rect){r.x+12,r.y+20,r.w-24,20},2,ink,items[i],false);
        }
        const char *backup=update_backup_name(),*legacy=update_legacy_backup_name();
        settings_panel_heading(48,228,758,theme,cc_text(CC_TX_UP_RECOVERY_GROUP));
        const Rect meta={48,272,758,42};
        settings_panel_row(meta,theme,false,false);
        setup_copy((Rect){meta.x+12,meta.y+1,meta.w-24,20},2,ink,backup[0]?backup:legacy[0]?legacy:cc_text(CC_TX_RECOVERY_UNVERIFIED),false);
        if(backup[0])setup_copy((Rect){meta.x+12,meta.y+22,meta.w-24,20},1,muted,cc_text(update_boot_verified()?CC_TX_UP_BOOT_OK:CC_TX_UP_BOOT_WAIT),false);
        else if(legacy[0])setup_copy((Rect){meta.x+12,meta.y+22,meta.w-24,20},1,muted,cc_text(CC_TX_UP_LEGACY_HELP),false);
        settings_panel_heading(48,322,758,theme,cc_text(CC_TX_UP_OPTIONS_GROUP));
        const bool recover=update_recovery_available();
        const CcTextId ids[]={p->automatic?CC_TX_UP_AUTO_ON:CC_TX_UP_AUTO_OFF,CC_TX_UP_CHECK_NOW,CC_TX_UP_CLOSE,
                             recover?CC_TX_RECOVERY_ACTION:CC_TX_UP_ENABLE_BACKUP};
        const Icon icons[]={ICON_UPDATE,ICON_TRAY,ICON_BACK,ICON_SAVE};
        for(unsigned i=0;i<((recover||legacy[0])?4u:3u);i++){
            const Rect r=up_action_rect(v->update_layer,i);const bool focus=v->update_choice==i;
            if(i==0){
                settings_panel_row(r,theme,focus,true);
                action_icon(r.x+12,r.y+13,2,icons[i],accent);
                setup_copy((Rect){r.x+42,r.y+3,r.w-112,r.h-6},2,ink,cc_text(ids[i]),false);
                setting_switch_keyed((Rect){r.x+r.w-64,r.y+(r.h-28)/2,52,28},theme,p->automatic,true,0);
            }else{
                settings_panel_choice(r,theme,focus,false,true);
                action_icon(r.x+12,r.y+13,2,icons[i],accent);
                setup_copy((Rect){r.x+42,r.y+3,r.w-52,r.h-6},2,ink,cc_text(ids[i]),false);
            }
        }
    }
    if(v->update_save_error)fit_label(49,433,756,1,ink,cc_text(v->update_layer==UPDATE_LAYER_RECOVERY?CC_TX_RECOVERY_UNVERIFIED:CC_TX_UP_SAVE_ERROR));
}
static void draw_restore_feedback(const UiView *view,const DriveView *d)
{
    static const CcTextId phases[]={
        CC_TX_PREPARING_RESTORATION_0781,CC_TX_RESTORE_COMPARING,CC_TX_CREATING_BACKUP_0483,
        CC_TX_COPYING_AND_VERIFYING_THE_SAVE_0319,CC_TX_INSTALLING_THE_SAVE_IN_PROFILES_0518,
        CC_TX_CONFIRMING_CHANGES_0303,CC_TX_RESTORATION_COMPLETE_0901,CC_TX_RECOVERING_THE_PREVIOUS_STATE_0864
    };
    const bool running=d->restoring,failed=d->restore_failed;
    const RestoreFeedback phase=restore_feedback(d->percent);
    const uint32_t tone=running?(phase==RESTORE_FEEDBACK_RECOVER?theme_warning():accent):failed?theme_error():green;
    for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,background);
    card((Rect){48,52,758,394},border,cream);
    fit_label(68,77,718,3,ink,cc_text(CC_TX_PREPARING_RESTORATION_0781));
    const SaveItem *restore_game=saves_game_by_title(d->restore_title_id);
    char restore_name[32];snprintf(restore_name,sizeof(restore_name),"%016llx",(unsigned long long)d->restore_title_id);
    fit_label(68,110,718,2,muted,restore_game?restore_game->name:d->backup.title[0]?d->backup.title:restore_name);
    if(running){
        fit_label(68,158,718,2,tone,cc_text(phases[phase]));
        pill((Rect){98,224,55,54},12,beige);action_icon(110,232,4,ICON_SAVE,tone);
        pill((Rect){692,224,55,54},12,beige);action_icon(703,232,4,ICON_WIIU_CONSOLE,tone);
        fit_label(100,283,65,1,muted,"SD");fit_label(691,283,72,1,muted,"Wii U");
        for(int i=0;i<=32;++i)pill((Rect){166+i*16,256-(4*i*(32-i)*40)/(32*32),4,3},2,border);
        if(phase<=RESTORE_FEEDBACK_CONFIRM && !(notch_options&NOTCH_REDUCE_MOTION))
            add_motion((Rect){166,256,512,40},tone,MOTION_RESTORE_ARC);
        const bool measured=d->percent>=5 && d->percent<=100;
        progress_bar((Rect){68,328,718,8},measured?(int)d->percent:-1,tone);
        if(measured){
            char amount[80];
            snprintf(amount,sizeof(amount),cc_text(CC_TX_U_COMPLETE_U_REMAINING_0037),d->percent,100-d->percent);
            fit_label(68,351,718,2,muted,amount);
        }
    }else{
        const unsigned age=(unsigned)OSTicksToMilliseconds(OSGetSystemTime()-(OSTime)view->restore_feedback_at);
        const unsigned rise=(notch_options&NOTCH_REDUCE_MOTION)||age>=220?0:(220-age)*16/220;
        pill((Rect){382,167+(int)rise,90,90},30,icon_mix(cream,tone,47));
        action_icon(403,188+(int)rise,6,failed?ICON_INFO:ICON_CHECK,tone);
        cloud_wrap(96,280,659,2,ink,cc_tr(d->restore.message),3);
        if(d->restore.backup[0]){
            char where[194];snprintf(where,sizeof(where),"SD:/%s",d->restore.backup);
            fit_label(92,363,670,1,muted,where);
        }
        shortcut_id(restore_leave,CC_TX_B_BACK_0208);
        if(failed&&!d->restore.pending&&(d->detail||d->restore.can_retry))
            shortcut_id(restore_retry_button,CC_TX_A_RETRY_0081);
    }
}

#include "online_export_modal.inc"
static unsigned switch_scene(const UiView *view)
{
    if(view->setup.active)return view->setup.step==SETUP_CONTROLS?100u:0u;
    if(view->update_layer)return 200u+(unsigned)view->update_layer;
    if(view->settings_open&&!view->resting&&!view->queue_open&&!view->alerts_modal&&!view->offer_open)return 1u+view->settings_page;
    return 0;
}
static bool switch_paint_due(const UiView *view,OSTime now){
    if(!switch_context||switch_context!=switch_scene(view)||switch_reduced)return false;
    const uint64_t ms=OSTicksToMilliseconds(now);
    for(unsigned i=0;i<CC_SWITCH_COUNT;++i)if(cc_switch_due(&switch_motion[i],ms))return true;
    return false;
}
static void draw_screen_base(const UiView *view)
{
    /* Every full scene starts without an inherited content mask. A scoped
       clip is balanced locally after the surface and all its contents. */
    content_clip.count=0;
    if(!capture){
        unsigned context=switch_scene(view);
        if(context!=switch_context){memset(switch_motion,0,sizeof switch_motion);switch_context=context;}
        switch_reduced=view->setup.active?view->setup.prefs.reduce!=0:(notch_options&NOTCH_REDUCE_MOTION)!=0;
    }
#ifndef CREAM_PERF_BASELINE
    if(!capture)cloud_skeleton_count=0;
#endif
#ifdef CC_HOVER_SHAPES
    if(!capture&&!sc_frame_only && ++hover_surfaces.generation==0)++hover_surfaces.generation;
#endif
    render_wiimote=view->wiimote_control;
    pane_wide=legacy_pane(view);
    if(!capture&&!sc_frame_only)memset(sc_z,0,sizeof(sc_z));
    if(view->online_exporting){
        /* Never retain the old decompression/progress motions underneath
           this full-screen operation. It has its own bounded compositor. */
        if(!capture){motion_count=0;lan_motion.kind=LAN_MOTION_NONE;}
        sc_close();draw_online_export(view);return;
    }
    if(view->setup.active){sc_close();draw_setup(view);return;}
    if(view->cloud && (drive_view()->restoring || drive_view()->restore_finished)){
        sc_close();draw_restore_feedback(view,drive_view());return;
    }
    if(update_view()->phase==UPDATE_READY){
        /* One terminal scene shared by TV, DRC, CPU and GPU. Never compose
           live overlays, a stale notes sheet, or input targets behind it. */
        sc_close();
        for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,background);
        if(update_is_recovery()){
            card((Rect){147,112,560,245},accent,cream);
            pill((Rect){175,146,43,43},15,icon_mix(cream,green,52));
            action_icon(185,155,3,ICON_CHECK,green);
            fit_label(232,153,440,3,ink,cc_text(CC_TX_RECOVERY_EXIT));
            fit_label(232,184,437,2,muted,update_view()->version);
            cloud_wrap(177,221,500,1,ink,view->settings_notice[0]?view->settings_notice:update_view()->status,3);
        }else{
            card((Rect){24,56,806,369},accent,cream);
            pill((Rect){49,79,58,58},18,icon_mix(cream,green,52));
            action_icon(62,92,4,ICON_CHECK,green);
            fit_label(126,79,674,3,ink,cc_text(update_view()->downgrade?CC_TX_UP_OLDER_READY:CC_TX_NEW_VERSION_READY_0716));
            fit_label(126,115,674,2,muted,update_view()->version);
            cloud_wrap(48,154,758,1,ink,view->settings_notice[0]?view->settings_notice:cc_text(CC_TX_UPDATE_FINALIZE_ON_EXIT),2);
            draw_update_stage_rail(view);
        }
        if(update_is_recovery()){
            shortcut_state_id(update_ready_menu_choice,CC_TX_B_CANCEL_0202,true);
            shortcut_id(update_ready_restart,CC_TX_RECOVERY_SWITCH_EXIT);
        }else if(update_restart_supported()){
            shortcut_state_id(update_ready_menu_choice,CC_TX_A_RETURN_TO_WII_U_MENU_0091,true);
            shortcut_id(update_ready_restart,CC_TX_UP_RESTART_HINT);
            fit_label(186,341,482,1,muted,cc_text(CC_TX_UP_RESTART_FALLBACK));
        }else shortcut_state_id(update_ready_return,CC_TX_A_RETURN_TO_WII_U_MENU_0091,true);
        return;
    }
    if(view->update_layer==UPDATE_LAYER_DIAGNOSTICS||view->update_layer==UPDATE_LAYER_RECOVERY){sc_close();draw_up_layer(view);return;}
    if(ui_update_sheet(view)){
        pane_wide=false;sc_close();
        if(!capture)lan_motion.kind=LAN_MOTION_NONE;
#ifndef CREAM_PERF_BASELINE
        motion_count=0;
#endif
        draw_update_settings(view);
        if(view->update_confirm||view->update_notes_full){
            dim_zone((Rect){0,0,WIDTH,HEIGHT},0x101318ff,150);
            draw_update_sheet(view);
        }
        return;
    }
    if(!capture) lan_motion.kind=LAN_MOTION_NONE;
    const unsigned sheet=ui_update_sheet(view);
    const bool detected=view->update_layer==UPDATE_LAYER_OFFER;
    const bool modal=view->drop_plan||(view->alerts_modal&&!view->offer_open)||sheet||detected;
    const bool drawer=!modal && !view->queue_open && !view->notch_demo && compact_drawer && (view->workspace_nav || rail_motion.px) && ui_workspace_section(view)>=0;
    static unsigned last_overlay;unsigned overlay=detected?6:sheet?2u+sheet:modal?1:drawer?2:0;
    static int last_section=-1;int section=drawer?ui_workspace_section(view):-1;
    static unsigned last_media_revision, last_appearance;
    static size_t last_count, last_cursor;
    static bool last_loading;
    unsigned revision=section==5?media_revision():0;
    size_t count=section==5?media_count():section==6?ui_activity_count(view):section==2?drive_view()->count:0;
    size_t cursor=section==5?media_selected():section==6?view->activity_cursor:section==2?drive_view()->selected:0;
    bool loading=section==5?media_loading():section==6||section==2?drive_view()->busy:false;
    if(!overlay || overlay!=last_overlay || section!=last_section ||
       (drawer && (revision!=last_media_revision || count!=last_count || cursor!=last_cursor ||
                   loading!=last_loading || appearance_rev!=last_appearance)))alerts_backdrop_ready=false;
    last_media_revision=revision;last_count=count;last_cursor=cursor;
    last_loading=loading;last_appearance=appearance_rev;
    last_section=section;
    last_overlay=overlay;
    if(!view->queue_open || modal)notch_backdrop_ready=false;
    if(!overlay || !alerts_backdrop_ready){
        draw_scene(view);
        if(overlay){
            alerts_composing=true;
            if(!drawer)draw_clock_layer(NULL,view,OSGetSystemTime());
            draw_rest_controls_layer(NULL,view,OSGetSystemTime());
            alerts_composing=false;
        }
    }
    if(drawer){
#ifndef CREAM_PERF_BASELINE
        if(!capture)cloud_skeleton_count=0;
#endif
        alerts_blur();draw_workspace_rail(view,(unsigned)ui_workspace_section(view));
        if(!capture)lan_motion.kind=LAN_MOTION_NONE;
#ifndef CREAM_PERF_BASELINE
        motion_count=0;
#endif
        return;
    }
    if(modal){
#ifndef CREAM_PERF_BASELINE
        if(!capture)cloud_skeleton_count=0;
#endif
        /* Erase motions from the blurred scene BEFORE composing the modal.
           Only the popup's single cheap signal primitive survives. */
#ifndef CREAM_PERF_BASELINE
        motion_count=0;
#endif
        if(detected){sc_close();alerts_blur_level(87);draw_detected_update(view);}
        else if(sheet){alerts_blur_level(87);draw_update_sheet(view);}
        else{alerts_blur();if(view->drop_plan)draw_drop(view->drop_plan);else draw_alerts_modal(view);}
        if(!capture)lan_motion.kind=LAN_MOTION_NONE;
        return;
    }
    if(compact_drawer && !view->queue_open)draw_closed_tab(view);
    if (view->toast_started && view->cloud_progress!=2 && !view->queue_open && !view->offer_open && !view->delete_dialog && (!view->gallery_full || view->resting)) {
        unsigned elapsed=(unsigned)OSTicksToMilliseconds(OSGetSystemTime()-view->toast_started);
        if (elapsed<UI_TOAST_MS) {
            unsigned in=elapsed<240?240-elapsed:0,out=elapsed>UI_TOAST_MS-270?elapsed-(UI_TOAST_MS-270):0;
            unsigned clipped=363*in*in/(240*240)+363*out*out/(270*270);
            int width=363-(int)clipped;
            if(width>=28) {
                const int x=818-width;
                const uint32_t color=view->toast_direction==ISSUE_RECEIVED?green:accent;
                const bool details=*view->toast_message;
                card((Rect){x,75,width,details?54:28},color,cream);
                action_icon(x+7,81,2,view->toast_direction==ISSUE_SENT?ICON_SEND:
                    view->toast_direction==ISSUE_RECEIVED?ICON_TRAY:ICON_BELL,color);
                if(width>=65) {
                    fit_label(x+29,81,width-37,2,ink,cc_tr(view->toast_title));
                    if(details)fit_label(x+29,104,width-37,1,muted,cc_tr(view->toast_message));
                }
            }
        }
    }
    if(view->resting && view->rest_display.phase==REST_DISPLAY_ASLEEP && view->rest_display.wake_hint_until_ms) {
        int y=view->queue_open?DOCK_TOP+notch_goal(view)+5:94;
        if(y>441)y=441;
        const Rect advice={414,y,426,34};
        card(advice,accent,cream);
        action_icon(advice.x+12,advice.y+9,2,ICON_GAMEPAD,accent);
        fit_label(advice.x+39,advice.y+7,advice.w-49,2,ink,cc_text(CC_TX_LCD_CHORD_THEN_HOLD));
    }
    if (!view->resting && view->list_edge) {
        unsigned ms=(unsigned)OSTicksToMilliseconds(OSGetSystemTime()-view->list_edge);
        if (ms<160) {
            int width=120*(160-ms)/160;
            pill((Rect){427-width/2,395,width,4},2,accent);
        }
    }
    if (!view->delete_dialog) return;
#ifndef CREAM_PERF_BASELINE
    if(!capture)cloud_skeleton_count=0;
#endif
    if(!capture)lan_motion.kind=LAN_MOTION_NONE;
    card((Rect){124,148,606,202},accent,cream);
    label(151,169,540,3,ink,cc_text(CC_TX_DELETE_ITEM_1194));
    const char *messages[]={cc_text(CC_TX_EMPTY),cc_text(CC_TX_SELECTED_MEDIA_WILL_BE_REMOVED_FROM_SD_0919),
        cc_text(CC_TX_DRIVE_ITEM_WILL_MOVE_TO_TRASH_0389),cc_text(CC_TX_THE_LOCAL_RECEIVED_COPY_WILL_BE_REMOVE_0918),
        cc_text(CC_TX_THE_ALERT_WILL_BE_REMOVED_FROM_THE_DOC_0387)};
    if(view->delete_dialog==2) {
        const DriveView *d=drive_view();
        const bool folder=d->selected<d->count &&
            (d->kinds[d->selected]==DRIVE_FOLDER || d->kinds[d->selected]==DRIVE_SAVE_FOLDER);
        fit_label(151,210,548,2,ink,d->selected<d->count?d->files[d->selected]:cc_text(CC_TX_EMPTY));
        fit_label(151,245,548,1,muted,folder?cc_text(CC_TX_THE_FOLDER_AND_CONTENTS_WILL_MOVE_TO_D_0540):messages[2]);
    } else if(view->delete_dialog==1 && media_mark_count()) {
        char quantity[96];
        snprintf(quantity,sizeof(quantity),cc_text(CC_TX_DELETE_U_SELECTED_ITEMS_FROM_SD_0403),(unsigned)media_mark_count());
        fit_label(151,210,548,2,ink,quantity);
        fit_label(151,245,548,1,muted,cc_text(CC_TX_THIS_CANNOT_BE_UNDONE_0442));
    } else label(151,226,548,2,muted,messages[view->delete_dialog]);
    shortcut_id(delete_cancel,CC_TX_B_CANCEL_0202);
    shortcut_id(delete_accept,CC_TX_A_DELETE_0074);
#ifndef CREAM_PERF_BASELINE
    motion_count=0;
#endif
}

static void draw_screen(const UiView *view){
    static bool np_blur_ready;static uint32_t *np_blur_pixels;
    if(!view->now_playing)np_blur_ready=false;
    draw_screen_base(view);
    if(view->now_playing){blur_backdrop(&np_blur_pixels,&np_blur_ready,142);np_draw_modal(view);}
}

static bool media_grid_page_id(int page){return page>=90 && page<90+3*MEDIA_FILTER_COUNT;}

static int page_id(const UiView *view)
{
    if(view->resting)return 80;
    if (view->settings_open) return view->cache_page?79:
        view->settings_page>=13?68+(int)view->settings_page:67+(int)view->settings_page;
    if (view->home) return 50;
    if (view->history) return 51;
    if (view->sent_open) return 52;
    if (view->files_open) return view->file_preview ? 56 : view->file_storage ? 55 : 53;
    if (view->issues_open) return 54;
    if (view->transfer.page != TRANSFER_NONE) return 6 + view->transfer.page;
    if (view->saved) {
        if (view->save_search) return 5;
        return view->multi ? (view->save_detail ? 12 : 11) : view->save_detail ? 4 : 3;
    }
    if (view->cloud) {
        const DriveView *drive = drive_view();
        if (view->drive_rename_open) return 28;
        if(view->cloud_progress==2)return CLOUD_TRASH_SCENE;
        if(cloud_current_workspace(view,drive))return CLOUD_WORKSPACE_SCENE;
        return drive->detail ? 29 : drive->pending ? 30 : 31 + (int)drive->page;
    }
    if(view->gallery)return proto_media_grid(view)?90+(int)media_source()*MEDIA_FILTER_COUNT+(int)media_filter():46;
    if (view->target) return 2;
    if (view->connections_open) return 14;
    return 0;
}

/* Logical route: independent of model loading and rail eligibility. */
static int workspace_scene_route(const UiView *v)
{
    if(v->settings_open)return 7;
    if(v->home)return 0;
    if(v->connections_open)return 1;
    if(v->history||v->sent_open||v->issues_open)return 6;
    if(v->files_open)return 4;
    if(v->gallery)return 5;
    if(v->saved)return 3;
    if(v->cloud_workspace&&v->cloud)return 2;
    return -1;
}

static bool cloud_entrance_safe(const UiView *v)
{
    return cloud_current_workspace(v,drive_view())&&!v->settings_open&&!v->resting&&!v->queue_open&&
        !v->target&&!v->offer_open&&!v->drop_plan&&!v->alerts_modal&&!v->delete_dialog&&!v->setup.active&&
        !v->update_layer&&!v->cloud_inspect&&!v->cloud_account_open&&v->transfer.page==TRANSFER_NONE;
}
bool ui_cloud_entrance_active(const UiView *view)
{
#ifndef CREAM_PERF_BASELINE
    return renderer && have_frame && !(notch_options&NOTCH_REDUCE_MOTION)&&cloud_entrance_safe(view)&&
        ((transition_start&&transition_local==CLOUD_ENTRANCE_TRANSITION)||last_page!=CLOUD_WORKSPACE_SCENE);
#else
    (void)view;return false;
#endif
}

static size_t page_focus(const UiView *view, int page)
{
    if(view->update_layer)return 13000u+4*view->update_layer+view->update_choice;
    /* The rail cursor is not document focus and cannot page its content. */
    if(view->settings_open && view->settings_page==UI_UPDATE_PAGE && !view->cache_page)
        return view->update_confirm?256+view->settings_selected:(size_t)update_view()->phase;
    if(view->settings_open && view->settings_page==UI_SAVE_LAYOUT_PAGE && !view->cache_page)
        return view->saved_preview_cursor+(view->saved_preview_grid?UI_SAVE_LAYOUT_EXAMPLES:0);
    if(page>=67 && page<=82 && page!=80)return view->settings_selected;
    if (page == 3 || page == 11) return view->save_accounts?view->account_selected:view->game_selected;
    if (page == 4 || page == 12) return view->profile_selected;
    if (page == 5 || page == 28) return view->key_selected;
    if (page == 14) return view->connection_selected;
    if (page == 20) return view->queue_cursor;
    if (view->queue_open && view->dock_tab == DOCK_ALERTS) return view->alert_selected;
    if (page == 53) return view->files_selected;
    if (page == 54) return view->issue_selected;
    if (page == 21) return view->settings_selected;
    if(page==46 || media_grid_page_id(page))return media_selected();
    return page == 0 ? view->selected : 0;
}

static unsigned transition_elapsed(OSTime now)
{
    return transition_start ? (unsigned)OSTicksToMilliseconds(now - transition_start) : 180;
}

#ifndef CREAM_PERF_BASELINE
/* Status/geometry changes repaint the scene; timer text only changes once
 * per second. The GPU renders video and a small progress overlay at cadence. */
static bool clip_view_playing(const UiView *view)
{
    return renderer && view && view->gallery && view->media_detail && !view->gallery_filter_nav &&
        !view->media_info && !view->resting && !view->queue_open && !view->offer_open &&
        !view->settings_open && !view->delete_dialog && view->transfer.page==TRANSFER_NONE &&
        video_status()==VIDEO_PLAYING && gpu_clip_picture.w && !gpu_clip_failed;
}
static unsigned ui_live_target(const UiView *view)
{
    if(!renderer || !view)return 0;
    return clip_ui_target(view->gallery,view->wiimote_control,view->controller_pointer.visible,
                          clip_view_playing(view),video_present_fps());
}
static bool clip_controls_visible(const UiView *view,OSTime now)
{
    return !view->gallery_full || now<view->gallery_controls_until;
}
#endif
bool ui_video_needs_redraw(const UiView *view)
{
#ifndef CREAM_PERF_BASELINE
    static int last_status=-1,last_position=-1;
    static unsigned last_revision;
    const int status=video_status(),position=video_position();
    const unsigned revision=video_frame_revision();
    const bool new_picture=last_revision!=revision;
    const bool state_changed=status!=last_status;
    last_revision=revision;last_status=status;
    if(renderer && gpu_clip_picture.w && !gpu_clip_failed && !state_changed) {
        if(new_picture)gpu_clip_repaint=true;
        if(!clip_controls_visible(view,OSGetSystemTime()) ||
           (position>=0 && position/1000==last_position/1000))return false;
    }
    last_position=position;
#else
    (void)view;
#endif
    return true;
}

static bool sd_overview_visible(const UiView *view){
    return view->files_open&&view->file_storage&&!view->resting&&!view->queue_open&&
       !view->offer_open&&!view->settings_open&&!(notch_options&NOTCH_REDUCE_MOTION);
}
static bool sd_scan_animating(const UiView *view)
{
    if(!sd_overview_visible(view))return false;
    const BrowserView *files=file_browser_view();
    return files->scanning && !files->scan_cancelling && files->scan_phase!=SD_SCAN_SAVE;
}
static bool sd_reveal_due(const UiView *view,OSTime now){
    /* Require one terminal full-opacity paint even if a frame is delayed
       beyond the nominal duration. */
    return sd_overview_visible(view)&&!file_browser_view()->scanning&&view->storage_reveal&&
        storage_values_revealed!=view->storage_reveal&&now-last_present>=OSMillisecondsToTicks(40);
}

bool ui_animating(const UiView *view)
{
    if(np_show(view,np_time())&&OSGetSystemTime()-last_present>=OSMillisecondsToTicks(30))return true;
    /* Do not spend the next VSync presenting the OLD list position with
       a freshly moved cursor while the scroll frame is due a few ms later. */
    if(sc_owner && sc_moving()){
        if(sc_output_px!=sc_pos())return false;
        /* A cached hover/touch-only frame just before the next scroll sample
           can consume its VBlank; share the same deadline for both layers. */
        if(!cc_scroll_due(sc_deadline30,OSTicksToMilliseconds(OSGetSystemTime())))return false;
    }
    bool busy = !view->resting && ((view->saved && (saves_loading() || saves_thumbnails_loading() || saves_filter_busy())) ||
        (view->gallery && media_loading()) || (view->target && !view->verification) || view->activity == UI_SCANNING);
    OSTime now = OSGetSystemTime();
    rest_repaint=false;
    if(view->resting && !view->queue_open && !view->offer_open) {
        unsigned frame,hint;
        rest_phase((uint64_t)OSTicksToMilliseconds(now-view->rest_started),
            !rest_art || (notch_options&NOTCH_REDUCE_MOTION),&frame,&hint);
        rest_repaint=frame!=rest_last_frame || hint!=rest_last_hint ||
            (!renderer && rest_lid_coverage(view,now)!=rest_last_lid);
    }
    const bool reduce_hud=(notch_options&NOTCH_REDUCE_MOTION)!=0;
#ifdef CREAM_PERF_BASELINE
    const bool sd_software=true;
#else
    const bool sd_software=renderer==NULL;
#endif
    if(sd_software && settings_axis_software && !reduce_hud && view->settings_open && !view->resting &&
       !view->queue_open && !view->alerts_modal && !view->offer_open &&
       (unsigned)OSTicksToMilliseconds(now)/180u!=settings_axis_painted)return true;
    if(switch_paint_due(view,now) && now-last_present>=OSMillisecondsToTicks(renderer?26:40))return true;
    if(sd_scan_animating(view) && now-last_present>=OSMillisecondsToTicks(65))return true;
    if(sd_reveal_due(view,now))return true;
    const WiiPointerCursor ir=view->controller_pointer;
    const uint64_t pointer_ms=OSTicksToMilliseconds(now);
    wii_fx_update(&pointer_fx,ir,pointer_ms);
    const bool pointer_motion_due=!reduce_hud && pointer_pending_animation(&pointer_fx,pointer_ms);
    if((hover_dirty || (ir.visible && hover_id!=UI_NONE && hc_effect_phase(solid_style,control_prefs.hover,hover_started,pointer_ms,reduce_hud)!=hover_phase_painted) || ir.visible!=pointer_presented.visible ||
        (ir.visible && (ir.x!=pointer_presented.x || ir.y!=pointer_presented.y ||
                       ir.grabbing!=pointer_presented.grabbing || ir.held!=pointer_presented.held || ir.pressed_ms!=pointer_presented.pressed_ms)) ||
        pointer_motion_due || pointer_motion_due!=pointer_fx_live_presented) &&
       now-last_present>=OSMillisecondsToTicks(renderer?17:40))return true;
    if(cloud_trash_visible(view)&&cloud_trash_visual_due(&cloud_trash_visual,true,drive_view()->trash_state,reduce_hud)&&
       now-last_present>=OSMillisecondsToTicks(renderer?32:48))return true;
    if(view->online_exporting)
        return online_visual_due(&online_visual,view->online_export_phase,reduce_hud)&&
            now-last_present>=OSMillisecondsToTicks(renderer?32:48);
    if(update_motion_due(view) && now-last_present>=OSMillisecondsToTicks(renderer?32:48))return true;
    const uint64_t hud_ms=OSTicksToMilliseconds(now);
    if(view->resting&&view->rest_order_phase && !reduce_hud && hud_ms-view->rest_order_since<160u &&
        now-last_present>=OSMillisecondsToTicks(renderer?17:32))return true;
    const bool touch_active=touch_fx_visual(&view->touch_fx,hud_ms,reduce_hud);
    const bool warning=touch_fx_warning(&view->touch_fx,hud_ms);
    const bool rest_skin_moving=renderer &&
        (rest_gpu_progress!=view->rest_progress || rest_gpu_arc!=view->rest_arc_progress || (view->resting && !view->queue_open && !view->offer_open &&
                                               rest_gpu_lid!=rest_lid_coverage(view,now)));
    const bool touch_moving=touch_active && (hud_x!=view->touch_fx.x || hud_y!=view->touch_fx.y ||
        (!reduce_hud && (touch_fx_animating(&view->touch_fx,hud_ms) ||
        (view->touch_fx.accepted && control_prefs.touch_hold &&
         hold_over_cup(view->touch_fx.start_x,view->touch_fx.start_y) &&
         hud_ms-view->touch_fx.down_at<3000))));
    const bool hud_changed=(touch_active!=hud_touch_visible || warning!=hud_warning_visible);
    const bool rest_meter_due=view->resting && !view->rest_rockola && !view->queue_open && !view->offer_open &&
        audio_has_tracks() && !audio_paused_music() && !audio_music_silenced() && !reduce_hud;
    const bool steam_due=view->resting && !view->rest_progress && !view->rest_pour_started && !reduce_hud && !view->gallery_full && !view->setup.active && !view->update_layer && !view->alerts_modal && !(compact_drawer&&view->workspace_nav) && now-last_present>=OSMillisecondsToTicks(renderer?33u:(view->resting?72u:100u));
    const bool meter_due=(settings_music_meter(view) || rest_meter_due) &&
        !audio_paused_music() && now-last_present>=OSMillisecondsToTicks(48);
    const bool lid_motion=view->resting &&
        (view->rest_display.phase==REST_DISPLAY_CLOSING || view->rest_display.phase==REST_DISPLAY_OPENING);
    const bool notch_demo_motion=view->settings_open&&view->settings_page==UI_NOTCH_PREVIEW_PAGE &&
        (view->notch_preview_scenario>=2 || (view->notch_preview_probe&&now-view->notch_preview_probe<OSMillisecondsToTicks(2600)) ||
        (view->notch_preview_changed&&now-view->notch_preview_changed<OSMillisecondsToTicks(250)));
    const bool notice_cpu_pulse=!renderer&&!reduce_hud&&view->alerts_modal&&view->inbox.popup==NP_PROBE&&nc_probe_active(&view->inbox.probe);
    if(notice_cpu_pulse&&now-last_present>=OSMillisecondsToTicks(40))return true;
    bool live_motion = lid_motion || gallery_scroll_running(view,now) ||
        (nav_mark_active(&nav_selection,hud_ms,NAV_SELECTION_MS)||nav_mark_active(&nav_cursor,hud_ms,NAV_FOCUS_MS));
#ifndef CREAM_PERF_BASELINE
    if(renderer && cloud_skeleton_count && !transition_start && !reduce_hud &&
       !(compact_drawer&&(view->workspace_nav||rail_motion.px)) &&
       now-last_present>=OSMillisecondsToTicks(50))return true;
#endif
    static bool lan_probe_was_visible = false,lan_scan_was_visible=false;
    const bool lan_scan_motion=!reduce_hud && view->connections_open && !view->lan_ip_open &&
        !view->target && !view->settings_open && !view->resting && !view->queue_open && !view->alerts_modal &&
        (view->activity==UI_SCANNING || view->hosting);
    const bool target_arrival_motion=!reduce_hud && view->transfer.page==TRANSFER_TARGETS &&
        !view->settings_open && !view->queue_open && !view->resting && now<lan_arrival_until;
    const bool lan_arrival_motion=!reduce_hud && ((view->connections_open && !view->lan_ip_open) || target_arrival_motion) &&
        !view->settings_open && !view->queue_open && !view->resting && now<lan_arrival_until;
    const bool lan_scan_changed=lan_scan_motion!=lan_scan_was_visible;
    lan_scan_was_visible=lan_scan_motion;
    bool lan_probe_motion = !reduce_hud && view->settings_open && view->settings_page==UI_NOTCH_PREVIEW_PAGE &&
        view->notch_preview_level && view->notch_preview_tab==DOCK_LINKS && view->notch_preview_probe &&
        now-view->notch_preview_probe<OSMillisecondsToTicks(PROBE_LEG_MS*2+PROBE_HOLD_MS+PROBE_TAIL_MS);
    if (!view->target && !view->settings_open &&
        ((!view->resting && view->connections_open && !view->queue_open) || (view->queue_open && view->dock_tab==DOCK_LINKS))) {
        for (size_t i = 0; i < view->connection_count; ++i)
            if (lan_probe_phase(&view->connections[i], now) >= 0) { lan_probe_motion = true; break; }
    }
#ifndef CREAM_PERF_BASELINE
    for (size_t i = 0; i < motion_count; ++i) {
        MotionKind kind = motion[i].kind;
        bool running = kind == MOTION_RESTORE_ARC ? !reduce_hud && now-last_present>=OSMillisecondsToTicks(32) : kind == MOTION_VERTICAL_PAD ? !reduce_hud && now-last_present>=OSMillisecondsToTicks(80) :
                       kind == MOTION_STORAGE ? storage_reveal_start &&
                       now - storage_reveal_start < OSMillisecondsToTicks(STORAGE_REVEAL_MS) :
                       kind != MOTION_FOCUS || (focus_start && now - focus_start < OSMillisecondsToTicks(220));
        if (running) {
            live_motion = true;
            break;
        }
    }
#endif
    const bool lan_probe_changed = lan_probe_motion != lan_probe_was_visible;
    lan_probe_was_visible = lan_probe_motion;
    lan_probe_repaint=lan_probe_motion || lan_probe_changed || lan_scan_changed || target_arrival_motion ||
        ((lan_scan_motion || lan_arrival_motion) && !renderer);
    lan_probe_scene_changed=lan_probe_changed || lan_scan_changed;
    notch_motion_repaint=notch_motion_started!=0;
#ifndef CREAM_PERF_BASELINE
    // Keep a genuine, independent scan-out cadence while viewing video,
    // irrespective of whether decoding has supplied a new PTS. The local
    // log counts decoded/presented-unique separately from render refreshes.
    const unsigned live_target=ui_live_target(view);
    if(live_target &&
       clip_pacer_due(&gpu_clip_pacer,(uint64_t)OSTicksToMicroseconds(now),live_target))return true;
    if(gpu_clip_repaint && video_status()!=VIDEO_PLAYING)return true;
#endif
    bool header_motion=(notch_header_changed&&now-notch_header_changed<OSMillisecondsToTicks(330))||
                       (notch_cells_changed&&now-notch_cells_changed<OSMillisecondsToTicks(330));
    if(header_motion && !(notch_options&NOTCH_HIDE) && now-last_present>=OSMillisecondsToTicks(33))return true;
    if (lan_probe_changed || lan_scan_changed || hud_changed) return true;
    if(touch_moving && now-last_present>=OSMillisecondsToTicks(17))return true;
    if(rest_skin_moving && now-last_present>=OSMillisecondsToTicks(16))return true;
    if(view->rest_pour_started && !(notch_options&NOTCH_REDUCE_MOTION))
        return now-last_present>=OSMillisecondsToTicks(17);
    unsigned interval = (renderer && (lan_probe_motion || (lan_motion.kind==LAN_MOTION_MAP && (lan_motion.scanning || lan_motion.hosting || lan_arrival_motion)))) || live_motion || transition_start || dock_started || gpu_notch_started || gpu_dock_tab_started || gpu_dock_exit_started || gpu_lan_close_exit_started ? 16 : busy ? 24 : rest_repaint || lan_probe_motion ? 34 : 65;
    bool transfer_animation = view->queue_open && view->dock_tab == DOCK_TRANSFERS &&
        (view->queue->active || (drive_view()->transfer && !drive_view()->percent));
    return steam_due || meter_due || (notch_demo_motion&&now-last_present>=OSMillisecondsToTicks(250)) || ((busy || transition_start || dock_started || transfer_animation ||
        live_motion || lan_probe_motion || lan_scan_motion || lan_arrival_motion || notch_motion_repaint || gpu_notch_started || gpu_dock_tab_started || gpu_dock_exit_started || gpu_lan_close_exit_started || rest_repaint) &&
        now-last_present >= (OSTime)OSMillisecondsToTicks(interval));
}

static void slide(unsigned elapsed)
{
    if (elapsed >= 180) return;
    int remaining = 180 - (int)elapsed;
    int distance = transition_cards ? 86 : 34;
    int shift = distance * remaining * remaining / (180 * 180);
    if (!shift) return;
    int left = transition_cards ? 94 : 0, width = transition_cards ? 664 : WIDTH;
    int top = transition_cards ? CAROUSEL_Y : transition_panel ? 115 : 84;
    int bottom = transition_cards ? CAROUSEL_Y + CAROUSEL_H : transition_panel ? 398 : HEIGHT;
    for (int y = top; y < bottom; ++y) {
        uint32_t *row = canvas + y * WIDTH + left;
        const uint32_t *old = previous_canvas + y * WIDTH + left;
        size_t shown = (size_t)(width - shift) * sizeof(*row);
        size_t entering = (size_t)shift * sizeof(*row);
        if (transition_direction > 0) {
            memmove(row + shift, row, shown);
            memcpy(row, old + width - shift, entering);
        } else {
            memmove(row, row + shift, shown);
            memcpy(row + width - shift, old, entering);
        }
    }
}

static unsigned pour_overlay(const UiView *view,SDL_Renderer *output,OSTime now)
{
    if(update_view()->phase==UPDATE_READY || !view->rest_pour_started || (notch_options&NOTCH_REDUCE_MOTION))return 0;
    uint64_t elapsed=OSTicksToMilliseconds(now-view->rest_pour_started);
    if(elapsed>=900)return 0;
    const unsigned frame=(unsigned)(elapsed*(REST_POUR_FRAMES-1)/900);
    SDL_Rect strips[REST_POUR_COLS];
    const uint32_t colors[]={icon_mix(accent,cream,100),icon_mix(accent,ink,47)};
    for(unsigned layer=0;layer<2;++layer) {
        const uint32_t color=colors[layer];
        int used=0;
        for(int i=0;i<REST_POUR_COLS;++i) {
            int y=rest_pour_surface[frame][i]+(layer?11:0);
            if(y>=HEIGHT)continue;
            if(y<0)y=0;
            int x=i*WIDTH/REST_POUR_COLS;
            int w=(i+1)*WIDTH/REST_POUR_COLS-x;
            if(output)strips[used++]=(SDL_Rect){x,y,w,HEIGHT-y};
            else pill((Rect){x,y,w,HEIGHT-y},0,color);
        }
        if(output && used) {
            SDL_SetRenderDrawColor(output,color>>24,color>>16,color>>8,255);
            SDL_RenderFillRects(output,strips,used);
        }
    }
    return 2;
}

/* Draw the same small status motion in GPU and software. Busy uses a
 * travelling segment, never an invented percentage. Terminal uses only
 * the decorative left edge, then becomes permanently static. */
static void online_motion_rect(SDL_Renderer *out,Rect r,uint32_t color)
{
    if(r.w<=0||r.h<=0)return;
    if(out){
        SDL_Rect area={r.x,r.y,r.w,r.h};
        SDL_SetRenderDrawColor(out,color>>24,color>>16,color>>8,255);
        SDL_RenderFillRect(out,&area);
    }else for(int y=r.y;y<r.y+r.h;++y)horizontal(r.x,y,r.w,color);
}
static void draw_online_motion(SDL_Renderer *out,const UiView *view,uint64_t now,bool reduce)
{
    const uint32_t tone=online_export_tone(view);
    if(online_terminal(view->online_export_phase)){
        Rect r=online_export_result_edge;
        online_motion_rect(out,r,icon_mix(cream,tone,24));
        r.h=(int)online_visual_result_span(&online_visual,now,reduce,(unsigned)r.h);
        online_motion_rect(out,r,tone);
    }else{
        Rect r=online_export_busy_track;
        online_motion_rect(out,r,border);
        const unsigned span=128;
        r.x+=(int)online_visual_busy_offset(&online_visual,now,reduce,(unsigned)r.w-span);
        r.w=(int)span;online_motion_rect(out,r,tone);
    }
}
/* Native TV/DRC share the same visual clock. The busy segment never
 * covers the icon; success fills from the left, error opens from the center.
 * Both settle into a static receipt using the confirmed worker phase. */
static void draw_cloud_trash_motion(SDL_Renderer *out,const UiView *view,uint64_t now)
{
    if(!cloud_trash_visible(view)){cloud_trash_visual=(CloudTrashVisual){0};return;}
    const unsigned phase=drive_view()->trash_state;
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)!=0;
    cloud_trash_visual_begin(&cloud_trash_visual,phase,now);
    const Rect panel=pane_rect(compact_drawer,cloud_trash_panel);
    Rect track={panel.x+panel.w/2-120,panel.y+178,240,4};
    const uint32_t tone=phase==CLOUD_TRASH_RUNNING?accent:phase==CLOUD_TRASH_OK?green:theme_error();
    online_motion_rect(out,track,icon_mix(cream,tone,28));
    if(phase==CLOUD_TRASH_RUNNING){
        const unsigned span=52;
        track.x+=(int)cloud_trash_busy_offset(&cloud_trash_visual,now,reduce,(unsigned)track.w-span);
        track.w=(int)span;
    }else{
        const int full=track.w;
        track.w=(int)cloud_trash_result_span(&cloud_trash_visual,now,reduce,(unsigned)full);
        if(phase==CLOUD_TRASH_FAILED)track.x+=(full-track.w)/2;
    }
    online_motion_rect(out,track,tone);
    const int center=panel.x+panel.w/2;
    const unsigned elapsed=cloud_trash_elapsed(&cloud_trash_visual,now);
    if(phase==CLOUD_TRASH_RUNNING&&!reduce){
        /* Two small paper fragments fall toward the bin, staying above its
           lid. Draw over the tinted badge only, not over the trash icon. */
        for(unsigned i=0;i<2;++i){
            unsigned t=(elapsed+310u*i)%CLOUD_TRASH_BUSY_MS;
            if(t>=640)continue;
            int x=center+(i?15:-21),y=panel.y+17+(int)(t*10u/640u);
            online_motion_rect(out,(Rect){x,y,6,3},tone);
        }
    }else if(phase==CLOUD_TRASH_FAILED&&!reduce&&elapsed<CLOUD_TRASH_ERROR_MS){
        /* A short two-beat warning pulse outside the badge, not a permanent
           busy state and not a shake of the text or its hitboxes. */
        const unsigned pulse=elapsed%195u;
        const unsigned strength=pulse<=97?pulse:194u-pulse;
        const int mark=(int)(strength*12u/97u);
        const uint32_t edge=icon_mix(cream,tone,(unsigned)(60u+strength*165u/97u));
        if(mark){
            online_motion_rect(out,(Rect){center-45-mark/2,panel.y+42,mark,3},edge);
            online_motion_rect(out,(Rect){center+45-mark/2,panel.y+42,mark,3},edge);
        }
    }
    cloud_trash_visual_presented(&cloud_trash_visual,now,reduce);
}
static bool present_online_modal(const UiView *view,bool redraw)
{
    if(!view->online_exporting){
        online_visual=(OnlineExportVisual){0};
        return false;
    }
    /* No clock, steam, notch animation, media layer, or stale busy motion may
       be composited over the receipt, including during a drawer transition. */
    transition_start=dock_started=notch_motion_started=gpu_notch_started=
        gpu_dock_tab_started=gpu_dock_exit_started=0;
#ifndef CREAM_PERF_BASELINE
    gpu_notch_pending_redraw=false;cloud_entry_pending=workspace_entry_pending=false;
    workspace_painted_ready=workspace_snapshot_valid=false;
    gallery_painted_safe=gallery_snapshot_valid=gallery_slide_pending=false;context_painted_ready=context_pending=false;
#endif
    motion_count=0;lan_motion.kind=LAN_MOTION_NONE;
    if(redraw||!have_frame||needs_buffers||!online_visual.visible||
       online_visual.phase!=view->online_export_phase){
        draw_screen(view);
        if(renderer)update_scene();
        needs_buffers=false;
    }
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    const bool reduce=(notch_options&NOTCH_REDUCE_MOTION)!=0;
    online_visual_begin(&online_visual,view->online_export_phase,now);
    if(renderer){
        clear_output(renderer);SDL_RenderCopy(renderer,texture,NULL,NULL);
        draw_online_motion(renderer,view,now,reduce);
        draw_controller_pointer(renderer,view);SDL_RenderPresent(renderer);
        if(pad_renderer){
            clear_output(pad_renderer);SDL_RenderCopy(pad_renderer,pad_texture,NULL,NULL);
            draw_online_motion(pad_renderer,view,now,reduce);
            draw_controller_pointer(pad_renderer,view);SDL_RenderPresent(pad_renderer);
        }
    }else{
        draw_online_motion(NULL,view,now,reduce);
        if(frames[SCREEN_DRC])present(SCREEN_DRC,view);
        if(frames[SCREEN_TV])present(SCREEN_TV,view);
    }
    online_visual_presented(&online_visual,now,reduce);
    have_frame=true;last_present=last_tv_present=OSGetSystemTime();return true;
}

static void draw_frame(const UiView *view, bool redraw)
{
    OSTime start = OSGetSystemTime();
    if (!ProcUIInForeground()) return;
    if (needs_buffers && renderer) {
        needs_buffers = false;
        have_frame = false;
        redraw = true;
    } else if (needs_buffers) {
        OSScreenInit();
        activate_screens();
        have_frame = false;
        redraw = true;
    }
    if(present_online_modal(view,redraw))return;
    if(view->now_playing || view->setup.active || view->update_layer || ui_update_sheet(view) || update_view()->phase==UPDATE_READY){
        transition_start=0;
        if(redraw || !have_frame)draw_screen(view);
        else update_motion_partial(view);
        if(renderer){if(redraw || !have_frame)update_scene();present_flat(view);}
        else{
            if(frames[SCREEN_DRC])present(SCREEN_DRC,view);
            if(frames[SCREEN_TV])present(SCREEN_TV,view);
        }
        update_motion_presented(view);
        have_frame=true;last_present=last_tv_present=OSGetSystemTime();return;
    }
    update_motion_presented(view);
    OSTime now = OSGetSystemTime();
    int page = page_id(view);
    size_t focus = page_focus(view, page);
    bool cards = page == last_page && (page == 3 || page == 4 || page == 11 || page == 12) && focus != last_focus &&
        (page!=3 || !ui_saved_grid_active(view));
    bool folder_ready = page == 53 && page == last_page && view->file_content_revision != last_file_content;
    const bool rest_change=page!=last_page && (page==80 || last_page==80);
    const bool cloud_entrance=page==CLOUD_WORKSPACE_SCENE&&page!=last_page;
    /* Software fallback presents the complete new canvas once; no split
       page fragments or CPU blend over hundreds of thousands of pixels. */
    const bool trash_edge=page!=last_page&&(page==CLOUD_TRASH_SCENE||last_page==CLOUD_TRASH_SCENE);
    if(cloud_entrance||trash_edge)transition_start=0;
    static int last_route=-1;int route=workspace_scene_route(view);
    const bool section_changed=route!=last_route;
    last_route=route;
    if(section_changed || (view->workspace_nav||rail_motion.px))transition_start=0;
    bool change = !section_changed && !view->workspace_nav && !rail_motion.px &&
        !trash_edge && !cloud_entrance && !rest_change && !(page>=74&&page<=77&&last_page>=74&&last_page<=77) &&
        (cards || folder_ready); /* OS screen has no immutable pair of GPU pages. */
    if (have_frame && change && !(notch_options&NOTCH_REDUCE_MOTION)) {
        if (!previous_canvas) previous_canvas = malloc(sizeof(canvas));
        if (!base_canvas) base_canvas = malloc(sizeof(canvas));
    }
    if (have_frame && previous_canvas && base_canvas && change && !(notch_options&NOTCH_REDUCE_MOTION)) {
        memcpy(previous_canvas, canvas, sizeof(canvas));
        transition_start = now;
        transition_cards = cards;
        transition_panel = folder_ready || (page >= 53 && page <= 56 && last_page >= 53 && last_page <= 56);
        transition_direction = (folder_ready || (cards ? focus > last_focus : page > last_page)) ? 1 : -1;
    } else if (!have_frame || rest_change || (notch_options&NOTCH_REDUCE_MOTION)) {
        transition_start = 0;
    }
    last_page = page;
    last_focus = focus;
    last_file_content = view->file_content_revision;
    const bool busy = (view->saved && (saves_loading() || saves_thumbnails_loading() || saves_filter_busy())) || (view->gallery && media_loading()) || (view->target && !view->verification) || view->activity == UI_SCANNING || view->queue->active;
    if (redraw || busy || dock_started || view->rest_pour_started || (!renderer&&view->alerts_modal&&
        view->inbox.popup==NP_PROBE&&nc_probe_active(&view->inbox.probe)&&!ui_notice_reduced_motion())) {
        draw_screen(view);
#ifdef CREAM_PERF
        draw_perf();
#endif
        if (transition_start) memcpy(base_canvas, canvas, sizeof(canvas));
    } else if (transition_start) {
        memcpy(canvas, base_canvas, sizeof(canvas));
    }
    unsigned elapsed = transition_elapsed(now);
    bool settling = transition_start && elapsed >= 180;
    if (settling) transition_start = 0;
    slide(elapsed);
    if(!transition_start)draw_cloud_trash_motion(NULL,view,OSTicksToMilliseconds(OSGetSystemTime()));
    if(!renderer && !transition_start)draw_shared_scroll(NULL,view);
    if(!renderer)draw_clock_layer(NULL,view,now);
    if(!renderer)draw_rest_controls_layer(NULL,view,now);
    if(!renderer)pour_overlay(view,NULL,now);
    if(!renderer)np_draw_overlay(NULL,view,now);
    if (renderer) {
        update_scene();
        OSTime before_present = OSGetSystemTime();
        present_flat(view);
        perf_frame(start, before_present, 1, 1);
        have_frame = true;
        last_present = OSGetSystemTime();
        return;
    }
    OSTime before_present = OSGetSystemTime();
    if (frames[SCREEN_DRC]) present(SCREEN_DRC,view);
    if (frames[SCREEN_TV] && (!frames[SCREEN_DRC] || !have_frame || settling ||
        (!busy && !transition_start) || now - last_tv_present >= (OSTime)OSMillisecondsToTicks(65))) {
        present(SCREEN_TV,view);
        last_tv_present = now;
    }
    perf_frame(start, before_present, 0, 0);
    have_frame = true;
    last_present = OSGetSystemTime();
}

#ifdef CREAM_PERF_BASELINE
bool ui_ready(void) {return true;}
void ui_draw(const UiView *view) { video_present_picture();draw_frame(notch_preview_view(view), true); }
void ui_animate(const UiView *view) { video_present_picture();draw_frame(notch_preview_view(view),!renderer || (view->settings_open&&view->settings_page==UI_NOTCH_PREVIEW_PAGE) || lan_probe_repaint ||
    notch_motion_repaint || rest_repaint || cloud_trash_visible(view) || sd_scan_animating(view) || sd_reveal_due(view,OSGetSystemTime()) || switch_paint_due(view,OSGetSystemTime())); }

void ui_idle(const UiView *view)
{
    if (!have_frame || !ProcUIInForeground()) return;
    if (OSGetSystemTime() - last_present < (OSTime)OSMillisecondsToTicks(985)) return;
    if(!renderer) {
        if(frames[SCREEN_DRC])present(SCREEN_DRC,view);
        if(frames[SCREEN_TV])present(SCREEN_TV,view);
        last_present=last_tv_present=OSGetSystemTime();
        return;
    }
    OSTime start = OSGetSystemTime();
    OSTime before = OSGetSystemTime();
    present_flat(view);
    perf_frame(start, before, 1, 1);
    last_present = OSGetSystemTime();
}

#else
bool ui_ready(void)
{
    return !renderer || renderer_vsync || !frame_deadline || OSGetSystemTime() >= frame_deadline;
}

static void advance_frame(OSTime now)
{
    const OSTime period = (OSTime)(OSMicrosecondsToTicks(16667));
    if (!frame_deadline || now - frame_deadline >= period) frame_deadline = now;
    frame_deadline += period;
}

static unsigned draw_cloud_skeletons(SDL_Renderer *out,const UiView *v,OSTime now)
{
    if(!cloud_skeleton_count || transition_start || (notch_options&NOTCH_REDUCE_MOTION)||
       !v->cloud || v->queue_open || v->alerts_modal || v->delete_dialog || v->offer_open ||
       (compact_drawer&&(v->workspace_nav||rail_motion.px)))return 0;
    SDL_Rect boxes[CLOUD_SKELETON_LIMIT];
    unsigned count=0;
    for(unsigned i=0;i<cloud_skeleton_count;++i){
        const Rect r=cloud_skeletons[i];
        if(r.w>6&&r.h>4)boxes[count++]=(SDL_Rect){r.x+3,r.y+2,r.w-6,r.h-4};
    }
    if(!count)return 0;
    const uint32_t tint=appearance_skeleton(appearance_material_palette(current_theme,dark_mode,solid_style),
        (unsigned)OSTicksToMilliseconds(now));
    SDL_SetRenderDrawColor(out,tint>>24,(tint>>16)&255u,(tint>>8)&255u,255);
    SDL_RenderFillRects(out,boxes,(int)count);
    return 1;
}
static unsigned draw_motions(SDL_Renderer *renderer, OSTime now)
{
    unsigned ms = (unsigned)OSTicksToMilliseconds(now);
    unsigned draws = 0;
    for (size_t i = 0; i < motion_count; ++i) {
        const Motion *m = &motion[i];
        SDL_Rect r = {m->area.x, m->area.y, m->area.w, m->area.h};
        if(m->kind==MOTION_RESTORE_ARC){
            /* Tiny file silhouettes follow a quadratic arc. Dynamic overlay,
               no textures, allocation, I/O or scene invalidation per frame. */
            unsigned cycle=ms%1500u;
            for(unsigned i=0;i<3;++i){
                unsigned t=(cycle+i*500u)%1500u;
                int x=r.x+(int)(t*(unsigned)r.w/1500u);
                int y=r.y-(int)((uint64_t)4*t*(1500u-t)*r.h/2250000u);
                int side=(t<100||t>1375)?6:9;
                SDL_Rect page={x-side/2,y-side/2,side,side+3};
                SDL_SetRenderDrawColor(renderer,m->color>>24,m->color>>16,m->color>>8,255);
                SDL_RenderFillRect(renderer,&page);
                SDL_SetRenderDrawColor(renderer,cream>>24,cream>>16,cream>>8,255);
                SDL_RenderDrawLine(renderer,x-2,y,x+1,y);
                if(t<90||t>1410){
                    int dx=t<90?r.x-20:r.x+r.w+19;
                    SDL_RenderDrawLine(renderer,dx-3,r.y-15,dx,r.y-19);
                }
            }
            draws+=8;continue;
        }
        if(m->kind==MOTION_VERTICAL_PAD){
            const unsigned style=render_wiimote?CONTROL_WIIU:control_prefs.style;
            if(style>=CONTROL_STYLE_COUNT)continue;
            SDL_Texture **t=&vertical_pad_mask[renderer==pad_renderer][style];
            if(!*t){
                uint32_t pixels[DPAD_SIDE*DPAD_SIDE];
                for(unsigned y=0;y<DPAD_SIDE;y++)for(unsigned x=0;x<DPAD_SIDE;x++)
                    pixels[y*DPAD_SIDE+x]=0xffffff00u|cc_axis_mask((ControllerStyle)style,x,y);
                *t=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STATIC,DPAD_SIDE,DPAD_SIDE);
                if(*t && SDL_UpdateTexture(*t,NULL,pixels,DPAD_SIDE*4)<0){SDL_DestroyTexture(*t);*t=NULL;}
                if(*t)SDL_SetTextureBlendMode(*t,SDL_BLENDMODE_BLEND);
            }
            if(*t){SDL_SetTextureColorMod(*t,m->color>>24,m->color>>16,m->color>>8);
                for(unsigned side=0;side<2;side++){
                    SDL_Rect src={0,(int)side*DPAD_SIDE/2,DPAD_SIDE,DPAD_SIDE/2};
                    SDL_Rect dst={r.x,r.y+src.y,src.w,src.h};
                    SDL_SetTextureAlphaMod(*t,cc_axis_glow(ms,side));SDL_RenderCopy(renderer,*t,&src,&dst);
                }
                draws+=2;
            }
            continue;
        }
        if(m->kind==MOTION_HANDSHAKE){
            float p=(ms%1350)/1350.f;float f=p<.5f?p*2.f:(1.f-p)*2.f;
            f=f*f*(3.f-2.f*f);
            SDL_Rect points[3];int span=r.w/2-4;
            points[0]=(SDL_Rect){r.x+(int)(f*span),r.y,5,3};
            points[1]=(SDL_Rect){r.x+r.w-5-(int)(f*span),r.y,5,3};
            points[2]=(SDL_Rect){r.x+r.w/2-1,r.y-1,3,5};
            SDL_SetRenderDrawColor(renderer,m->color>>24,m->color>>16,m->color>>8,235);
            SDL_RenderFillRects(renderer,points,f>.85f?3:2);++draws;continue;
        }
        if(m->kind==MOTION_SD_DOWN){
            /* A small highlight travels down the SD arrow shaft. The static
               outline, contact pins and arrowhead are never obscured. */
            const unsigned tick=ms%980u;
            if(tick<780u){
                int x=r.x+r.w/2,y=r.y+(int)(r.h*.40f)+(int)((r.h*.30f)*tick/780.f);
                unsigned glow=tick<120?tick*220/120:tick>650?(780-tick)*220/130:220;
                uint32_t light=icon_mix(m->color,ink,160);
                SDL_SetRenderDrawColor(renderer,light>>24,light>>16,light>>8,(Uint8)glow);
                SDL_RenderDrawLine(renderer,x,y-1,x,y+1);++draws;
            }
            continue;
        }
        if(m->kind==MOTION_CLOUD_DOWN || m->kind==MOTION_CLOUD_UP){
            SDL_Texture **stamp=&cloud_stamp[renderer==pad_renderer];
            if(!*stamp){uint32_t pixels[32*32];
                for(int y=0;y<32;y++)for(int x=0;x<32;x++){
                    unsigned n=0;for(int iy=0;iy<2;iy++)for(int ix=0;ix<2;ix++)
                        n+=action_glyph(ICON_CLOUD,(2*x+ix+.5f)/64.f,(2*y+iy+.5f)/64.f);
                    pixels[y*32+x]=0xffffff00u|(n*255u/4u);
                }
                *stamp=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STATIC,32,32);
                if(*stamp && SDL_UpdateTexture(*stamp,NULL,pixels,128)<0){SDL_DestroyTexture(*stamp);*stamp=NULL;}
                if(*stamp)SDL_SetTextureBlendMode(*stamp,SDL_BLENDMODE_BLEND);
            }
            bool down=m->kind==MOTION_CLOUD_DOWN;
            const float t=(ms%1700u)/1700.f;
            const float arrow_fraction=.38f;
            int side=r.w>34?32:r.w>25?24:16;
            SDL_Rect dst={r.x+(r.w-side)/2,r.y,side,side};
            bool arrow_phase=down?t>1.f-arrow_fraction:t<arrow_fraction;
            float sweep=down?t/(1.f-arrow_fraction):1.f-(t-arrow_fraction)/(1.f-arrow_fraction);
            if(!arrow_phase && *stamp){
                int pos=(int)roundf(31.f*sweep);
                for(int glow=0;glow<2;++glow){
                    int radius=glow?2:6,top=pos-radius,bottom=pos+radius+1;
                    if(top<0)top=0;if(bottom>32)bottom=32;
                    if(top>=bottom)continue;
                    SDL_Rect src={0,top,32,bottom-top};
                    SDL_Rect band={dst.x,dst.y+top*side/32,side,((bottom*side+31)/32)-(top*side/32)};
                    unsigned blend=glow?130:52;
                    uint32_t color=icon_mix(m->color,0xFFFFFFFFu,blend);
                    SDL_SetTextureColorMod(*stamp,color>>24,color>>16,color>>8);
                    SDL_SetTextureAlphaMod(*stamp,glow?245:122);
                    SDL_RenderCopy(renderer,*stamp,&src,&band);++draws;
                }
            }
            if(arrow_phase){
                float f=down?(t-(1.f-arrow_fraction))/arrow_fraction:1.f-t/arrow_fraction;
                int cx=r.x+r.w/2,base=dst.y+side-4,range=r.h-side-4;
                if(range<2)range=2;
                int cy=base+(int)roundf(f*range);
                int dir=down?1:-1;
                int taper=(r.w>30)?4:3;
                SDL_SetRenderDrawColor(renderer,m->color>>24,m->color>>16,m->color>>8,220);
                SDL_Rect stem={cx-1,cy-2,3,5};SDL_RenderFillRect(renderer,&stem);++draws;
                for(int j=0;j<taper;++j){
                    int yy=cy+dir*(j+1),span=taper-j;
                    SDL_RenderDrawLine(renderer,cx-span,yy,cx+span,yy);++draws;
                }
            }
            continue;
        }
        if(m->kind==MOTION_SIGNAL_SCAN){
            for(unsigned i=0;i<4;++i){
                int h=4+3*(int)i;SDL_Rect bar={r.x+(int)i*7,r.y+r.h-h,5,h};
                uint32_t c=icon_mix(border,m->color,signal_scan_weight(ms,i));
                SDL_SetRenderDrawColor(renderer,c>>24,c>>16,c>>8,255);SDL_RenderFillRect(renderer,&bar);
            }
            draws+=4;continue;
        }
        if(m->kind==MOTION_UPDATE_ICON){
            /* One antialiased white glyph per output, tinted/rotated by the
               renderer. If a GPU allocation fails the static icon remains. */
            SDL_Texture **cache=&update_spinner[renderer==pad_renderer];
            if(!*cache){
                const int side=40;uint32_t px[40*40];
                for(int y=0;y<side;++y)for(int x=0;x<side;++x){
                    unsigned hits=0;for(int sy=0;sy<2;++sy)for(int sx=0;sx<2;++sx)
                        hits+=action_glyph(ICON_UPDATE,(x*2+sx+.5f)/(side*2.f),(y*2+sy+.5f)/(side*2.f));
                    px[y*side+x]=0xffffff00u|((hits*255+2)/4);
                }
                *cache=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STATIC,side,side);
                if(*cache && SDL_UpdateTexture(*cache,NULL,px,side*4)<0){SDL_DestroyTexture(*cache);*cache=NULL;}
                if(*cache){SDL_SetTextureBlendMode(*cache,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(*cache,SDL_ScaleModeLinear);}
            }
            if(*cache){
                uint32_t base=icon_mix(cream,m->color,26);
                SDL_SetRenderDrawColor(renderer,base>>24,base>>16,base>>8,255);
                SDL_RenderFillRect(renderer,&r);
                SDL_SetTextureColorMod(*cache,m->color>>24,m->color>>16,m->color>>8);
                SDL_RenderCopyEx(renderer,*cache,NULL,&r,(double)(ms%1500)*360./1500.,NULL,SDL_FLIP_NONE);draws+=2;
            }
            continue;
        }
        if (m->kind == MOTION_SKELETON) {
            const uint32_t tint=appearance_skeleton(appearance_material_palette(current_theme,dark_mode,solid_style),ms);
            SDL_SetRenderDrawColor(renderer,tint>>24,(tint>>16)&255u,(tint>>8)&255u,255);
            SDL_Rect body = {r.x + 3, r.y + 2, r.w - 6, r.h - 4};
            SDL_RenderFillRect(renderer, &body);
            ++draws;
            continue;
        }
        if (m->kind == MOTION_FOCUS) {
            unsigned elapsed = focus_start ? (unsigned)OSTicksToMilliseconds(now - focus_start) : 220;
            if (elapsed >= 220) continue;
            int maximum=r.w;
            int span=(int)elapsed;
            if(span<140){int left=140-span;r.w=maximum-(maximum*left*left)/(140*140);}
            else r.w=maximum-(maximum*(span-140))/(80*5);
            if(r.w<2)r.w=2;
        } else if (m->kind == MOTION_STORAGE) {
            unsigned elapsed = (unsigned)OSTicksToMilliseconds(now-storage_reveal_start);
            if (elapsed >= STORAGE_REVEAL_MS) continue;
            int concealed = r.w * (int)(STORAGE_REVEAL_MS-elapsed) * (int)(STORAGE_REVEAL_MS-elapsed) / (STORAGE_REVEAL_MS*STORAGE_REVEAL_MS);
            if (concealed <= 0) continue;
            r.x += r.w-concealed;
            r.w = concealed;
        } else if (m->kind == MOTION_PULSE) {
            unsigned phase = ms % 1000;
            if (phase >= 500) phase = 999 - phase;
            int full = r.w;
            r.w = 12 + (full - 12) * (int)phase / 500;
            r.x += (full - r.w) / 2;
        } else if (m->kind == MOTION_BAR) {
            progress_segment(&r.x,&r.w,ms);
        } else {
            unsigned phase = ms % 1600;
            if ((m->kind == MOTION_PACKET_BACK) != (phase >= 800)) continue;
            phase %= 800;
            if (m->kind == MOTION_PACKET_BACK) phase = 799 - phase;
            float t=phase/799.f;t=t*t*(3.f-2.f*t);
            r.x += (int)(t*(r.w-9));
            r.w = 9;
        }
        SDL_SetRenderDrawColor(renderer, m->color >> 24, m->color >> 16, m->color >> 8, 255);
        if (r.h >= 7) {
            SDL_Rect body = {r.x + 2, r.y, r.w - 4, r.h};
            SDL_Rect edges = {r.x, r.y + 2, r.w, r.h - 4};
            SDL_RenderFillRect(renderer, &body);
            SDL_RenderFillRect(renderer, &edges);
            draws += 2;
        } else {
            SDL_RenderFillRect(renderer, &r);
            ++draws;
        }
    }
    return draws;
}

/* Keep the background, cards and fonts cached. Draw only the moving LAN
 * elements each frame instead of uploading another 854x480 software canvas. */
static void lan_render_fill(SDL_Renderer *output,Rect rect,uint32_t color)
{
    SDL_Rect r={rect.x,rect.y,rect.w,rect.h};
    SDL_SetRenderDrawColor(output,color>>24,color>>16,color>>8,color);
    SDL_RenderFillRect(output,&r);
}
static unsigned lan_render_dot(SDL_Renderer *output,int x,int y,int t,bool failed,unsigned opacity)
{
    const unsigned peak=(unsigned)(t<500?t:1000-t);
    const int halo=5+(int)(peak*10/500),core=3+(int)(peak*5/500);
    unsigned calls=0;
    const int radii[]={halo,core+1,core};
    const uint32_t colors[]={failed?0xD3837868:0xF4A74D73,0xFFF9EEFF,failed?0xA44338FF:0x8F4E15FF};
    for(unsigned stage=0;stage<3;++stage) {
        SDL_SetRenderDrawColor(output,colors[stage]>>24,colors[stage]>>16,colors[stage]>>8,(colors[stage]&255)*opacity/255u);
        const int r=radii[stage];
        SDL_Rect spans[32];int n=0;
        for(int dy=-r,dx=0;dy<=0;++dy) {
            while((dx+1)*(dx+1)+dy*dy<=r*r)++dx;
            spans[n++]=(SDL_Rect){x-dx,y+dy,2*dx+1,1};
            if(dy)spans[n++]=(SDL_Rect){x-dx,y-dy,2*dx+1,1};
        }
        SDL_RenderFillRects(output,spans,n);++calls;
    }
    return calls;
}
static unsigned nav_fill_gpu(SDL_Renderer *out,Rect r,unsigned alpha){
    if(r.h<=0)return 0;
    const int radius=material_radius(r,solid_style,true);
    SDL_Rect spans[65];unsigned n=0;
    for(int y=0;y<radius;++y){
        int x=solid_style==MATERIAL_ENAMEL?retro_inset(radius,y):
            radius-(int)sqrtf((float)(radius*radius-(radius-y)*(radius-y)));
        spans[n++]=(SDL_Rect){r.x+x,r.y+y,r.w-2*x,1};
        if(r.h-1-y!=y)spans[n++]=(SDL_Rect){r.x+x,r.y+r.h-1-y,r.w-2*x,1};
    }
    if(r.h>2*radius)spans[n++]=(SDL_Rect){r.x,r.y+radius,r.w,r.h-2*radius};
    SDL_SetRenderDrawColor(out,0,0,0,(Uint8)alpha);
    SDL_RenderFillRects(out,spans,n);return 1;
}
static unsigned draw_nav_led(SDL_Renderer *out,const UiView *v,OSTime now)
{
    if(!out)return 0;
    int active=ui_workspace_section(v);
    if(active<0)return 0;
    const bool visible=!v->notch_demo&&!v->queue_open&&!v->alerts_modal&&!v->offer_open&&!v->drop_plan&&
        (!compact_drawer||rail_motion.px);
    uint64_t ms=OSTicksToMilliseconds(now);
    nav_sync(v,(unsigned)active,ms,visible);
    if(!visible)return 0;
    const int slide=compact_drawer?rail_motion.px-DRAWER_TRAVEL:0;
    SDL_BlendMode mix;SDL_GetRenderDrawBlendMode(out,&mix);SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_BLEND);
    Rect selected=nav_mark_rect(nav_mark_frame(&nav_selection,ms,NAV_SELECTION_MS),slide);
    unsigned calls=nav_fill_gpu(out,selected,nav_dark_alpha());
    /* D-pad focus can wander freely. It never marks another page selected.
       If an IR cursor is over the menu, its existing contour owns the outline. */
    if(v->workspace_nav&&nav_cursor.ready&&!nav_pointer_owns_outline(v)){
        Rect r=nav_mark_rect(nav_mark_frame(&nav_cursor,ms,NAV_FOCUS_MS),slide);
        calls+=nav_outline(out,r);
    }
    SDL_SetRenderDrawBlendMode(out,mix);return calls;
}
static void capture_fill_gpu(void *ctx,Rect r,int radius,uint32_t color);
static void shared_scroll_capsule(SDL_Renderer *out,Rect r,uint32_t color)
{
    const int radius=(r.w<r.h?r.w:r.h)/2;
    if(out)capture_fill_gpu(out,r,radius,color);else pill(r,radius,color);
}
static unsigned draw_shared_scroll(SDL_Renderer *out,const UiView *v)
{
    int k=sc_scope(v);if(!sc_gesture_type(k)||k==SC_LAN_MAP)return 0;
    if(!sc_scrollable(k))return 0;
    const ScZone *z=&sc_z[k];
    const Rect track=sc_track(k,&z->r);
    const bool hot=(sc_owner==k&&sc_rail&&sc_pointer) ||
        (v->controller_pointer.visible&&sc_is_rail(k,&z->r,v->controller_pointer.x,v->controller_pointer.y)) ||
        (v->touch_fx.accepted&&sc_is_rail(k,&z->r,v->touch_fx.x,v->touch_fx.y));
    Rect thumb=sc_rail_thumb(k,hot);
    if(!hot && sc_owner!=k && (k==SC_GALLERY||k==SC_RECEIVED) && gallery_scroll_visible(v))
        thumb.y=gallery_scroll_interpolated(OSGetSystemTime());
    /* Same rounded rail and grip in the GPU and software paths, for both
       vertical/horizontal and narrow/wide states. No baked second track. */
    const Palette *staged=v->setup.active?appearance_material_palette(v->setup.prefs.theme,v->setup.prefs.dark!=0,v->setup.prefs.solid):NULL;
    const uint32_t track_tone=staged?icon_mix(staged->surface,staged->outline,146):icon_mix(cream,border,146);
    const uint32_t handle=staged?staged->primary:accent,grip=staged?staged->text:ink;
    shared_scroll_capsule(out,track,track_tone);shared_scroll_capsule(out,thumb,handle);
    if(hot){
        if(z->horiz)shared_scroll_capsule(out,(Rect){thumb.x+thumb.w/2-1,thumb.y+3,2,thumb.h-6},grip);
        else shared_scroll_capsule(out,(Rect){thumb.x+3,thumb.y+thumb.h/2-1,thumb.w-6,2},grip);
    }
    return hot?3:2;
}
static unsigned draw_rest_wave(SDL_Renderer *output,const UiView *view)
{
    if(!view->resting||view->rest_rockola||view->rest_seek_open||view->rest_volume_open||view->queue_open||view->offer_open||transition_start||gpu_notch_started||!audio_has_tracks()||
       audio_paused_music()||audio_music_silenced()||(notch_options&NOTCH_REDUCE_MOTION))return 0;
    unsigned levels[AUDIO_SPECTRUM_BARS];audio_music_spectrum(levels);
    SDL_Rect bars[AUDIO_SPECTRUM_BARS];
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i){int h=2+(int)(levels[i]>100?100:levels[i])*10/100;bars[i]=(SDL_Rect){462+(int)i*10,377-h,7,h};}
    const uint32_t tone=icon_mix(cream,accent,170);SDL_SetRenderDrawColor(output,tone>>24,tone>>16,tone>>8,255);
    SDL_RenderFillRects(output,bars,AUDIO_SPECTRUM_BARS);return 1;
}
static unsigned draw_settings_music_meter(SDL_Renderer *output,const UiView *view)
{
    if(!settings_music_meter(view) || audio_paused_music())return 0;
    unsigned level[AUDIO_SPECTRUM_BARS];
    audio_music_spectrum(level);
    const Rect area=view->resting?rest_music_art:pane_rect(legacy_pane(view),sound_display(player_art,sound_pos));
    if(!view->resting && (area.y<sound_viewport.y || area.y+area.h>sound_viewport.y+sound_viewport.h))return 0;
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i)
        if(level[i])lan_render_fill(output,music_bar(area,i,level[i]),icon_mix(beige,accent,105+(int)i*15));
    return AUDIO_SPECTRUM_BARS;
}

static unsigned draw_lan_motion(SDL_Renderer *output,OSTime now)
{
    if(!lan_motion.kind || transition_start || gpu_notch_started)return 0;
    SDL_BlendMode blend=SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(output,&blend);
    SDL_SetRenderDrawBlendMode(output,SDL_BLENDMODE_BLEND);
    unsigned calls=0;
    const Rect r=lan_motion.target,own=lan_motion.origin;
    if(lan_motion.kind==LAN_MOTION_MAP){
        if(lan_motion.hosting)calls+=lan_draw_waves(output,own,now,false);
        if(lan_motion.scanning)calls+=lan_draw_search_waves(output,own,now);
        if(!(notch_options&NOTCH_REDUCE_MOTION))for(size_t slot=0;slot<LAN_MAP_CARDS;++slot){
            const OSTime began=lan_motion.arrivals[slot];
            if(!began||now<began||now-began>=OSMillisecondsToTicks(440))continue;
            unsigned elapsed=(unsigned)OSTicksToMilliseconds(now-began);
            Rect card=lan_visible_card(slot);
            int inset=(int)((440-elapsed)*5/440);
            SDL_Rect pulse={card.x+inset,card.y+inset,card.w-inset*2,card.h-inset*2};
            SDL_SetRenderDrawColor(output,(accent>>24)&255,(accent>>16)&255,(accent>>8)&255,(440-elapsed)*185/440);
            SDL_RenderDrawRect(output,&pulse);++calls;
        }
    }
    if(lan_motion.kind==LAN_MOTION_ROW || lan_motion.slot<LAN_MAP_CARDS) {
        const LanMapPulse pulse=lan_map_pulse(&lan_motion.link,now);
        if(pulse.active) {
            if(lan_motion.kind==LAN_MOTION_MAP && pulse.flash) {
                SDL_SetRenderDrawColor(output,0xF4,0xA7,0x4D,0xFF);
                const SDL_Rect outline={own.x+1,own.y+1,own.w-2,own.h-2};
                SDL_RenderDrawRect(output,&outline);
                ++calls;
            }
            if(lan_motion.kind==LAN_MOTION_MAP && pulse.sweep>=0) {
                const int n=pulse.sweep*(r.w-16)/1000;
                const int x=lan_motion.slot%2?r.x+8+n:r.x+r.w-8-n;
                const int left=x-16<r.x+2?r.x+2:x-16,right=x+16>r.x+r.w-2?r.x+r.w-2:x+16;
                if(right>left) {
                    lan_render_fill(output,(Rect){left,r.y+4,right-left,r.h-8},dark_mode?0xFFC96637:0xFFC96672);
                    ++calls;
                }
            }
            if(pulse.cable>=0) {
                int x=r.x+pulse.cable*(r.w-2)/1000,y=r.y+1;
                if(lan_motion.kind==LAN_MOTION_MAP)lan_point(own,r,lan_motion.slot,pulse.cable,&x,&y);
                /* A short travelling trail makes direction legible on both the map
                   and notch, without repainting the full scene. */
                int prev=pulse.cable+((lan_motion.link.probe_ended && pulse.flash)?55:-55);
                if(prev>0 && prev<1000){int px=r.x+prev*(r.w-2)/1000,py=r.y+1;
                    if(lan_motion.kind==LAN_MOTION_MAP)lan_point(own,r,lan_motion.slot,prev,&px,&py);
                    SDL_SetRenderDrawColor(output,accent>>24,accent>>16,accent>>8,pulse.opacity/2);
                    SDL_RenderDrawLine(output,px,py,x,y);++calls;
                }
                calls+=lan_render_dot(output,x,y,pulse.cable,pulse.failed,pulse.opacity);
            }
        }
    }
    SDL_SetRenderDrawBlendMode(output,blend);
    return calls;
}

static unsigned copy_scene(SDL_Renderer *renderer, SDL_Texture *texture, SDL_Texture *previous_texture, OSTime now)
{
    if (!transition_start || !previous_texture) {
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        return 1;
    }
    unsigned elapsed = (unsigned)OSTicksToMilliseconds(now - transition_start);
    unsigned duration = transition_local==CLOUD_ENTRANCE_TRANSITION?CLOUD_ENTRANCE_MS:
        transition_local==3 || transition_local==4 ? WS_SLIDE_MS :
        (transition_local==6||transition_local==2) ? GS_SLIDE_MS : transition_local==12 ? GS_REVEAL_MS :
        transition_local==10 || transition_local==11 ? 180u : transition_cards || transition_panel ? 165u : 240u;
    if (elapsed >= duration) {
        transition_start = 0;
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        return 1;
    }
    float t = (float)(duration - elapsed) / duration;
    int shift = (int)((transition_cards ? 86 : 34) * t * t * t);
    if (!shift && transition_local!=2 && transition_local!=3 && transition_local!=4 && transition_local!=10 && transition_local!=5 && transition_local!=6 && transition_local!=7 && transition_local!=8 && transition_local!=9 && transition_local!=11 && transition_local!=12 && transition_local!=CLOUD_ENTRANCE_TRANSITION) { SDL_RenderCopy(renderer, texture, NULL, NULL); return 1; }
    SDL_Rect zone = {transition_cards ? 94 : 0, transition_cards ? CAROUSEL_Y : transition_panel ? 115 : 84,
                     transition_cards ? 664 : WIDTH, transition_cards ? CAROUSEL_H : transition_panel ? 283 : HEIGHT - 84};
    if(transition_local==10)zone=(SDL_Rect){0,70,WIDTH,HEIGHT-70};
    else if(transition_local==1)zone=(SDL_Rect){167,162,673,266};
    else if(transition_local==2){Rect f=pane_rect(compact_drawer,proto_save_feature);zone=(SDL_Rect){f.x,f.y,f.w,f.h};}
    else if(transition_local==3)zone=(SDL_Rect){167,78,673,352};
    else if(transition_local==4)zone=(SDL_Rect){0,DOCK_TOP,WIDTH,HEIGHT-DOCK_TOP};
    else if(transition_local==5)zone=(SDL_Rect){169,140,670,293};
    else if(transition_local==7){Rect r=saved_display(saved_layout_frame);zone=(SDL_Rect){r.x,r.y,r.w,r.h};}
    else if(transition_local==8)zone=(SDL_Rect){168,139,671,257};
    else if(transition_local==9)zone=(SDL_Rect){167,162,673,239};
    else if(transition_local==11){Rect r=pane_rect(compact_drawer,(Rect){168,139,670,285});zone=(SDL_Rect){r.x,r.y,r.w,r.h};}
    if(compact_drawer && transition_local!=10 && (transition_local==1||transition_local==3||transition_local==5||transition_local==8||transition_local==9)){
        int end=zone.x+zone.w;zone.x=34;zone.w=end-34;
    }
    if(transition_local==3 || transition_local==4 || transition_local==CLOUD_ENTRANCE_TRANSITION){
        /* One disjoint pair, fixed at the geometry of both retained
           endpoints. The rail/grip and its selection are drawn only once. */
        WsSlideFrame f=ws_slide_frame(workspace_transition_zone,transition_direction,elapsed);
        SDL_RenderCopy(renderer,texture,NULL,NULL);
        if(f.old_dst.h>0){
            SDL_Rect src={f.old_src.x,f.old_src.y,f.old_src.w,f.old_src.h},dst={f.old_dst.x,f.old_dst.y,f.old_dst.w,f.old_dst.h};
            SDL_RenderCopy(renderer,previous_texture,&src,&dst);
        }
        if(f.new_dst.h>0){
            SDL_Rect src={f.new_src.x,f.new_src.y,f.new_src.w,f.new_src.h},dst={f.new_dst.x,f.new_dst.y,f.new_dst.w,f.new_dst.h};
            SDL_RenderCopy(renderer,texture,&src,&dst);
        }
        return 1+(f.old_dst.h>0)+(f.new_dst.h>0);
    }
    if(transition_local==10){
        /* Move only the disappearing/appearing classic rail and crossfade
           the reflowed scene at native text size. No stretched fonts. */
        SDL_RenderCopy(renderer,texture,NULL,NULL);
        SDL_BlendMode blend;Uint8 alpha;
        SDL_GetTextureBlendMode(previous_texture,&blend);SDL_GetTextureAlphaMod(previous_texture,&alpha);
        SDL_SetTextureBlendMode(previous_texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(previous_texture,(Uint8)(255*t*t*(3.f-2.f*t)));
        const int delta=(int)(120.f*(1.f-t)*(1.f-t));
        if(compact_drawer){
            const SDL_Rect rail={0,70,164,378},body={164,70,690,HEIGHT-70};
            SDL_Rect rd=rail;rd.x-=delta;SDL_Rect bd=body;bd.x-=delta;
            SDL_RenderCopy(renderer,previous_texture,&rail,&rd);
            SDL_RenderCopy(renderer,previous_texture,&body,&bd);
        }else{
            const SDL_Rect body={40,70,814,HEIGHT-70};
            SDL_Rect bd=body;bd.x+=delta;SDL_RenderCopy(renderer,previous_texture,&body,&bd);
        }
        SDL_SetTextureBlendMode(previous_texture,blend);SDL_SetTextureAlphaMod(previous_texture,alpha);
        return 3;
    }
    if(transition_local==6 || transition_local==2){
        /* Same exact contiguous native-size slices as workspace navigation,
           transposed across the image/carousel viewport. */
        WsSlideFrame f=gs_slide_frame(gallery_transition_zone,transition_direction,elapsed);
        SDL_RenderCopy(renderer,texture,NULL,NULL);
        if(f.old_dst.w>0){
            SDL_Rect src={f.old_src.x,f.old_src.y,f.old_src.w,f.old_src.h},dst={f.old_dst.x,f.old_dst.y,f.old_dst.w,f.old_dst.h};
            SDL_RenderCopy(renderer,previous_texture,&src,&dst);
        }
        if(f.new_dst.w>0){
            SDL_Rect src={f.new_src.x,f.new_src.y,f.new_src.w,f.new_src.h},dst={f.new_dst.x,f.new_dst.y,f.new_dst.w,f.new_dst.h};
            SDL_RenderCopy(renderer,texture,&src,&dst);
        }
        return 1+(f.old_dst.w>0)+(f.new_dst.w>0);
    }
    if(transition_local==12){
        /* Genuine decoded image replaces its placeholder; never blend a live
           video frame or redraw controls over moving endpoints. */
        SDL_RenderCopy(renderer,texture,NULL,NULL);
        SDL_BlendMode blend;Uint8 alpha;
        SDL_GetTextureBlendMode(previous_texture,&blend);SDL_GetTextureAlphaMod(previous_texture,&alpha);
        SDL_SetTextureBlendMode(previous_texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(previous_texture,(Uint8)gs_reveal_alpha(elapsed));
        SDL_Rect body={gallery_transition_zone.x,gallery_transition_zone.y,
            gallery_transition_zone.w,gallery_transition_zone.h};
        SDL_RenderCopy(renderer,previous_texture,&body,&body);
        SDL_SetTextureAlphaMod(previous_texture,alpha);SDL_SetTextureBlendMode(previous_texture,blend);
        return 2;
    }
    if(transition_local==9) {
        SDL_RenderCopy(renderer,texture,NULL,NULL);
        int travel=(int)(44*t*t*t);
        SDL_Rect dest=zone;dest.y+=transition_direction*travel;
        SDL_RenderSetClipRect(renderer,&zone);
        SDL_RenderCopy(renderer,texture,&zone,&dest);
        SDL_BlendMode blend=SDL_BLENDMODE_NONE;Uint8 alpha=255;
        SDL_GetTextureBlendMode(previous_texture,&blend);
        SDL_GetTextureAlphaMod(previous_texture,&alpha);
        SDL_SetTextureBlendMode(previous_texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(previous_texture,(Uint8)(255.f*t*t));
        dest=zone;dest.y-=transition_direction*(44-travel);
        SDL_RenderCopy(renderer,previous_texture,&zone,&dest);
        SDL_SetTextureAlphaMod(previous_texture,alpha);SDL_SetTextureBlendMode(previous_texture,blend);
        SDL_RenderSetClipRect(renderer,NULL);
        return 3;
    }
    if(transition_local==2 || transition_local==4 || transition_local==5 ||
       transition_local==7 || transition_local==8 || transition_local==10 || transition_local==11) {
        /* Keep the panels and text at native size throughout these transitions. */
        SDL_RenderCopy(renderer,texture,NULL,NULL);
        SDL_BlendMode blend=SDL_BLENDMODE_NONE;
        Uint8 alpha=255;
        SDL_GetTextureBlendMode(previous_texture,&blend);
        SDL_GetTextureAlphaMod(previous_texture,&alpha);
        SDL_SetTextureBlendMode(previous_texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(previous_texture,(Uint8)(255.f*t*t*(3.f-2.f*t)));
        SDL_RenderCopy(renderer,previous_texture,&zone,&zone);
        SDL_SetTextureAlphaMod(previous_texture,alpha);
        SDL_SetTextureBlendMode(previous_texture,blend);
        return 2;
    }
    if(shift>=zone.w)shift=zone.w-1;
    SDL_Rect edges[] = {{0, 0, WIDTH, zone.y},
                        {0, zone.y + zone.h, WIDTH, HEIGHT - zone.y - zone.h},
                        {0, zone.y, zone.x, zone.h},
                        {zone.x + zone.w, zone.y, WIDTH - zone.x - zone.w, zone.h}};
    unsigned draws = 2;
    for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
        if (!edges[i].w || !edges[i].h) continue;
        SDL_RenderCopy(renderer, texture, &edges[i], &edges[i]);
        ++draws;
    }
    SDL_Rect current = zone, current_dst = zone, old = zone, old_dst = zone;
    current.w = current_dst.w = zone.w - shift;
    old.w = old_dst.w = shift;
    if (transition_direction > 0) {
        current_dst.x += shift;
        old.x += zone.w - shift;
    } else {
        current.x += shift;
        old_dst.x += zone.w - shift;
    }
    if(transition_local){current=zone;}
    SDL_RenderCopy(renderer, texture, &current, &current_dst);
    SDL_RenderCopy(renderer, previous_texture, &old, &old_dst);
    return draws;
}

static void swap_scene_buffers(void)
{
    SDL_Texture *swap = texture;
    texture = previous_texture;
    previous_texture = swap;
    if (pad_previous) {
        swap = pad_texture;
        pad_texture = pad_previous;
        pad_previous = swap;
    }
}

/* One optional CPU copy for retargets. Normally use the existing native
 * texture pair. A quick opposite/third selection freezes the last visible
 * body before swapping and painting the latest target. */
static bool workspace_transition_source(WsRect zone,bool interrupted)
{
    if(!workspace_previous)workspace_previous=malloc(sizeof(canvas));
    if(!workspace_previous){workspace_snapshot_valid=false;workspace_transition_zone=zone;return !interrupted;}
    if(interrupted && workspace_snapshot_valid && ws_same_zone(zone,workspace_transition_zone)){
        ws_freeze_slide(workspace_previous,canvas,WIDTH,zone,transition_direction,workspace_presented_elapsed);
        SDL_Rect body={zone.x,zone.y,zone.w,zone.h};
        bool ok=upload_scene_part(&body,workspace_previous+(size_t)zone.y*WIDTH+zone.x);
        for(unsigned i=0;i<2;++i)if(shelf_scene[i].tv==texture)shelf_scene[i].valid=false;
        if(!ok){workspace_snapshot_valid=false;return false;}
    }else memcpy(workspace_previous,canvas,sizeof(canvas));
    workspace_transition_zone=zone;workspace_snapshot_valid=true;
    return true;
}

/* A rapid opposite or third selection starts at the last scan-out,
 * never the old logical destination. Share the optional scratch allocation
 * with the mutually exclusive workspace transition. */
static bool gallery_transition_source(WsRect zone,bool interrupted)
{
    if(!workspace_previous)workspace_previous=malloc(sizeof(canvas));
    if(!workspace_previous){gallery_snapshot_valid=false;return false;}
    if(interrupted){
        if(!gallery_snapshot_valid||!ws_same_zone(zone,gallery_transition_zone))return false;
        if(transition_local==12)ws_freeze_dissolve(workspace_previous,canvas,WIDTH,zone,gs_reveal_alpha(gallery_presented_elapsed));
        else gs_freeze_slide(workspace_previous,canvas,WIDTH,zone,transition_direction,gallery_presented_elapsed);
        SDL_Rect body={zone.x,zone.y,zone.w,zone.h};
        bool ok=upload_scene_part(&body,workspace_previous+(size_t)zone.y*WIDTH+zone.x);
        for(unsigned i=0;i<2;++i)if(shelf_scene[i].tv==texture)shelf_scene[i].valid=false;
        if(!ok){gallery_snapshot_valid=false;return false;}
    }else memcpy(workspace_previous,canvas,sizeof(canvas));
    workspace_snapshot_valid=false;
    gallery_transition_zone=zone;gallery_snapshot_valid=true;
    return true;
}

/* Draw a compact rounded fill as one batch on hardware. Reuse the same
 * physical GamePad bezel artwork when dual-output replaces TV with DRC. */
static void capture_fill_gpu(void *ctx,Rect r,int radius,uint32_t color)
{
    SDL_Renderer *out=(SDL_Renderer *)ctx;
    if(r.w<=0 || r.h<=0)return;
    if(radius>r.w/2)radius=r.w/2;
    if(radius>r.h/2)radius=r.h/2;
    if(radius>15)radius=15;
    if(radius<=0){lan_render_fill(out,r,color);return;}
    SDL_Rect rows[31];int n=0;
    if(r.h>radius*2)rows[n++]=(SDL_Rect){r.x,r.y+radius,r.w,r.h-radius*2};
    for(int y=0;y<radius;++y) {
        int inset=radius;
        const int dy=radius-1-y;
        while(inset && (radius-inset+1)*(radius-inset+1)+dy*dy<=radius*radius)--inset;
        rows[n++]=(SDL_Rect){r.x+inset,r.y+y,r.w-2*inset,1};
        rows[n++]=(SDL_Rect){r.x+inset,r.y+r.h-1-y,r.w-2*inset,1};
    }
    SDL_SetRenderDrawColor(out,color>>24,color>>16,color>>8,color);
    SDL_RenderFillRects(out,rows,n);
}
static void capture_drc_gpu_badge(SDL_Renderer *out,Rect pane)
{
    /* Dual-output gets its own GamePad icon; never retain the mirrored TV
     * badge on the physical GamePad. It disappears with all other chrome. */
    const int x=pane.x+pane.w-35,y=pane.y+1;
    const uint32_t fill=icon_mix(cream,accent,36);
    capture_fill_gpu(out,(Rect){x-5,y,35,20},6,fill);
    capture_fill_gpu(out,(Rect){x,y+3,26,14},5,accent);
    capture_fill_gpu(out,(Rect){x+6,y+5,14,10},1,fill);
    capture_fill_gpu(out,(Rect){x+2,y+8,3,3},1,fill);
    capture_fill_gpu(out,(Rect){x+21,y+8,3,3},1,fill);
}
static bool capture_gpu_pixels(SDL_Renderer *out,unsigned slot,const uint32_t *pixels,
                               unsigned w,unsigned h,bool drc,Rect picture)
{
    if(slot>=PHOTO_SURFACE_COUNT || !pixels || !w || !h || picture.w<=0 || picture.h<=0)return false;
    static unsigned old_w[PHOTO_SURFACE_COUNT],old_h[PHOTO_SURFACE_COUNT],old_revision[PHOTO_SURFACE_COUNT];
    static bool old_drc[PHOTO_SURFACE_COUNT];
    const unsigned revision=media_revision();
    if(!photo_output_texture[slot] || old_w[slot]!=w || old_h[slot]!=h){
        if(photo_output_texture[slot])SDL_DestroyTexture(photo_output_texture[slot]);
        photo_output_texture[slot]=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,
            SDL_TEXTUREACCESS_STREAMING,(int)w,(int)h);
        if(!photo_output_texture[slot])return false;
        old_w[slot]=w;old_h[slot]=h;old_revision[slot]=revision-1;
        SDL_SetTextureScaleMode(photo_output_texture[slot],SDL_ScaleModeLinear);
    }
    if(revision!=old_revision[slot] || old_drc[slot]!=drc) {
        if(SDL_UpdateTexture(photo_output_texture[slot],NULL,pixels,(int)(w*sizeof(*pixels)))<0)return false;
        old_revision[slot]=revision;old_drc[slot]=drc;
    }
    SDL_Rect dest={picture.x,picture.y,picture.w,picture.h};
    return SDL_RenderCopy(out,photo_output_texture[slot],NULL,&dest)==0;
}
/* Compose still photos at native output resolution. In dual mode each
 * SDL renderer owns the capture from its corresponding Wii U screen.
 * Together mode sends both original textures to the high-resolution TV
 * rather than magnifying a software-canvas preview. */
static unsigned draw_photo_output(SDL_Renderer *out,const UiView *view,OSTime now)
{
    int output_w=0,output_h=0;
    if(!view || view->resting || !view->gallery || !view->media_detail || view->media_info ||
       view->offer_open || view->delete_dialog || view->settings_open || view->queue_open ||
       view->transfer.page!=TRANSFER_NONE || transition_start || gpu_notch_started || gallery_video())return 0;
    const bool paired=gallery_pair_ready(),shot=gallery_is_capture();
    const unsigned mode=gallery_capture_mode(view);
    const bool separate=paired && mode==GALLERY_DUAL;
    const unsigned slot=out==pad_renderer;
    if(!separate && (slot || (!shot && view->gallery_full && now<view->gallery_controls_until) ||
       SDL_GetRendererOutputSize(out,&output_w,&output_h)<0 || output_h<=HEIGHT))return 0;
    Rect area=gallery_photo_area(view,paired);
    if(shot) {
        const bool full=view->gallery_full,icons=!full || gallery_capture_chrome(view);
        unsigned tw=0,th=0,dw=0,dh=0;
        const uint32_t *tv=media_preview(&tw,&th);
        const uint32_t *drc=paired?media_drc_preview(&dw,&dh):NULL;
        if(paired && mode==GALLERY_TOGETHER) {
            Rect panes[2];capture_pair_layout(area,tw,th,dw,dh,true,panes);
            Rect tf=capture_fit(gallery_capture_content(panes[0],tw,th,icons,false),tw,th);
            Rect df=capture_fit(gallery_capture_content(panes[1],dw,dh,icons,true),dw,dh);
            unsigned draws=capture_gpu_pixels(out,0,tv,tw,th,false,tf)?1:0;
            draws+=capture_gpu_pixels(out,2,drc,dw,dh,true,df)?1:0;
            return draws;
        }
        const bool use_drc=paired && (mode==GALLERY_DRC || (separate && slot));
        const uint32_t *pixels=use_drc?drc:tv;
        const unsigned w=use_drc?dw:tw,h=use_drc?dh:th;
        Rect frame=capture_fit(gallery_capture_content(area,w,h,icons,use_drc||gallery_single_drc()),w,h);
        if(separate && slot) {
            /* Preserve the header, film and actions while replacing only the
             * TV capture well, not the actual GamePad controls/navigation. */
            capture_fill_gpu(out,area,0,full?0x151312FF:background);
            if(icons)capture_drc_gpu_badge(out,area);
        }
        return (separate && slot?1:0)+(capture_gpu_pixels(out,slot,pixels,w,h,use_drc,frame)?1:0);
    }
    unsigned w=0,h=0;
    const uint32_t *pixels=media_preview(&w,&h);
    if(!view->gallery_full)area=(Rect){area.x+5,area.y+5,area.w-10,area.h-10};
    return capture_gpu_pixels(out,slot,pixels,w,h,false,gallery_fit(area,w,h))?1:0;
}

enum { DOCK_EXIT_MS=310 };
/* First squeeze, then a short bubble pop; the same kernels feed TV and DRC.
   No simulation, file, peer or queue state is delayed for a transition. */
static float dock_ease(float v){if(v<=0)return 0;if(v>=1)return 1;return v*v*(3.f-2.f*v);}
static Rect dock_depart_box(Rect src,unsigned ms){
    float step=dock_ease((float)ms/235.f);
    float w=1.f-.955f*step,h=1.f-.88f*dock_ease((float)ms/250.f);
    int width=(int)(src.w*w+.5f),height=(int)(src.h*h+.5f);
    return (Rect){src.x+(src.w-width)/2,src.y+(src.h-height)/2,width,height};
}
static Rect dock_gather_box(Rect old,Rect to,unsigned ms,bool map){
    float ease=dock_ease(((float)ms-35.f)/255.f);
    if(map && old.x!=to.x){old.x=to.x+(old.x>to.x?12:-12);old.y=to.y+8;}
    return (Rect){old.x+(int)((to.x-old.x)*ease),old.y+(int)((to.y-old.y)*ease),
                  old.w+(int)((to.w-old.w)*ease),old.h+(int)((to.h-old.h)*ease)};
}
static bool dock_equal_rect(Rect a,Rect b){return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
static unsigned dock_exit_scope(const UiView *v){
    if(!v || v->alerts_modal || v->offer_open || v->resting)return 0;
    if(v->queue_open)return v->dock_tab==DOCK_LINKS?EXIT_LINKS:v->dock_tab==DOCK_TRANSFERS?EXIT_UPLOADS:v->dock_tab==DOCK_DOWNLOADS?EXIT_DOWNLOADS:0;
    return v->connections_open&&!v->settings_open&&!v->lan_ip_open&&!v->target?EXIT_MAP:0;
}
static size_t dock_scope_total(const UiView *v,unsigned scope){
    if(scope==EXIT_MAP)return v->connection_count+v->count;
    return scope==EXIT_LINKS?v->connection_count:dock_count_for(v,scope==EXIT_UPLOADS?DOCK_TRANSFERS:DOCK_DOWNLOADS);
}
static bool dock_contains_key(const UiView *v,unsigned scope,uint64_t key){
    size_t n=dock_scope_total(v,scope);
    if(scope==EXIT_LINKS||scope==EXIT_MAP){
        for(size_t i=0;i<n;++i){
            const LanServer *p=i<v->connection_count?&v->connections[i].device:&v->devices[i-v->connection_count];
            if(device_motion_key(p)==key)return true;
        }
    }else for(size_t i=0;i<n;++i){NotchTransfer t;if(notch_transfer_at(v,scope==EXIT_UPLOADS?DOCK_TRANSFERS:DOCK_DOWNLOADS,i,&t)&&t.key==key)return true;}
    return false;
}
static bool dock_prepare_exit(const UiView *v,unsigned old_scope,const DockTransferPixels *old,const DockTransferPixels *fresh){
    bool matching=dock_exit_scope(v)==old_scope;
    exit_map_animation=old_scope==EXIT_MAP;
    exit_clip_bottom=matching&&!exit_map_animation?(v->dock_details?dock_detail_footer(v).y:dock_summary_footer(dock_summary_height(v)).y)-4:0;
    exit_ghosts.count=exit_survivors_to.count=exit_survivors_from.count=0;
    if(!dock_missing_area(old,fresh,&gpu_dock_exit_source))return false;
    for(unsigned i=0;i<old->count;++i){
        if(!dock_contains_key(v,old_scope,old->row[i].key)){exit_ghosts.row[exit_ghosts.count++]=old->row[i];continue;}
        if(matching)for(unsigned j=0;j<fresh->count;++j)if(fresh->row[j].key==old->row[i].key &&
             !dock_equal_rect(old->row[i].visible,fresh->row[j].visible)){
            exit_survivors_to.row[exit_survivors_to.count++]=fresh->row[j];
            exit_survivors_from.row[exit_survivors_from.count++]=old->row[i];break;
        }
    }
    return exit_ghosts.count!=0;
}
/* Fine bright rim + soft flecks at the center of the collapsed row, not an
   opaque full-screen effect. No textures are allocated or recolored per frame. */
static unsigned dock_pop(SDL_Renderer *out,Rect origin,unsigned ms){
    if(ms<128||ms>=DOCK_EXIT_MS)return 0;
    float t=(ms-128.f)/(DOCK_EXIT_MS-128),expansion=dock_ease(t);
    float radius=3+18*expansion;int cx=origin.x+origin.w/2,cy=origin.y+origin.h/2;
    const float unit[8][2]={{1,0},{.707f,.707f},{0,1},{-.707f,.707f},{-1,0},{-.707f,-.707f},{0,-1},{.707f,-.707f}};
    SDL_FPoint arc[9];SDL_Rect dots[5];unsigned n=0;
    for(int i=0;i<8;++i){arc[i]=(SDL_FPoint){cx+unit[i][0]*radius,cy+unit[i][1]*radius};
        if(i%2==0||i==3){float d=radius+2+9*t;int side=ms<228?3:2;dots[n++]=(SDL_Rect){cx+(int)(unit[i][0]*d),cy+(int)(unit[i][1]*d),side,side};}}
    arc[8]=arc[0];int ir=(int)radius;
    LanSearchWave ring={{cx-ir,cy-ir,2*ir,2*ir},(unsigned)(178*(1.f-t)),ir,(unsigned)((radius-ir)*256)};
    SDL_SetRenderDrawColor(out,accent>>24,accent>>16,accent>>8,(uint8_t)ring.opacity);
    if(!lan_gpu_ring(out,&ring,accent,1.1f))SDL_RenderDrawLinesF(out,arc,9);
    SDL_RenderFillRects(out,dots,n);return 2;
}
static unsigned dock_exit_layer(SDL_Renderer *out,SDL_Texture *front,SDL_Texture *back,OSTime now){
    if(!gpu_dock_exit_started||!back||!front)return 0;
    unsigned ms=(unsigned)OSTicksToMilliseconds(now-gpu_dock_exit_started);
    if(ms>=DOCK_EXIT_MS)return 0;
    SDL_BlendMode mix,renderer_mix;Uint8 alpha=255;
    SDL_GetTextureBlendMode(back,&mix);SDL_GetTextureAlphaMod(back,&alpha);
    SDL_GetRenderDrawBlendMode(out,&renderer_mix);SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_BLEND);
    SDL_SetTextureBlendMode(back,SDL_BLENDMODE_BLEND);
    SDL_Rect previous_clip;bool clipped=SDL_RenderIsClipEnabled(out);SDL_RenderGetClipRect(out,&previous_clip);
    /* Let the old last row leave before the footer consumes its slot. The
       footer follows the physical panel edge during a height transition. */
    int footer_travel=0;
    if(exit_clip_bottom && gpu_notch_started && gpu_notch_from>gpu_notch_goal){
        unsigned shrink_ms=(unsigned)OSTicksToMilliseconds(now-gpu_notch_started);
        if(shrink_ms<NOTCH_MOTION_MS)footer_travel=notch_height_at(gpu_notch_from,gpu_notch_goal,shrink_ms)-gpu_notch_goal;
    }
    unsigned calls=0;
    if(footer_travel>0){
        SDL_Rect rail={37,exit_clip_bottom,780,38};
        SDL_SetRenderDrawColor(out,cream>>24,cream>>16,cream>>8,255);
        SDL_RenderFillRect(out,&rail);++calls;
    }
    if(exit_clip_bottom){SDL_Rect cap={30,103,792,exit_clip_bottom-103+footer_travel};if(clipped)SDL_IntersectRect(&cap,&previous_clip,&cap);SDL_RenderSetClipRect(out,&cap);}
    for(unsigned i=0;i<exit_survivors_to.count;++i){
        Rect p=exit_survivors_to.row[i].visible;SDL_Rect a={p.x,p.y,p.w,p.h};
        uint32_t bg=cream;SDL_SetRenderDrawColor(out,bg>>24,bg>>16,bg>>8,255);
        SDL_RenderFillRect(out,&a);++calls;
    }
    for(unsigned i=0;i<exit_survivors_to.count;++i){
        Rect p=exit_survivors_to.row[i].visible,d=dock_gather_box(exit_survivors_from.row[i].visible,p,ms,exit_map_animation);
        SDL_Rect src={p.x,p.y,p.w,p.h},dst={d.x,d.y,d.w,d.h};SDL_RenderCopy(out,front,&src,&dst);++calls;
    }
    SDL_SetTextureAlphaMod(back,(Uint8)(255*(1.f-dock_ease(((float)ms-65)/185.f))));
    for(unsigned i=0;i<exit_ghosts.count;++i){
        Rect p=exit_ghosts.row[i].visible,d=dock_depart_box(p,ms),burst=p;
        if(exit_clip_bottom){
            int floor=exit_clip_bottom+footer_travel-2,over=d.y+d.h-floor;
            if(over>0)d.y-=over;
            int center=burst.y+burst.h/2;
            if(center>floor-12)burst.y-=center-(floor-12);
        }
        if(ms<250){SDL_Rect src={p.x,p.y,p.w,p.h},dst={d.x,d.y,d.w,d.h};SDL_RenderCopy(out,back,&src,&dst);++calls;}
        calls+=dock_pop(out,burst,ms);
    }
    if(exit_clip_bottom)SDL_RenderSetClipRect(out,clipped?&previous_clip:NULL);
    if(footer_travel>0){
        SDL_Rect from={37,exit_clip_bottom,780,38},to=from;to.y+=footer_travel;
        SDL_RenderCopy(out,front,&from,&to);++calls;
    }
    SDL_SetTextureAlphaMod(back,alpha);SDL_SetTextureBlendMode(back,mix);SDL_SetRenderDrawBlendMode(out,renderer_mix);
    return calls;
}
static unsigned composite_dock_tab(SDL_Renderer *output,SDL_Texture *front,SDL_Texture *back,OSTime now){
    SDL_RenderCopy(output,front,NULL,NULL);
    if(!back||!gpu_dock_tab_started)return 1;
    const unsigned ms=(unsigned)OSTicksToMilliseconds(now-gpu_dock_tab_started);
    const SDL_Rect region={36,101,782,gpu_notch_goal+DOCK_TOP-147}; /* leave footer anchored */
    if(ms>=180||region.h<=0)return 1;
    const int t=180-(int)ms;
    const int remain=(int)((int64_t)region.w*t*t*t/(180*180*180));
    if(!remain)return 1;
    const int fresh=region.w-remain;
    SDL_Rect old_source=region,old_dest=region,new_source=region,new_dest=region;
    old_source.w=old_dest.w=remain;new_source.w=new_dest.w=fresh;
    if(gpu_dock_tab_direction>0){old_source.x+=fresh;new_dest.x+=remain;}
    else {old_dest.x+=fresh;new_source.x+=remain;}
    SDL_RenderCopy(output,back,&old_source,&old_dest);
    if(fresh)SDL_RenderCopy(output,front,&new_source,&new_dest);
    return fresh?3:2;
}
static unsigned notch_short_gpu(SDL_Renderer *out,SDL_Texture *under,int extent){
    if(extent<=0||extent>=48||!under)return 0;
    const int height=DOCK_TOP+extent;const bool retro=solid_style==MATERIAL_ENAMEL;
    const uint32_t shell=notch_face_tone(retro),rim=notch_rim_tone(retro);
    SDL_Rect area={20,DOCK_TOP,WIDTH-40,extent};
    SDL_RenderCopy(out,under,&area,&area);
    /* Up to 47 rows. Batch the opaque rim/face; only AA edge pixels
       require coverage blends. No extra texture uploads during animation. */
    SDL_Rect rims[96],faces[48];unsigned nr=0,nf=0,calls=1;
    enum { EDGE_QUADS=48*24*2 };
    static SDL_Vertex edge_verts[EDGE_QUADS*4];
    static int edge_indices[EDGE_QUADS*6];
    unsigned quads=0;
    SDL_BlendMode prev;SDL_GetRenderDrawBlendMode(out,&prev);SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_BLEND);
    for(int y=DOCK_TOP;y<height;y++){
        NotchRow row=notch_scanline(y,height,retro);
        if(retro&&row.hi==WIDTH/2){rims[nr++]=(SDL_Rect){row.lo,y,WIDTH-2*row.lo,1};continue;}
        for(int x=row.lo;x<row.hi;x++){
            NotchCoverage c=row.edge[x-row.lo];if(!c.outer)continue;
            uint32_t tone=icon_mix(rim,shell,(c.inner*255u)/c.outer);
            const SDL_Color col={(Uint8)(tone>>24),(Uint8)(tone>>16),(Uint8)(tone>>8),(Uint8)(c.outer*255u/16)};
            for(int side=0;side<2&&quads<EDGE_QUADS;side++){
                float l=(float)(side?WIDTH-1-x:x),t=(float)y;
                unsigned k=quads*4,j=quads*6;
                edge_verts[k]=(SDL_Vertex){{l,t},col,{0,0}};
                edge_verts[k+1]=(SDL_Vertex){{l+1,t},col,{0,0}};
                edge_verts[k+2]=(SDL_Vertex){{l,t+1},col,{0,0}};
                edge_verts[k+3]=(SDL_Vertex){{l+1,t+1},col,{0,0}};
                edge_indices[j]=k;edge_indices[j+1]=k+1;edge_indices[j+2]=k+2;
                edge_indices[j+3]=k+2;edge_indices[j+4]=k+1;edge_indices[j+5]=k+3;++quads;
            }
        }
        SDL_Rect middle={row.hi,y,WIDTH-2*row.hi,1};
        if(y>=height-(retro?3:1))rims[nr++]=middle;else faces[nf++]=middle;
    }
    if(nr){SDL_SetRenderDrawColor(out,rim>>24,rim>>16,rim>>8,255);SDL_RenderFillRects(out,rims,nr);++calls;}
    if(nf){SDL_SetRenderDrawColor(out,shell>>24,shell>>16,shell>>8,255);SDL_RenderFillRects(out,faces,nf);++calls;}
    if(quads){
        if(SDL_RenderGeometry(out,NULL,edge_verts,quads*4,edge_indices,quads*6)!=0)
            for(unsigned i=0;i<quads;i++){SDL_Vertex v=edge_verts[i*4];
                SDL_SetRenderDrawColor(out,v.color.r,v.color.g,v.color.b,v.color.a);
                SDL_RenderDrawPoint(out,(int)v.position.x,(int)v.position.y);}
        ++calls;
    }
    SDL_SetRenderDrawBlendMode(out,prev);return calls;
}
static unsigned composite_notch(SDL_Renderer *output,SDL_Texture *front,SDL_Texture *back,OSTime now)
{
    if(!gpu_notch_started || !back){
        SDL_RenderCopy(output,front,NULL,NULL);return 1;
    }
    unsigned ms=(unsigned)OSTicksToMilliseconds(now-gpu_notch_started);
    if(ms>=NOTCH_MOTION_MS){SDL_RenderCopy(output,front,NULL,NULL);return 1;}
    int h=notch_height_at(gpu_notch_from,gpu_notch_goal,ms);
    const bool opening=gpu_notch_goal>gpu_notch_from;
    /* On contraction conceal the destination footer until the moving footer
       reaches it. Otherwise two detail handles appear at once. */
    int floor=opening?h:gpu_notch_goal>=48?gpu_notch_goal-48:gpu_notch_goal;
    SDL_Rect patch={NOTCH_REGION_X,DOCK_TOP+floor,NOTCH_REGION_W,
                    opening?gpu_notch_goal-h:h-floor};
    SDL_RenderCopy(output,front,NULL,NULL);
    SDL_BlendMode backdrop_blend;Uint8 backdrop_alpha;
    SDL_GetTextureBlendMode(back,&backdrop_blend);SDL_GetTextureAlphaMod(back,&backdrop_alpha);
    SDL_SetTextureBlendMode(back,SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaMod(back,(Uint8)((NOTCH_MOTION_MS-ms)*255/NOTCH_MOTION_MS));
    const SDL_Rect header={0,0,WIDTH,DOCK_TOP};
    SDL_RenderCopy(output,back,&header,&header);
    const int bottom=DOCK_TOP+(gpu_notch_goal>gpu_notch_from?gpu_notch_goal:gpu_notch_from);
    const int gutter=compact_drawer&&opening?DRAWER_GRIP_W:0;
    const SDL_Rect background_tail={gutter,bottom,WIDTH-gutter,HEIGHT-bottom};
    if(background_tail.h>0)SDL_RenderCopy(output,back,&background_tail,&background_tail);
    SDL_SetTextureAlphaMod(back,backdrop_alpha);
    SDL_SetTextureBlendMode(back,backdrop_blend);
    if(patch.h>0){
        if(opening)SDL_RenderCopy(output,back,&patch,&patch);
        else{
            SDL_BlendMode blend;Uint8 alpha;
            SDL_GetTextureBlendMode(back,&blend);SDL_GetTextureAlphaMod(back,&alpha);
            SDL_SetTextureBlendMode(back,gpu_dock_exit_started?SDL_BLENDMODE_BLEND:SDL_BLENDMODE_NONE);
            SDL_SetTextureAlphaMod(back,gpu_dock_exit_started?(Uint8)((NOTCH_MOTION_MS-ms)*255/NOTCH_MOTION_MS):255);
            /* During a row exit the GPU already paints the old cards as shrinking
               bubbles. Stretch the clean inset here instead of drawing them twice. */
            if(gpu_dock_exit_started){
                SDL_Rect empty={NOTCH_REGION_X+8,patch.y,2,patch.h};
                SDL_RenderCopy(output,back,&empty,&patch);
            }else SDL_RenderCopy(output,back,&patch,&patch);
            SDL_SetTextureAlphaMod(back,alpha);SDL_SetTextureBlendMode(back,blend);
        }
    }
    /* A drawer has a moving bottom edge, not merely a disappearing slab.
       Carry its entire footer/corners with the expanding/contracting panel.
       When transfers finish, the dedicated row-exit compositor owns it. */
    unsigned footer=0;
    const int extent=opening?gpu_notch_goal:gpu_notch_back_extent;
    if(!gpu_dock_exit_started && extent>=48 && h>=48 && h!=extent){
        SDL_Rect source={NOTCH_REGION_X,DOCK_TOP+extent-48,NOTCH_REGION_W,48};
        SDL_Rect dest=source;dest.y=DOCK_TOP+h-48;
        SDL_RenderCopy(output,opening?front:back,&source,&dest);
        footer=1;
    }
    if(h>0&&h<48&&(!gpu_notch_goal||!gpu_notch_from))
        footer+=notch_short_gpu(output,opening?back:front,h);
    return (patch.h>0?3:2)+(background_tail.h>0)+footer;
}

/* The Wii U SDL 16-bit component mapping does not reliably deliver RGB.
 * Use the proven scene format RGBA8888, with no UI-side conversion. */
static SDL_Texture *clip_texture(SDL_Renderer *out,unsigned width,unsigned height)
{
    SDL_Texture *tex=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,
        SDL_TEXTUREACCESS_STREAMING,(int)width,(int)height);
    if(tex) {
        SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(tex,SDL_ScaleModeLinear);
    }
    return tex;
}
static void clip_texture_reset(ClipGpuSurface *surface)
{
    for(unsigned i=0;i<2;++i)if(surface->texture[i])SDL_DestroyTexture(surface->texture[i]);
    surface->texture[0]=surface->texture[1]=NULL;surface->front=0;surface->revision=0;
    surface->width=surface->height=0;
}
/* Close LAN is not a live control during departure. The visual is solely
   the old clean button raster, shrinking/fading with the drawer edge. */
static unsigned draw_lan_close_exit(SDL_Renderer *out,SDL_Texture *back,OSTime now){
    if(!out||!back||!gpu_lan_close_exit_started)return 0;
    unsigned ms=(unsigned)OSTicksToMilliseconds(now-gpu_lan_close_exit_started);
    if(ms>=NOTCH_MOTION_MS)return 0;
    Rect old=dock_link_button(DOCK_SESSION_CLOSE),anchor=old;
    const bool contracting=gpu_notch_started&&gpu_notch_goal<gpu_notch_from;
    int height=contracting?notch_height_at(gpu_notch_from,gpu_notch_goal,
        (unsigned)OSTicksToMilliseconds(now-gpu_notch_started)):gpu_notch_goal;
    if(contracting){
        if(height<48)return 0;
        anchor.y+=height-gpu_notch_back_extent;
        if(anchor.y<DOCK_TOP)return 0;
        if(!gpu_dock_exit_started){
            /* The compositor carries the entire old footer. Replace its old
               close pixels before painting the one animated copy. */
            const uint32_t shell=solid_style==MATERIAL_ENAMEL?icon_mix(background,0x000000FF,dark_mode?76:8):cream;
            SDL_SetRenderDrawColor(out,shell>>24,shell>>16,shell>>8,255);
            SDL_Rect clear={anchor.x,anchor.y,anchor.w,anchor.h};
            SDL_RenderFillRect(out,&clear);
            int static_h=DOCK_TOP+height-old.y;
            if(static_h>0 && anchor.y!=old.y){
                if(static_h>old.h)static_h=old.h;
                SDL_Rect old_clear={old.x,old.y,old.w,static_h};SDL_RenderFillRect(out,&old_clear);
            }
        }
    }
    const float t=(float)ms/NOTCH_MOTION_MS,eased=t*t*(3.f-2.f*t);
    const float scale=1.f-.82f*eased;
    int w=(int)(old.w*scale+.5f),h=(int)(old.h*scale+.5f);
    if(w<1||h<1)return 0;
    SDL_Rect src={old.x,old.y,old.w,old.h},
        dst={anchor.x+(anchor.w-w)/2,anchor.y+(anchor.h-h)/2,w,h};
    SDL_BlendMode mix;Uint8 alpha;SDL_GetTextureBlendMode(back,&mix);SDL_GetTextureAlphaMod(back,&alpha);
    SDL_SetTextureBlendMode(back,SDL_BLENDMODE_BLEND);SDL_SetTextureAlphaMod(back,(Uint8)(255.f*(1.f-eased)));
    SDL_RenderCopy(out,back,&src,&dst);
    SDL_SetTextureAlphaMod(back,alpha);SDL_SetTextureBlendMode(back,mix);
    return 1;
}
static bool clip_update(SDL_Renderer *out,ClipGpuSurface *surface,unsigned w,unsigned h,unsigned revision)
{
    unsigned pw=0,ph=0,pitch=0;
    const void *pixels=video_frame_upload(&pw,&ph,&pitch);
    if(!pixels || pw!=w || ph!=h || pitch!=clip_upload_width(w) ||
       pitch>VIDEO_FRAME_MAX_W || !h || h>VIDEO_FRAME_MAX_H)return false;
    /* Full aligned texture upload: the Wii U SDL backend chooses its single
     * DMA copy when texture pitch and source pitch match. Old fixed 640
     * texture + narrower rectangles forced a CPU row-copy loop every frame. */
    if(surface->width!=pitch || surface->height!=h) {
        clip_texture_reset(surface);
        surface->width=pitch;surface->height=h;
    }
    const unsigned next=surface->front^1u;
    if(!surface->texture[next]) {
        surface->texture[next]=clip_texture(out,pitch,h);
        if(!surface->texture[next])return false;
    }
    const OSTime upload_begin=OSGetSystemTime();
    const int uploaded=SDL_UpdateTexture(surface->texture[next],NULL,pixels,(int)(pitch*4u));
    video_note_upload((unsigned)OSTicksToMicroseconds(OSGetSystemTime()-upload_begin));
    if(uploaded<0)return false;
    surface->front=next;surface->revision=revision;
    return true;
}
static unsigned draw_gpu_clip(SDL_Renderer *out)
{
    unsigned w=0,h=0;
    if(!gpu_clip_picture.w || gpu_clip_failed || !video_frame_dimensions(&w,&h) ||
       w>VIDEO_FRAME_MAX_W || h>VIDEO_FRAME_MAX_H)return 0;
    const unsigned slot=out==pad_renderer,revision=video_frame_revision();
    ClipGpuSurface *surface=&clip_surface[slot];
    if(!surface->texture[surface->front] || surface->revision!=revision) {
        if(!clip_update(out,surface,w,h,revision)) {
            clip_texture_reset(surface);
            if(!clip_update(out,surface,w,h,revision)) {
                gpu_clip_failed=gpu_clip_repaint=true;return 0;
            }
        }
    }
    const Rect picture=gallery_fit(gpu_clip_picture,w,h);
    const SDL_Rect src={0,0,(int)w,(int)h},dst={picture.x,picture.y,picture.w,picture.h};
    return SDL_RenderCopy(out,surface->texture[surface->front],&src,&dst)==0?1u:0u;
}

static unsigned draw_gpu_clip_progress(SDL_Renderer *out,const UiView *view,OSTime now)
{
    if(!clip_view_playing(view) || !clip_controls_visible(view,now) ||
       media_resume_busy() || media_resume_pending())return 0;
    const Rect track=gallery_video_progress_track(gallery_video_layout(view->gallery_full));
    const int pos=video_position(),duration=video_duration();
    if(duration<=0 || track.w<=0 || pos<0)return 0;
    const int at=pos>=duration?track.w:(int)((int64_t)pos*track.w/duration);
    SDL_SetRenderDrawColor(out,(Uint8)(accent>>24),(Uint8)(accent>>16),(Uint8)(accent>>8),255);
    const SDL_Rect line={track.x,track.y,at,track.h};
    if(at)SDL_RenderFillRect(out,&line);
    const SDL_Rect knob={track.x+at-3,track.y-2,6,8};
    SDL_RenderFillRect(out,&knob);
    return 1u+(at!=0);
}
static bool scroll_tile_paint(const UiView *v,unsigned now,bool changing){
    const int k=sc_owner;
    if(!sc_frame_only || !scroll_tile.valid || changing || !k || scroll_tile.owner!=k || scroll_tile.ctx!=sc_key ||
        scroll_tile.count!=sc_z[k].count || memcmp(&scroll_tile.r,&sc_z[k].r,sizeof(Rect)) ||
        /* Redraw timestamps and deferred UI updates periodically even on a
           perfectly steady long gesture. Never serve a cached modal. */
        now-scroll_tile.birth>=400u || capture || needs_buffers || !have_frame || v->save_panel ||
        v->alerts_modal || v->offer_open || v->drop_plan || v->workspace_nav || v->resting ||
        v->delete_dialog || v->transfer.page!=TRANSFER_NONE || v->setup.active || rail_motion.px ||
        gpu_notch_started || gpu_dock_tab_started || gpu_dock_exit_started || transition_start ||
        (v->toast_started && OSGetSystemTime()-(OSTime)v->toast_started<OSMillisecondsToTicks(UI_TOAST_MS)))return false;
#ifdef CREAM_PERF
    if(perf_enabled())return false;
#endif
    Rect r=scroll_tile.r;
    /* Keep stationary GPU effects (header/footer), regenerate row-bound ones. */
    for(size_t i=0;i<motion_count;){Rect b=motion[i].area;
        if(b.x<r.x+r.w && b.x+b.w>r.x && b.y<r.y+r.h && b.y+b.h>r.y){memmove(motion+i,motion+i+1,(motion_count-i-1)*sizeof(*motion));--motion_count;}
        else ++i;}
    scroll_tile_copy(scroll_tile.back,scroll_tile.bg,false);
    sc_partial_rows=true;
    switch(k){
        case SC_SAVES:draw_proto_saves(v);break;
        case SC_ACCOUNTS:draw_save_accounts(v);break;
        case SC_GALLERY:draw_proto_gallery(v);break;
        case SC_SETTINGS:case SC_APPEARANCE:case SC_INPUT_SETTINGS:case SC_CONNECTION_SETTINGS:
        case SC_CACHE_SETTINGS:case SC_PRIVACY:case SC_SETTINGS_OTHER:draw_settings(v);break;
        case SC_DOCK_PEER:case SC_DOCK_TX:draw_dock_panel(v);break;
        default:sc_partial_rows=false;return false;
    }
    sc_partial_rows=false;
    return true;
}
static void gpu_frame(const UiView *view, bool redraw)
{
    OSTime start = OSGetSystemTime();
    if (!ProcUIInForeground()) return;
    static int last_layout=-1;static bool last_sim;
    const bool layout_change=last_layout>=0 && last_layout!=(int)compact_drawer;
    const bool fresh_sim=compact_drawer&&view->notch_demo&&!last_sim;
    if(layout_change||fresh_sim){
        sc_reset();sc_card_clear(false);sc_frame_only=false;
        sc_rail_ready=sc_under_ready=sc_plane.valid=alerts_backdrop_ready=notch_backdrop_ready=false;
        dock_under_valid=dock_panel_valid=save_blur_ready=false;
        transition_start=gpu_dock_tab_started=gpu_notch_started=gpu_dock_exit_started=0;
        gallery_painted_safe=gallery_snapshot_valid=gallery_slide_pending=false;context_painted_ready=context_pending=false;
        notch_motion_started=0;gpu_notch_goal=notch_goal(view);gpu_notch_pending_redraw=false;gpu_clip_last_scene=0;
        if(fresh_sim)have_frame=false; /* no stale menu in the very first simulator frame */
        redraw=true;
    }
    last_layout=(int)compact_drawer;last_sim=view->notch_demo;
    if(present_online_modal(view,redraw))return;
    if(view->now_playing || view->setup.active || view->update_layer || ui_update_sheet(view) || update_view()->phase==UPDATE_READY){
        workspace_painted_ready=workspace_snapshot_valid=false;
        gallery_painted_safe=gallery_snapshot_valid=gallery_slide_pending=false;context_painted_ready=context_pending=false;
        workspace_entry_pending=cloud_entry_pending=false;transition_start=0;
        /* No prior notch/scroll transitions or live movie layer over the modal. */
        if(redraw || !have_frame || needs_buffers){draw_screen(view);update_scene();needs_buffers=false;}
        else update_motion_partial(view);
        const OSTime painted=OSGetSystemTime();
        present_flat(view);update_motion_presented(view);have_frame=true;last_present=last_tv_present=OSGetSystemTime();
        if(redraw&&sc_owner&&sc_moving()&&sc_pos()!=sc_output_px)
            cc_scroll_observe(&sc_pacing,(unsigned)OSTicksToMicroseconds(painted-start),(unsigned)OSTicksToMicroseconds(last_present-start));
        return;
    }
    update_motion_presented(view);
    /* The software fallback needs a selected image to build its CPU canvas.
       On the GPU choose the frame after building the UI: a settings/notch
       change or HD canvas upload can itself take longer than a media frame. */
    const bool selected_early=gpu_clip_failed || !gpu_clip_picture.w;
    if(selected_early && video_present_picture() && gpu_clip_failed)redraw=true;
    if (needs_buffers) {
        needs_buffers = false;
        have_frame = false;
        dock_started = 0;
        if (view) dock_target = view->queue_open;
        redraw = true;
        gpu_clip_failed=false;gpu_clip_identity[0]=0;gpu_clip_pacer=(ClipPacer){0};gpu_clip_scene_pending=false;
    }
#ifdef CREAM_PERF
    static OSTime next_overlay;
    if (perf_enabled() && start >= next_overlay) {
        next_overlay = start + OSMillisecondsToTicks(500);
        redraw = true;
    }
#endif
    bool reset_output = !have_frame;
    bool retained_scroll=false;unsigned scroll_paint_us=0,scroll_upload_us=0;
    const int notch=notch_goal(view);
    const bool notch_changed=notch!=gpu_notch_goal;
    static size_t prior_count;static unsigned previous_scope;static bool prior_demo,warning_was_open,prior_close_lan;
    static DockTransferPixels clean_warning_rows;
    const bool warning_open=view->drop_plan!=NULL || ui_update_sheet(view);
    static unsigned last_demo_scenario;
    bool changed_model=prior_demo!=view->notch_demo || (view->notch_demo&&last_demo_scenario!=view->notch_preview_scenario);
    last_demo_scenario=view->notch_preview_scenario;
    const bool close_lan=view->queue_open&&view->dock_details&&view->dock_tab==DOCK_LINKS&&
        ui_dock_link_action(view,DOCK_SESSION_CLOSE)!=UI_NONE;
    const bool close_depart=prior_close_lan&&!close_lan&&!warning_open&&!changed_model&&have_frame&&previous_texture&&
        !view->offer_open&&!view->alerts_modal&&!(notch_options&NOTCH_REDUCE_MOTION);
    if(!warning_open)prior_close_lan=close_lan;
    if(close_lan||warning_open||changed_model||!have_frame||view->offer_open||view->alerts_modal||
       (notch_options&NOTCH_REDUCE_MOTION)||
       (gpu_lan_close_exit_started&&start-gpu_lan_close_exit_started>=OSMillisecondsToTicks(NOTCH_MOTION_MS)))
        gpu_lan_close_exit_started=0;
    const unsigned old_scope=previous_scope,scope=dock_exit_scope(view);
    bool same_context=scope==old_scope || (old_scope&&old_scope!=EXIT_MAP && (view->queue_open || !dock_scope_total(view,old_scope)));
    size_t remain=old_scope?dock_scope_total(view,old_scope):0;
    bool replaced=false;
    if(redraw && !sc_frame_only && !changed_model && !warning_open && scope && scope==old_scope && remain==prior_count){
        const DockTransferPixels *on_screen=warning_was_open?&clean_warning_rows:&dock_pixels;
        for(unsigned i=0;i<on_screen->count&&!replaced;++i)replaced=!dock_contains_key(view,old_scope,on_screen->row[i].key);
    }
    bool transfer_exit=old_scope && !warning_open && same_context && (remain<prior_count||replaced) && !changed_model && have_frame &&
        previous_texture && !view->offer_open && !view->alerts_modal && !(notch_options&NOTCH_REDUCE_MOTION);
    /* Hold an uncontaminated back buffer under the disconnect confirmation.
       Never shrink/copy the pixels of the dialog as if it were a device. */
    if(warning_open&&!warning_was_open&&have_frame&&previous_texture){
        clean_warning_rows=dock_pixels;swap_scene_buffers();
        transition_start=gpu_dock_tab_started=gpu_notch_started=gpu_dock_exit_started=0;
    }
    const bool kept_warning=warning_was_open && !warning_open;
    DockTransferPixels old_pixels=kept_warning?clean_warning_rows:dock_pixels;
    if(gpu_dock_exit_started && (start-gpu_dock_exit_started>=OSMillisecondsToTicks(DOCK_EXIT_MS) ||
       changed_model || warning_open || view->offer_open || view->alerts_modal || notch_options&NOTCH_REDUCE_MOTION))gpu_dock_exit_started=0;
    if(!warning_open){previous_scope=scope;prior_count=scope?dock_scope_total(view,scope):0;}
    warning_was_open=warning_open;
    prior_demo=view->notch_demo;
    static unsigned previous_dock_tab=DOCK_LINKS;
    const bool tab_changed=notch && gpu_notch_goal && previous_dock_tab!=view->dock_tab;
    previous_dock_tab=view->dock_tab;
    if(!close_depart && (notch_changed||tab_changed))gpu_lan_close_exit_started=0;
    bool notch_restart=false;
    if(!have_frame || warning_open || (notch_options&NOTCH_REDUCE_MOTION) || !previous_texture || (view&&(view->offer_open||view->alerts_modal))) {
        gpu_notch_started=gpu_dock_tab_started=0;gpu_notch_goal=notch;
        redraw|=gpu_notch_pending_redraw;gpu_notch_pending_redraw=false;
    } else if(notch_changed){
        const int prior_goal=gpu_notch_goal;
        const int current=gpu_notch_started?notch_height_at(gpu_notch_from,gpu_notch_goal,
            (unsigned)OSTicksToMilliseconds(start-gpu_notch_started)):gpu_notch_goal;
        gpu_dock_tab_started=0;
        gpu_notch_from=current;gpu_notch_goal=notch;gpu_notch_back_extent=prior_goal;
        gpu_notch_started=start;notch_restart=true;
        gpu_notch_pending_redraw=false;
        /* On a quick ZR reversal the painted old endpoint becomes the new
           back texture; current gives the visible height, not its source size. */
        if(!(transfer_exit&&kept_warning))swap_scene_buffers();
        gpu_dock_exit_started=transfer_exit?start:0;
        transition_start=0;
        redraw=true;
    } else if(gpu_notch_started && start-gpu_notch_started>=OSMillisecondsToTicks(NOTCH_MOTION_MS)) {
        gpu_notch_started=0;
        redraw|=gpu_notch_pending_redraw;gpu_notch_pending_redraw=false;
    }
    if(gpu_notch_started && !notch_restart && !tab_changed && !changed_model && !transfer_exit){
        /* Keep the two endpoint textures immutable while the drawer moves.
           Preview/progress ticks cannot spend the whole animation rerasterizing. */
        gpu_notch_pending_redraw|=redraw;redraw=false;
    }
    if(gpu_dock_tab_started&&start-gpu_dock_tab_started>=OSMillisecondsToTicks(180))gpu_dock_tab_started=0;
    if(transfer_exit&&!notch_changed&&!gpu_notch_started){
        if(!kept_warning)swap_scene_buffers();gpu_dock_exit_started=start;gpu_dock_tab_started=0;transition_start=0;redraw=true;
    }
    if(!warning_open&&!transfer_exit&&!view->alerts_modal&&tab_changed&&!notch_changed&&!gpu_notch_started&&!(notch_options&NOTCH_REDUCE_MOTION)&&previous_texture){
        gpu_dock_exit_started=0;
        if(!gpu_dock_tab_started){swap_scene_buffers();gpu_dock_tab_started=start;gpu_dock_tab_direction=view->dock_slide_direction>=0?1:-1;}
        else gpu_dock_tab_started=0; /* latest interaction wins; do not reuse a partial frame */
        transition_start=0;redraw=true;
    }
    if(close_depart){
        /* Notch/peer/tab transitions retain the clean previous texture.
           A close-only state change has the same source ownership. */
        if(!notch_changed&&!transfer_exit&&!tab_changed){if(!kept_warning)swap_scene_buffers();redraw=true;}
        gpu_lan_close_exit_started=start;
    }
    /* A transient GPU upload failure falls back for this file only. Retry
       once on a different clip or after leaving/re-entering its viewer. */
    const MediaItem *clip_item=view && view->gallery && view->media_detail && gallery_video()?
        media_item(media_selected()):NULL;
    const char *clip_path=clip_item?clip_item->path:"";
    if(strcmp(gpu_clip_identity,clip_path)) {
        snprintf(gpu_clip_identity,sizeof(gpu_clip_identity),"%s",clip_path);
        gpu_clip_failed=false;
    }
    redraw=redraw || (gpu_clip_failed && gpu_clip_picture.w);
    gpu_clip_repaint=false;
    /* Do not rerasterize the entire scene for off-screen activity. Actual
     * viewer changes still paint immediately, including entering/leaving a
     * modal and hiding/revealing the transport controls. */
    static bool was_full,was_controls,was_clip_playing,was_drawer;
    static bool was_resume;
    static uint64_t was_toast;
    static size_t was_media;
    const bool clip_now=clip_view_playing(view);
    const bool controls_now=clip_controls_visible(view,start);
    const bool resume_now=media_resume_pending() || media_resume_busy();
    const size_t media_now=media_selected();
    const bool toast_visible=view->toast_started && (uint64_t)start-view->toast_started<(uint64_t)OSMillisecondsToTicks(UI_TOAST_MS);
    static bool was_toast_visible;
    const bool drawer_now=compact_drawer&&(view->workspace_nav||rail_motion.px);
    const bool clip_geometry_new=was_drawer!=drawer_now || was_toast_visible!=toast_visible || was_full!=view->gallery_full || was_controls!=controls_now ||
        was_clip_playing!=clip_now || was_resume!=resume_now || was_toast!=view->toast_started || was_media!=media_now;
    was_toast_visible=toast_visible;
    if(clip_now && !clip_geometry_new && !reset_output && !notch_changed && !transfer_exit &&
       !view->alerts_modal && !view->drop_plan && !gpu_notch_started && gpu_clip_last_scene &&
       clip_defer_static_scene(view->gallery_full,controls_now,toast_visible || view->workspace_nav,
          (unsigned)OSTicksToMilliseconds(start-gpu_clip_last_scene))) {
        if(redraw)gpu_clip_scene_pending=true;
        redraw=false;
    } else if(gpu_clip_scene_pending)redraw=true;
    if(clip_geometry_new && (clip_now || was_clip_playing))redraw=true;
    if(!ui_live_target(view))gpu_clip_pacer=(ClipPacer){0};
    /* If a live notch takes over, the pending Cloud change belongs to its
       immutable-endpoint redraw queue, not an extra repaint mid-drawer. */
    if(gpu_notch_started&&!notch_restart){
        gpu_notch_pending_redraw|=cloud_entry_pending||workspace_entry_pending;
        cloud_entry_pending=workspace_entry_pending=false;
    }
    bool cloud_entry_started=false,workspace_entry_started=false;
    const MediaItem *gallery_current=view->gallery&&view->media_detail?media_item(media_now):NULL;
    const bool ordinary_photo=gallery_current&&!media_playable(gallery_current->name);
    const bool dual_photo=ordinary_photo&&gallery_current->drc_path[0]&&gallery_capture_mode(view)==GALLERY_DUAL;
    unsigned gallery_pw=0,gallery_ph=0;
    const bool gallery_ready=ordinary_photo&&
        (media_preview(&gallery_pw,&gallery_ph)||media_drc_preview(&gallery_pw,&gallery_ph));
    const WsRect gallery_zone=view->gallery_full?(WsRect){0,DOCK_TOP,WIDTH,HEIGHT-DOCK_TOP}:
        (WsRect){compact_drawer?48:viewer_picture.x,viewer_picture.y,viewer_picture.x+viewer_picture.w-(compact_drawer?48:viewer_picture.x),327};
    const bool gallery_safe=ordinary_photo&&!dual_photo&&have_frame&&previous_texture&&
        !view->media_info&&!view->workspace_nav&&!drawer_now&&!view->queue_open&&!view->settings_open&&!view->resting&&
        !view->offer_open&&!view->alerts_modal&&!view->drop_plan&&!view->delete_dialog&&view->transfer.page==TRANSFER_NONE&&
        !warning_open&&!notch_changed&&!gpu_notch_started&&!gpu_dock_tab_started&&!gpu_dock_exit_started&&!transfer_exit&&!notch&&
        !clip_now&&!was_clip_playing&&!layout_change&&!reset_output&&!(notch_options&NOTCH_REDUCE_MOTION);
    const bool gallery_same=gallery_safe&&gallery_painted_safe&&ws_same_zone(gallery_zone,gallery_painted_zone)&&
        gallery_painted_mode==view->gallery_pair_mode;
    const bool gallery_inflight=transition_start&&(transition_local==6||transition_local==12);
    const unsigned gallery_ms=transition_start?
        (unsigned)OSTicksToMilliseconds(start>=transition_start?start-transition_start:0):GS_SLIDE_MS;
    const unsigned gallery_duration=transition_local==12?GS_REVEAL_MS:GS_SLIDE_MS;
    const bool gallery_interrupt=gallery_inflight&&gallery_same&&last_focus!=media_now&&redraw;
    const bool gallery_settled=gallery_inflight&&!gallery_interrupt&&
        (!gallery_same||gallery_ms>=gallery_duration);
    redraw=ws_repaint(gallery_inflight,gallery_same&&last_focus==media_now,gallery_same,
        gallery_ms,gallery_duration,redraw,&gallery_slide_pending);
    if(gallery_settled){transition_start=0;gallery_snapshot_valid=false;redraw=true;}
    const Rect cp=pane_rect(compact_drawer,proto_save_modal);
    const WsRect context_zone={cp.x,cp.y,cp.w,HEIGHT-cp.y};
    const bool context_safe=view->save_panel&&have_frame&&previous_texture&&
        !view->queue_open&&!view->alerts_modal&&!view->offer_open&&!view->drop_plan&&!view->delete_dialog&&
        !view->settings_open&&!view->workspace_nav&&!rail_motion.px&&!warning_open&&!notch_changed&&
        !gpu_notch_started&&!gpu_dock_tab_started&&!gpu_dock_exit_started&&!layout_change&&!reset_output&&
        !(notch_options&NOTCH_REDUCE_MOTION);
    const bool context_same=context_safe&&context_painted_ready&&ws_same_zone(context_zone,context_painted_zone);
    const bool context_changed=context_same&&(context_painted_game!=view->game_selected||context_painted_layer!=view->save_panel_layer);
    const bool context_inflight=transition_start&&transition_local==2;
    const unsigned context_ms=transition_start?(unsigned)OSTicksToMilliseconds(start>=transition_start?start-transition_start:0):GS_SLIDE_MS;
    const bool context_interrupt=context_inflight&&context_changed&&redraw;
    const bool context_settled=context_inflight&&!context_interrupt&&(!context_same||context_ms>=GS_SLIDE_MS);
    redraw=ws_repaint(context_inflight,context_same&&!context_changed,context_same,context_ms,GS_SLIDE_MS,redraw,&context_pending);
    if(context_settled){transition_start=0;gallery_snapshot_valid=false;redraw=true;}
    int route=workspace_scene_route(view),route_page=page_id(view);
    int eligible=ui_workspace_section(view);
    WsRect zone=ws_zone(compact_drawer,rail_motion.px,DRAWER_GRIP_W,WIDTH,HEIGHT);
    bool workspace_safe=have_frame && previous_texture && eligible>=0 && route>=0 &&
        !layout_change&&!reset_output&&!warning_open&&!notch_changed&&!gpu_notch_started&&
        !gpu_dock_tab_started&&!gpu_dock_exit_started&&!transfer_exit&&!notch&&!view->save_panel&&
        !view->alerts_modal&&!view->offer_open&&!view->delete_dialog&&!view->cloud_account_open&&
        !view->gallery_full&&!(view->gallery&&view->media_detail&&gallery_video())&&
        !clip_now&&!was_clip_playing&&!(notch_options&NOTCH_REDUCE_MOTION);
    bool workspace_same=workspace_painted_ready&&workspace_painted_compact==compact_drawer&&
        workspace_painted_drawer==drawer_now&&workspace_painted_rail==rail_motion.px&&ws_same_zone(zone,workspace_painted_zone);
    bool same_route=route==workspace_painted_route&&route_page==workspace_painted_page;
    const bool cloud_inflight=transition_start&&transition_local==CLOUD_ENTRANCE_TRANSITION;
    const bool workspace_inflight=transition_start&&(transition_local==3||transition_local==4);
    const bool cloud_safe=workspace_safe&&cloud_entrance_safe(view);
    const unsigned visual_elapsed=transition_start?
        (unsigned)OSTicksToMilliseconds(start>=transition_start?start-transition_start:0):WS_SLIDE_MS;
    /* A new route must not be swallowed by a loading redraw. For same
       route, retain both native endpoints; flush coalesced updates once. */
    const bool retain=workspace_safe&&workspace_same&&same_route;
    redraw=ws_repaint(workspace_inflight,retain,retain,visual_elapsed,WS_SLIDE_MS,redraw,&workspace_entry_pending);
    redraw=cloud_entrance_repaint(cloud_inflight,cloud_safe&&retain,visual_elapsed,redraw,&cloud_entry_pending);
    const bool interrupt=(workspace_inflight||cloud_inflight)&&redraw&&!same_route&&workspace_safe&&workspace_same;
    const bool workspace_settled=(workspace_inflight||cloud_inflight)&&!interrupt&&
       (!retain||(cloud_inflight&&!cloud_safe)||visual_elapsed>=(cloud_inflight?CLOUD_ENTRANCE_MS:WS_SLIDE_MS));
    if(workspace_settled){
        transition_start=0;workspace_snapshot_valid=false;
        redraw=true; /* finish the exact native endpoint, then release updates */
    }
    if(redraw && view) {
        if(!sc_frame_only || warning_open || transfer_exit){sc_plane.valid=false;sc_card_clear(false);}
        dock_panel_valid=false;
        int page=page_id(view);
        size_t focus=page_focus(view,page);
        static bool old_context=false,old_rail_focus=false;
        const bool section_changed=workspace_painted_ready&&route>=0&&route!=workspace_painted_route;
        const bool rail_stable=!compact_drawer && !view->workspace_nav && !old_rail_focus;
        const bool context_edge=view->save_panel!=old_context;
        const bool context_move=context_changed&&!context_settled;
        const bool settings_slide=page>=67 && page<=68+UI_UPDATE_PAGE && page!=80 &&
            last_page>=67 && last_page<=68+UI_UPDATE_PAGE && last_page!=80 && page!=last_page;
        const bool saved_preview_change=page==68+UI_SAVE_LAYOUT_PAGE && page==last_page &&
            rail_stable && focus/UI_SAVE_LAYOUT_EXAMPLES!=last_focus/UI_SAVE_LAYOUT_EXAMPLES && !view->queue_open;
        const bool credit_sections=page>=74&&page<=77&&last_page>=74&&last_page<=77&&page!=last_page&&!view->queue_open;
        const bool credit_move=page==75 && page==last_page && !view->workspace_nav && !old_rail_focus &&
            !rail_motion.px && focus!=last_focus && !view->queue_open;
        const bool filter_slide=media_grid_page_id(page) && media_grid_page_id(last_page) && page!=last_page;
        const bool media_page_move=page==last_page && media_grid_page_id(page) && rail_stable &&
            !sc_nav.active&&!sc_follow_owned&&focus/MEDIA_GRID_PAGE!=last_focus/MEDIA_GRID_PAGE;
        const bool saved_grid_move=page==3 && page==last_page && rail_stable && !view->save_panel &&
            ui_saved_grid_active(view) && focus/SAVE_GRID_SLOTS!=last_focus/SAVE_GRID_SLOTS;
        const bool rest_change=page!=last_page && (page==80 || last_page==80);
        const bool cloud_entry=page==CLOUD_WORKSPACE_SCENE&&section_changed&&cloud_safe;
        const bool trash_edge=page!=last_page&&(page==CLOUD_TRASH_SCENE||last_page==CLOUD_TRASH_SCENE);
        if(trash_edge)transition_start=0;
        /* Async Drive pages/filter completion are not route navigation. */
        const bool regular_slide=(section_changed || (page!=last_page&&route!=2)) && !trash_edge && !rest_change &&
            workspace_safe && workspace_same;
        const bool cards=page==last_page && (page==3 || page==4 || page==11 || page==12) && focus!=last_focus &&
            !view->save_panel && rail_stable && !saves_filter_busy() && (page!=3 || !ui_saved_grid_active(view));
        const bool film_move=page==46&&page==last_page&&gallery_same&&focus!=last_focus;
        const bool film_reveal=page==46&&page==last_page&&gallery_same&&focus==last_focus&&gallery_ready&&!gallery_painted_ready;
        const bool folder=page==53 && page==last_page && view->file_content_revision!=last_file_content;
        const bool can_transition=!warning_open && !view->alerts_modal && !gpu_notch_started && !gpu_dock_tab_started &&
            !gpu_dock_exit_started && !notch && have_frame && previous_texture && !context_edge &&
            !(notch_options&NOTCH_REDUCE_MOTION) && !layout_change && !workspace_settled;
        bool wanted=can_transition && (context_move||filter_slide||regular_slide||cards||folder||film_move||film_reveal||saved_preview_change||media_page_move||saved_grid_move||credit_move);
        /* Section change outranks any local page/focus rule. */
        unsigned kind=cloud_entry?CLOUD_ENTRANCE_TRANSITION:section_changed&&regular_slide?3:credit_sections||credit_move?11:saved_preview_change?7:media_page_move?9:saved_grid_move?8:film_move?6:film_reveal?12:filter_slide?1:context_move?2:settings_slide?4:cards&&page==3?5:regular_slide?3:0;
        const bool body_motion=kind==3||kind==4||kind==CLOUD_ENTRANCE_TRANSITION;
        if((body_motion&&(!workspace_safe||!workspace_same))||(interrupt&&!body_motion))wanted=false;
        if(wanted&&body_motion&&!workspace_transition_source(zone,interrupt))wanted=false;
        const bool gallery_motion=kind==6||kind==12||kind==2;
        if(wanted&&gallery_motion&&!gallery_transition_source(kind==2?context_zone:gallery_zone,
            kind==2?context_interrupt:gallery_interrupt))wanted=false;
        if(!wanted&&gallery_inflight&&(gallery_interrupt||!gallery_same)){transition_start=0;gallery_snapshot_valid=false;}
        if(!wanted&&context_inflight&&(context_interrupt||!context_same)){transition_start=0;gallery_snapshot_valid=false;}
        if(wanted){
            swap_scene_buffers();transition_start=start;
            transition_cards=cards;transition_panel=folder;
            transition_local=kind;
            if(!body_motion)workspace_snapshot_valid=false;
            if(!gallery_motion)gallery_snapshot_valid=false;
            cloud_entry_started=kind==CLOUD_ENTRANCE_TRANSITION;workspace_entry_started=transition_local==3||transition_local==4||gallery_motion;
            const bool forward=body_motion?ws_direction(workspace_painted_route,route,last_page,page)>0:
                context_move?(context_painted_game!=view->game_selected?view->game_selected>context_painted_game:
                  (view->save_panel_layer+SAVE_CONTEXT_LAYERS-context_painted_layer)%SAVE_CONTEXT_LAYERS==1):
                (cards||media_page_move||saved_grid_move||film_move||saved_preview_change||credit_move?focus>last_focus:page>last_page);
            transition_direction=forward?1:-1;
        }else if(!have_frame || notch_changed || context_edge || rest_change || !same_route ||
                 (notch_options&NOTCH_REDUCE_MOTION)){
            transition_start=0;workspace_snapshot_valid=gallery_snapshot_valid=false;
        }
        if(layout_change && have_frame && previous_texture && !(notch_options&NOTCH_REDUCE_MOTION) &&
            !view->notch_demo && !view->queue_open && !view->alerts_modal){
            swap_scene_buffers();transition_start=start;transition_local=10;
            transition_cards=transition_panel=false;workspace_entry_started=true;
        }
        if(page!=last_page || focus!=last_focus)focus_start=start;
        workspace_painted_route=route;workspace_painted_page=page;
        workspace_painted_zone=zone;workspace_painted_drawer=drawer_now;
        workspace_painted_compact=compact_drawer;workspace_painted_rail=rail_motion.px;
        workspace_painted_ready=eligible>=0&&route>=0&&!notch&&!view->alerts_modal&&!warning_open&&!view->offer_open&&
            !view->delete_dialog&&!view->gallery_full&&!view->save_panel&&!view->cloud_account_open&&
            !(view->gallery&&view->media_detail&&gallery_video())&&!clip_now;
        last_page=page;last_focus=focus;last_file_content=view->file_content_revision;old_context=view->save_panel;old_rail_focus=view->workspace_nav;
        gallery_painted_safe=gallery_safe;gallery_painted_zone=gallery_zone;gallery_painted_ready=gallery_ready;
        gallery_painted_mode=view->gallery_pair_mode;
        context_painted_ready=context_safe;context_painted_zone=context_zone;
        context_painted_game=view->game_selected;context_painted_layer=view->save_panel_layer;
        gpu_clip_picture=(Rect){0};
        gpu_clip_build=!gpu_clip_failed && view->gallery && view->media_detail &&
            !view->gallery_filter_nav && !view->media_info && !view->resting && !view->queue_open &&
            !gpu_notch_started && !view->alerts_modal && !view->offer_open && !view->settings_open && !view->delete_dialog &&
            !(compact_drawer&&(view->workspace_nav||rail_motion.px)) &&
            view->transfer.page==TRANSFER_NONE; /* toast ends above the normal video rectangle */
        gpu_paint_notch=true;dock_pixels_scope=warning_open?0:scope;dock_pixels.count=0;
        const OSTime paint_begin=OSGetSystemTime();
        retained_scroll=scroll_tile_paint(view,(unsigned)OSTicksToMilliseconds(start),
            notch_changed || transfer_exit || changed_model || reset_output || layout_change || fresh_sim || warning_open);
        if(!retained_scroll){scroll_tile.valid=false;draw_screen(view);}
        scroll_paint_us=(unsigned)OSTicksToMicroseconds(OSGetSystemTime()-paint_begin);
        gpu_paint_notch=gpu_clip_build=false;
#ifdef CREAM_PERF
        draw_perf();
#endif
        const OSTime upload_begin=OSGetSystemTime();
        if(retained_scroll){
            /* Include adjacent progress/scroll rails. One lock per display,
               no full-canvas diff, no stale shelf mirror after a partial update. */
            Rect r=scroll_tile.r;SDL_Rect band={0,r.y,WIDTH,r.h};
            if(!upload_scene_part(&band,canvas+(size_t)r.y*WIDTH))(void)upload_scene_part(NULL,canvas);
            for(unsigned i=0;i<2;++i)if(shelf_scene[i].tv==texture)shelf_scene[i].valid=false;
        }else update_scene_saved(page==3 || page==4 || page==11 || page==12 || sc_frame_only);
        scroll_upload_us=(unsigned)OSTicksToMicroseconds(OSGetSystemTime()-upload_begin);
        if(cloud_entry_started||workspace_entry_started)transition_start=OSGetSystemTime();
        if(ui_live_target(view))video_note_scene();
        gpu_clip_last_scene=start;gpu_clip_scene_pending=false;
        was_drawer=drawer_now;was_full=view->gallery_full;was_controls=controls_now;
        was_clip_playing=clip_view_playing(view);was_resume=resume_now;
        was_media=media_now;was_toast=view->toast_started;
    }
    if(transfer_exit && gpu_dock_exit_started &&
       !dock_prepare_exit(view,old_scope,&old_pixels,&dock_pixels))gpu_dock_exit_started=0;
    if (reset_output) clear_output(renderer);
    /* Painting and uploading the target can take longer than an animation on
       Wii U. Start the visual clock only AFTER both scene textures exist. */
    const OSTime notch_present=OSGetSystemTime();
    if(notch_restart && gpu_notch_started)gpu_notch_started=notch_present;
    if(close_depart&&gpu_lan_close_exit_started)gpu_lan_close_exit_started=notch_present;
    const OSTime scene_now=(cloud_entry_started||workspace_entry_started)?transition_start:start;
    const bool cloud_dissolving=transition_start&&transition_local==CLOUD_ENTRANCE_TRANSITION;
    const bool body_sliding=transition_start&&(transition_local==3||transition_local==4);
    const bool gallery_moving=transition_start&&(transition_local==6||transition_local==12||transition_local==2);
    const bool body_moving=cloud_dissolving||body_sliding||gallery_moving;
    if(gallery_moving)gallery_presented_elapsed=(unsigned)OSTicksToMilliseconds(scene_now>=transition_start?scene_now-transition_start:0);
    if(body_moving)workspace_presented_elapsed=(unsigned)OSTicksToMilliseconds(scene_now>=transition_start?scene_now-transition_start:0);
    unsigned draws = gpu_notch_started ? composite_notch(renderer,texture,previous_texture,notch_present) :
                    gpu_dock_tab_started ? composite_dock_tab(renderer,texture,previous_texture,start):
                                  copy_scene(renderer,texture,previous_texture,scene_now) + (body_moving?0:draw_motions(renderer,start));
    if(!gpu_notch_started&&!gpu_dock_tab_started){
        draws+=draw_cloud_skeletons(renderer,view,scene_now);
        if(!transition_start)draw_cloud_trash_motion(renderer,view,OSTicksToMilliseconds(notch_present));
    }
    draws += dock_exit_layer(renderer,texture,previous_texture,gpu_notch_started?notch_present:start);
    draws += draw_lan_close_exit(renderer,previous_texture,notch_present);
    if(!view->alerts_modal && !(compact_drawer&&view->workspace_nav)){
        if(!gpu_notch_started&&!body_moving)draws+=draw_lan_motion(renderer,start);
        if(!body_moving)draws+=draw_photo_output(renderer,view,start);
    }
    if(!selected_early && gpu_clip_picture.w)video_present_picture();
    unsigned visible_clip=draw_gpu_clip(renderer);
    draws += visible_clip + draw_gpu_clip_progress(renderer,view,start);
    if(!body_moving&&!view->alerts_modal && !(compact_drawer&&view->workspace_nav))draws += draw_settings_music_meter(renderer,view) + draw_rest_wave(renderer,view);
    draws+=draw_nav_led(renderer,view,notch_present);
    if(!transition_start&&!gpu_notch_started&&!gpu_dock_tab_started)draws+=draw_shared_scroll(renderer,view);
    draw_clock_layer(renderer,view,start);
    draw_rest_controls_layer(renderer,view,start);
    draws += pour_overlay(view,renderer,start);
    np_draw_overlay(renderer,view,start);
    draws += draw_controller_pointer(renderer,view);
    unsigned tv_swap=0,pad_swap=0;
    if (pad_renderer) {
        const OSTime tv_submit=OSGetSystemTime();
        SDL_RenderPresent(renderer);
        tv_swap=(unsigned)OSTicksToMicroseconds(OSGetSystemTime()-tv_submit);
        if (reset_output) clear_output(pad_renderer);
        draws += gpu_notch_started ? composite_notch(pad_renderer,pad_texture,pad_previous,notch_present) :
            gpu_dock_tab_started ? composite_dock_tab(pad_renderer,pad_texture,pad_previous,start):
                              copy_scene(pad_renderer,pad_texture,pad_previous,scene_now) + (body_moving?0:draw_motions(pad_renderer,start));
        if(!gpu_notch_started&&!gpu_dock_tab_started){
            draws+=draw_cloud_skeletons(pad_renderer,view,scene_now);
            if(!transition_start)draw_cloud_trash_motion(pad_renderer,view,OSTicksToMilliseconds(notch_present));
        }
        draws += dock_exit_layer(pad_renderer,pad_texture,pad_previous,gpu_notch_started?notch_present:start);
        draws += draw_lan_close_exit(pad_renderer,pad_previous,notch_present);
        if(!view->alerts_modal && !(compact_drawer&&view->workspace_nav)){
            if(!gpu_notch_started&&!body_moving)draws+=draw_lan_motion(pad_renderer,start);
            if(!body_moving)draws+=draw_photo_output(pad_renderer,view,start);
        }
        const unsigned pad_clip=draw_gpu_clip(pad_renderer);
        visible_clip|=pad_clip;
        draws += pad_clip + draw_gpu_clip_progress(pad_renderer,view,start);
        if(!body_moving&&!view->alerts_modal && !(compact_drawer&&view->workspace_nav))draws += draw_settings_music_meter(pad_renderer,view) + draw_rest_wave(pad_renderer,view);
        draws+=draw_nav_led(pad_renderer,view,notch_present);
        if(!transition_start&&!gpu_notch_started&&!gpu_dock_tab_started)draws+=draw_shared_scroll(pad_renderer,view);
        draw_clock_layer(pad_renderer,view,start);
        draw_rest_controls_layer(pad_renderer,view,start);
        draws += pour_overlay(view,pad_renderer,start);
        draws += draw_gamepad_eyelids(pad_renderer,view,start);
        np_draw_overlay(pad_renderer,view,start);
        draws += draw_controller_pointer(pad_renderer,view);
    }
    OSTime before_present = OSGetSystemTime();
    SDL_RenderPresent(pad_renderer ? pad_renderer : renderer);
    const OSTime submitted=OSGetSystemTime();
    if(pad_renderer)pad_swap=(unsigned)OSTicksToMicroseconds(submitted-before_present);
    else tv_swap=(unsigned)OSTicksToMicroseconds(submitted-before_present);
    if(visible_clip && video_status()==VIDEO_PLAYING) {
        video_note_present(video_frame_revision());
        unsigned elapsed=(unsigned)OSTicksToMicroseconds(submitted-start);
        video_note_output(tv_swap,pad_swap,elapsed>tv_swap+pad_swap?elapsed-tv_swap-pad_swap:0);
    }
    if(redraw&&sc_owner&&sc_moving()&&sc_pos()!=sc_output_px){
        const unsigned total=(unsigned)OSTicksToMicroseconds(submitted-start),wait=tv_swap+pad_swap;
        cc_scroll_observe(&sc_pacing,total>wait?total-wait:0,total);
    }
    cc_runtime_scroll_present(sc_moving()?(unsigned)sc_owner:0u,(unsigned)sc_pointer,redraw?sc_pos():sc_output_px,
        retained_scroll,scroll_paint_us,scroll_upload_us,tv_swap+pad_swap,(uint64_t)OSTicksToMicroseconds(submitted));
    const unsigned live_target=ui_live_target(view);
    if(live_target)
        clip_pacer_presented(&gpu_clip_pacer,(uint64_t)OSTicksToMicroseconds(start),live_target);
    perf_frame(start,before_present,draws,1 + !!previous_texture + !!pad_texture + !!pad_previous);
    have_frame = true;
    last_present = OSGetSystemTime();
    if (!renderer_vsync) advance_frame(start);
}

void ui_draw(const UiView *view)
{
    if(!sc_frame_only)scroll_tile.valid=sc_under_ready=sc_rail_ready=sc_plane.valid=false;
    sc_nav_validate(view,OSTicksToMilliseconds(OSGetSystemTime()));
    view=notch_preview_view(view);
    if (renderer) gpu_frame(view, true);
    else {sc_pacing.fast=false;video_present_picture();draw_frame(view,true);}
    sc_nav.active=false;
}

void ui_animate(const UiView *view)
{
    sc_nav_validate(view,OSTicksToMilliseconds(OSGetSystemTime()));
    view=notch_preview_view(view);
    if (renderer) {
        static OSTime demo_refresh;
        OSTime now=OSGetSystemTime();
        bool demo_due=view->notch_demo && !gpu_notch_started && !gpu_dock_tab_started && now-demo_refresh>=OSMillisecondsToTicks(250);
        if(demo_due)demo_refresh=now;
        bool header_motion=(notch_header_changed && now-notch_header_changed<OSMillisecondsToTicks(330)) || (notch_cells_changed && now-notch_cells_changed<OSMillisecondsToTicks(330));
        bool storage_due=(sd_scan_animating(view)&&now-last_present>=OSMillisecondsToTicks(65))||sd_reveal_due(view,now);
        gpu_frame(view,header_motion || demo_due || lan_probe_scene_changed || notch_motion_repaint || rest_repaint || storage_due || switch_paint_due(view,now));
    }
    else {video_present_picture();draw_frame(view,update_motion_mode(view)==UP_MOTION_NONE);}
    sc_nav.active=false;
}

void ui_idle(const UiView *view)
{
    view=notch_preview_view(view);
    if (!ui_ready() || !ProcUIInForeground()) return;
    if(renderer && needs_buffers){gpu_frame(view,true);return;}
    /* Present a cached frame so external HUDs get a heartbeat without redrawing the UI. */
    if(!have_frame || OSGetSystemTime()-last_present<(OSTime)OSMillisecondsToTicks(985))return;
    if(renderer)gpu_frame(view,false);
    else {
        if(frames[SCREEN_DRC])present(SCREEN_DRC,view);
        if(frames[SCREEN_TV])present(SCREEN_TV,view);
        last_present=last_tv_present=OSGetSystemTime();
    }
}
#endif

const char *ui_backend(void) { return renderer_name; }
bool ui_accelerated(void) { return renderer != NULL; }
static void bmp_u32(uint8_t *bytes, uint32_t value)
{
    for (unsigned int i = 0; i < 4; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
}

bool ui_save_capture(const char *path, const UiView *view)
{
    view=notch_preview_view(view);
    const size_t bytes = CAPTURE_STRIDE * HEIGHT;
    capture = calloc(1, bytes);
    if (!capture) return false;
    draw_screen(view);
    draw_shared_scroll(NULL,view);
    draw_clock_layer(NULL,view,OSGetSystemTime());
    draw_rest_controls_layer(NULL,view,OSGetSystemTime());
    FILE *file = fopen(path, "wb");
    bool saved = false;
    if (file) {
        uint8_t header[54] = { 'B', 'M' };
        bmp_u32(header + 2, (uint32_t)(sizeof(header) + bytes));
        bmp_u32(header + 10, sizeof(header));
        bmp_u32(header + 14, 40);
        bmp_u32(header + 18, WIDTH);
        bmp_u32(header + 22, HEIGHT);
        header[26] = 1;
        header[28] = 24;
        bmp_u32(header + 34, (uint32_t)bytes);
        saved = fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
                fwrite(capture, 1, bytes, file) == bytes;
        if (fclose(file) != 0) saved = false;
    }
    free(capture);
    capture = NULL;
    return saved;
}


static int sc_scope(const UiView *v){
    if(v->now_playing||v->online_plan_stage||v->rest_controller_menu)return SC_NONE;
    if(v->setup.active)return v->setup.step==SETUP_APPEARANCE||v->setup.step==SETUP_CONTROLS?SC_SETUP:SC_NONE;
    if(update_view()->phase==UPDATE_READY||v->online_exporting||v->update_layer==UPDATE_LAYER_DIAGNOSTICS||v->update_layer==UPDATE_LAYER_RECOVERY)return SC_NONE;
    if(ui_update_sheet(v))return v->update_notes_full?SC_NOTES_FULL:SC_NONE;
    if(v->drop_plan || (compact_drawer && (v->workspace_nav||rail_motion.px)))return 0;
 if(v->offer_open||v->delete_dialog||v->issue_actions||v->dock_close_confirm||v->dock_stop_confirm||
    v->file_delete||v->lan_ip_open||v->drive_rename_open)return SC_NONE;
 if(v->alerts_modal)return v->inbox.popup||!ui_alert_item_count(v)?SC_NONE:SC_ALERTS;
 bool demo=!v->queue_open&&v->settings_open && v->settings_page==UI_NOTCH_PREVIEW_PAGE;
 if(v->queue_open||demo){
  if(demo&&!v->notch_preview_level)return SC_NONE;
  unsigned tab=demo?v->notch_preview_tab:v->dock_tab;
  if(tab==DOCK_ALERTS)return SC_ISSUES;
  if(!(demo?v->notch_preview_level==2:v->dock_details))return SC_DOCK_SUM;
  return tab==DOCK_LINKS?SC_DOCK_PEER:SC_DOCK_TX;
 }
 if(v->rest_controller_menu||v->online_plan_stage)return SC_NONE;
 if(v->resting)return v->rest_rockola&&!v->rest_controller_menu&&!v->rest_order_phase?SC_ROCKOLA:SC_NONE;
 if(v->settings_open){
  if(v->cache_page)return v->cache_page==1?SC_CACHE_SETTINGS:SC_NONE;
   if(v->music_remove||v->update_confirm)return SC_NONE;
  switch(v->settings_page){
   case 0:return SC_SETTINGS;case 3:return SC_MUSIC_PICK;case 4:return SC_MUSIC_LIB;
   case 6:return SC_NONE;case 13:return SC_PRIVACY;case UI_UPDATE_PAGE:return v->update_notes_full?SC_NOTES_FULL:SC_NONE;
   case 1:return SC_APPEARANCE;case 5:return SC_CONNECTION_SETTINGS;
   case UI_INPUT_SETTINGS_PAGE:return SC_INPUT_SETTINGS;
   case UI_DEBUG_PAGE:return !v->debug.detail&&!v->debug.state?SC_DEBUG:SC_NONE;
   case 2:case 11:return SC_SETTINGS_OTHER;case UI_SAVE_LAYOUT_PAGE:return SC_SAVE_PREVIEW;
   case 7:case 8:case 9:case 10:case 12:return SC_NONE;
   default:return SC_SETTINGS_OTHER;
  }
 }
 if(v->transfer.page!=TRANSFER_NONE)return v->transfer.page==TRANSFER_TARGETS?SC_TARGETS:SC_NONE;
 if(v->history)return v->movement_open&&(v->movement_detail||v->movement_confirm)?SC_NONE:SC_HISTORY;
 if(v->issues_open)return SC_ISSUES;
 if(v->sent_open)return !v->queue_detail?SC_QUEUE:SC_NONE;
 if(v->files_open)return v->file_preview||v->file_storage?SC_NONE:SC_FILES;
 if(v->gallery)return v->media_detail||v->media_info?SC_NONE:v->received_images?SC_RECEIVED:SC_GALLERY;
 if(v->saved)return v->save_panel||v->account_panel||v->save_search?SC_NONE:v->save_accounts?SC_ACCOUNTS:proto_saves_layout(v)?SC_SAVES:SC_SAVE_LEGACY;
 if(v->cloud && !v->cloud_inspect && !v->cloud_account_open && !drive_view()->busy){
  const DriveView *d=drive_view();if(cloud_library_layout(d)&&!drive_cloud_loading())return SC_CLOUD;
  if(!v->received_actions&&!d->upload_prompt&&!d->pending&&!d->restoring&&!d->slot_source&&!d->transfer)
    return d->detail?SC_DRIVE_DETAIL:!v->cloud_workspace?SC_DRIVE:SC_NONE;
 }
 if(v->connections_open && !v->target)return v->lan_detail_open?SC_NONE:SC_LAN_MAP;
 if(!v->cloud&&!v->home&&!v->target&&!v->connections_open)return SC_DEVICES;
 return SC_NONE;
}
static int sc_context(const UiView *v){
 switch(sc_scope(v)){
  case SC_DOCK_SUM:case SC_DOCK_PEER:case SC_DOCK_TX:return v->queue_open?(int)v->dock_tab:100+v->notch_preview_tab+8*v->notch_preview_scenario;
  case SC_GALLERY:case SC_RECEIVED:return (int)media_filter()+8*(int)media_source();
  case SC_DEBUG:return (int)(v->debug.previous+2*v->debug.preview+4*v->debug.filter+16*v->debug.oldest);
   case SC_PRIVACY:return v->lan_rule_addresses?1+(int)v->lan_rule_group:0;
  case SC_FILES:return (int)v->file_content_revision;
  case SC_HISTORY:if(v->movement_open)return 0x70000000+(int)v->movement_filter*2+(int)v->movement_errors;return (int)(v->activity_tab+8*v->activity_state_filter+(v->activity_device_filter[0]?(activity_peer_hash(0,v->activity_device_filter)&0x3fffffff):0));
  case SC_SAVES:return ui_saved_grid_active(v)+2*(int)saves_location_filter()+8*(int)saves_date_filter();
  case SC_CLOUD:return (int)v->cloud_location;
  case SC_NOTES_FULL:return v->update_notes_current?0:1+(int)update_view()->release_index;
  case SC_SETUP:return (int)v->setup.step;
  case SC_SAVE_PREVIEW:return (int)v->saved_preview_grid;
  default:return (int)v->settings_page;
 }
}
/* Pace raster work from observed cost. Fast GX2 lists render on every display
 * frame; expensive paths/OSScreen drop gracefully to 30Hz. The pointer itself
 * uses its existing lightweight GPU layer and remains independent. */
void ui_draw_scroll(const UiView *view){
    sc_frame_only=renderer && sc_owner; /* cache pixels even for reduced-motion direct drags */
    ui_draw(view);
    sc_frame_only=false;
}
void ui_setup_scroll_sync(UiView *v){
    if(sc_owner!=SC_SETUP||sc_context(v)!=sc_key)return;
    const int p=sc_follow_owned?(int)sc_follow.to:sc_output_px;
    if(v->setup.step==SETUP_CONTROLS)v->setup.control_scroll=p;
    else if(v->setup.step==SETUP_APPEARANCE)v->setup.appearance_scroll=p;
    setup_focus_visible(&v->setup);
}
bool ui_scroll_frame(UiView *v,uint64_t ms,bool controller){
 sc_dock_target=false;
 if(!sc_owner){
    if(controller&&!(notch_options&NOTCH_REDUCE_MOTION))sc_nav_capture(v,ms,-1.f);
    return false;
 }
 if(!v->setup.active&&compact_drawer && (v->workspace_nav||rail_motion.px)){
    if(sc_follow_owned){sc_reset();return false;}
    if(sc_pointer)ui_scroll_abort(sc_pointer);
    sc_pan.v=0;sc_output_px=sc_pos();return false;
 }
 if(sc_scope(v)!=sc_owner||sc_context(v)!=sc_key){
  if(v->gallery&&v->media_detail&&(sc_owner==SC_GALLERY||sc_owner==SC_RECEIVED)){
   /* sc_context(view) is NONE in detail; save the live list key instead. */
   const int old=sc_key;gallery_capture_bookmark(v,sc_owner);gallery_bookmark.key=old;
  }
  sc_reset();return true;}
 if(!sc_scrollable(sc_owner)){sc_reset();return true;}

 if(sc_follow_owned){
    if(controller){
        /* D-pad focus already belongs to the logical target. Retarget from
         * the screen, not an intermediate row that was never selected. */
        const float shown=(float)sc_output_px;
        /* Continuous documents store the offset produced by their previous
         * paint. Restore the intended logical target before the next input
         * (including A on the currently selected item); no hidden focus. */
        const int target=(int)(ks_clamp(sc_follow.to,sc_pan.limit)+.5f);
        switch(sc_owner){
         case SC_SETTINGS:v->settings_top=(unsigned)target;break;
         case SC_SETUP:if(v->setup.step==SETUP_CONTROLS)v->setup.control_scroll=target;
             else v->setup.appearance_scroll=target;break;
         case SC_APPEARANCE:appearance_pos=target;break;
         case SC_INPUT_SETTINGS:input_doc_pos=target;break;
         case SC_CONNECTION_SETTINGS:connection_doc_pos=target;break;
         case SC_CACHE_SETTINGS:cache_doc_pos=target;break;
         case SC_SETTINGS_OTHER:if(v->settings_page==2)sound_pos=target;else if(v->settings_page==11)notch_doc_pos=target;break;
         default:break;
        }
        sc_reset();
        if(!(notch_options&NOTCH_REDUCE_MOTION))sc_nav_capture(v,ms,shown);
        return true;
    }
    if(sc_follow.active){
        if(notch_options&NOTCH_REDUCE_MOTION)sc_follow.active=false;
        sc_pan.p=ks_clamp(cc_scroll_follow_at(&sc_follow,ms),sc_pan.limit);
    }
    return false;
 }
 if(controller){
  const float shown=ks_clamp((float)sc_output_px,sc_pan.limit);
  sc_pan.p=shown; /* focus handoff must use the viewport actually presented */
  if(sc_owner==SC_GALLERY||sc_owner==SC_RECEIVED)gallery_capture_bookmark(v,sc_owner);
  ScZone *z=&sc_z[sc_owner];
  if(z->count&&z->per){
#define SC_SYNC(a) do{size_t t=sc_reveal_target((a),z);(a)=t<z->count?t:z->count-1;}while(0)
   switch(sc_owner){
    case SC_DOCK_SUM:case SC_DOCK_PEER:case SC_DOCK_TX:
     if(v->queue_open){if(v->dock_tab==DOCK_LINKS){SC_SYNC(v->dock_peer);v->dock_link_focus=-1;}else{SC_SYNC(v->dock_transfer);}}
     else if(v->notch_preview_tab==DOCK_LINKS){SC_SYNC(v->notch_preview_peer);v->notch_preview_focus=-1;}else{SC_SYNC(v->notch_preview_transfer);}break;
    case SC_APPEARANCE:{
         appearance_pos=sc_pos();
         if(v->settings_selected>=APPEARANCE_END || !settings_document_fully_visible(app_choice(v->settings_selected),APP_DOC_TOP,APP_DOC_HEIGHT,appearance_pos))
             for(unsigned i=0;i<APPEARANCE_END;i++)if(settings_document_fully_visible(app_choice(i),APP_DOC_TOP,APP_DOC_HEIGHT,appearance_pos)){v->settings_selected=i;break;}
         appearance_last=v->settings_selected;break;
     }
     case SC_INPUT_SETTINGS:{
         input_doc_pos=sc_pos();
         if(v->settings_selected>=CONTROL_SETTINGS_COUNT || !settings_document_fully_visible(controller_option_rect(v->settings_selected),150,CONTROL_DOC_H-10,input_doc_pos))
             for(unsigned j=0;j<CONTROL_SETTINGS_COUNT;++j){unsigned i=j<CONTROL_OPTION_COUNT?control_document_order[j]:j;
                 if(settings_document_fully_visible(controller_option_rect(i),150,CONTROL_DOC_H-10,input_doc_pos)){v->settings_selected=i;break;}}
         input_doc_last=v->settings_selected;break;
     }
     case SC_CONNECTION_SETTINGS:{
         connection_doc_pos=sc_pos();
         if(v->settings_selected>=CONNECTION_OPTIONS || !settings_document_fully_visible(connection_options[v->settings_selected],CONNECTION_DOC_TOP,CONNECTION_DOC_H,connection_doc_pos))
             for(unsigned i=0;i<CONNECTION_OPTIONS;++i)if(settings_document_fully_visible(connection_options[i],CONNECTION_DOC_TOP,CONNECTION_DOC_H,connection_doc_pos)){v->settings_selected=i;break;}
         connection_doc_last=v->settings_selected;break;
     }
     case SC_CACHE_SETTINGS:{
         cache_doc_pos=sc_pos();
         if(v->settings_selected>=5 || !settings_document_fully_visible(cache_list_card(v->settings_selected),CACHE_DOC_TOP,CACHE_DOC_H,cache_doc_pos))
             for(unsigned i=0;i<5;++i)if(settings_document_fully_visible(cache_list_card(i),CACHE_DOC_TOP,CACHE_DOC_H,cache_doc_pos)){v->settings_selected=i;break;}
         cache_doc_last=v->settings_selected;break;
     }
     case SC_DEBUG:if(!v->debug.follow){
        cc_debug_manual_offset(&v->debug,(unsigned)(sc_pos()/z->pitch));
        if(sc_pos()!=(int)cc_debug_latest_offset(&v->debug)*z->pitch)v->debug.follow=false;
        cc_debug_view(&v->debug);
     }break;
    case SC_ALERTS:SC_SYNC(v->alerts_cursor);break;
    case SC_SETTINGS:settings_visible_focus(v,(unsigned)sc_pos());break;
    case SC_SETUP:ui_setup_scroll_sync(v);break;
    case SC_SAVE_PREVIEW:SC_SYNC(v->saved_preview_cursor);break;
    case SC_SAVES:SC_SYNC(v->game_selected);break;
    case SC_SAVE_LEGACY:if(v->save_detail){SC_SYNC(v->profile_selected);}else{SC_SYNC(v->game_selected);}break;
    case SC_ACCOUNTS:SC_SYNC(v->account_selected);break;
    case SC_GALLERY:case SC_RECEIVED:{size_t i=media_selected(),t=i;SC_SYNC(t);if(i!=t)media_select(t);break;}
    case SC_SETTINGS_OTHER:if(v->settings_page==2){
        sound_pos=sc_pos();
        if(v->settings_selected>=SOUND_OPTION_COUNT||!sound_control_enabled(v->settings_selected)||
           !settings_document_fully_visible(player_controls[v->settings_selected],sound_viewport.y,sound_viewport.h,sound_pos))
            for(unsigned j=0;j<SOUND_OPTION_COUNT;++j){unsigned i=sound_order[j];if(sound_control_enabled(i)&&
                settings_document_fully_visible(player_controls[i],sound_viewport.y,sound_viewport.h,sound_pos)){v->settings_selected=i;break;}}
        sound_last=v->settings_selected;
    }else if(v->settings_page==11){
        notch_doc_pos=sc_pos();
        if(v->settings_selected>UI_NOTCH_PREVIEW_OPTION ||
           !settings_document_fully_visible(notch_setting_row(v->settings_selected),NOTCH_DOC_TOP,NOTCH_DOC_H,notch_doc_pos))
            for(unsigned i=0;i<=UI_NOTCH_PREVIEW_OPTION;++i)if(settings_document_fully_visible(notch_setting_row(i),NOTCH_DOC_TOP,NOTCH_DOC_H,notch_doc_pos)){v->settings_selected=i;break;}
        notch_doc_last=v->settings_selected;
    }else SC_SYNC(v->settings_selected);break;
    case SC_MUSIC_PICK:case SC_MUSIC_LIB:case SC_PRIVACY:SC_SYNC(v->settings_selected);break;
    case SC_FILES:SC_SYNC(v->files_selected);break;case SC_HISTORY:if(v->movement_open){size_t i=movement_selected(v);SC_SYNC(i);v->movement_page=i/3;v->movement_cursor=(unsigned)(i%3);}else SC_SYNC(v->activity_cursor);break;
    case SC_ROCKOLA:SC_SYNC(v->rest_rockola_cursor);break;case SC_TARGETS:SC_SYNC(v->transfer.selected);break;
    case SC_ISSUES:if(v->queue_open){SC_SYNC(v->alert_selected);}else{SC_SYNC(v->issue_selected);}break;
    case SC_QUEUE:SC_SYNC(v->queue_cursor);break;
    case SC_NOTES:case SC_NOTES_FULL:v->update_scroll=sc_pos()/z->pitch;break;
    case SC_DEVICES:SC_SYNC(v->selected);break;
    case SC_DRIVE_DETAIL:{size_t i=drive_view()->review?drive_view()->review_cursor:drive_view()->profile,t=i;SC_SYNC(t);if(t!=i)drive_choose(t);break;}
    case SC_DRIVE:case SC_CLOUD:{size_t i=drive_view()->selected,t=i;SC_SYNC(t);if(t!=i)drive_choose(t);break;}
   }
#undef SC_SYNC
  }
  sc_reset();
  if(!(notch_options&NOTCH_REDUCE_MOTION))sc_nav_capture(v,ms,shown);
  return true;
 }
 if(notch_options&NOTCH_REDUCE_MOTION)sc_pan.v=sc_pan.down?sc_pan.v:0;
 const ScZone *zone=&sc_z[sc_owner];
 const int stride=zone->pitch>0?zone->pitch:1,before=sc_pos();
 ks_tick(&sc_pan,ms);
 if(!sc_pan.down)sc_feedback(zone,before,sc_pos(),ms);
 if(sc_owner==SC_SAVE_PREVIEW){
  size_t slot=sc_reveal_target(v->saved_preview_cursor,&sc_z[SC_SAVE_PREVIEW]);
  if(slot>=UI_SAVE_LAYOUT_EXAMPLES)slot=UI_SAVE_LAYOUT_EXAMPLES-1;
  if(slot!=v->saved_preview_cursor){v->saved_preview_cursor=slot;return true;}
 }
 if(sc_owner==SC_LAN_MAP){
  size_t row=sc_lan_target(v->connection_count+v->count,v->connection_selected,LAN_MAP_CARDS);
  sc_output_px=sc_pos(); /* static wiring; repaint only when crossing a page */
  if(row!=v->connection_selected){v->connection_selected=row;v->lan_action=0;return true;}
 }
 return false;
}
/* Physical note scrolling shares the actual touch/IR viewport and its
 * frame pacing. The initial key edge is still handled by update_input. */
void ui_update_notes_reset(void){
    if(sc_owner==SC_NOTES_FULL)sc_reset();
    if(sc_nav.kind==SC_NOTES_FULL)sc_nav.active=false;
    sc_notes_hold=(CcNotesHold){0};sc_notes_running=false;
}
void ui_update_notes_step(UiView *v,int direction){
    const size_t limit=ui_update_full_limit(v);
    if(sc_owner==SC_NOTES_FULL){
        v->update_scroll=(size_t)(sc_pos()/sc_z[SC_NOTES_FULL].pitch);
        sc_reset();
    }
    if(direction<0&&v->update_scroll)--v->update_scroll;
    else if(direction>0&&v->update_scroll<limit)++v->update_scroll;
}
void ui_update_notes_hold(UiView *v,uint64_t ms,int source,int direction,bool pressed){
    if(ui_update_sheet(v)!=1 || !sc_scrollable(SC_NOTES_FULL) ||
       (sc_owner==SC_NOTES_FULL&&sc_pointer)){
        sc_notes_hold=(CcNotesHold){0};sc_notes_running=false;return;
    }
    ScZone *z=&sc_z[SC_NOTES_FULL];
    float delta=cc_notes_hold_tick(&sc_notes_hold,ms,source,direction,pressed,z->pitch);
    if(!delta){sc_notes_running=false;return;}
    const float limit=(float)(z->count-z->visible)*z->pitch;
    if(sc_owner!=SC_NOTES_FULL || sc_key!=sc_context(v)){
        sc_reset();sc_owner=SC_NOTES_FULL;sc_key=sc_context(v);
        sc_pan=(KineticScroll){.p=(float)z->base*z->pitch,.limit=limit};
        sc_output_px=sc_pos();
    }
    if(sc_follow_owned){sc_follow=(CcScrollFollow){0};sc_follow_owned=false;}
    sc_pan.v=0;sc_pan.limit=limit;
    sc_pan.p=ks_clamp(sc_pan.p+delta,limit);
    sc_notes_running=sc_pos()!=sc_output_px;
    v->update_scroll=(size_t)(sc_pos()/z->pitch);
}
/* Debug has a bounded event window. Resolve it after BOTH touch/IR paths
 * and after the recorder's newest snapshot, immediately before painting.
 * A stationary grip follows a newly appended event; a physical departure
 * from the latest edge holds history, even if only a few pixels moved. */
void ui_debug_scroll_reset(void){if(sc_owner==SC_DEBUG)sc_reset();}
bool ui_debug_scroll_sync(UiView *v){
 if(sc_owner!=SC_DEBUG)return false;
 if(sc_scope(v)!=SC_DEBUG||sc_context(v)!=sc_key){sc_reset();return true;}
 CcDebugView *d=&v->debug;
 const int stride=sc_z[SC_DEBUG].pitch;
 const int limit=(int)cc_debug_max_offset(d->window.total)*stride;
 if(stride<=0||limit<=0){sc_reset();return true;}
 const int latest=(int)cc_debug_latest_offset(d)*stride;
 const int before=sc_pos();
 const bool moved=before!=sc_output_px;
 sc_pan.limit=(float)limit;sc_pan.p=ks_clamp(sc_pan.p,sc_pan.limit);
 int pos=sc_pos();
 if(!moved){
     /* Native latest/anchor can move when a record is appended or evicted.
      * Preserve its fractional placement rather than reverting to stale
      * indices left by the previous draw. */
     int target=d->follow?latest:(int)d->offset*stride+pos%stride;
     sc_pan.p=ks_clamp((float)target,sc_pan.limit);pos=sc_pos();
     if(d->follow&&!sc_pan.down){sc_reset();return true;}
     return pos!=before;
 }
 const unsigned offset=(unsigned)(pos/stride);
 const bool follow=cc_debug_live(d)&&pos==latest;
 if(offset==d->offset&&d->follow==follow)return false;
 const unsigned old=d->offset;const bool was_follow=d->follow;
 cc_debug_manual_offset(d,offset);
 d->follow=follow; /* partial rows are not the exact latest boundary */
 if(!cc_debug_view(d)){d->offset=old;d->follow=was_follow;sc_pan.p=ks_clamp((float)sc_output_px,sc_pan.limit);return false;}
 if(d->follow&&!sc_pan.down)sc_reset();
 return true;
}
/* Never consume a movement in a polling iteration that cannot present it.
 * Sample after both input paths, not before the latest touch/IR packet. */
bool ui_scroll_draw_due(uint64_t ms){
 return sc_owner && sc_output_px!=sc_pos() &&
     (!sc_moving() || cc_scroll_due(sc_deadline30,ms));
}
/* Hold overlay-only swaps while an already-sampled scroll position is waiting
 * for its own present. One dual-display swap for rows AND pointer, not an
 * IR/steam swap on the eve of the next list slot. Stationary grips still
 * receive their HUD feedback; releasing returns immediately to normal. */
bool ui_scroll_overlay_allowed(uint64_t ms){
 return !sc_owner || !sc_moving() || (sc_output_px==sc_pos() && cc_scroll_due(sc_deadline30,ms));
}
void ui_scroll_did_animate(uint64_t ms){
 (void)ms; /* A pointer/steam-only present must not spend a list-position slot. */
}
void ui_scroll_did_draw(uint64_t ms){
 if(sc_owner){
     const int px=sc_pos();const bool moved=px!=sc_output_px;sc_output_px=px;
     if(!sc_moving())sc_deadline30=0;else if(moved||!sc_deadline30)sc_deadline30=cc_scroll_advance(sc_deadline30,ms,cc_scroll_period(&sc_pacing));
 }
}

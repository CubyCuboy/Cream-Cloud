#pragma once
#include "debug_view.h"
#include "diagnostics.h"
#include "experimental_display.h"
#include "concentration.h"
#include "setup_wizard.h"
#include "online_export_state.h"
#include "transfer_preview.h"
#define UI_TOAST_MS 3600u

#include <stdint.h>
#include "lan.h"
#include "send_queue.h"
#include "saves.h"
#include "rest_display.h"
#include "rest_player_layout.h"
#include "now_playing_state.h"
#include "touch_fx.h"
#include "preview_alerts.h"
#include "notice_center.h"
#include "preview_peers.h"
#include "wiimote_pointer.h"
#include "control_press.h"
#include "help_catalog.h"

typedef enum { UI_IDLE, UI_SCANNING, UI_VERIFYING, UI_RECONNECTING } UiActivity;
enum { CONNECTION_LIMIT = LAN_MAX_SERVERS * 2 };
typedef struct {
    LanServer device;
    const char *status;
    uint64_t probe_started, probe_ended,last_seen,connected_since;
    int probe_ms, status_ms;
    bool live_measured;
    bool probe_ok;
} UiConnection;
enum { ISSUE_ALL, ISSUE_RECEIVED, ISSUE_SENT, ISSUE_GENERAL, ISSUE_LIMIT = 64 };
typedef struct {
    unsigned direction, key, serial, retry_batch;
    unsigned notice_kind,drive_ticket,queue_attempt; bool read,chosen,notice_cloud,notice_error; LanServer notice_peer;LanNoticeObject notice_object;
    size_t retry_target;
    char title[95], message[160],update_version[32];
    MediaItem media;
} TransferIssue;
enum { DOCK_LINKS, DOCK_TRANSFERS, DOCK_DOWNLOADS, DOCK_ALERTS, DOCK_TAB_COUNT };
enum { DOCK_PEER_TEST, DOCK_PEER_IP, DOCK_PEER_DROP, DOCK_SESSION_IP,
       DOCK_SESSION_CLOSE, DOCK_SESSION_STOP, DOCK_LINK_ACTION_COUNT };
enum { CLOUD_FOCUS_LOCATIONS, CLOUD_FOCUS_FILES, CLOUD_FOCUS_DETAILS, CLOUD_FOCUS_PROFILE };
enum { SAVE_CONTEXT_LAYERS=2 };
unsigned ui_save_actions(unsigned layer,const int **actions);
enum { SAVE_GLYPH_NONE,SAVE_GLYPH_SD,SAVE_GLYPH_LAN,SAVE_GLYPH_CLOUD,SAVE_GLYPH_COPY_SEND,
       SAVE_GLYPH_PROFILE,SAVE_GLYPH_RESTORE,SAVE_GLYPH_HISTORY,SAVE_GLYPH_STAR,SAVE_GLYPH_MARK };
typedef struct { int command;unsigned label,glyph;bool enabled; } UiSaveAction;
UiSaveAction ui_save_action(size_t game,int command,bool account_games);
bool ui_concentration_first_painted(const CcFocusModal *m);
typedef enum { TRANSFER_NONE, TRANSFER_SCOPE, TRANSFER_ACTIONS, TRANSFER_TARGETS, TRANSFER_RESULT, TRANSFER_CONFIRM, TRANSFER_ACCOUNT_ONLINE, TRANSFER_LAN_REVIEW, TRANSFER_LOCAL_COPY } TransferPage;
typedef struct {
    TransferPage page;
    bool all, profile_backup, account, selection, received, multimedia, media_many;
    bool fixed_action, scope_required, scope_confirmed, scope_favorite_pending;
    bool local_copy_painted;
    bool lan_slot_ready,lan_slot_approved,lan_slot_painted;unsigned lan_slot_first;
    unsigned lan_slot_state[QUEUE_MAX_TARGETS],lan_slot_matches[QUEUE_MAX_TARGETS];
    AccountOnlineChoice account_online;
    uint32_t account_scope_ids[12];
    size_t account_scope_count, account_scope_selection;
    unsigned scope_choice; /* 0: no explicit choice, 1: profile, 2: all */
    uint32_t scope_profile_id;
    size_t scope_profile_count;
    uint64_t scope_title;
    bool scope_usb;
    size_t selected, count;
    unsigned checked, action;
    LanServer devices[QUEUE_MAX_TARGETS];
    char message[120], media_name[160], media_path[600];
} UiTransfer;

typedef struct {
    CcFocusModal concentration;
    CcDiagnostics diagnostics;
    char update_notice_request[32],update_notice_return[32],update_notice_previous_message[120];
    bool update_notice_notes,update_notice_started,update_previous_request;
    uint64_t alerts_motion_since;bool alerts_motion_closing,alerts_motion_drain;
    unsigned upload_prompt_step;
    char slot_name[41];
    bool files_open, files_origin, sent_open, file_delete, file_preview, file_storage, issues_open;
    unsigned issue_filter, issue_count, issue_selected;
    TransferIssue issues[ISSUE_LIMIT];
    bool issue_actions;
    TransferIssue issue_action;
    char file_notice[110];
    unsigned cloud_progress; /* 1: upload/download; 2: cloud trash */
    bool cloud, cloud_workspace, cloud_inspect, drive_rename_open, saved, save_detail, save_accounts, save_search, hosting, queue_open, queue_detail, settings_open, multi;
    UiActivity activity;
    const char *notice, *own_ip;
    const LanServer *devices, *peer, *target, *links;
    const QueueView *queue;
    uint64_t key_pulse_at;size_t key_pulse_key;
    unsigned search_revision; /* committed result changes, not individual keystrokes */
    CcSearchSuggestions search_suggestions; /* atomic keyboard chip set */
    size_t count, selected, game_selected, profile_selected, account_selected, key_selected, link_count, queue_selected, queue_cursor;
    unsigned account_network;
    bool account_games, account_panel, account_favorite_pending;
    uint64_t lan_error_until;
    bool home, history, cloud_source, connections_open, gallery, media_detail, media_info, media_multi;
    uint64_t storage_reveal;
    unsigned files_selected, file_content_revision;
    uint64_t gallery_controls_until;
    bool gallery_full,gallery_photo_zoom;
    unsigned gallery_pair_mode;
    bool file_storage_focus;
    unsigned home_selected, offer_selected, media_delete_revision;
    unsigned save_control, save_panel_choice, save_panel_layer, workspace_cursor;
    bool save_panel_backward;
    bool workspace_nav, gallery_filter_nav, resting;
    bool now_playing;
    NowPlayingState now_music;
    bool rest_volume_open,rest_rockola,rest_seek_open;
    unsigned audio_slider_active,rest_seek_preview;
    unsigned rest_order_phase,rest_order_selected;
    uint64_t rest_order_since;
    bool rest_controller_menu,rest_disconnect_on_sleep,sensor_bar_auto,rest_sleep_prompt,rest_sleep_disconnect;
    unsigned rest_sleep_choice;
    unsigned sensor_bar_status;
    unsigned rest_controller_cursor,rest_controller_mask,rest_disconnect_target;
    unsigned rest_power_stage,rest_power_keep;uint32_t rest_power_signature;bool rest_gamepad_live,rest_lcd_consent_yes;
    uint32_t rest_power_generations[4];bool rest_entry_enabled,rest_preferred_enabling;
    unsigned rest_entry_keep,rest_entry_choices;uint32_t rest_entry_keep_generation;bool rest_entry_keeper_live;
    unsigned rest_controller_kinds[4];
    size_t rest_rockola_cursor;
    uint64_t rest_volume_tap;
    char rest_music_notice[144];
    uint64_t rest_started, rest_pour_started;
    TouchFx touch_fx;
    bool gamepad_control,wiimote_control,nunchuk_control;
    uint8_t controller_press[CC_PRESS_KEYS],controller_stick_press[CC_PRESS_KEYS];
    unsigned rest_nunchuk_mask;
    unsigned controller_kind,controller_battery,controller_battery_max;
    bool controller_battery_valid,controller_charging;
    unsigned clock_hour,clock_minute;
    bool clock_valid;
    WiiPointerCursor controller_pointer;
    bool rest_pour_switched;
    unsigned rest_progress,rest_arc_progress;
    uint64_t restore_feedback_at;
    RestDisplay rest_display;
    bool rest_display_error;
    unsigned gallery_filter_cursor,gallery_action_focus;
    bool save_panel, received_actions, received_picker, received_more;
    bool game_backup_review_painted;
    uint32_t game_backup_accounts[12];
    size_t game_backup_account_count,game_backup_recovery_first;

    unsigned lan_action,lan_detail_action,lan_detail_ops_page, received_choice;
    bool lan_ip_open, lan_show_ip, lan_live_status, lan_private_ips,lan_detail_open;
    LanServer lan_detail_peer;
    LanNetworkInfo lan_network;
    size_t lan_rule_group;
    bool lan_rule_addresses,lan_rules_show_ip;
    char lan_peer_ip_host[16];
    unsigned short lan_peer_ip_port;
    char lan_ip[24];
    size_t received_user;
    uint64_t received_start;
    bool received_images;
    bool numeric_keys;
    unsigned shift_mode;
    uint64_t last_shift;
    unsigned dock_tab, cloud_column, cloud_location;
    uint64_t notch_pinned;
    bool dock_details, dock_show_ip;
    unsigned storage_action,system_entry;
    bool update_from_system_storage;
    const struct PeerDropPlan *drop_plan;
    bool dock_close_confirm, dock_stop_confirm;
    int dock_focus, dock_link_focus;
    size_t dock_peer, dock_transfer;
    int dock_transfer_focus,dock_slide_direction;
    uint64_t dock_transfer_key;
    struct { char host[16]; unsigned short port; } dock_peer_ips[CONNECTION_LIMIT];
    uint64_t save_panel_start;
    unsigned alert_selected;
    unsigned activity_tab,activity_ip_slot,activity_state_filter;
    char activity_device_filter[100];
    int activity_filter_focus;
    uint64_t activity_ips[12];
    bool activity_return;
    size_t activity_cursor;
    uint64_t toast_started;
    unsigned toast_direction;
    char toast_title[95],toast_message[128];
    LanOffer offer;
    bool offer_open, offer_pending, alerts_modal;
    unsigned char demo_alert_outcome[2];
    unsigned alerts_cursor;
    LanServer inbox_probe_peer; NoticeNav inbox; NoticeDemo inbox_demo; bool offer_read,offer_chosen;
    char media_delete[120];
    unsigned verification;
    LanVerifyPhase verification_phase;
    char verification_message[124];
    UiConnection connections[CONNECTION_LIMIT];
    size_t connection_count, connection_selected;
    size_t settings_selected, music_count, marked, cache_count;
    unsigned cache_page, settings_page, delete_dialog;
    bool music_exit_prompt; unsigned music_exit_focus,music_exit_target;
    bool appearance_profile_confirm;unsigned appearance_profile_slot,appearance_profile_confirm_focus;
    bool movement_open,movement_detail,movement_confirm,movement_errors;size_t movement_page;unsigned movement_cursor,movement_filter;int movement_filter_focus;
    bool cloud_account_open,cloud_account_confirm;
    bool cloud_timezone_unsaved;
    /* Isolated settings demo; never shared with live queue or LAN. */
    unsigned notch_preview_scenario,notch_preview_level,notch_preview_tab;
    uint64_t notch_preview_started,notch_preview_changed;
    bool notch_preview_pinned,notch_demo;
    size_t notch_preview_peer,notch_preview_transfer;
    int notch_preview_focus,notch_preview_direction;
    TransferPreview preview_queue;
    bool preview_halted;
    unsigned notch_preview_completed;
    unsigned notch_preview_paused,notch_preview_cancelled,notch_preview_priority,notch_preview_ips,notch_preview_disconnected;
    uint64_t notch_preview_probe, notch_preview_pinned_key;
    size_t notch_preview_probe_peer;
    uint64_t notch_preview_pause_tick[6],notch_preview_pause_total[6];
    bool update_confirm,music_remove,update_notes_full,update_notes_current,update_notes_from_offer;
    unsigned update_layer,update_choice;
    bool update_save_error;
    char music_remove_id[160];
    size_t update_scroll;
    bool saved_preview_grid;
    size_t saved_preview_cursor;
    int lan_receive_progress;
    bool lan_incoming;
    uint64_t list_edge;
    CacheInventory cache;
    size_t media_cache_count;
    uint64_t media_cache_bytes;
    CcDebugView debug;
    SetupWizard setup;
    unsigned cache_group,settings_top;
    size_t cache_processed,cache_expected;
    uint64_t cache_reclaimed,cache_feedback_until;
    bool cache_failed,cache_from_storage,cache_measuring_storage,online_exporting;
    unsigned online_export_bytes,online_export_phase;
    bool online_export_cancel_requested,online_sharing;
    unsigned online_plan_stage,online_plan_cursor;
    OnlineExportPlan online_plan;
    char online_plan_profile[64];
    OnlineExportReceipt online_export_receipt;
    char online_export_message[256];
    uint8_t marked_games[SAVE_GAME_LIMIT], marked_profiles[SAVE_PROFILE_LIMIT];
    char query[CC_SEARCH_TITLE_CAP], rename[241], settings_notice[120], queue_notice[100];
    UiTransfer transfer;
    unsigned animation_ms;
    CcHelpState help;
} UiView;

bool ui_init(const char *sd_mount);
void ui_shutdown(void);
void ui_suspend(void);
void ui_draw(const UiView *view);
/* Last safe screen, before blocking shutdown/installer work. */
void ui_exit_screen(bool finalizing,bool restarting);
SetupOptions ui_setup_current(bool privacy,bool live);
void ui_setup_refresh_notices(SetupOptions *options);
bool ui_setup_apply(const char *mount,SetupOptions options);
bool ui_save_capture(const char *path, const UiView *view);
bool ui_scroll_begin(const UiView *,int,int,int,uint64_t);
bool ui_scroll_drag(int,int,int,uint64_t);
bool ui_scroll_release(int,uint64_t,bool);
void ui_scroll_abort(int);
bool ui_scroll_frame(UiView *,uint64_t,bool);
void ui_debug_scroll_reset(void);
bool ui_debug_scroll_sync(UiView *);
bool ui_scroll_draw_due(uint64_t);
bool ui_scroll_overlay_allowed(uint64_t ms);
void ui_scroll_did_animate(uint64_t ms);
void ui_scroll_did_draw(uint64_t);
bool ui_scroll_handle_at(const UiView *v,int x,int y);
bool ui_scroll_at(const UiView *,int,int);
bool ui_scroll_lock_pointer(int,int *,int *);
void ui_draw_scroll(const UiView *);
size_t ui_scroll_dock_base(size_t);
int ui_touch(int x, int y, const UiView *view);
bool ui_rockola_transition_active(void);
bool ui_help_transition_active(void);
bool ui_now_playing_toast_at(const UiView *view,int x,int y);
bool ui_now_playing_allowed(const UiView *view);
int ui_audio_slider_hit(const UiView *v,int x,int y,int *left,int *right);
bool ui_audio_slider_valid(const UiView *v,unsigned kind);
bool ui_concentration_rect(const UiView *,int,int,int,CcFocusRect *);
enum { UI_CONCENTRATION_CLOSE=-8000,UI_CONCENTRATION_ACTION0=-8010 };
void ui_hover_sample(const UiView *view,bool valid,int x,int y,uint64_t ms);
enum { UI_LOCAL = -1, UI_CLOUD = -2, UI_SEARCH = -3, UI_NONE = -4,
       UI_HOST = -5, UI_STOP = -6, UI_SAVED = -7, UI_BACK = -8, UI_FIND_GAME = -9, UI_PREVIOUS = -10, UI_NEXT = -11, UI_TRANSFER = -12, UI_ALL = -13, UI_ONE = -14, UI_SEND = -15, UI_QUEUE = -16, UI_SETTINGS = -17, UI_COPY = -18, UI_PROFILE_BACKUP = -19, UI_MARK = -20, UI_QUEUE_DETAIL = -21, UI_QUEUE_LOG = -22, UI_DRIVE = -23, UI_DRIVE_REFRESH = -24, UI_DRIVE_PAGE = -25, UI_DRIVE_UNLINK = -26, UI_DRIVE_BACK = -27, UI_DRIVE_TARGET = -28, UI_DRIVE_STORAGE = -29, UI_DRIVE_REMOVE = -30, UI_DRIVE_RENAME = -31, UI_DRIVE_TRASH = -32, UI_DRIVE_SEND = -33, UI_DRIVE_UPLOAD = -34, UI_DRIVE_LOG = -35, UI_DRIVE_SLOT = -36, UI_DRIVE_GAME = -37, UI_DRIVE_EXPORT = -38, UI_CONNECTIONS = -39, UI_TEST_LINK = -40, UI_TEST_ALL = -41, UI_DROP_LINK = -42, UI_GALLERY = -43, UI_MEDIA_RECEIVED = -44, UI_MEDIA_CAPTURES = -45, UI_MEDIA_SEND = -46, UI_VERIFY_BACK = -47, UI_SEND_LAN = -48, UI_HOME = -49, UI_HISTORY = -50, UI_RECEIVED = -51, UI_MEDIA_INFO = -52, UI_MEDIA_MARK = -53, UI_MEDIA_TRASH = -54, UI_MEDIA_CLOUD = -55, UI_OFFER_ONCE = -56, UI_OFFER_SESSION = -57, UI_OFFER_ALWAYS = -58, UI_OFFER_DENY = -59, UI_DRIVE_MATCH = -60, UI_DRIVE_CLONE_ALL = -61, UI_DRIVE_CONTENTS = -62, UI_OFFER_REVIEW = -63, UI_SAVE_ORDER = -64, UI_SAVE_FAVORITES = -65, UI_SAVE_FAVORITE = -66, UI_SAVE_PANEL_PROFILES = -67, UI_DOCK_ALERTS = -68, UI_DOCK_LINKS = -69, UI_DOCK_QUEUE = -70, UI_DOCK_DISMISS = -71, UI_RECEIVED_ACTIONS = -72, UI_RECEIVED_PICK = -73, UI_RECEIVED_APPLY = -74, UI_RECEIVED_MORE = -75, UI_DOCK_PREVIOUS = -76, UI_DOCK_NEXT = -77, UI_RECEIVED_MEDIA = -78, UI_RECEIVED_INCIDENTS = -79, UI_SENT = -80, UI_SAVE_ACCOUNTS = -81, UI_ACCOUNT_NETWORK = -82, UI_ACCOUNT_BACKUP = -83, UI_CLOUD_SAVES = -84, UI_CLOUD_GALLERY = -85, UI_CLOUD_ACCOUNTS = -86, UI_CLOUD_PREVIOUS = -87, UI_CLOUD_NEXT = -88, UI_ACCOUNT_GAMES = -89, UI_ACCOUNT_MARKED = -90, UI_ACCOUNT_COMPLETE = -91, UI_ACCOUNT_ONLINE = -92, UI_SAVE_GAMES_TAB = -93, UI_SAVE_ACCOUNTS_TAB = -94, UI_FILES = -95, UI_FILES_OPEN = -96, UI_FILES_REFRESH = -97, UI_FILES_DELETE = -98, UI_ISSUES_IN = -99, UI_ISSUES_OUT = -100, UI_ISSUES_DRIVE = -101, UI_ISSUES_CLEAR = -102, UI_FILES_STORAGE = -103, UI_DOCK_DOWNLOADS = -104, UI_SAVE_LAYER = -105, UI_MEDIA_FULL = -106, UI_MEDIA_CONTROLS = -107, UI_VIDEO_PLAY = -108, UI_VIDEO_BACK = -109, UI_VIDEO_FORWARD = -110, UI_DOCK_DETAILS = -111, UI_LAN_IP = -112, UI_LAN_SHOW_IP = -113, UI_SAVE_LAYER_PREVIOUS = -114, UI_SAVE_PIN = -115, UI_SAVE_REVIEW = -116, UI_SAVE_MANAGE = -117, UI_HISTORY_TAB0 = -118, UI_HISTORY_TAB1 = -119, UI_HISTORY_TAB2 = -120, UI_HISTORY_TAB3 = -121, UI_HISTORY_TAB4 = -122, UI_MEDIA_FILTER_ALL = -123, UI_MEDIA_FILTER_PHOTOS = -124, UI_MEDIA_FILTER_VIDEOS = -125, UI_DOCK_PIN_HEADER = -126, UI_DOCK_PIN_ROW0 = -127, UI_DOCK_PIN_ROW1 = -128, UI_DOCK_PIN_ROW2 = -129, UI_DOCK_PIN_ROW3 = -130, UI_LAN_PEER_IP0 = -131, UI_LAN_PEER_ACTION0 = -137, UI_NAV0 = -143, UI_NAV_TOGGLE = -151, UI_MEDIA_FILTER_AUDIO = -152, UI_MUSIC_PARENT = -189, UI_MUSIC_ROOT = -190, UI_REST_HOLD = -153, UI_REST_RESUME = -154, UI_CLOUD_INSPECT = -170, UI_CLOUD_INSPECT_ACTION = -171, UI_CLOUD_DOWNLOAD = -172, UI_REST_SLEEP = -180, UI_REST_MUSIC = -175, UI_REST_NEXT = -176, UI_REST_PREV = -177, UI_REST_MUTE = -178, UI_REST_LOOP = -179 };
enum { UI_NOW_OPEN=-2500, UI_NOW_CLOSE=-2501, UI_NOW_PREVIOUS=-2502,
       UI_NOW_PAUSE=-2503, UI_NOW_NEXT=-2504, UI_NOW_VOLUME=-2505, UI_NOW_SEEK=-2506,
       UI_NOW_MUTE=-2507, UI_NOW_REPEAT=-2508, UI_NOW_ORDER=-2509, UI_NOW_ORDER_ROW0=-2510 };
enum { UI_REST_ROCKOLA=-241, UI_REST_VOL_DOWN=-242, UI_REST_VOL_UP=-243,
       UI_REST_ROCKOLA_CLOSE=-244, UI_REST_ROCKOLA_PARENT=-245, UI_REST_ROCKOLA_LIBRARY=-246, UI_REST_ROCKOLA_ORDER=-247,
       UI_REST_ROCKOLA_FAVORITE_0=-10000, UI_REST_ROCKOLA_EXCLUDE_0=-13000, UI_ROCKOLA_ACTION_LIMIT=2304 };
enum { UI_ROCKOLA_ROWS=5, UI_SAVE_VERSION_HISTORY=-560,UI_SAVE_LOCATION_FILTER=-561,UI_SAVE_DATE_FILTER=-562,UI_STORAGE_CACHE=-563, UI_SAVE_COPY_ACCOUNT=-564, UI_LOCAL_COPY_ACCOUNT0=-565, UI_LOCAL_COPY_CONFIRM=-577, UI_LOCAL_COPY_PREV=-578, UI_LOCAL_COPY_NEXT=-579, UI_GAME_BACKUP_RECOVERY=-580 };
enum { UI_VIDEO_RESUME=-532,UI_VIDEO_RESTART=-533,UI_ISSUE_ACTIONS=-534,UI_ISSUE_EXECUTE=-535 };
size_t ui_rockola_first(size_t cursor,size_t count);

enum { UI_KEY_LAYER = 26, UI_KEY_SHIFT, UI_KEY_ERASE, UI_KEY_SPACE, UI_KEY_SUBMIT, UI_KEY_CLOSE, UI_KEY_CLEAR, UI_KEY_SUGGEST0, UI_KEY_COUNT=UI_KEY_SUGGEST0+CC_SUGGEST_COUNT };
size_t ui_move_key(const UiView *view, int dx, int dy);
bool ui_search_suggestions_tick(UiView *view);
bool ui_search_pick(UiView *view,size_t key);
bool ui_edit_query(UiView *view, size_t key);
size_t ui_queue_live_rows(const UiView *view);
unsigned ui_dock_tabs(const UiView *view, unsigned tabs[3]);
int ui_dock_link_action(const UiView *view,int focus);
int ui_dock_link_move(const UiView *view,int focus,int dx,int dy);
enum { UI_HISTORY_IP_BASE=-23000 };
bool ui_history_toggle_ip(UiView *view,size_t ordinal);
bool ui_lan_detail_peer(const UiView *view,LanServer *peer);
size_t ui_lan_detail_ops_count(const UiView *view);
size_t ui_history_count(const UiView *view);
size_t ui_activity_count(const UiView *view);
bool ui_activity_filters_available(const UiView *view);
bool ui_activity_focus_available(const UiView *view,int focus);
int ui_activity_focus_hit(const UiView *view,int focus);
void ui_gallery_bookmark(const UiView *view);
void ui_gallery_return(const UiView *view);
void ui_files_bookmark(const UiView *view);
void ui_files_return(const UiView *view);
size_t ui_activity_ordinal(const UiView *view,size_t filtered);
void ui_activity_cycle_filter(UiView *view,bool state);
bool ui_activity_continue_available(const UiView *view,size_t raw);
size_t ui_history_send_index(const UiView *view,size_t ordinal);
enum { HISTORY_RECEIVED,HISTORY_SENT,HISTORY_PENDING,HISTORY_TAB_COUNT };
enum { HISTORY_NONE,HISTORY_OFFER,HISTORY_INCOMING,HISTORY_CLOUD,HISTORY_SEND };
enum { UI_HISTORY_PREV=-350,UI_HISTORY_NEXT=-351,UI_HISTORY_PAUSE=-352,
       UI_HISTORY_PRIORITY=-353,UI_HISTORY_CANCEL=-354,UI_HISTORY_ARCHIVE=-355,UI_HISTORY_FILTER_DEVICE=-356,UI_HISTORY_FILTER_STATE=-357,UI_HISTORY_CONTINUE=-358,UI_LAN_DETAIL_TEST=-359,UI_LAN_DETAIL_DROP=-370,UI_LAN_DETAIL_PREV=-371,UI_LAN_DETAIL_NEXT=-372 };
enum { UI_SLOT_PICK_ROW0=-4620,UI_SLOT_PICK_NEW=-4650,UI_SLOT_PICK_PREV=-4651,UI_SLOT_PICK_NEXT=-4652,UI_SLOT_PICK_ACCEPT=-4653,UI_SLOT_PICK_CANCEL=-4654 };
enum { UI_CLOUD_ACCOUNT=-2370, UI_CLOUD_ACCOUNT_CHANGE=-2371, UI_CLOUD_TZ_CYCLE=-2372, UI_CLOUD_TZ_DEC=-2373, UI_CLOUD_TZ_INC=-2374, UI_SCOPE_PREV=-3200, UI_SCOPE_NEXT=-3201, UI_SCOPE_CONFIRM=-3202, UI_CLOUD_CANCEL_PROGRESS=-3203, UI_ACCOUNT_WITHOUT_ONLINE=-3204, UI_ACCOUNT_WITH_ONLINE=-3205, UI_ACCOUNT_FAVORITE=-3206 };
int ui_history_pending_kind(const UiView *view,size_t ordinal);
bool ui_history_control_available(const UiView *view,size_t ordinal,TransferControl action);
bool ui_history_paused(const UiView *view,size_t ordinal);

unsigned ui_dock_step(const UiView *view,unsigned from,int direction);
bool ui_toggle_transfer_pin(UiView *view,int row);
int ui_preview_peer_move(const UiView *view,int focus,int dx,int dy);
int ui_preview_peer_action(const UiView *view,int focus);
unsigned ui_notch_preview_step(const UiView *view,int direction);
int ui_notch_preview_transfer_action(const UiView *view,int focus);
unsigned ui_notch_preview_transfer_bit(const UiView *view);
uint64_t ui_notch_preview_transfer_key(const UiView *view,bool header);
uint64_t ui_dock_transfer_key(const UiView *view);
size_t ui_notch_preview_transfer_count(const UiView *view);
size_t ui_notch_preview_peer_count(const UiView *view);
size_t ui_dock_transfer_count(const UiView *view);
int ui_dock_transfer_action(const UiView *view,int focus);
bool ui_dock_transfer_control(UiView *view,int action);
bool ui_dock_peer_ip(UiView *view,size_t selected,bool toggle);

bool ui_animating(const UiView *view);
void ui_animate(const UiView *view);
bool ui_video_needs_redraw(const UiView *view);

void ui_idle(const UiView *view);
bool ui_ready(void);
bool ui_accelerated(void);
/* No new file actions against a Cloud destination that is still entering. */
bool ui_cloud_entrance_active(const UiView *view);
const char *ui_backend(void);

unsigned ui_tv_height(void);
bool ui_select_theme(const char *mount, size_t index);
bool ui_select_style(const char *mount,unsigned material);
bool ui_select_appearance_choice(const char *mount,size_t choice);
const char *ui_appearance_locked_hint(size_t choice);
unsigned ui_setup_move(const SetupWizard *w,int dx,int dy);
bool ui_saved_grid_active(const UiView *view);
bool ui_saved_grid_preference(void);
bool ui_apply_saved_grid(const char *mount,bool grid);
size_t ui_saved_preview_move(bool grid,size_t cursor,int dx,int dy,int page);
enum { UI_SAVE_LAYOUT_PAGE=15, UI_SAVE_LAYOUT_EXAMPLES=18 };
enum { UI_APPEARANCE_PROFILES_PAGE=29 };
enum { UI_AP_PROFILE_UP=1u,UI_AP_PROFILE_DOWN=2u,UI_AP_PROFILE_LEFT=4u,UI_AP_PROFILE_RIGHT=8u,UI_AP_PROFILE_A=16u,UI_AP_PROFILE_B=32u };
enum { UI_SAVE_LAYOUT_CAROUSEL=-200, UI_SAVE_LAYOUT_GRID=-201, UI_SAVE_LAYOUT_APPLY=-202 };
enum { SAVE_GRID_COLUMNS=6,SAVE_GRID_ROWS=2,SAVE_GRID_SLOTS=SAVE_GRID_COLUMNS*SAVE_GRID_ROWS };
bool ui_scroll_saved_page(size_t *selected,size_t count,int dir);
size_t ui_save_grid_move(size_t selected,size_t count,int dx,int dy);
size_t ui_save_grid_page(size_t selected,size_t count,int dir);
/* Hint styles are visual only: input mappings and hardware support do not change. */
enum { UI_INPUT_SETTINGS_PAGE=14, UI_INPUT_SETTINGS_TILE=7 };
enum { UI_NOTCH_PREVIEW_PAGE=17, UI_NOTCH_PREVIEW_OPTION=8,UI_NOTCH_POPUPS_OPTION=9, UI_NOTCH_MUSIC_OPTION=10, NOTCH_PREVIEW_SCENARIOS=5 };
enum { UI_NOTCH_DEMO_PREV=-280,UI_NOTCH_DEMO_NEXT=-281,UI_NOTCH_DEMO_PLAY=-282,
       UI_NOTCH_DEMO_TAB_PREV=-283,UI_NOTCH_DEMO_TAB_NEXT=-284,UI_NOTCH_DEMO_PIN=-285,
       UI_NOTCH_DEMO_ALERT=-286,UI_NOTCH_DEMO_TEST=-287,UI_DOCK_PEER_IP=-288,
       UI_DOCK_TRANSFER_PAUSE=-289,UI_DOCK_TRANSFER_CANCEL=-290,UI_DOCK_TRANSFER_PRIORITY=-291, UI_DOCK_PEER_IP_ROW0=-292, UI_DOCK_CARD_TEST0=-360, UI_DOCK_CARD_DROP0=-364 };
enum { UI_GALLERY_PAIR=-221,UI_GALLERY_ZOOM=-222 };
enum { GALLERY_TV,GALLERY_DRC,GALLERY_TOGETHER,GALLERY_DUAL };
bool ui_gallery_dual_outputs(void);
enum { UI_LANGUAGE_PAGE=18, UI_MOVEMENT_PAGE=20, UI_MOVEMENT_TILE=10, UI_EFFECTS_PAGE=21,UI_MUSIC_CUSTOM_PAGE=22 };
enum { UI_SUPPORT_PAGE=23, UI_HELP_PAGE=24, UI_HELP_SETTINGS_TILE=13 };
/* Experimental is a distinct root page. The actual display mode lives in Appearance. */
enum { UI_EXPERIMENTAL_PAGE=26, UI_EXPERIMENTAL_TILE=14, UI_ASYM_CHOICE=1000 };
bool ui_experimental_enabled(void);
bool ui_experimental_toggle(const char *mount);
bool ui_asym_needs_restart(void);
bool ui_asym_gamepad_seen(bool available);
CcAsymMode ui_asym_presented_mode(void);
bool ui_asym_status_nav(int direction);
bool ui_asym_status_pointer(WiiPointerCursor pointer);
bool ui_asym_status_touch(int x,int y);
enum { UI_SUPPORT_OPEN=-580, UI_HELP_OPEN=-581, UI_HELP_SEARCH=-582, UI_HELP_CAT_PREV=-583,
    UI_HELP_CAT_NEXT=-584, UI_HELP_PREV=-585, UI_HELP_NEXT=-586, UI_HELP_QR=-587, UI_HELP_SCOPE=-588, UI_HELP_ROW0=-590 };
bool ui_music_custom_open(UiView *v);
void ui_music_custom_cancel(void);
bool ui_music_custom_request_exit(UiView *v,unsigned destination);
bool ui_music_custom_is_dirty(const UiView *v);
bool ui_music_custom_input(UiView *v,const char *mount,int hit,unsigned buttons);
bool ui_music_custom_slider(UiView *v,unsigned kind,unsigned percent);
#define UI_MUSIC_SLIDER_FIRST 100u
enum { UI_MC_UP=1u,UI_MC_DOWN=2u,UI_MC_LEFT=4u,UI_MC_RIGHT=8u,UI_MC_A=16u,UI_MC_B=32u,UI_MC_L=64u,UI_MC_R=128u,UI_MC_RESET=256u,UI_MC_SAVE=512u };
enum { UI_EFFECT_PREVIEW_0=-2350 };
enum { UI_REST_ORDER_OPEN=-2380, UI_REST_ORDER_0=-2381, UI_REST_ORDER_CLOSE=-2384,
       UI_REST_CONTROLLERS=-2385, UI_REST_CONTROLLER_0=-2386, UI_REST_CONTROLLER_CLOSE=-2391,
       UI_REST_DISCONNECT_ACCEPT=-2392, UI_REST_DISCONNECT_CANCEL=-2393, UI_REST_SEEK_OPEN=-2394 };
enum { UI_ONLINE_DUMP=-2480,UI_ONLINE_ACTIVE=-2481,UI_ONLINE_TARGET=-2482,UI_ONLINE_CONFIRM=-2483,UI_ONLINE_PLAN_BACK=-2484 };
enum { UPDATE_LAYER_NONE,UPDATE_LAYER_OFFER,UPDATE_LAYER_DIAGNOSTICS,UPDATE_LAYER_RECOVERY,UPDATE_LAYER_READY };
enum { UI_UP_DIAG=-3100, UI_UP_ACTION0=-3101, UI_UPDATE_NOTES_INSTALLED=-3110, UI_UPDATE_RESTART=-3111, UI_UPDATE_VERSION_PREV=-3112, UI_UPDATE_VERSION_NEXT=-3113, UI_UPDATE_NOTES_GO=-3114, UI_UPDATE_DOWNLOAD_BG=-3115, UI_UPDATE_LATER=-3116, UI_DOCK_UPDATE_NOTES=-3117, UI_DOCK_UPDATE_OPEN=-3118 };
enum { UI_DIAGNOSTICS_PAGE=28, UI_DIAGNOSTICS_SETTINGS_TILE=15, UI_DOCK_OPERATION_OPEN=-3119, UI_DOCK_MUSIC_OPEN=-3120 };
bool ui_notch_music_available(const UiView *v);
enum { UI_UPDATE_PAGE=16, UI_UPDATE_SETTINGS_TILE=8, UI_LANGUAGE_SETTINGS_TILE=9 };
enum { UI_STORAGE_BACKUPS=-610, /* -611 retired: direct NAND browsing */ UI_STORAGE_INVENTORY_ROW0=-612,
       UI_STORAGE_INVENTORY_PREV=-620, UI_STORAGE_INVENTORY_NEXT=-621, UI_STORAGE_INVENTORY_RELOAD=-622,
       UI_STORAGE_APP_UPDATES=-623 };
enum { UI_UPDATE_CHECK=-203, UI_UPDATE_INSTALL=-204, UI_UPDATE_CANCEL=-205, UI_UPDATE_EXIT=-206,
       UI_UPDATE_NOTES_UP=-207, UI_UPDATE_NOTES_DOWN=-208, UI_UPDATE_NOTES_FULL=-495, UI_MODAL_ROW0=-740 };
unsigned ui_appearance_open(void);
void ui_appearance_profiles_open(UiView *v,const char *mount);
bool ui_appearance_profiles_input(UiView *v,uint32_t buttons,int hit,const char *mount);
bool ui_drawer_enabled(void);
bool ui_drawer_frame(UiView *v,uint64_t ms);
bool ui_drawer_at(const UiView *v,int x,int y);
bool ui_drawer_pointer(UiView *v,int owner,bool first,bool down,bool lost,int x,int y,uint64_t ms);
enum { UI_DRAWER_TOGGLE=-847, UI_DEMO_FREEZE=-846 };
enum { UI_SAMPLE_ACCEPT=-820,UI_SAMPLE_DENY=-821,UI_SAMPLE_CANCEL=-822 };
enum { UI_MUSIC_REMOVE=-209, UI_MUSIC_REMOVE_ACCEPT=-210, UI_MUSIC_REMOVE_CANCEL=-211, UI_MUSIC_ADD=-212, UI_MUSIC_RESTORE=-629 };
enum { UI_LAN_PERMISSIONS_IP=-213 };
unsigned ui_update_sheet(const UiView *view);
int ui_update_primary(const UiView *view);
size_t ui_update_full_limit(const UiView *view);
void ui_update_notes_reset(void);
void ui_update_notes_step(UiView *,int);
void ui_update_notes_hold(UiView *,uint64_t,int,int,bool);
unsigned ui_alert_item_count(const UiView *view);
const UiView *ui_inbox_model(const UiView *v);
NoticeRow ui_inbox_row(const UiView *model,unsigned index);
unsigned inbox_row_capabilities(const UiView *model,NoticeRow row,unsigned index);
uint64_t ui_inbox_painted(unsigned index);
bool ui_touch_enabled(void);
unsigned ui_touch_vibration(void);
unsigned ui_controller_style(void);
bool ui_select_input_option(const char *mount,unsigned option);
int ui_workspace_section(const UiView *view);
enum { UI_CREDIT_PREVIOUS=-1250, UI_CREDIT_NEXT=-1251, UI_CREDIT_SECTION_NEXT=-1252 };
enum { UI_SETTINGS_SCROLL_UP=-680, UI_SETTINGS_SCROLL_DOWN=-681 };
void ui_settings_scroll(UiView *v,int direction);
void ui_settings_reveal(UiView *v);
bool ui_settings_root_action(size_t id);
void ui_setup_scroll_sync(UiView *v);
size_t ui_settings_move(unsigned page,size_t current,int dx,int dy);
bool ui_toggle_notch_setting(const char *mount,unsigned setting);
bool ui_dock_allows_expansion(void);
bool ui_dock_has_content(const UiView *view);
bool ui_notice_reduced_motion(void);
bool ui_toggle_tv_hd(const char *mount);

int ui_received_tab(const UiView *view);
size_t ui_settings_count(const UiView *view);

enum { UI_REST_SLEEP_KEEP=-8100,UI_REST_SLEEP_DISCONNECT=-8101,UI_REST_SLEEP_CANCEL=-8102 };
enum { UI_POWER_ALL=-8200,UI_POWER_KEEP=-8201,UI_POWER_LCD=-8202,UI_POWER_KEEP0=-8203,UI_POWER_PREFERRED=-8208 };

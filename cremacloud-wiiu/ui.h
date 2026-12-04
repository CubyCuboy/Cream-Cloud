#pragma once

#include "lan.h"
#include "send_queue.h"
#include "saves.h"

typedef enum { UI_IDLE, UI_SCANNING, UI_VERIFYING, UI_RECONNECTING } UiActivity;
enum { CONNECTION_LIMIT = LAN_MAX_SERVERS * 2 };
typedef struct { LanServer device; const char *status; } UiConnection;
enum { DOCK_LINKS, DOCK_TRANSFERS, DOCK_ALERTS };
typedef enum { TRANSFER_NONE, TRANSFER_SCOPE, TRANSFER_ACTIONS, TRANSFER_TARGETS, TRANSFER_RESULT } TransferPage;
typedef struct {
    TransferPage page;
    bool all, profile_backup, selection, received, multimedia, media_many;
    size_t selected, count;
    unsigned checked, action;
    LanServer devices[QUEUE_MAX_TARGETS];
    char message[120], media_name[160], media_path[600];
} UiTransfer;

typedef struct {
    bool cloud, drive_rename_open, saved, save_detail, save_search, hosting, queue_open, queue_detail, settings_open, multi;
    UiActivity activity;
    const char *notice, *own_ip;
    const LanServer *devices, *peer, *target, *links;
    const QueueView *queue;
    size_t count, selected, game_selected, profile_selected, key_selected, link_count, queue_selected;
    bool home, history, cloud_source, connections_open, gallery, media_detail, media_info, media_multi;
    unsigned home_selected, offer_selected, media_delete_revision;
    unsigned save_control, save_panel_choice;
    bool save_panel, received_actions, received_picker, received_more;
    unsigned lan_action, received_choice;
    size_t received_user;
    uint64_t received_start;
    bool received_images;
    bool numeric_keys;
    unsigned dock_tab;
    int dock_focus;
    size_t dock_peer;
    uint64_t save_panel_start;
    char alerts[4][128];
    unsigned alert_count, alert_selected;
    LanOffer offer;
    bool offer_open, offer_pending;
    char media_delete[120];
    unsigned verification;
    LanVerifyPhase verification_phase;
    char verification_message[124];
    UiConnection connections[CONNECTION_LIMIT];
    size_t connection_count, connection_selected;
    size_t settings_selected, music_count, marked, cache_count;
    unsigned cache_page, settings_page, delete_dialog;
    int lan_receive_progress;
    bool lan_incoming;
    uint64_t list_edge;
    char delete_notice[128];
    CacheInventory cache;
    unsigned cache_group;
    uint8_t marked_games[SAVE_GAME_LIMIT], marked_profiles[SAVE_PROFILE_LIMIT];
    char query[41], rename[41], settings_notice[120], queue_notice[100];
    UiTransfer transfer;
    unsigned animation_ms;
} UiView;

bool ui_init(const char *sd_mount);
void ui_shutdown(void);
void ui_suspend(void);
void ui_draw(const UiView *view);
bool ui_save_capture(const char *path, const UiView *view);
int ui_touch(int x, int y, const UiView *view);
enum { UI_LOCAL = -1, UI_CLOUD = -2, UI_SEARCH = -3, UI_NONE = -4,
       UI_HOST = -5, UI_STOP = -6, UI_SAVED = -7, UI_BACK = -8, UI_FIND_GAME = -9, UI_PREVIOUS = -10, UI_NEXT = -11, UI_TRANSFER = -12, UI_ALL = -13, UI_ONE = -14, UI_SEND = -15, UI_QUEUE = -16, UI_SETTINGS = -17, UI_COPY = -18, UI_PROFILE_BACKUP = -19, UI_MARK = -20, UI_QUEUE_DETAIL = -21, UI_QUEUE_LOG = -22, UI_DRIVE = -23, UI_DRIVE_REFRESH = -24, UI_DRIVE_PAGE = -25, UI_DRIVE_UNLINK = -26, UI_DRIVE_BACK = -27, UI_DRIVE_TARGET = -28, UI_DRIVE_STORAGE = -29, UI_DRIVE_REMOVE = -30, UI_DRIVE_RENAME = -31, UI_DRIVE_TRASH = -32, UI_DRIVE_SEND = -33, UI_DRIVE_UPLOAD = -34, UI_DRIVE_LOG = -35, UI_DRIVE_SLOT = -36, UI_DRIVE_GAME = -37, UI_DRIVE_EXPORT = -38, UI_CONNECTIONS = -39, UI_TEST_LINK = -40, UI_TEST_ALL = -41, UI_DROP_LINK = -42, UI_GALLERY = -43, UI_MEDIA_RECEIVED = -44, UI_MEDIA_CAPTURES = -45, UI_MEDIA_SEND = -46, UI_VERIFY_BACK = -47, UI_SEND_LAN = -48, UI_HOME = -49, UI_HISTORY = -50, UI_RECEIVED = -51, UI_MEDIA_INFO = -52, UI_MEDIA_MARK = -53, UI_MEDIA_TRASH = -54, UI_MEDIA_CLOUD = -55, UI_OFFER_ONCE = -56, UI_OFFER_SESSION = -57, UI_OFFER_ALWAYS = -58, UI_OFFER_DENY = -59, UI_DRIVE_MATCH = -60, UI_DRIVE_CLONE_ALL = -61, UI_DRIVE_CONTENTS = -62, UI_OFFER_REVIEW = -63, UI_SAVE_ORDER = -64, UI_SAVE_FAVORITES = -65, UI_SAVE_FAVORITE = -66, UI_SAVE_PANEL_PROFILES = -67, UI_DOCK_ALERTS = -68, UI_DOCK_LINKS = -69, UI_DOCK_QUEUE = -70, UI_DOCK_DISMISS = -71, UI_RECEIVED_ACTIONS = -72, UI_RECEIVED_PICK = -73, UI_RECEIVED_APPLY = -74, UI_RECEIVED_MORE = -75, UI_DOCK_PREVIOUS = -76, UI_DOCK_NEXT = -77, UI_RECEIVED_MEDIA = -78, UI_RECEIVED_INCIDENTS = -79 };

enum { UI_KEY_LAYER = 26, UI_KEY_COUNT = 30 };
size_t ui_move_key(const UiView *view, int dx, int dy);
bool ui_edit_query(UiView *view, size_t key);

bool ui_animating(const UiView *view);
void ui_animate(const UiView *view);

void ui_idle(const UiView *view);
bool ui_ready(void);
bool ui_accelerated(void);
const char *ui_backend(void);

bool ui_tv_hd(void);
bool ui_toggle_tv_hd(const char *mount);

int ui_received_tab(const UiView *view);
size_t ui_settings_count(const UiView *view);

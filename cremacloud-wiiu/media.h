#pragma once
struct CcCacheSweep;
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { MEDIA_WIDTH = 1920, MEDIA_HEIGHT = 1080 };
typedef enum { MEDIA_SCREEN_NONE, MEDIA_SCREEN_TV, MEDIA_SCREEN_DRC } MediaScreen;
typedef struct {
    char name[160], path[600];
    int64_t date;
    uint64_t bytes;
    char origin[104], channel[20];
    bool capture;
    MediaScreen screen;
    char drc_path[600],drc_name[160];
    uint64_t drc_bytes;
    int64_t drc_date;
} MediaItem;

void media_init(const char *mount);
const char *media_mime(const char *name);
bool media_playable(const char *name);
bool media_take_received(const char *channel,MediaItem *item);
void media_publish_received_backup(const char *path,const char *name,const char *origin,const char *channel);
bool media_store(const char *part, const char *name, const char *digest,const char *origin,const char *channel,uint64_t elapsed_ms);
enum { MEDIA_ANY, MEDIA_PHOTOS, MEDIA_VIDEOS, MEDIA_AUDIO, MEDIA_FILTER_COUNT };
void media_list(bool captures);
typedef enum { MEDIA_SOURCE_ALL, MEDIA_SOURCE_RECEIVED, MEDIA_SOURCE_CAPTURES } MediaSource;
void media_list_filtered(MediaSource source,unsigned filter);
MediaSource media_source(void);
unsigned media_filter(void);
void media_list_received_images(void);
void media_set_visible(bool visible);
void media_set_detail(bool detail);
void media_defer_preview(bool deferred);
bool media_tick(void);
bool media_loading(void);
bool media_work_active(void);
bool media_read_failed(void);
void media_invalidate_inbox(void);
bool media_captures(void);
size_t media_count(void);
bool media_menu_count(MediaSource source,unsigned filter,size_t *count);
const MediaItem *media_item(size_t index);
bool media_screen_file(size_t index,bool drc,MediaItem *file);
void media_select(size_t index);
size_t media_selected(void);
enum { MEDIA_GRID_PAGE = 6 };
size_t media_first_visible(void);
void media_hint_grid(size_t first);
enum { MEDIA_SEND_HISTORY = 64 };
typedef struct {
    char name[160], channel[24], destination[100];
    int64_t date;
    uint64_t bytes,elapsed_ms;
    char device_type[24],host[16];unsigned record_id;bool from_previous_session;
} MediaSendEvent;
bool media_take_sent_notice(MediaSendEvent *out);
bool media_sent_snapshot(MediaSendEvent events[MEDIA_SEND_HISTORY], size_t *count, unsigned *revision);
bool media_open_received(const MediaItem *item);
/* Ownership of a validated browser snapshot transfers on success. The
 * ordinary gallery catalogue and deletion permissions remain independent. */
bool media_open_folder(MediaItem *items,size_t count,size_t index);
void media_close_folder(void);
bool media_folder_view(void);
/* Slot-level loading distinguishes a missing album cover or failed decode
 * from an actively requested thumbnail. */
bool media_thumbnail_pending(size_t index);
bool media_clear_movement_archive(void);
/* Real failed transfer events, not notification samples; direction 1=received,
 * 2=sent, 3=general (no invented sender/receiver). */
void media_record_transfer_error(unsigned direction,const char *name,const char *channel,
    const char *origin,const char *destination,const char *device_type,const char *error);
void media_record_received_backup(const char *name,const char *origin,const char *channel,uint64_t bytes,uint64_t elapsed);
void media_record_send(const char *path,const char *name,const char *channel,const char *destination,bool offered);
void media_record_send_measured(const char *path,const char *name,const char *channel,const char *destination,bool offered,uint64_t bytes,uint64_t elapsed_ms,const char *device_type,const char *host);
const uint32_t *media_preview(unsigned *width, unsigned *height);
const uint32_t *media_drc_preview(unsigned *width,unsigned *height);
bool media_toggle(size_t index);
bool media_marked(size_t index);
size_t media_mark_count(void);
unsigned media_revision(void);
void media_clear_marks(void);
size_t media_delete_selection(bool visible_drc);
const uint32_t *media_thumbnail(size_t index, unsigned *w, unsigned *h);
/* Actual source metadata; 0 denotes unknown, never the preview dimensions. */
void media_metadata(size_t index,unsigned *duration_ms,unsigned *w,unsigned *h);
void media_resume_lookup(const MediaItem *item);
bool media_resume_busy(void);
bool media_resume_tick(void);
void media_resume_store(const MediaItem *item,int position,int duration);
bool media_resume_pending(void);
int media_resume_position(void);
void media_resume_offer(int position);

/* Only called on main thread while no media worker is active. */
bool media_cache_inventory(size_t *count,uint64_t *bytes);
bool media_cache_slice(struct CcCacheSweep *state,int group);
bool media_cache_clear(void);
void media_shutdown(void);

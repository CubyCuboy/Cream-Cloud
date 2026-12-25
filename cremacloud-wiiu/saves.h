#pragma once
struct CcCacheSweep;

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cloud_mii.h"
#include "search_suggestions.h"

enum { SAVE_GRID_COVER=58, SAVE_ICON = 96, SAVE_GAME_LIMIT = 8192, SAVE_PROFILE_LIMIT = 128 };
typedef struct {
    char name[256];
    uint32_t pixels[SAVE_ICON * SAVE_ICON];
    bool has_icon, pending_icon,cover_opaque;
    const uint32_t *grid_pixels; /* resident pre-scaled game art, never used for save data */
    char detail[96];
} SaveItem;

enum { SAVE_CACHE_GAMES, SAVE_CACHE_MIIS, SAVE_CACHE_IMAGES, SAVE_CACHE_INDEX };
typedef struct {
    size_t counts[3];
    uint64_t bytes[3];
    bool ready;
} CacheInventory;
void saves_cache_inventory(CacheInventory *inventory);
bool saves_cache_slice(struct CcCacheSweep *state,int group);
bool saves_cache_clear(unsigned kind);
bool saves_cache_writable(void);

bool saves_open(void);
void saves_catalog_preferences(const char *mount);
const char *saves_order_name(void);
bool saves_favorites_only(void);
void saves_cycle_order(const char *query);
void saves_switch_favorites(const char *query);
bool saves_game_favorite(size_t index);
bool saves_toggle_favorite(size_t index, const char *query);
bool saves_game_pinned(size_t index);
bool saves_toggle_pin(size_t *index);
bool saves_play_minutes(uint64_t title, uint32_t user, unsigned *minutes);
void saves_close(void);
size_t saves_game_count(void);
const SaveItem *saves_game(size_t index);
void saves_warm_edges(size_t first,size_t visible,size_t total);
const SaveItem *saves_game_by_title(uint64_t id);
const uint32_t *saves_account_picture(uint32_t id, const char *name);
/* Exact account avatar, freshly read from ACT or miiimg00.dat; never a guessed image. */
bool saves_cloud_avatar(uint32_t id,CloudMiiRaster *out);
bool saves_cloud_avatar_for_preview(uint32_t id,CloudMiiRaster *out,const uint8_t *verified_32px);
bool saves_poll_icons(void);
bool saves_thumbnails_loading(void);
bool saves_select_game(size_t index);
size_t saves_refresh_view_order(size_t selected);
bool saves_poll_loading(void);
bool saves_loading(void);
bool saves_background_busy(void);
size_t saves_profile_count(void);
uint32_t saves_favorite_account(void);
bool saves_toggle_favorite_account(uint32_t id);
bool saves_favorite_profile(size_t *index);
const SaveItem *saves_profile(size_t index);
bool saves_read_failed(void);


enum { SAVE_LOCATION_ALL,SAVE_LOCATION_MLC,SAVE_LOCATION_USB,SAVE_LOCATION_COUNT };
enum { SAVE_DATE_ALL,SAVE_DATE_THIS_YEAR,SAVE_DATE_OLDER,SAVE_DATE_UNKNOWN,SAVE_DATE_COUNT };
unsigned saves_location_filter(void);
unsigned saves_date_filter(void);
void saves_cycle_location(const char *query);
void saves_cycle_date(const char *query);
void saves_set_filter(const char *query);
void saves_filter_account(uint32_t id, const char *query);
void saves_prefetch_accounts(void);
bool saves_filter_busy(void);
bool saves_filter_step(void);
/* Bounded incremental lookup of already loaded titles in the active save scope. */
bool saves_search_suggestions(const char *draft,CcSearchSuggestions *out);

typedef struct {
    uint64_t title_id;
    bool usb;
    char game[256];
} SaveExport;

bool saves_export_info(size_t game, SaveExport *info);
bool saves_export_title(size_t index, SaveExport *info);
bool saves_export_account_title(size_t index, uint32_t id, SaveExport *info);
bool saves_export_selection(size_t index, SaveExport *info);
size_t saves_title_count(void);
void saves_export_title_name(SaveExport *info);
void saves_account_label(uint32_t id, char *name, size_t size);
size_t saves_accounts(uint32_t ids[12], char names[12][64]);
bool saves_export_profile(size_t index, uint32_t *id, const char **name);

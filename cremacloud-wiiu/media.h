#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { MEDIA_WIDTH = 434, MEDIA_HEIGHT = 244 };
typedef struct {
    char name[160], path[600];
    int64_t date;
    char origin[104], channel[20];
} MediaItem;

void media_init(const char *mount);
const char *media_mime(const char *name);
bool media_store(const char *part, const char *name, const char *digest,const char *origin,const char *channel);
void media_list(bool captures);
void media_list_received_images(void);
bool media_tick(void);
bool media_loading(void);
bool media_captures(void);
size_t media_count(void);
const MediaItem *media_item(size_t index);
void media_select(size_t index);
size_t media_selected(void);
size_t media_first_visible(void);
void media_record_send(const char *path,const char *name,const char *channel,const char *destination,bool offered);
const uint32_t *media_preview(unsigned *width, unsigned *height);
bool media_toggle(size_t index);
bool media_marked(size_t index);
size_t media_mark_count(void);
unsigned media_revision(void);
void media_clear_marks(void);
size_t media_delete_selection(void);
const uint32_t *media_thumbnail(size_t index, unsigned *w, unsigned *h);
void media_shutdown(void);

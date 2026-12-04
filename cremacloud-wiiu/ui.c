#include "ui.h"
#include "drive.h"
#include "media.h"
#include <time.h>
#include "third_party/qrcodegen.h"
#include "perf.h"
#include "saves.h"
#include "audio.h"

#include <SDL.h>
#include <SDL_ttf.h>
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
static const Rect launch[] = {{22, 104, 398, 104}, {434, 104, 398, 104},
    {22, 219, 398, 104}, {434, 219, 398, 104}, {22, 334, 398, 104}, {434, 334, 398, 104}};
static const Rect offer_review = {540, 132, 260, 38};
static const Rect context_saves = {36, 84, 245, 37}, context_gallery = {293, 84, 245, 37};
static const Rect context_home = {550, 84, 268, 37};
static const Rect received_tabs[]={{92,84,210,37},{322,84,210,37},{552,84,210,37}};
static const Rect received_previous={36,84,46,37}, received_next={772,84,46,37};

int ui_received_tab(const UiView *view)
{
    const DriveView *drive=drive_view();
    if (view->settings_open || view->queue_open || view->offer_open || view->delete_dialog ||
        view->transfer.page!=TRANSFER_NONE || drive->busy) return -1;
    if (view->gallery && view->received_images && !view->media_detail && !view->media_info) return 1;
    if (!view->cloud || view->drive_rename_open || drive->detail) return -1;
    return drive->page==DRIVE_RECEIVED ? 0 : drive->page==DRIVE_INCIDENTS ? 2 : -1;
}
static const Rect history_in = {36, 153, 380, 146}, history_out = {434, 153, 384, 146};
static const Rect gallery_tabs[] = {{36, 84, 385, 32}, {433, 84, 385, 32}};
static const Rect drive_entry = {687, 119, 131, 37};
static const Rect save_find = {518, 119, 157, 37};
static const Rect save_order = {228, 408, 188, 44}, save_favorites = {428, 408, 179, 44};
static const Rect save_favorite = {619, 408, 199, 44};
static const Rect search_button = { 641, 408, 177, 44 };
static const Rect queue_notch = {0, 0, WIDTH, 28};
static const Rect settings_button = {535, 34, 92, 35};
static const Rect saved_button = { 36, 408, 177, 44 };
static const Rect host_button = { 228, 408, 225, 44 };
static const Rect stop_button = { 228, 408, 225, 44 };
static const Rect drive_extra = { 465, 408, 163, 44 };
static const Rect drive_parent = {228,408,225,44};
enum { DRIVE_LIST_TOP = 210, DRIVE_LIST_STEP = 45, DRIVE_LIST_HEIGHT = 42 };
static const Rect lan_connections = { 465, 408, 163, 44 };
static const Rect drive_contents = {304, 133, 157, 38};
static const Rect drive_remove = { 645, 133, 159, 38 };
static const Rect drive_storage_button = { 470, 133, 166, 38 };
static const uint32_t background = 0xF7F0E6FF, ink = 0x2E231AFF;
static const uint32_t muted = 0x5F5347FF, accent = 0x6F4E37FF;
static const uint32_t cream = 0xFFFDF9FF, beige = 0xEDE2D4FF;
static const uint32_t border = 0xDCD0C2FF, green = 0x3E7C5BFF;
static void *frames[2];
static uint32_t frame_sizes[2];
static uint32_t canvas[WIDTH * HEIGHT];
static uint32_t *previous_canvas, *base_canvas;
static uint32_t *dock_under;
static OSTime dock_started;
static bool dock_target, dock_under_valid;
static int dock_from, dock_to;
enum { DOCK_TOP = 28, DOCK_TRAVEL = HEIGHT - DOCK_TOP, DOCK_DURATION = 230 };

static OSTime transition_start, last_present, last_tv_present;
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture, *previous_texture;
static OSTime frame_deadline;
static bool renderer_vsync;
static bool prefer_hd;
static char renderer_name[64] = "OSScreen";
#ifndef CREAM_PERF_BASELINE
typedef enum { MOTION_BAR, MOTION_NOTCH, MOTION_PACKET_OUT, MOTION_PACKET_BACK, MOTION_SKELETON, MOTION_SCAN, MOTION_FOCUS } MotionKind;
typedef struct { Rect area; uint32_t color; MotionKind kind; } Motion;
static Motion motion[16];
static size_t motion_count;
static OSTime focus_start;
static bool add_motion(Rect area, uint32_t color, MotionKind kind);
#endif
static bool tv_initialized[2];
static bool have_frame, transition_cards;
static int last_page, transition_direction;
static size_t last_focus;
enum { CAPTURE_STRIDE = (WIDTH * 3 + 3) & ~3 };
static uint8_t *capture;
static bool needs_buffers = true;
enum { BODY_FONT_PT = 16, TITLE_FONT_PT = 24 };
enum { TEXT_CACHE_SIZE = 48 };
static struct { TTF_Font *font; SDL_Surface *surface; char text[256]; } text_cache[TEXT_CACHE_SIZE];
static size_t text_cache_cursor;
static TTF_Font *body_font;
static TTF_Font *title_font;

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
        int length = snprintf(path, sizeof(path), "%s/wiiu/apps/cremacloud/ui.ttf", sd_mount);
        if (length > 0 && length < (int)sizeof(path)) custom_font = path;
    }
    body_font = open_font(custom_font, BODY_FONT_PT);
    title_font = open_font(custom_font, TITLE_FONT_PT);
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


bool ui_tv_hd(void) { return prefer_hd; }

static bool video_path(char path[256], const char *mount)
{
    if (!mount) return false;
    int n = snprintf(path, 256, "%s/cream-cloud-video.cfg", mount);
    return n > 0 && n < 256;
}

bool ui_toggle_tv_hd(const char *mount)
{
    char path[256];
    if (!video_path(path, mount)) return false;
    FILE *file = fopen(path, "w");
    if (!file) return false;
    bool ok = fputs(prefer_hd ? "SD\n" : "HD\n", file) >= 0;
    if (fclose(file) != 0 || !ok) return false;
    prefer_hd = !prefer_hd;
    return true;
}

static bool start_renderer(bool hd)
{
    window = SDL_CreateWindow("Cream Cloud", 0, 0, hd ? 1280 : WIDTH, hd ? 720 : HEIGHT, 0);
    if (window) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (renderer && (!hd || SDL_RenderSetLogicalSize(renderer, WIDTH, HEIGHT) == 0))
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                    SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
    if (texture) return true;
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    renderer = NULL;
    window = NULL;
    return false;
}

bool ui_init(const char *sd_mount)
{
    char path[256], choice[8];
    FILE *prefs = video_path(path, sd_mount) ? fopen(path, "r") : NULL;
    if (prefs) {
        prefer_hd = fgets(choice, sizeof(choice), prefs) && strncmp(choice, "HD", 2) == 0;
        fclose(prefs);
    }
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) == 0) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, prefer_hd ? "linear" : "nearest");
        if (!start_renderer(prefer_hd) && prefer_hd) start_renderer(false);
        if (texture) {
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
            SDL_RendererInfo info;
            if (SDL_GetRendererInfo(renderer, &info) == 0)
                snprintf(renderer_name, sizeof(renderer_name), "%s", info.name);
#ifndef CREAM_PERF_BASELINE
            previous_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
            if (previous_texture) SDL_SetTextureBlendMode(previous_texture, SDL_BLENDMODE_NONE);
            renderer_vsync=SDL_RenderSetVSync(renderer,1)==0;
#endif
            WHBLogPrint("Vídeo: renderizado GX2 por SDL.");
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
    WHBLogPrint("Vídeo: renderizado de respaldo OSScreen.");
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
    needs_buffers = true;
    frame_deadline = 0;
    perf_pause();
}

void ui_shutdown(void)
{
    free(previous_canvas);
    free(base_canvas);
    free(dock_under);
    dock_under = NULL;
    for (size_t i = 0; i < TEXT_CACHE_SIZE; ++i)
        if (text_cache[i].surface) SDL_FreeSurface(text_cache[i].surface);
    if (body_font) TTF_CloseFont(body_font);
    if (title_font) TTF_CloseFont(title_font);
    if (TTF_WasInit()) TTF_Quit();
    if (renderer) {
        if (previous_texture) SDL_DestroyTexture(previous_texture);
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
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
    if (y < 0 || y >= HEIGHT || width <= 0) return;
    int right = x + width;
    if (x < 0) x = 0;
    if (right > WIDTH) right = WIDTH;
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

static void pill(Rect rect, int radius, uint32_t color)
{
    for (int row = 0; row < rect.h; ++row) {
        int edge = row < radius ? radius - row - 1
            : row >= rect.h - radius ? row - rect.h + radius : 0;
        int inset = 0;
        while (inset < radius && (radius - inset) * (radius - inset) + edge * edge > radius * radius)
            ++inset;
        horizontal(rect.x + inset, rect.y + row, rect.w - 2 * inset, color);
    }
}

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

static bool draw_font(TTF_Font *font, int x, int y, int width, int height,
                      uint32_t color, const char *value)
{
    if (!font) return false;
    if (!*value) return true;
    bool cached = false;
    SDL_Surface *glyphs = NULL;
    for (size_t i = 0; i < TEXT_CACHE_SIZE; ++i) {
        if (text_cache[i].surface && text_cache[i].font == font && strcmp(text_cache[i].text, value) == 0) {
            glyphs = text_cache[i].surface;
            cached = true;
            break;
        }
    }
    if (!glyphs) {
        const SDL_Color white = {255, 255, 255, 255};
        glyphs = TTF_RenderUTF8_Solid(font, value, white);
        if (!glyphs) return false;
        if (strlen(value) < sizeof(text_cache[0].text)) {
            size_t slot = text_cache_cursor++ % TEXT_CACHE_SIZE;
            if (text_cache[slot].surface) SDL_FreeSurface(text_cache[slot].surface);
            text_cache[slot].font = font;
            text_cache[slot].surface = glyphs;
            snprintf(text_cache[slot].text, sizeof(text_cache[slot].text), "%s", value);
            cached = true;
        }
    }
    int right = glyphs->w < width ? glyphs->w : width;
    y += (height - glyphs->h) / 2;
    for (int row = 0; row < glyphs->h; ++row) {
        const uint8_t *pixels = (const uint8_t *)glyphs->pixels + row * glyphs->pitch;
        for (int column = 0; column < right;) {
            if (!pixels[column]) {
                ++column;
                continue;
            }
            int start = column++;
            while (column < right && pixels[column]) ++column;
            horizontal(x + start, y + row, column - start, color);
        }
    }
    if (!cached) SDL_FreeSurface(glyphs);
    return true;
}

static void label(int x, int y, int width, int size, uint32_t color, const char *value)
{
    if (draw_font(size == 3 ? title_font : body_font, x, y, width, 7 * size, color, value))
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

static bool contains(Rect rect, int x, int y)
{
    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

static const Rect player_controls[] = {
    {48,153,226,40},{284,153,286,40},{580,153,226,40},
    {36,207,782,39},{36,251,782,39},{36,295,782,39},
    {36,342,384,42},{434,342,384,42}
};
static const Rect appearance_resolution = {36,123,782,48};

static Rect device_row(size_t row)
{
    return (Rect){ 36, 188 + (int)row * ROW_STEP, 782, 42 };
}

static size_t visible_start(size_t selected)
{
    return selected < ROWS_SHOWN ? 0 : selected - ROWS_SHOWN + 1;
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
static const Rect transfer_button = {469, 408, 204, 44};
static const Rect send_button = {641, 408, 177, 44};

static const Rect received_arrows[] = {{515,388,72,36},{723,388,72,36}};
static Rect received_button(unsigned option) { return (Rect){515,175+(int)option*47,280,40}; }
static Rect recipient_card(unsigned slot) { return (Rect){114+(int)slot*210,208,198,133}; }

static Rect save_panel_button(unsigned choice)
{
    return (Rect){521,177 + (int)choice*50,270,43};
}

static const Rect dock_previous = {40,43,58,34}, dock_next = {756,43,58,34};
static const Rect dock_tabs[] = {{111,43,204,34},{325,43,204,34},{539,43,204,34}};
static const Rect delete_cancel = {151,280,237,44}, delete_accept = {465,280,237,44};
static const Rect dock_permission = {553,365,265,35};
static const Rect dock_drop = {226,408,175,44}, dock_drop_all = {412,408,181,44}, dock_stop = {604,408,214,44};
static const Rect dismiss_notice = {552,408,266,44};
static const Rect dock_offer = {572,91,233,35};

static Rect save_card(size_t slot)
{
    return (Rect){94 + (int)slot * 224, CAROUSEL_Y, 216, CAROUSEL_H};
}

static size_t first_save_card(size_t selected, size_t count)
{
    if (count <= CARDS_SHOWN || selected == 0) return 0;
    size_t max = count - CARDS_SHOWN;
    return selected - 1 < max ? selected - 1 : max;
}

static bool key_visible(const UiView *view, size_t key)
{
    (void)view;
    return key < UI_KEY_COUNT;
}

static Rect key_rect(size_t key)
{
    static const Rect actions[] = {{36,350,112,45},{159,350,174,45},{344,350,230,45},{585,350,233,45}};
    if (key >= UI_KEY_LAYER) return actions[key-UI_KEY_LAYER];
    size_t start = key < 10 ? 0 : key < 19 ? 10 : 19;
    int x = start == 0 ? 36 : start == 10 ? 75 : 154;
    int y = start == 0 ? 174 : start == 10 ? 228 : 282;
    return (Rect){x+(int)(key-start)*79,y,71,46};
}

size_t ui_move_key(const UiView *view, int dx, int dy)
{
    size_t best = view->key_selected;
    if (!dx && !dy) return best;
    Rect from = key_rect(best);
    int best_score = 1000000;
    for (size_t i = 0; i < UI_KEY_COUNT; ++i) {
        if (!key_visible(view,i) || i == view->key_selected) continue;
        Rect r = key_rect(i);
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
    const char *chars = view->numeric_keys ? "1234567890!?@#$%&*()-_.,:+" : "QWERTYUIOPASDFGHJKLZXCVBNM";
    return key < strlen(chars) ? chars[key] : 0;
}

bool ui_edit_query(UiView *view, size_t key)
{
    char *query = view->drive_rename_open ? view->rename : view->query;
    if (key == UI_KEY_LAYER) { view->numeric_keys = !view->numeric_keys; view->key_selected = 0; return true; }
    size_t length = strlen(query);
    if (key == UI_KEY_COUNT - 1) {
        view->save_search = false;
        return false;
    }
    if (key == UI_KEY_COUNT - 3) {
        if (!length) return false;
        query[length - 1] = 0;
        return true;
    }
    char c = key == UI_KEY_COUNT - 2 ? ' ' : key_char(view,key);
    if (!c || length + 1 >= sizeof(view->query)) return false;
    query[length] = c;
    query[length + 1] = 0;
    return true;
}

static Rect queue_row(size_t row) { return (Rect){36, 144 + (int)row * 52, 782, 48}; }

static const Rect gallery_back = {36,401,164,46}, gallery_send = {212,401,242,46};
static const Rect gallery_upload = {466,401,352,46};
static Rect gallery_arrow(Rect rect, bool detail) { if (!detail) rect.y = 216; return rect; }
static const Rect gallery_mark = {36, 123, 146, 30}, gallery_trash = {535, 123, 146, 30};
static const Rect gallery_info = {191, 123, 122, 30}, gallery_refresh = {690, 123, 128, 30};
static Rect gallery_control(Rect rect, bool detail) { if (detail) rect.y = 87; return rect; }
static Rect photo_card(size_t slot) { return (Rect){94 + (int)slot * 224, 162, 216, 180}; }

static Rect action_card(size_t index)
{
    return (Rect){36, 165 + (int)index * 64, 782, 55};
}

static Rect offer_row(size_t row) { return (Rect){115, 203 + (int)row * 43, 624, 38}; }

int ui_touch(int x, int y, const UiView *view)
{
    if (view->offer_open) {
        for (size_t i = 0; i < 4; ++i)
            if (contains(offer_row(i), x, y)) return UI_OFFER_ONCE - (int)i;
        return UI_NONE;
    }
    if (dock_started && y >= DOCK_TOP && !view->offer_open) return UI_NONE;
    if (view->offer_pending && view->queue_open && contains(dock_offer,x,y)) return UI_OFFER_REVIEW;
    if (view->offer_pending && (!view->queue_open &&
        (view->cloud && drive_view()->page == DRIVE_RECEIVED && !drive_view()->detail)) &&
        contains(offer_review,x,y)) return UI_OFFER_REVIEW;
    if (view->delete_dialog) {
        if (contains(delete_cancel,x,y)) return UI_BACK;
        if (contains(delete_accept,x,y)) return UI_DRIVE_REMOVE;
        return UI_NONE;
    }
    if (contains(queue_notch, x, y)) return UI_QUEUE;
    if (!view->queue_open && !view->settings_open && contains(settings_button, x, y) && !view->saved) return UI_SETTINGS;
    if (!view->queue_open && !view->settings_open && view->home) {
        const int hits[] = {UI_LOCAL, UI_CLOUD, UI_SAVED, UI_GALLERY, UI_RECEIVED, UI_SETTINGS};
        for (size_t i = 0; i < sizeof(hits)/sizeof(hits[0]); ++i)
            if (contains(launch[i], x, y)) return hits[i];
        return UI_NONE;
    }
    if (!view->queue_open && !view->settings_open && view->history) {
        if (contains(history_in, x, y)) return UI_RECEIVED;
        if (contains(history_out, x, y)) return UI_QUEUE;
        if (contains(host_button, x, y)) return UI_GALLERY;
        return contains(saved_button, x, y) ? UI_HOME : UI_NONE;
    }
    int inbox_tab=ui_received_tab(view);
    if (inbox_tab>=0) {
        const int tabs[]={UI_RECEIVED,UI_RECEIVED_MEDIA,UI_RECEIVED_INCIDENTS};
        for (int i=0;i<3;++i) if (contains(received_tabs[i],x,y)) return i==inbox_tab ? UI_NONE : tabs[i];
        if (contains(received_previous,x,y)) return tabs[(inbox_tab+2)%3];
        if (contains(received_next,x,y)) return tabs[(inbox_tab+1)%3];
    }
    const bool service = !view->target && !view->queue_open && !view->settings_open && !view->saved && !view->gallery &&
                         !view->connections_open && !view->drive_rename_open && view->transfer.page == TRANSFER_NONE;
    if (service && inbox_tab<0) {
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
        if (contains(saved_button, x, y)) return UI_BACK;
        if (contains(host_button,x,y)) return UI_SEARCH;
        if (contains(lan_connections,x,y)) return UI_TEST_ALL;
        if (contains(search_button,x,y)) return view->hosting || view->peer ? UI_STOP : UI_HOST;
        if (contains((Rect){646,108,172,35},x,y)) return UI_DROP_LINK;
        size_t first = visible_start(view->connection_selected);
        for (size_t row = 0; row < ROWS_SHOWN && first + row < view->connection_count+view->count; ++row)
            if (contains(device_row(row), x, y)) return (int)(first + row);
        return UI_NONE;
    }
    if (!view->saved && !view->queue_open && contains(settings_button, x, y)) return UI_SETTINGS;
    if (view->settings_open && !view->queue_open) {
        if (contains(saved_button, x, y)) return UI_BACK;
        if (!view->cache_page && view->settings_page==2) {
            for (int i=0;i<8;++i) if (contains(player_controls[i],x,y)) return i;
            return UI_NONE;
        }
        if (!view->cache_page && view->settings_page==1)
            return contains(appearance_resolution,x,y) ? 0 : UI_NONE;
        size_t first = visible_start(view->settings_selected);
        size_t count = view->cache_page == 1 ? 4 : view->cache_page == 2 ? 1 :
                       view->cache_page == 3 ? 1 : ui_settings_count(view);
        for (size_t row = 0; row < ROWS_SHOWN && first + row < count; ++row)
            if (contains(device_row(row), x, y)) return (int)(first + row);
        return UI_NONE;
    }
    if (view->queue_open) {
        if (contains(dock_previous,x,y)) return UI_DOCK_PREVIOUS;
        if (contains(dock_next,x,y)) return UI_DOCK_NEXT;
        const int tabs[] = {UI_DOCK_LINKS,UI_DOCK_QUEUE,UI_DOCK_ALERTS};
        for (size_t i = 0; i < 3; ++i)
            if (contains(dock_tabs[i],x,y)) return tabs[i];
        if (view->dock_tab == DOCK_ALERTS) {
            if (view->alert_count && contains(dismiss_notice,x,y)) return UI_DOCK_DISMISS;
            for (size_t i = 0; i < view->alert_count; ++i)
                if (contains(queue_row(i),x,y)) return (int)i;
        }
        if (view->dock_tab==DOCK_LINKS) {
            if (view->connection_count && contains(dock_permission,x,y)) return UI_SETTINGS;
            if (view->hosting && contains(dock_stop,x,y)) return UI_STOP;
            if (view->connection_count && contains(dock_drop,x,y)) return UI_DROP_LINK;
            if (view->connection_count && contains(dock_drop_all,x,y)) return UI_ALL;
            size_t first=visible_start(view->dock_peer);
            for (size_t i=0;i<ROWS_SHOWN && first+i<view->connection_count;++i)
                if (contains(queue_row(i),x,y)) return (int)(first+i);
        }
        if (view->dock_tab != DOCK_TRANSFERS) return contains(saved_button,x,y) ? UI_BACK : UI_NONE;
        if (contains(saved_button, x, y)) return UI_BACK;
        if (contains(search_button, x, y)) return UI_SEND;
        if (view->queue_detail) {
            if (contains(host_button, x, y)) return UI_QUEUE_LOG;
            return UI_NONE;
        }
        if (contains(host_button, x, y)) return UI_QUEUE_DETAIL;
        const size_t first = visible_start(view->queue_selected);
        for (size_t row = 0; row < ROWS_SHOWN && first + row < view->queue->count; ++row)
            if (contains(queue_row(row), x, y)) return (int)(first + row);
        return UI_NONE;
    }
    if (view->saved || view->transfer.page != TRANSFER_NONE) {
        if (view->save_panel && view->transfer.page == TRANSFER_NONE) {
            const int actions[] = {UI_SAVE_PANEL_PROFILES,UI_SEND_LAN,UI_DRIVE_UPLOAD,UI_BACK};
            for (unsigned i = 0; i < 4; ++i)
                if (contains(save_panel_button(i),x,y)) return actions[i];
            return UI_NONE;
        }
        const UiTransfer *t = &view->transfer;
        if (t->page != TRANSFER_NONE) {
            if (contains(saved_button, x, y)) return UI_BACK;
            if (t->page == TRANSFER_SCOPE) {
                if (contains(choice_one, x, y)) return UI_ONE;
                if (contains(choice_all, x, y)) return UI_ALL;
            } else if (t->page == TRANSFER_ACTIONS) {
                const int actions[] = {UI_COPY, UI_SEND_LAN, UI_DRIVE_UPLOAD};
                for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i)
                    if (contains(action_card(i), x, y)) return actions[i];
            } else if (t->page == TRANSFER_TARGETS) {
                if (t->checked && contains(send_button, x, y)) return UI_SEND;
                if (contains(host_button, x, y)) return UI_SEARCH;
                size_t first = visible_start(t->selected);
                for (size_t row = 0; row < ROWS_SHOWN && first + row < t->count; ++row)
                    if (contains(device_row(row), x, y)) return (int)(first + row);
            }
            return UI_NONE;
        }
        if (view->multi) {
            if (view->marked && contains(transfer_button, x, y)) return UI_TRANSFER;
        } else if (view->save_detail && saves_profile_count()) {
            if (contains(transfer_button, x, y)) return UI_TRANSFER;
            if (contains(game_find_button, x, y)) return UI_PROFILE_BACKUP;
        }
        if (view->save_search) {
            for (size_t key = 0; key < UI_KEY_COUNT; ++key)
                if (key_visible(view,key) && contains(key_rect(key), x, y)) return (int)key;
            if (contains(saved_button, x, y)) return UI_BACK;
            return UI_NONE;
        }
        if (contains(saved_button, x, y) && !view->save_detail && !view->multi) return UI_LOCAL;
        if (view->save_detail && contains(host_button, x, y)) return UI_BACK;
        if (!view->multi && !view->save_detail) {
            if (contains(save_find,x,y)) return UI_FIND_GAME;
            if (contains(save_order,x,y)) return UI_SAVE_ORDER;
            if (contains(save_favorites,x,y)) return UI_SAVE_FAVORITES;
            if (saves_game_count() && contains(save_favorite,x,y)) return UI_SAVE_FAVORITE;
        }
        if (!view->multi && !view->save_detail && contains(drive_entry, x, y)) return UI_CLOUD;
        const size_t count = view->save_detail ? saves_profile_count() : saves_game_count();
        const size_t selected = view->save_detail ? view->profile_selected : view->game_selected;
        if (selected && contains(previous_button, x, y)) return UI_PREVIOUS;
        if (selected + 1 < count && contains(next_button, x, y)) return UI_NEXT;
        const size_t first = first_save_card(selected, count);
        for (size_t slot = 0; slot < CARDS_SHOWN && first + slot < count; ++slot)
            if (contains(save_card(slot), x, y)) return (int)(first + slot);
        return UI_NONE;
    }
    if (view->gallery) {
        if (!view->received_images && !view->media_detail && contains(gallery_tabs[0], x, y)) return UI_MEDIA_RECEIVED;
        if (!view->received_images && !view->media_detail && contains(gallery_tabs[1], x, y)) return UI_MEDIA_CAPTURES;
        if (contains(gallery_back, x, y)) return UI_BACK;
        if (!view->received_images && contains(gallery_control(gallery_refresh, view->media_detail), x, y)) return UI_SEARCH;
        if (contains(gallery_control(gallery_info, view->media_detail), x, y)) return UI_MEDIA_INFO;
        if (contains(gallery_control(gallery_mark, view->media_detail), x, y)) return UI_MEDIA_MARK;
        if (contains(gallery_control(gallery_trash, view->media_detail), x, y)) return UI_MEDIA_TRASH;
        if (media_count() && contains(gallery_send,x,y)) return view->received_images ? (view->media_detail ? UI_NONE : (int)media_selected()) : UI_MEDIA_SEND;
        if (drive_view()->linked && media_count() && contains(gallery_upload, x, y)) return UI_MEDIA_CLOUD;
        size_t selected = media_selected(), count = media_count();
        if (selected && contains(gallery_arrow(previous_button,view->media_detail), x, y)) return UI_PREVIOUS;
        if (selected + 1 < count && contains(gallery_arrow(next_button,view->media_detail), x, y)) return UI_NEXT;
        if (!view->media_detail)
            for (size_t slot = 0; slot < 3; ++slot) {
                size_t index = media_first_visible() + slot;
                if (index < count && contains(photo_card(slot), x, y)) return (int)index;
            }
        return UI_NONE;
    }
    if (view->cloud) {
        if (view->drive_rename_open) {
            if (contains(saved_button,x,y)) return UI_BACK;
            for (size_t key=0; key<UI_KEY_COUNT; ++key)
                if (key_visible(view,key) && contains(key_rect(key),x,y)) return (int)key;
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
                    if (contains(received_button(i),x,y)) return view->received_more ? more[i] : primary[i];
                return UI_NONE;
            }
            if (contains(search_button,x,y)) return d->review ? UI_DRIVE : UI_RECEIVED_ACTIONS;
            if (x>=54 && x<796 && y>=230 && y<374) {
                size_t first = d->profile > 2 ? d->profile-2 : 0;
                size_t index = first+(size_t)(y-230)/48;
                if (index<d->backup.count) return (int)index;
            }
            return UI_NONE;
        }
        if (drive_can_browse_save() && contains(drive_contents,x,y)) return UI_DRIVE_CONTENTS;
        if ((d->page == DRIVE_RECEIVED || d->page == DRIVE_CLOUD || d->page == DRIVE_INCIDENTS) && contains(drive_parent,x,y)) return UI_BACK;
        if (contains(saved_button,x,y)) return UI_DRIVE;
        if (contains(search_button,x,y)) return d->page==DRIVE_INCIDENTS ? UI_DRIVE_LOG : UI_DRIVE_REFRESH;
        if (contains(host_button,x,y) && d->page != DRIVE_CLOUD && d->page != DRIVE_RECEIVED) return d->pending ? UI_DRIVE_UNLINK : UI_DRIVE_PAGE;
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
            size_t first = visible_start(d->selected);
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
    size_t first = visible_start(view->selected);
    for (size_t row = 0; row < ROWS_SHOWN && first + row < view->count; ++row)
        if (contains(device_row(row), x, y)) return (int)(first + row);
    return UI_NONE;
}

static void card(Rect rect, uint32_t edge, uint32_t fill)
{
    pill(rect, 12, edge);
    pill((Rect){rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2}, 11, fill);
    horizontal(rect.x + 14, rect.y + 2, rect.w - 28, 0xFFFFFFB0);
}

static void focus_line(Rect rect)
{
    const int radius = 12;
    for (int row = 0; row < rect.h; ++row) {
        int dy = row < radius ? radius-row : row >= rect.h-radius ? row-(rect.h-radius-1) : 0;
        int inset = dy ? radius-(int)sqrtf((float)(radius*radius-dy*dy)) : 0;
        if (row < 3 || row >= rect.h-3)
            horizontal(rect.x+inset,rect.y+row,rect.w-2*inset,accent);
        else {
            horizontal(rect.x+inset,rect.y+row,3,accent);
            horizontal(rect.x+rect.w-inset-3,rect.y+row,3,accent);
        }
    }
}

typedef enum { ICON_NONE, ICON_LAN, ICON_CLOUD, ICON_TRAY, ICON_GEAR, ICON_SEARCH, ICON_SAVE, ICON_PHOTO,
    ICON_COPY, ICON_SEND, ICON_BACK, ICON_CHECK, ICON_STOP, ICON_PLAY, ICON_INFO, ICON_TRASH, ICON_HOME,
    ICON_PHONE, ICON_TABLET, ICON_GAMEPAD, ICON_DESKTOP, ICON_NETWORK, ICON_BELL, ICON_STYLUS } Icon;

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
    case ICON_INFO:
        return (icon_circle(x,y,.5f,.5f,.43f) && !icon_circle(x,y,.5f,.5f,.34f)) ||
            icon_circle(x,y,.5f,.32f,.057f) || LINE(.5f,.50f,.5f,.71f);
    case ICON_TRASH:
        return LINE(.15f,.28f,.85f,.28f) || LINE(.38f,.14f,.62f,.14f) ||
            (BOX(.24f,.38f,.76f,.88f,.10f) && !BOX(.34f,.37f,.66f,.78f,.03f));
    case ICON_HOME:
        return LINE(.10f,.48f,.50f,.13f) || LINE(.50f,.13f,.90f,.48f) ||
            (BOX(.24f,.45f,.76f,.88f,.04f) && !BOX(.42f,.59f,.58f,.90f,.03f));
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
    enum { MAX_SIZE = 32, SAMPLES = 4 };
    static uint8_t masks[ICON_STYLUS+1][3][MAX_SIZE*MAX_SIZE];
    static bool ready[ICON_STYLUS+1][3];
    if (scale < 2 || scale > 4) return;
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
    for (int row = 0; row < size; ++row)
        for (int col = 0; col < size; ++col) {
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
    else if (!strncmp(type,"wiiu",4)) icon = ICON_GAMEPAD;
    else if (!strncmp(type,"windows",7) || !strncmp(type,"linux",5) || !strncmp(type,"mac",3))
        icon = ICON_DESKTOP;
    action_icon(x+5,y,3,icon,color);
}

static Icon shortcut_icon(const char *text)
{
    if (strstr(text, "Ajustes")) return ICON_GEAR;
    if (strstr(text, "Buscar") || strstr(text, "Actualizar")) return ICON_SEARCH;
    if (strstr(text, "Galería") || strstr(text, "Capturas")) return ICON_PHOTO;
    if (strstr(text, "Drive") || strstr(text, "Vincular")) return ICON_CLOUD;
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

static void glossy_button_state(Rect rect, bool focused)
{
    pill(rect,13,focused ? accent : 0xBCA791FF);
    pill((Rect){rect.x+2,rect.y+2,rect.w-4,rect.h-4},11,focused ? 0xCBA57FFF : 0xE6D3BFFF);
    pill((Rect){rect.x+3,rect.y+3,rect.w-6,rect.h/2+3},10,focused ? 0xE6C5A4FF : 0xF8EEE2FF);
    horizontal(rect.x+12,rect.y+4,rect.w-24,0xFFFCF8FF);
}

typedef enum {
    PAD_NONE, PAD_A, PAD_B, PAD_X, PAD_Y, PAD_L, PAD_R, PAD_ZL, PAD_ZR,
    PAD_L3, PAD_R3, PAD_PLUS, PAD_MINUS, PAD_LEFT, PAD_RIGHT, PAD_UP, PAD_DOWN, PAD_HOME, PAD_STYLUS
} PadButton;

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
    return focused ? (PadColors){0x69462FFF,0x3D281AFF,0xFFF8EBFF} :
                     (PadColors){0xFCF1E1FF,0x69462FFF,0x40271AFF};
}

static void draw_pad_button(int x,int y,PadButton button,PadColors colors)
{
    const int w=pad_width(button), h=22;
    const bool shoulder=button>=PAD_L && button<=PAD_ZR;
    const bool direction=button>=PAD_LEFT && button<=PAD_DOWN;
    if (shoulder) {
        // Rounded trigger with an arched top and a flat lower edge.
        pill((Rect){x,y,w,h},10,colors.outline);
        pill((Rect){x+1,y+1,w-2,h-2},9,colors.surface);
        horizontal(x+4,y+h-4,w-8,colors.outline);
        horizontal(x+5,y+h-3,w-10,colors.surface);
        horizontal(x+6,y+h-2,w-12,colors.outline);
    } else {
        const int radius=(button<=PAD_Y || button==PAD_L3 || button==PAD_R3) ? h/2 : 6;
        pill((Rect){x,y,w,h},radius,colors.outline);
        pill((Rect){x+1,y+1,w-2,h-2},radius-1,colors.surface);
    }

    if (button==PAD_HOME) {
        action_icon(x+3,y+3,2,ICON_HOME,colors.legend);
    } else if (button==PAD_STYLUS) {
        action_icon(x+2,y-1,3,ICON_STYLUS,colors.legend);
    } else if (button==PAD_PLUS || button==PAD_MINUS) {
        horizontal(x+6,y+10,10,colors.legend);
        horizontal(x+6,y+11,10,colors.legend);
        if (button==PAD_PLUS)
            for (int row=y+6;row<y+16;++row) horizontal(x+10,row,2,colors.legend);
    } else if (direction) {
        int cx=x+w/2, cy=y+h/2;
        if (button==PAD_LEFT || button==PAD_RIGHT) {
            int sign=button==PAD_LEFT ? -1 : 1;
            horizontal(cx-5,cy,11,colors.legend);
            horizontal(cx-5,cy+1,11,colors.legend);
            for (int step=0;step<=4;++step) {
                int px=cx+sign*(5-step);
                horizontal(px,cy-step,2,colors.legend);
                horizontal(px,cy+step,2,colors.legend);
            }
        } else {
            int sign=button==PAD_UP ? -1 : 1;
            for (int offset=-5;offset<=5;++offset) horizontal(cx,cy+offset,2,colors.legend);
            for (int step=0;step<=4;++step) {
                int py=cy+sign*(5-step);
                horizontal(cx-step,py,2,colors.legend);
                horizontal(cx+step,py,2,colors.legend);
            }
        }
    } else {
        static const char *legends[]={"","A","B","X","Y","L","R","ZL","ZR","L3","R3"};
        const char *legend=legends[button];
        int width=(int)strlen(legend)*12-2;
        if (body_font) TTF_SizeUTF8(body_font,legend,&width,NULL);
        label(x+(w-width)/2,y+4,width+1,2,colors.legend,legend);
    }
}

static size_t shortcut_buttons(const char *text,PadButton buttons[2],const char **description,char *join)
{
    const char *end=strstr(text,"  ");
    if (!end) end=text+strlen(text);
    *description=*end ? end+2 : end;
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
    }
    if (*join) {
        buttons[0]=pad_button(text,(size_t)(separator-text));
        buttons[1]=pad_button(separator+skip,(size_t)(end-separator-skip));
        return buttons[0] && buttons[1] ? 2 : 0;
    }
    buttons[0]=pad_button(text,(size_t)(end-text));
    return buttons[0] ? 1 : 0;
}

static int draw_pad_hint(int x,int y,int width,const char *text,bool focused)
{
    PadButton buttons[2];
    const char *description;
    char join;
    size_t count=shortcut_buttons(text,buttons,&description,&join);
    int badge_width=count ? pad_width(buttons[0]) : 0;
    if (count==2) badge_width+=12+pad_width(buttons[1]);
    if (!count || badge_width>width) {
        label(x,y+4,width,2,ink,text);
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

static void shortcut_state(Rect rect,const char *text,bool focused)
{
    glossy_button_state(rect,focused);
    Icon icon=shortcut_icon(text);
    PadButton buttons[2];
    const char *description;
    char join;
    size_t count=shortcut_buttons(text,buttons,&description,&join);
    if (rect.w<85 || (count==2 && rect.w<205)) icon=ICON_NONE;
    int icon_size=rect.h>=32 ? 24 : 16;
    if (icon) action_icon(rect.x+9,rect.y+(rect.h-icon_size)/2,icon_size/8,icon,accent);
    int pad=icon ? icon_size+14 : 10;
    if (!count) label(rect.x+pad,rect.y+(rect.h-14)/2,rect.w-pad-8,2,ink,text);
    else draw_pad_hint(rect.x+pad,rect.y+(rect.h-22)/2,rect.w-pad-8,text,focused);
}

static void shortcut(Rect rect, const char *text)
{
    shortcut_state(rect,text,false);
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
            else canvas[(y + row) * WIDTH + x + col] = color | 255;
        }
    }
}

static void draw_search(const UiView *view)
{
    label(36,85,782,3,ink,view->drive_rename_open ? "Cambiar nombre del slot" : "Buscar juego");
    const char *query = view->drive_rename_open ? view->rename : view->query;
    card((Rect){36,117,782,44},accent,0xD7EBE3FF);
    label(52,130,750,2,*query ? ink : muted,*query ? query :
          view->drive_rename_open ? "Escribe el nombre del slot" : "Escribe el nombre del juego");
    for (size_t key = 0; key < UI_KEY_COUNT; ++key) {
        if (!key_visible(view,key)) continue;
        Rect rect = key_rect(key);
        bool selected = key == view->key_selected;
        if (key >= UI_KEY_LAYER) {
            const char *actions[] = {view->numeric_keys ? "ABC" : "123 / #!","B  Borrar","Y  Espacio",
                                     view->drive_rename_open ? "+  Guardar" : "+  Buscar"};
            shortcut_state(rect,actions[key-UI_KEY_LAYER],selected);
        } else {
            char text[2] = {key_char(view,key),0};
            card(rect,selected ? accent : border,selected ? beige : cream);
            if (selected) focus_line(rect);
            label(rect.x+28,rect.y+14,40,2,ink,text);
        }
    }
    shortcut(saved_button,"Cerrar teclado");
    draw_pad_hint(241,420,216,"A  Pulsar tecla",false);
    draw_pad_hint(473,420,320,"Stylus  Tocar una tecla",false);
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

static void activity_line(int x, int y, int width, OSTime now);

static void format_cache_size(char *out, size_t capacity, uint64_t bytes)
{
    if (bytes < 1024) snprintf(out,capacity,"%u B",(unsigned)bytes);
    else if (bytes < 1048576) snprintf(out,capacity,"%.1f KiB",(double)bytes/1024);
    else snprintf(out,capacity,"%.2f MiB",(double)bytes/1048576);
}

static void draw_cache_settings(const UiView *view)
{
    const char *names[] = {"Juegos","Miis","Sistema","Limpiar imágenes de juegos y Miis"};
    const char *help[] = {"Reutiliza el icono de cada juego cuando vuelves a ver sus partidas.",
                          "Guarda el retrato de cada perfil y lo actualiza cuando cambia su Mii.",
                          "Recuerda títulos y resultados para acelerar las próximas búsquedas.",
                          "Elimina iconos y retratos. Conserva el catálogo y los favoritos."};
    const Icon icons[] = {ICON_GAMEPAD,ICON_PHOTO,ICON_SEARCH,ICON_TRASH};
    const bool overview = view->cache_page == 1, confirm = view->cache_page == 3;
    const size_t group = view->cache_group;
    const CacheInventory *cache = &view->cache;
    char size[40], info[128];
    uint64_t total = cache->bytes[0]+cache->bytes[1]+cache->bytes[2];
    format_cache_size(size,sizeof(size),overview ? total : group == 3 ? total-cache->bytes[2] : cache->bytes[group]);
    label(36,99,490,3,ink,overview ? "Almacenamiento en la SD" : confirm ? "Confirmar limpieza" : names[group]);
    snprintf(info,sizeof(info),"%s · %s",overview ? "Total" : "Grupo",size);
    label(565,106,255,2,accent,info);
    label(36,145,782,2,muted,overview ? "Cream Cloud guarda copias locales para cargar antes tus juegos y perfiles." : help[group]);
    size_t count = overview ? 4 : 1;
    size_t first = visible_start(view->settings_selected);
    for (size_t row = 0; row < ROWS_SHOWN && first+row<count; ++row) {
        size_t i = first+row;
        Rect r = device_row(row);
        bool focused = i == view->settings_selected;
        card(r,focused ? accent : border,focused ? beige : cream);
        if (focused) focus_line(r);
        const char *name;
        Icon icon;
        info[0] = 0;
        if (overview) {
            name = names[i]; icon = icons[i];
            if (i < 3) {
                format_cache_size(size,sizeof(size),cache->bytes[i]);
                snprintf(info,sizeof(info),"%u archivos · %s",(unsigned)cache->counts[i],size);
            }
        } else {
            name = confirm ? "Confirmar borrado" : "Limpiar esta categoría";
            icon = ICON_TRASH;
        }
        action_icon(52,r.y+9,2,icon,accent);
        label(92,r.y+12,450,2,ink,name);
        label(560,r.y+12,247,2,muted,info);
    }
    const char *hint = overview ? help[view->settings_selected] :
        confirm ? "Los guardados y favoritos se conservan. La caché se regenera al usar la app." :
        "Puedes limpiar esta categoría para recuperar espacio en la SD.";
    label(36,375,782,2,muted,!cache->ready ? "No se pudo leer toda la caché. Comprueba la SD." :
          view->settings_notice[0] ? view->settings_notice : hint);
    shortcut(saved_button,"B  Volver");
}

size_t ui_settings_count(const UiView *v)
{
    if (v->settings_page == 1 || v->settings_page==5) return 1;
    if (v->settings_page == 2) return 8;
    if (v->settings_page == 4) return v->music_count+1;
    if (v->settings_page == 3) return v->music_count;
    return 4;
}

static void draw_settings(const UiView *view)
{
    if (view->cache_page) { draw_cache_settings(view); return; }
    unsigned page=view->settings_page;
    const char *titles[]={"Configuración","Apariencia","Sonido y vibración","Agregar música","Biblioteca de música","Consentimiento LAN"};
    label(36,85,782,3,ink,titles[page]);
    if (page==1) {
        shortcut_state(appearance_resolution,ui_tv_hd() ? "Resolución de TV · HD 1280 × 720" :
            "Resolución de TV · Estándar 854 × 480",true);
        label(36,199,770,3,ink,"Temas");
        card((Rect){36,238,782,68},accent,beige);
        action_icon(54,256,3,ICON_CHECK,accent);
        label(100,258,610,2,ink,"Café con leche · Activo por defecto");
        label(52,327,740,2,muted,"Más temas próximamente");
    } else if (page==2) {
        card((Rect){36,116,782,84},border,beige);
        label(52,125,566,2,ink,audio_current());
        label(644,125,164,2,muted,audio_paused_music() ? "En pausa" : "Reproduciendo");
        const char *names[]={"Anterior",audio_paused_music() ? "Reproducir" : "Pausar","Siguiente",
            "Música","Efectos","Vibración","Biblioteca","Agregar desde la SD"};
        for (size_t i=0;i<8;++i) {
            Rect r=player_controls[i];
            shortcut_state(r,names[i],view->settings_selected==i);
            if (i>=3 && i<=5) {
                int level=audio_level(i-3);
                pill((Rect){405,r.y+17,245,6},3,border);
                if (level) pill((Rect){405,r.y+17,245*level/100,6},3,accent);
                char value[28]; snprintf(value,sizeof(value),"‹  %d%%  ›",level);
                label(680,r.y+10,132,2,ink,value);
            }
        }
    }
    if (page==1 || page==2) {
        label(36,387,782,2,muted,view->settings_notice);
        shortcut(saved_button,"B  Volver");
        label(244,423,565,2,muted,page==2 ? "← / →  Ajustar o navegar     A  Elegir" : "A  Cambiar resolución");
        return;
    }
    label(36,132,782,2,muted,page==3 ? "Elige un MP3 de la raíz de la SD." :
          page==4 ? "Selecciona una pista para reproducirla." : page==5 ? "Regla global para recibir guardados y multimedia por LAN." : "Preferencias de Cream Cloud");
    size_t first=visible_start(view->settings_selected);
    for (size_t row=0; row<ROWS_SHOWN && first+row<ui_settings_count(view); ++row) {
        size_t i=first+row;
        Rect r=device_row(row);
        bool focus=i==view->settings_selected;
        card(r,focus ? accent : border,focus ? beige : cream);
        if (focus) focus_line(r);
        const char *root[]={"Apariencia","Caché en la SD","Sonido y vibración","Consentimiento LAN"};
        const char *rules[]={"Preguntar y respetar permisos por dispositivo","Aceptar todas las recepciones LAN","Rechazar todas las recepciones LAN"};
        const char *name=page==5 ? rules[lan_global_rule()] : !page ? root[i] : page==3 ? audio_track(i) : i ? audio_track(i-1) : "Coffee Time";
        label(54,r.y+13,740,2,ink,name);
    }
    if (page==3 && !view->music_count) label(54,204,742,2,muted,"No hay MP3 en la raíz de la SD.");
    label(36,376,782,2,muted,view->settings_notice);
    shortcut(saved_button,"B  Volver");
    label(241,424,560,2,muted,page==2 ? "← / →  Ajustar nivel     A  Seleccionar" : "A  Seleccionar");
}

static void skeleton_block(Rect area)
{
    uint32_t tone = 0xE7D8C7FF;
#ifndef CREAM_PERF_BASELINE
    if (add_motion(area, tone, MOTION_SKELETON)) {
        pill(area, 6, tone);
        return;
    }
#endif
    unsigned phase = (unsigned)OSTicksToMilliseconds(OSGetSystemTime()) % 1000;
    unsigned light = (phase < 500 ? phase : 1000 - phase) / 32;
    pill(area, 6, tone + (light << 24) + (light << 16) + (light << 8));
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
    const SaveItem *game = saves_game(view->game_selected);
    Rect tile = {246-offset/3,166,216,190};
    card(tile,accent,cream);
    if (game) {
        save_icon(tile.x+(tile.w-SAVE_ICON)/2,tile.y+8,game,false,cream);
        save_title(tile,game->name);
    }
    card((Rect){505+offset,120,307,267},border,cream);
    label(521+offset,139,270,3,ink,"Acciones del juego");
    const char *actions[] = {"Ver perfiles","Enviar a LAN","Subir a la nube","Cerrar"};
    for (unsigned i = 0; i < 4; ++i) {
        Rect rect = save_panel_button(i);
        rect.x += offset;
        shortcut_state(rect,actions[i],i == view->save_panel_choice);
    }
}

static void draw_saves(const UiView *view)
{
    if (view->save_search) {
        draw_search(view);
        return;
    }
    if (view->save_panel) { draw_save_panel(view); return; }
    const bool detail = view->save_detail;
    const SaveItem *game = detail ? saves_game(view->game_selected) : NULL;
    label(36, 119, detail ? 500 : 480, 3, ink, detail ? "Perfiles con guardado" : "Partidas guardadas");
    label(36, 146, 480, 2, muted, game ? game->name :
          view->query[0] ? view->query : "Memoria de la consola y USB");
    if (!view->multi && !detail) {
        shortcut(save_find, "X  Buscar");
        shortcut_state(drive_entry,"Nube",view->save_control == (saves_game_count() ? 4u : 3u));
    }
    if (!view->multi && detail && saves_profile_count()) {
        shortcut_state(game_find_button,"Respaldar perfil",view->save_control != 0);
    }
    const size_t count = detail ? saves_profile_count() : saves_game_count();
    const size_t selected = detail ? view->profile_selected : view->game_selected;
    const bool searching = !detail && saves_filter_busy();
    const bool loading = saves_loading();
    if (!count) {
        const char *message = saves_read_failed() ? "No se pudo leer el catálogo de guardados." :
            loading ? "Cargando partidas…" : searching ? "Buscando juegos…" : detail ? "No hay perfiles para este guardado." :
            view->query[0] ? "Sin coincidencias. Pulsa X para una búsqueda nueva." :
            saves_favorites_only() ? "No hay favoritos. Selecciona Ver todos para volver." : "No se encontraron partidas guardadas.";
        if (loading || searching) {
            for (size_t slot = 0; slot < CARDS_SHOWN; ++slot) {
                Rect rect = save_card(slot);
                card(rect, border, cream);
                skeleton_card(rect, false);
            }
            label(96, 365, 660, 2, muted, message);
            if (searching && !loading) {
                Rect track = {96, 390, 663, 3};
                horizontal(track.x, track.y, track.w, border);
#ifndef CREAM_PERF_BASELINE
                if (!add_motion(track, accent, MOTION_SCAN))
#endif
                    horizontal(track.x + (int)(OSTicksToMilliseconds(OSGetSystemTime()) % 1100) *
                               (track.w - 80) / 1100, track.y, 80, accent);
            }
        } else empty_panel((Rect){36,183,782,155},MASK(pattern_saves),
                           view->query[0] ? MASK(empty_search) : MASK(empty_saves_local),
                           saves_read_failed() ? "Guardados no disponibles" :
                           view->query[0] ? "Sin resultados" : detail ? "Sin perfiles" : "Sin partidas",message);
    }
    const size_t first = first_save_card(selected, count);
    for (size_t slot = 0; slot < CARDS_SHOWN && first + slot < count; ++slot) {
        const size_t index = first + slot;
        const SaveItem *item = detail ? saves_profile(index) : saves_game(index);
        if (!item) continue;
        const bool focused = selected == index;
        const uint32_t fill = focused ? 0xF0E0D0FF : cream;
        Rect rect = save_card(slot);
        bool marked = view->multi && (detail ? view->marked_profiles[index] : view->marked_games[index]);
        card(rect, marked ? green : focused ? accent : border, marked ? 0xE2EFE5FF : fill);
        if (focused && !view->save_control) focus_line(rect);
        if (marked) label(rect.x + 14, rect.y + 14, 44, 2, green, "Sí");
        else if (!detail && saves_game_favorite(index))
            label(rect.x + 14, rect.y + 14, 44, 2, accent, "★");
        bool name_pending = !detail && item->pending_icon && strlen(item->name) == 16 &&
                            strspn(item->name, "0123456789ABCDEF") == 16;
        if (!detail && item->pending_icon) skeleton_card(rect, !name_pending);
        else save_icon(rect.x + (rect.w - SAVE_ICON) / 2, rect.y + 7, item, detail, fill);
        if (!name_pending) save_title(rect, item->name);
        if (detail && item->detail[0])
            label(rect.x + 14, rect.y + 145, rect.w - 28, 2, muted, item->detail);
        else if (focused && !view->multi && !detail)
            draw_pad_hint(rect.x+14,rect.y+140,rect.w-28,"A  Acciones",false);
    }
    if (selected) shortcut(previous_button, "<");
    if (selected + 1 < count) shortcut(next_button, ">");
    if (count) {
        char position[64];
        snprintf(position, sizeof(position), !detail && view->query[0] ? "%u / %u resultados" : "%u / %u",
                 (unsigned)selected + 1, (unsigned)count);
        if (view->multi)
            snprintf(position, sizeof(position), "%u marcados · B salir de selección", (unsigned)view->marked);
        label(97, 365, 650, 2, muted, position);
    }
    if (view->multi) {
        if (view->marked) shortcut(transfer_button, "X  Acciones");
    } else if (detail) {
        shortcut(host_button, "B  Volver a juegos");
        if (count) shortcut(transfer_button, "X  Acciones");
    } else {
        shortcut(saved_button, "B  Volver");
        char order[64];
        snprintf(order,sizeof(order),"Orden · %s",saves_order_name());
        shortcut_state(save_order,order,view->save_control == 1);
        shortcut_state(save_favorites,saves_favorites_only() ? "Ver todos" : "Favoritos",view->save_control == 2);
        if (count) shortcut_state(save_favorite,saves_game_favorite(selected) ?
            "Y  Quitar favorito" : "Y  Añadir favorito",view->save_control == 3);
    }
}

#ifndef CREAM_PERF_BASELINE
static bool add_motion(Rect area, uint32_t color, MotionKind kind)
{
    if (!renderer || capture || motion_count == sizeof(motion) / sizeof(motion[0])) return false;
    motion[motion_count++] = (Motion){area, color, kind};
    return true;
}
#endif

static void activity_line(int x, int y, int width, OSTime now)
{
    unsigned ms = (unsigned)OSTicksToMilliseconds(now);
    int position = (int)((ms % 1100) * (unsigned)(width - 58) / 1100);
    pill((Rect){x, y, width, 7}, 3, beige);
#ifndef CREAM_PERF_BASELINE
    if (add_motion((Rect){x, y, width, 7}, accent, MOTION_BAR)) return;
#endif
    pill((Rect){x + position, y, 58, 7}, 3, accent);
}

static void draw_transfer(const UiView *view)
{
    const UiTransfer *t = &view->transfer;
    const SaveItem *game = saves_game(view->game_selected);
    const SaveItem *profile = saves_profile(view->profile_selected);
    label(36, 96, 782, 3, ink, t->multimedia ? "Enviar archivo" : t->received ? "Enviar respaldo recibido" :
          t->page == TRANSFER_SCOPE ? "Elige los perfiles" : "Acciones de guardado");
    if (t->multimedia) label(36, 132, 782, 2, muted, t->media_many ? "Archivos marcados" : t->media_name);
    else if (t->received) label(36, 132, 782, 2, muted, drive_view()->backup.title);
    else if (t->profile_backup && profile) label(36, 132, 782, 2, muted, profile->name);
    else if (t->selection) {
        char text[96];
        snprintf(text, sizeof(text), "%u %s seleccionados", (unsigned)view->marked,
                 view->save_detail ? "perfiles" : "juegos");
        label(36, 132, 782, 2, muted, text);
    } else if (game) label(36, 132, 782, 2, muted, game->name);
    if (t->page == TRANSFER_SCOPE) {
        card(choice_one, t->all ? border : accent, t->all ? cream : beige);
        card(choice_all, t->all ? accent : border, t->all ? beige : cream);
        label(56, 204, 334, 3, ink, "Un perfil");
        label(453, 204, 345, 3, ink, "Todos los perfiles");
        if (profile) label(56, 252, 334, 2, muted, profile->name);
        label(453, 252, 345, 2, muted, "Incluye el guardado compartido si existe");
        draw_pad_hint(241,420,210,"A  Continuar",false);
    } else if (t->page == TRANSFER_ACTIONS) {
        const char *labels[] = {"Copiar a SD", "Enviar a LAN", "Subir a la nube"};
        const char *details[] = {"Guardar un ZIP en la tarjeta", "Elegir uno o varios dispositivos",
                                 drive_view()->linked ? "Crear un slot o subir el respaldo" : "Vincular Google Drive"};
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
        draw_pad_hint(241,420,360,"A  Elegir destino",false);
    } else if (t->page == TRANSFER_TARGETS) {
        label(36, 160, 782, 2, ink, t->multimedia ? "Marca los dispositivos que recibirán el archivo" : "Verifica y marca los dispositivos que recibirán el guardado");
        const size_t first = visible_start(t->selected);
        for (size_t row = 0; row < ROWS_SHOWN && first + row < t->count; ++row) {
            const size_t index = first + row;
            const LanServer *device = &t->devices[index];
            const bool checked = (t->checked & (1u << index)) != 0;
            Rect rect = device_row(row);
            card(rect, index == t->selected ? accent : border, checked ? 0xE1EDE1FF : cream);
            device_icon(50, rect.y + 9, device->type, accent, checked ? 0xE1EDE1FF : cream);
            label(96, rect.y + 13, 485, 2, ink, device->name);
            label(600, rect.y + 13, 130, 2, muted, device->host);
            bool verified = false;
            for (size_t i = 0; i < view->link_count; ++i)
                if (view->links[i].port == device->port && !strcmp(view->links[i].host,device->host)) verified = true;
            label(730, rect.y + 13, 75, 2, checked ? green : muted,
                  verified ? "" : "Verificar");
            if (verified) {
                card((Rect){761,rect.y+9,24,24},checked ? green : border,cream);
                if (checked) action_icon(765,rect.y+13,2,ICON_CHECK,green);
            }
        }
        if (!t->count)
            label(54, 221, 744, 2, muted, view->activity == UI_SCANNING ?
                  "Buscando dispositivos…" : "Abre Conexión LAN en Android o PC y pulsa X.");
        if (view->activity == UI_SCANNING) activity_line(36, 381, 782, OSGetSystemTime());
        else shortcut(host_button, "X  Buscar dispositivos");
        if (t->message[0]) label(36,384,782,2,muted,t->message);
        if (t->checked) shortcut(send_button, "R  Enviar");
    } else {
        card((Rect){36, 190, 782, 132}, border, cream);
        label(56, 217, 742, 2, ink, t->message);
    }
    shortcut(saved_button, "B  Volver");
}

static const char *send_state(SendState state)
{
    switch (state) {
        case PACKING: return "Preparando ZIP";
        case UPLOADING: return "Enviando";
        case SENT: return "Entregado";
        case OFFERED: return "Para descargar";
        case SEND_REJECTED: return "Rechazado";
        case SEND_FAILED: return "Error";
        case SEND_CANCELLED: return "Cancelado";
        default: return "En espera";
    }
}

static bool sending(SendState state) { return state == PACKING || state == UPLOADING; }

static void draw_connection_status(const char *status, bool linked, bool reconnecting)
{
    enum { X = 629, Y = 36, W = 176, H = 30 };
    static uint32_t pixels[W * H];
    static char previous[144];
    static bool previous_link, previous_reconnect;
    if (!capture && previous_link == linked && previous_reconnect == reconnecting &&
        !strcmp(previous,status)) {
        for (int row = 0; row < H; ++row)
            memcpy(canvas+(Y+row)*WIDTH+X,pixels+row*W,W*sizeof(uint32_t));
        return;
    }
    pill((Rect){X,Y,W,H},14,linked ? 0xE2EFE5FF : beige);
    pill((Rect){640,47,8,8},4,reconnecting ? 0xA46931FF : linked ? green : muted);
    label(656,44,141,2,ink,status);
    if (!capture) {
        for (int row = 0; row < H; ++row)
            memcpy(pixels+row*W,canvas+(Y+row)*WIDTH+X,W*sizeof(uint32_t));
        snprintf(previous,sizeof(previous),"%s",status);
        previous_link = linked;
        previous_reconnect = reconnecting;
    }
}

static void draw_notch(const UiView *view)
{
    static const char *types[] = {"android","tablet","windows","wiiu",""};
    static const uint32_t tones[] = {0x57916AFF,0x997442FF,0xC0763AFF,0x437CB5FF,0x8B65A5FF};
    unsigned connected[5] = {0};
    for (size_t i = 0; i < view->link_count; ++i) {
        const char *type = view->links[i].type;
        size_t kind = strstr(type,"tablet") || !strncmp(type,"ipad",4) ? 1 :
            !strncmp(type,"android",7) || !strncmp(type,"ios",3) ? 0 :
            !strncmp(type,"wiiu",4) ? 3 :
            !strncmp(type,"windows",7) || !strncmp(type,"linux",5) || !strncmp(type,"mac",3) ? 2 : 4;
        ++connected[kind];
    }
    const DriveView *drive = drive_view();
    int lan_percent=view->lan_receive_progress;
    bool lan_down=view->lan_incoming;
    if (lan_percent<0) for (size_t i=0;i<view->queue->count;++i)
        if (view->queue->rows[i].state==UPLOADING) { lan_percent=view->queue->rows[i].progress; break; }
    char key[160];
    snprintf(key,sizeof(key),"%u/%u/%u/%u/%u/%u/%u/%u/%zu/%zu/%zu/%u/%u/%u/%d/%u/%u",
             connected[0],connected[1],connected[2],connected[3],connected[4],
             drive->linked,drive->transfer,drive->transfer ? drive->percent : 0,
             view->queue->pending,view->queue->active,view->queue->sent,view->offer_pending,view->hosting,view->alert_count,lan_percent,lan_down,drive->downloading);
    static char previous[160];
    static uint32_t pixels[WIDTH * 28];
    if (!capture && !strcmp(key,previous)) {
        memcpy(canvas,pixels,sizeof(pixels));
        return;
    }
    pill(queue_notch,0,beige);
    label(12,6,134,2,ink,view->hosting ? "LAN (Host):" : "LAN (Cliente):");
    int x = 128;
    for (size_t i = 0; i < 5 && x < 335; ++i) if (connected[i]) {
        device_icon(x,2,types[i],tones[i],cream);
        x += 32;
        if (connected[i] > 1) {
            char count[16];
            snprintf(count,sizeof(count),"(%u)",connected[i]);
            label(x,6,42,2,ink,count);
            x += 38;
        }
    }
    if (x == 128) label(x,6,200,2,muted,"Sin dispositivos");
    pill((Rect){371,9,10,10},5,drive->linked ? green : border);
    char state[120];
    if (lan_percent>=0) {
        snprintf(state,sizeof(state),"LAN %s %d%%",lan_down ? "↓" : "↑",lan_percent);
        pill((Rect){0,0,362,28},0,beige);
        label(12,4,330,2,ink,state);
        pill((Rect){12,22,335,3},1,border);
        if (lan_percent) pill((Rect){12,22,335*lan_percent/100,3},1,accent);
    }
    if (drive->transfer) snprintf(state,sizeof(state),"Nube %s %u%%",drive->downloading ? "↓" : "↑",drive->percent);
    else snprintf(state,sizeof(state),"Nube");
    label(390,4,145,2,ink,state);
    if (drive->transfer) {
        pill((Rect){372,22,154,3},1,border);
        if (drive->percent) pill((Rect){372,22,154*drive->percent/100,3},1,green);
    }
    unsigned sent = (unsigned)view->queue->sent;
    snprintf(state,sizeof(state),"−  Dock · %u cola · %u activos · %u enviados · %u avisos",
             (unsigned)view->queue->pending,(unsigned)view->queue->active,sent,view->alert_count);
    draw_pad_hint(548,3,297,state,false);
    if (!capture) {
        memcpy(pixels,canvas,sizeof(pixels));
        snprintf(previous,sizeof(previous),"%s",key);
    }
}

static void draw_queue_detail(const UiView *view, const SendRow *row)
{
    char line[180];
    label(36, 95, 782, 3, ink, "Detalle del envío");
    card((Rect){36, 139, 782, 240}, border, cream);
    label(53, 155, 741, 2, ink, row->game);
    snprintf(line, sizeof(line), "%s · %s:%u", row->device, row->host, row->port);
    label(53, 181, 741, 2, muted, line);
    snprintf(line, sizeof(line), "%s · Intento %u · %u%%", send_state(row->state), row->attempts, row->progress);
    label(53, 207, 741, 2, ink, line);
    label(53, 231, 741, 2, muted, row->scope);
    const char *error = row->error;
    for (unsigned y = 262; *error && y <= 349; y += 19) {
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
    if (view->queue_notice[0]) label(36, 387, 782, 2, muted, view->queue_notice);
    shortcut(saved_button, "B  Volver");
    shortcut(host_button, "ZL + +  Guardar log");
    if (row->state == SEND_FAILED) shortcut(search_button, "X  Reintentar");
}

static void draw_queue(const UiView *view)
{
    const QueueView *q = view->queue;
    if (view->queue_detail && view->queue_selected < q->count) {
        draw_queue_detail(view, &q->rows[view->queue_selected]);
        return;
    }
    char text[164];
    label(36, 95, 782, 3, ink, "Cola de envíos");
    snprintf(text, sizeof(text), "%u en espera   ·   %u en curso   ·   %u entregados   ·   %u con error",
             (unsigned)q->pending, (unsigned)q->active, (unsigned)q->sent, (unsigned)q->failed);
    label(36, 124, 576, 2, muted, text);
    snprintf(text,sizeof(text),"Drive ↓ %u",drive_view()->downloaded);
    label(670,124,145,2,muted,text);
    const DriveView *drive = drive_view();
    bool show_drive = drive->transfer || drive->transfer_result[0];
    if (show_drive) {
        action_icon(38,358,2,ICON_CLOUD,accent);
        if (drive->transfer)
            snprintf(text,sizeof(text),"Google Drive · %.104s · %u%%",drive->transfer_label,drive->percent);
        else snprintf(text,sizeof(text),"Google Drive · %.122s",drive->transfer_label);
        label(76,361,735,2,ink,text);
        if (drive->transfer) {
            pill((Rect){77,390,720,6},3,border);
            if (drive->percent) pill((Rect){77,390,(int)(720 * drive->percent / 100),6},3,accent);
            else activity_line(77,387,720,OSGetSystemTime());
        } else label(76,386,735,2,ink,drive->transfer_result);
    }
    if (!q->count) {
        empty_panel((Rect){36,155,782,150},MASK(pattern_lan),MASK(empty_queue),
                    "Sin transferencias LAN","Los envíos de guardados y multimedia aparecerán aquí.");
    }
    size_t first = visible_start(view->queue_selected);
    for (size_t row = 0; row < ROWS_SHOWN && first + row < q->count; ++row) {
        size_t index = first + row;
        const SendRow *item = &q->rows[index];
        Rect rect = queue_row(row);
        card(rect, index == view->queue_selected ? accent : border, sending(item->state) ? beige : cream);
        if (index == view->queue_selected) focus_line(rect);
        device_icon(48,rect.y+13,"wiiu",accent,cream);
        action_icon(78,rect.y+15,2,ICON_SEND,accent);
        device_icon(104,rect.y+13,item->type,accent,cream);
        label(145,rect.y+7,468,2,ink,item->game);
        snprintf(text, sizeof(text), "%.79s · %s", item->device, item->host);
        label(145, rect.y + 27, 468, 2, muted, text);
        if (item->state == UPLOADING) snprintf(text, sizeof(text), "%s · %u%%", send_state(item->state), item->progress);
        else snprintf(text, sizeof(text), "%s", send_state(item->state));
        label(626, rect.y + 9, 181, 2, item->state == SENT ? green : ink, text);
        if (item->state == UPLOADING) {
            pill((Rect){626, rect.y + 33, 169, 5}, 2, border);
            int width = 4 + (int)(item->progress * 165 / 100);
            pill((Rect){626, rect.y + 33, width, 5}, 2, accent);
        } else if (item->state == PACKING) {
            activity_line(626, rect.y + 32, 169, OSGetSystemTime());
        }
    }
    if (view->queue_selected < q->count) {
        const SendRow *item = &q->rows[view->queue_selected];
        snprintf(text, sizeof(text), "%u/%u · Envío #%u · %s", (unsigned)view->queue_selected + 1,
                 (unsigned)q->count, item->batch, item->error[0] ? item->error : send_state(item->state));
        if (!show_drive) label(36, 364, 782, 2, muted, text);
        if (!show_drive) label(36, 386, 782, 2, muted, view->queue_notice[0] ? view->queue_notice : item->scope);
        shortcut(host_button, "A  Ver detalle");
        if (item->state == SEND_FAILED) shortcut(search_button, "X  Reintentar");
        else if (item->state == QUEUED || sending(item->state)) shortcut(search_button, "X  Cancelar");
    }
    shortcut(saved_button, "B  Volver");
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
    snprintf(line, sizeof(line), "%u FPS · media %u · %u us · %s", p->fps, p->average, p->frame_us, renderer_name);
    label(430, 354, 374, 2, cream, line);
    snprintf(line, sizeof(line), "CPU lógica %u · dibujo %u · present %u us", p->logic_us, p->draw_us, p->present_us);
    label(430, 371, 374, 2, cream, line);
    snprintf(line, sizeof(line), "P95 %u · P99 %u us · >16.67 ms %u/%u", p->p95_us,p->p99_us,p->late,p->samples);
    label(430, 388, 374, 2, cream, line);
    snprintf(line, sizeof(line), "Draw UI %u · texturas UI %u · tareas %u", p->draws,p->textures,p->workers);
    label(430, 405, 374, 2, cream, line);
    for (int i = 0; i < 48; ++i) {
        unsigned bar = p->trace[i] / 1900;
        if (bar > 24) bar = 24;
        for (unsigned y = 0; y < bar; ++y)
            horizontal(431 + i * 7, 446 - y, 5, p->trace[i] > 16667 ? 0xE4AD6EFF : 0x97C19EFF);
    }
}
#endif

static void draw_connections(const UiView *view)
{
    label(36, 148, 515, 2, ink, "Conexiones LAN");
    char ip[64];
    snprintf(ip, sizeof(ip), "Wii U · %s", view->own_ip[0] ? view->own_ip : "Sin IP");
    label(545, 148, 273, 2, muted, ip);
    size_t first = visible_start(view->connection_selected);
    for (size_t row = 0; row < ROWS_SHOWN && row+first < view->connection_count+view->count; ++row) {
        size_t index = row+first;
        UiConnection nearby = {0};
        const UiConnection *link;
        if (index < view->connection_count) link = &view->connections[index];
        else {
            nearby.device = view->devices[index-view->connection_count];
            nearby.status = "A para verificar";
            link = &nearby;
        }
        Rect rect = device_row(row);
        bool selected = index == view->connection_selected && !view->lan_action;
        uint32_t fill = selected ? beige : cream;
        card(rect, selected ? accent : border, fill);
        if (selected) focus_line(rect);
        device_icon(50, rect.y + 9, link->device.type, accent, fill);
        label(100, rect.y + 12, 394, 2, ink, link->device.name);
        label(498, rect.y + 12, 155, 2, muted, link->status);
        label(660, rect.y + 12, 145, 2, muted, link->device.host);
    }
    if (!view->connection_count && !view->count)
        empty_panel((Rect){36,184,782,158},MASK(pattern_lan),MASK(empty_lan),
                    view->activity==UI_SCANNING ? "Buscando dispositivos…" : "Sin dispositivos",
                    "Abre Cream Cloud en Android o Windows para conectarte.");
    if (view->activity == UI_SCANNING) activity_line(36,369,782,OSGetSystemTime());
    label(36,382,782,2,muted,view->notice);
    shortcut(saved_button,"B  Volver");
    shortcut_state(host_button,view->activity == UI_SCANNING ? "Cancelar búsqueda" : "Buscar LAN",view->lan_action == 1);
    shortcut_state(lan_connections,"Probar todas",view->lan_action == 2);
    if (view->connection_selected < view->connection_count)
        shortcut_state((Rect){646,108,172,35},"Desconectar",view->lan_action == 3);
    shortcut_state(search_button,view->hosting || view->peer ? "Apagar LAN" : "Iniciar servidor",view->lan_action == 4);
}

static void draw_gallery(const UiView *view)
{
    const bool captures = media_captures();
    if (!view->received_images && !view->media_detail) {
    card(gallery_tabs[0], border, captures || view->received_images ? beige : cream);
    card(gallery_tabs[1], border, captures || view->received_images ? cream : beige);
    action_icon(51, 92, 2, ICON_TRAY, accent);
    action_icon(448, 92, 2, ICON_PHOTO, accent);
    draw_pad_hint(77,88,240, view->received_images ? "L  Guardados" : "L  Recibidos",!captures && !view->received_images);
    draw_pad_hint(474,88,326, view->received_images ? "R  Imágenes" : "R  Capturas",captures || view->received_images);
    }
    const size_t count = media_count(), selected = media_selected();
    const MediaItem *item = media_item(selected);
    if (item) {
        if (!view->received_images) shortcut(gallery_control(gallery_mark, view->media_detail), "ZL  Marcar");
        shortcut(gallery_control(gallery_trash, view->media_detail), view->received_images ? "X  Eliminar" : "−  Eliminar");
        shortcut(gallery_control(gallery_info, view->media_detail), view->received_images ? "Y  Datos" : "A  Info");
    }
    if (!view->received_images) shortcut(gallery_control(gallery_refresh, view->media_detail), count ? "Actualizar" : "X  Actualizar");
    Rect box = view->media_detail ? (Rect){95, 123, 664, 257} : (Rect){200, 162, 454, 180};
    if (item && !view->media_detail && !view->media_info) {
        for (size_t slot = 0; slot < 3; ++slot) {
            size_t index = media_first_visible() + slot;
            if (index >= count) continue;
            const MediaItem *photo = media_item(index);
            Rect rect = photo_card(slot);
            bool chosen = media_marked(index);
            card(rect, chosen ? green : index == selected ? accent : border, chosen ? 0xE2EFE5FF : cream);
            unsigned tw, th;
            const uint32_t *thumb = media_thumbnail(index,&tw,&th);
            if (thumb) {
                int x = rect.x + (rect.w - (int)tw) / 2, y = rect.y + 14 + (106 - (int)th) / 2;
                for (unsigned row = 0; row < th; ++row) {
                    if (capture) for (unsigned col = 0; col < tw; ++col)
                        horizontal(x + col, y + row, 1, thumb[row * tw + col]);
                    else memcpy(canvas + (y + row) * WIDTH + x, thumb + row * tw, tw * sizeof(*thumb));
                }
            } else if (media_loading()) skeleton_block((Rect){rect.x + 25,rect.y + 14,166,106});
            else action_icon(rect.x + 91, rect.y + 54, 4, ICON_PHOTO, accent);
            label(rect.x + 12, rect.y + 127, rect.w - 24, 2, ink, photo->name);
            if (chosen) action_icon(rect.x + 13,rect.y + 152,2,ICON_CHECK,green);
        }
    } else if (!item && !media_loading()) {
        empty_panel((Rect){36,162,782,180},MASK(pattern_media),
                    view->received_images ? MASK(empty_received) : MASK(empty_gallery),
                    view->received_images ? "Sin imágenes recibidas" : captures ? "Sin capturas" : "Galería vacía",
                    captures ? "Las capturas de Wii U aparecerán aquí." : "Las imágenes recibidas aparecerán aquí.");
    } else {
    card(box, item && media_marked(selected) ? green : border, beige);
    unsigned w, h;
    const uint32_t *pixels = media_preview(&w, &h);
    if (pixels && !view->media_info) {
        unsigned show_w = w, show_h = h;
        if (show_h > (unsigned)box.h - 10) {
            show_h = (unsigned)box.h - 10;
            show_w = w * show_h / h;
            if (!show_w) show_w = 1;
        }
        int x = box.x + (box.w - (int)show_w) / 2, y = box.y + (box.h - (int)show_h) / 2;
        for (unsigned row = 0; row < show_h; ++row)
            for (unsigned col = 0; col < show_w; ++col) {
                uint32_t pixel = pixels[row * h / show_h * w + col * w / show_w];
                if (capture) horizontal(x + col, y + row, 1, pixel);
                else canvas[(y + row) * WIDTH + x + col] = pixel;
            }
    } else if (view->media_info && item) {
        char date[96] = "Fecha no disponible";
        struct tm local;
        time_t time = (time_t)item->date;
        if (localtime_r(&time,&local)) strftime(date,sizeof(date),"%d/%m/%Y · %H:%M",&local);
        label(box.x + 20, 216, box.w - 40, 2, ink, item->name);
        label(box.x + 20, 250, box.w - 40, 2, muted, media_mime(item->name));
        label(box.x + 20, 278, box.w - 40, 2, muted, date);
        if (!captures) {
            label(box.x+20,193,box.w-40,2,ink,item->origin[0] ? item->origin : "Origen no registrado");
            label(box.x+20,306,box.w-40,2,muted,item->channel[0] ? item->channel : "Canal no registrado");
        } else label(box.x + 20, 306, box.w - 40, 2, muted, captures ? "Captura de Wii U" : "Archivo recibido");
    } else if (media_loading()) {
        skeleton_block((Rect){box.x + 24, box.y + 25, box.w - 48, box.h - 50});
    } else {
        label(box.x + 16, 261, box.w - 32, 2, muted, count ? "Vista previa no disponible." :
               captures ? "Sin capturas en wiiu/screenshots." : "Aquí verás tus archivos recibidos.");
    }
    }
    if (selected) shortcut(gallery_arrow(previous_button,view->media_detail), "<");
    if (selected + 1 < count) shortcut(gallery_arrow(next_button,view->media_detail), ">");
    char status[166];
    if (view->media_delete[0]) snprintf(status,sizeof(status),"%s",view->media_delete);
    else if (view->received_images && item) snprintf(status,sizeof(status),"%u / %u · %.120s",(unsigned)selected+1,(unsigned)count,item->name);
    else if (item) snprintf(status,sizeof(status),"%u / %u · %u marcados · %.95s",(unsigned)selected + 1,(unsigned)count,
                            (unsigned)media_mark_count(),item->name);
    else snprintf(status,sizeof(status),"%s",view->notice);
    label(36, view->media_detail ? 382 : 358, 782, 2, muted, status);
    shortcut(gallery_back, view->media_detail ? "B  Cerrar" : "B  Volver");
    if (view->received_images && count && !view->media_detail) shortcut(gallery_send,"A  Ver imagen");
    if (!view->received_images && count) shortcut(gallery_send, "X  Enviar por LAN");
    if (!view->received_images && drive_view()->linked && count) shortcut(gallery_upload, "Y  Subir a Google Drive");
}

static void launcher_card(Rect rect, Icon icon, bool selected, const char *title, const char *line, const char *second)
{
    card(rect, selected ? accent : border, selected ? beige : cream);
    action_icon(rect.x + 18, rect.y + 17, 4, icon, accent);
    label(rect.x + 66, rect.y + 18, rect.w - 82, 3, ink, title);
    label(rect.x + 66, rect.y + 50, rect.w - 82, 2, muted, line);
    if (*second) label(rect.x + 66, rect.y + 75, rect.w - 82, 2, muted, second);
}

static void draw_launcher(const UiView *view)
{
    if (view->history) {
        launcher_card(history_in, ICON_TRAY, false, "A  Recibidos", "Abre respaldos guardados", "o restaura perfiles.");
        launcher_card(history_out, ICON_SEND, false, "X  Enviados", "Consulta la cola y el estado", "de cada envío.");
        shortcut(saved_button, "B  Inicio");
        shortcut(host_button, "Y  Galería");
        return;
    }
    launcher_card(launch[0], ICON_LAN, view->home_selected == 0, "LAN", "Conecta celulares, tabletas y PC", "para compartir guardados y fotos.");
    launcher_card(launch[1], ICON_CLOUD, view->home_selected == 1, "Nube", "Vincula Google Drive para", "guardar y recuperar copias.");
    launcher_card(launch[2], ICON_SAVE, view->home_selected == 2, "Guardados", "Explora partidas y perfiles de la consola.", "");
    launcher_card(launch[3], ICON_PHOTO, view->home_selected == 3, "Multimedia", "Explora archivos recibidos y capturas.", "");
    launcher_card(launch[4], ICON_TRAY, view->home_selected == 4, "Recibidos",
                  view->offer_pending ? "Hay una transferencia por revisar." : "Consulta los respaldos que llegaron.", "");
    launcher_card(launch[5], ICON_GEAR, view->home_selected == 5, "Ajustes", "Configura la aplicación.", "");
}

static void draw_received_overlay(const UiView *view, const DriveView *drive)
{
    shortcut(saved_button,"B  Cancelar");
    if (view->received_picker) {
        uint32_t ids[12];
        char names[12][64];
        size_t count = saves_accounts(ids,names);
        card((Rect){35,121,783,265},border,cream);
        label(54,139,725,3,ink,"Elegir cuenta de destino");
        label(54,176,725,2,muted,"Selecciona la cuenta local que recibirá este guardado.");
        if (count) for (unsigned slot = 0; slot < 3; ++slot) {
            if (slot != 1 && count <= 2 && slot == 0) continue;
            if (slot != 1 && count == 1) continue;
            size_t index = (view->received_user+count+slot-1)%count;
            Rect rect = recipient_card(slot);
            card(rect,slot == 1 ? accent : border,slot == 1 ? 0xE6C5A4FF : beige);
            small_picture(rect.x+75,rect.y+9,48,saves_account_picture(ids[index],names[index]),ICON_INFO);
            label(rect.x+14,rect.y+67,170,2,ink,names[index]);
            unsigned minutes;
            char time[55];
            if (saves_play_minutes(drive->backup.title_id,ids[index],&minutes))
                snprintf(time,sizeof(time),"%u h %u min",minutes/60,minutes%60);
            else snprintf(time,sizeof(time),"Sin horas registradas");
            label(rect.x+14,rect.y+94,170,2,muted,time);
        }
        if (count > 1) { shortcut(previous_button,"<"); shortcut(next_button,">"); }
        if (count) shortcut(search_button,"A  Continuar");
    } else {
        unsigned elapsed = (unsigned)OSTicksToMilliseconds(OSGetSystemTime()-view->received_start);
        int offset = elapsed >= 200 ? 0 : (int)(200-elapsed)*300/200;
        card((Rect){498+offset,125,320,258},accent,cream);
        label(515+offset,144,280,3,ink,view->received_more ? "Más opciones" : "Acciones del respaldo");
        const char *actions[] = {"Elegir cuenta de destino","Restaurar perfiles coincidentes","Enviar a LAN","Subir a la nube"};
        const char *more[] = {"Actualizar slot","Exportar ZIP",drive->usb ? "Destino: USB" : "Destino: consola","Quitar copia local"};
        for (unsigned i = 0; i < 2; ++i) {
            Rect arrow = received_arrows[i];
            arrow.x += offset;
            shortcut(arrow,i ? "→" : "←");
        }
        label(636+offset,398,70,2,muted,view->received_more ? "2 / 2" : "1 / 2");
        for (unsigned i = 0; i < 4; ++i) {
            Rect rect = received_button(i);
            rect.x += offset;
            shortcut_state(rect,view->received_more ? more[i] : actions[i],view->received_choice == i);
        }
    }
}

static void draw_page(const UiView *view)
{
#ifndef CREAM_PERF_BASELINE
    if (!capture) motion_count = 0;
#endif
    const bool reconnecting = view->activity == UI_RECONNECTING;
    const DriveView *drive = drive_view();
    const bool cloud_status = view->cloud || ((view->saved || view->gallery) && view->cloud_source);
    const bool linked = cloud_status ? drive->linked : view->peer != NULL;
    const char *status = cloud_status ? (linked ? "Drive vinculado" : "Vincular Drive") :
                        reconnecting ? "Reconectando" : linked ? "Conectado" : "No conectado";
    char text[144];

    for (int y = 0; y < HEIGHT; ++y) horizontal(0, y, WIDTH, background);
    paint_theme_mask(MASK(pattern_app),0,0,background,accent,true);
    card((Rect){36, 29, 782, 44}, border, cream);
    const char *title = view->queue_open ? "Cola" : view->settings_open && view->cache_page ? "Caché" : view->settings_open ? "Ajustes" : view->home ? "Cream Cloud" :
        view->transfer.page ? "Transferir" : view->gallery ? (view->media_info ? "Información" : view->media_detail ? "Visor" : view->received_images ? "Imágenes recibidas" : "Galería") :
        view->saved ? (view->save_detail ? "Perfiles" : "Guardados") : view->history ? "Actividad" :
        view->cloud ? (drive->page == DRIVE_RECEIVED ? "Recibidos" : drive->page == DRIVE_INCIDENTS ? "Incidencias" : "Nube") :
        view->connections_open ? "Conexiones" : view->target ? "Verificación" : "LAN";
    const char *subtitle = view->queue_open ? "Estado de envíos" : view->settings_open && view->cache_page ? "Memoria de la SD" : view->settings_open ? "Preferencias" : view->home ? "0.5 Alpha" :
        view->transfer.page ? "Perfiles y destinos" : view->gallery ? (media_captures() ? "Capturas de Wii U" : "Multimedia recibida") :
        view->saved ? (view->save_detail ? "Cuentas con partida" : "Juegos y perfiles") :
        view->history ? "Recibidos y enviados" : view->cloud ? (drive->page == DRIVE_RECEIVED ? "Copias y restauración" :
        drive->page == DRIVE_INCIDENTS ? "Historial de errores" : "Google Drive") :
        view->target ? "Ping y SHA-256" : "Dispositivos locales";
    label(54, 34, 166, 3, ink, title);
    label(54, 56, 166, 2, muted, subtitle);
    draw_notch(view);
    if (!view->saved && !view->queue_open) {
        card(settings_button, border, beige);
        action_icon(settings_button.x + 34, settings_button.y + 6, 3, ICON_GEAR, accent);
    }
    if (!cloud_status && view->link_count > 1) {
        snprintf(text, sizeof(text), "%u conectados", (unsigned)view->link_count);
        status = text;
    }
    draw_connection_status(status,linked,reconnecting && !cloud_status);
    if (drive->transfer && !view->offer_open) {
        char operation[96];
        snprintf(operation,sizeof(operation),"%.72s · %u%%",drive->transfer_label,drive->percent);
        pill((Rect){235,35,295,32},11,beige);
        label(245,42,275,2,ink,operation);
        if (drive->percent) horizontal(246,63,273*(int)drive->percent/100,green);
        else activity_line(245,64,275,OSGetSystemTime());
    }
    if (view->offer_open) {
        card((Rect){81, 90, 692, 300}, accent, cream);
        label(115, 108, 624, 3, ink, "¿Recibir este archivo?");
        snprintf(text, sizeof(text), "%.75s · %s", view->offer.device, view->offer.address);
        label(115, 147, 624, 2, muted, text);
        label(115, 172, 624, 2, ink, view->offer.file);
        const char *actions[] = {"Aceptar una vez", "Aceptar durante esta sesión", "Aceptar siempre", "Cancelar"};
        for (size_t i = 0; i < 4; ++i) {
            Rect row = offer_row(i);
            if (i == view->offer_selected) pill(row, 12, 0xEAD9C8FF);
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
    int inbox_tab=ui_received_tab(view);
    if (inbox_tab>=0) {
        shortcut(received_previous,"L");
        shortcut(received_next,"R");
        const char *tabs[]={"Guardados","Multimedia","Incidencias"};
        for (int i=0;i<3;++i) shortcut_state(received_tabs[i],tabs[i],i==inbox_tab);
    }
    if (inbox_tab<0 && !view->target && !view->connections_open && !view->saved && !view->gallery &&
        view->transfer.page == TRANSFER_NONE && !view->drive_rename_open) {
        bool ready = view->cloud ? (drive_view()->linked || drive_view()->page == DRIVE_RECEIVED) && !drive_view()->detail && !drive_view()->pending : view->link_count != 0;
        if (ready) {
            bool library = view->cloud && drive_view()->page == DRIVE_CLOUD;
            shortcut_state(context_saves,library ? "Guardado nube" : "L  Guardados",library && !drive_cloud_media());
            shortcut_state(context_gallery,view->cloud && drive_view()->page == DRIVE_RECEIVED ? "R  Imágenes" : library ? "Galería" : view->cloud ? "R  Galería" : "Y  Galería",library && drive_cloud_media());
        }
        if (!view->cloud) shortcut(context_home,"Inicio");
    }
    if (view->saved || view->transfer.page != TRANSFER_NONE) {
        if (view->transfer.page != TRANSFER_NONE) draw_transfer(view);
        else draw_saves(view);
        return;
    }

    if (view->gallery) { draw_gallery(view); return; }

    if (view->connections_open && !view->target) { draw_connections(view); return; }
    if (view->cloud) {
        if (view->drive_rename_open) { draw_search(view); return; }
        const DriveView *d = drive_view();
        Rect drive_panel=d->detail ? (Rect){36,133,782,242} : (Rect){36,128,782,266};
        card(drive_panel,border,cream);
        if (!d->pending && !d->detail) {
            ThemeMask pattern=d->page==DRIVE_CLOUD ? (drive_cloud_media() ? MASK(pattern_media) : MASK(pattern_drive)) : MASK(pattern_saves);
            container_pattern(pattern,drive_panel,cream);
        }
        const char *pages[] = {"ZIP en la SD", "Google Drive", "Recibidos", "Incidencias"};
        if (d->detail) {
            const SaveItem *game = saves_game_by_title(d->backup.title_id);
            small_picture(54, 143, 46, game && game->has_icon ? game->pixels : NULL, ICON_SAVE);
            label(111, 145, 220, 3, ink, d->backup.title);
            char profiles[48];
            snprintf(profiles,sizeof(profiles),"%u %s",(unsigned)d->backup.count,
                     d->backup.count == 1 ? "perfil" : "perfiles");
            label(111, 170, 220, 2, muted, profiles);
        } else {
            label(54, 143, drive_name_available() || drive_can_browse_save() ? 240 : 535, 3, ink,
                  d->pending ? "Vincular Google Drive" :
                  d->page == DRIVE_CLOUD && d->linked ? (d->folder[0] ? d->folder : drive_cloud_media() ? "Galería de Drive" : "Guardado nube") : pages[d->page]);
        }
        if (drive_can_browse_save()) shortcut(drive_contents, "ZL  Ver archivos");
        if (d->page == DRIVE_RECEIVED && !d->detail && view->offer_pending) {
            shortcut(offer_review,"Y  Revisar solicitud");
            char pending[180];
            snprintf(pending,sizeof(pending),"Pendiente · %.65s · %.85s",view->offer.device,view->offer.file);
            label(54,185,732,2,accent,pending);
        }
        if (d->page == DRIVE_INCIDENTS && d->count && !d->busy && !d->review) {
            const char *detail = d->restore.message[0] && !d->selected ? d->restore.message : d->details[d->selected];
            label(54,185,732,2,muted,detail);
        } else if (!d->detail && d->page == DRIVE_CLOUD && d->folder[0]) {
            label(54,187,741,2,muted,d->status);
        } else if (!(d->page == DRIVE_RECEIVED && !d->detail && view->offer_pending))
            label(54, d->detail ? 206 : 185, d->detail ? 390 : 732, 2, muted, d->status);
        if (d->pending) {
            label(54, 240, 525, 2, ink, d->url);
            label(54, 275, 525, 3, accent, d->code);
            label(54, 311, 525, 2, muted, "Escanea el QR o abre la dirección e introduce el código.");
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
            size_t first = d->profile > 2 ? d->profile - 2 : 0;
            for (size_t i = first; i < d->backup.count && i < first + 3; ++i) {
                Rect entry = {54, 230 + (int)(i-first)*48, 742, 42};
                card(entry, i == d->profile ? accent : border, i == d->profile ? beige : cream);
                const uint32_t *face = saves_account_picture(d->backup.profiles[i].id,d->backup.profiles[i].name);
                small_picture(62,entry.y+4,34,face,ICON_INFO);
                label(104, entry.y+7, 676, 2, ink, d->backup.profiles[i].name);
                char map[130];
                snprintf(map, sizeof(map), "%s%s", d->include[i] ? "Destino: " : "Omitir · ",
                         d->target_labels[i][0] ? d->target_labels[i] : "Sin destino");
                label(104, entry.y+25, 676, 1, muted, map);
            }
        } else {
            size_t first = visible_start(d->selected);
            for (size_t i = first; i < d->count && i < first + ROWS_SHOWN; ++i) {
                Rect entry = {54, DRIVE_LIST_TOP + (int)(i-first)*DRIVE_LIST_STEP, 742, DRIVE_LIST_HEIGHT};
                card(entry, i == d->selected ? accent : border, i == d->selected ? beige : cream);
                const SaveItem *game = d->page == DRIVE_CLOUD ? saves_game_by_title(d->title_ids[i]) : NULL;
                bool folder=d->page==DRIVE_CLOUD && (d->kinds[i]==DRIVE_FOLDER || d->kinds[i]==DRIVE_SAVE_FOLDER);
                if (d->page==DRIVE_INCIDENTS) {
                    action_icon(64,entry.y+8,3,ICON_BELL,accent);
                    if (i==d->selected) focus_line(entry);
                } else if (folder) {
                    pill((Rect){65,entry.y+8,16,9},3,accent);
                    pill((Rect){65,entry.y+14,33,19},4,accent);
                } else small_picture(65,entry.y+4,32,game && game->has_icon ? game->pixels : NULL,
                                      d->page==DRIVE_CLOUD && d->kinds[i]==DRIVE_MEDIA ? ICON_PHOTO : ICON_SAVE);
                label(116, entry.y + (d->details[i][0] ? 6 : 16), 660, 2, ink, d->files[i]);
                if (d->details[i][0]) label(116, entry.y + 23, 660, 2, muted, d->details[i]);
            }
            if (!d->count) {
                if (d->busy) {
                    label(54,245,730,2,muted,"Cargando…");
                    skeleton_block((Rect){54,273,580,20});
                } else if (d->page==DRIVE_CLOUD) {
                    bool media=drive_cloud_media();
                    empty_panel((Rect){54,216,746,129},media ? MASK(pattern_media) : MASK(pattern_drive),
                                !d->linked ? MASK(empty_drive) : media ? MASK(empty_media_drive) : MASK(empty_saves_drive),
                                !d->linked ? "Drive sin vincular" : media ? "Sin multimedia" : "Sin guardados en la nube",
                                !d->linked ? "Vincula tu cuenta para acceder a Drive." :
                                media ? "Aquí aparecerán las imágenes y capturas que subas." : "Sube un respaldo para crear un slot.");
                } else {
                    bool received=d->page==DRIVE_RECEIVED;
                    bool incidents=d->page==DRIVE_INCIDENTS;
                    empty_panel((Rect){54,216,746,129},MASK(pattern_saves),
                                received ? MASK(empty_received) : incidents ? MASK(empty_alerts) : MASK(empty_saves_local),
                                received ? "Sin respaldos recibidos" : incidents ? "Sin incidencias" : "Sin respaldos en la SD",
                                received ? "Los respaldos que recibas aparecerán aquí." : incidents ? "" : "Puedes crear uno en Guardados.");
                }
            }
        }
        if (d->detail) {
            if (view->received_actions || view->received_picker) draw_received_overlay(view,d);
            else {
                shortcut(saved_button,d->review ? "B  Cancelar" : "B  Volver");
                if (!d->busy && d->backup.count)
                    shortcut(search_button,d->review ? (d->create_profile ? "A  Crear partida" : "A  Restaurar") : "A  Acciones");
            }
        } else if (!d->pending) {
            if (d->page == DRIVE_CLOUD || d->page == DRIVE_RECEIVED || d->page == DRIVE_INCIDENTS) shortcut(drive_parent,"B  Volver");
            const char *actions[] = {"A  Subir ZIP", "A  Descargar", "A  Abrir", "A  Reintentar"};
            if (d->page < DRIVE_RECEIVED && !d->linked) shortcut(saved_button, "A  Vincular");
            else if (d->count && !d->busy && d->page == DRIVE_CLOUD && d->kinds[d->selected] == DRIVE_FOLDER)
                shortcut(saved_button, "A  Abrir carpeta");
            else if (d->count && !d->busy && d->page == DRIVE_CLOUD && d->kinds[d->selected] == DRIVE_MEDIA)
                shortcut(saved_button, "A  Descargar");
            else if (d->count && !d->busy && d->page == DRIVE_CLOUD && d->kinds[d->selected] == DRIVE_SAVE_FOLDER)
                shortcut(saved_button, "A  Abrir respaldo");
            else if (d->count && !(d->page == DRIVE_CLOUD && (d->kinds[d->selected] == DRIVE_FILE || d->kinds[d->selected] == DRIVE_MEDIA || d->kinds[d->selected] == DRIVE_SAVE_FOLDER))) shortcut(saved_button, d->slot_source ?
                d->slot_review ? "A  Conservar otros" : "A  Elegir slot" :
                d->page == DRIVE_INCIDENTS && d->restore.pending && d->selected == 0 ? "A  Recuperar" : actions[d->page]);
            if (d->page == DRIVE_LOCAL) shortcut(host_button, "← / →  Vistas de Drive");
            if (!d->busy && d->page!=DRIVE_INCIDENTS && !(d->page == DRIVE_CLOUD && drive_cloud_media())) shortcut(search_button, "X  Actualizar");
            if (d->slot_review) shortcut(drive_storage_button, "ZL + +  Reemplazar");
            else if (d->page == DRIVE_LOCAL && d->linked && d->count && !d->busy)
                shortcut(drive_storage_button, "ZL + +  Actualizar slot");
            if (drive_name_available()) {
                if (!drive_cloud_media()) shortcut(drive_storage_button, "Renombrar");
                shortcut(drive_remove, "Y  Eliminar");
            }
            if (d->page == DRIVE_INCIDENTS) {
                if (d->count) {
                    shortcut(drive_extra,"Y  Cancelar");
                    shortcut(search_button,"X  Guardar log");
                }
            } else if (d->linked && d->page != DRIVE_CLOUD && d->page != DRIVE_RECEIVED) shortcut(drive_extra, "−  Desvincular");
        } else shortcut(host_button, "−  Cancelar");
    } else {
        if (view->target) {
            uint32_t state_color = view->verification == 1 ? green : view->verification == 2 ? 0x9B563AFF : accent;
            card((Rect){36, 145, 782, 205}, state_color, cream);
            label(56, 164, 730, 3, ink, view->verification == 1 ? "Verificación completada" :
                  view->verification == 2 ? "La prueba no se completó" : "Verificando conexión…");
            device_icon(122, 225, "wiiu_app", accent, cream);
            device_icon(690, 225, view->target->type, accent, cream);
            pill((Rect){171,234,505,4},2,view->verification == 1 ? green : border);
            if (!view->verification) {
                const char *phase[] = {"Buscando respuesta al ping", "Verificando el paquete SHA-256", "Confirmando el enlace mutuo"};
                label(245,199,400,2,muted,phase[view->verification_phase]);
            }
            if (!view->verification) {
            unsigned phase = view->animation_ms % 1200;
            int outgoing = (int)(phase * 502 / 1200);
#ifndef CREAM_PERF_BASELINE
            if (!add_motion((Rect){171, 231, 511, 9}, accent, MOTION_PACKET_OUT))
#endif
                pill((Rect){171 + outgoing, 231, 9, 9}, 4, accent);
#ifndef CREAM_PERF_BASELINE
            if (!add_motion((Rect){163, 242, 511, 9}, green, MOTION_PACKET_BACK))
#endif
                pill((Rect){665 - outgoing, 242, 9, 9}, 4, green);
            } else pill((Rect){349, 220, 151, 29}, 14, state_color);
            if (view->verification) label(371, 227, 119, 2, cream, view->verification == 1 ? "SHA-256 OK" : "Revisar enlace");
            label(106, 270, 180, 2, ink, "Wii U");
            label(106, 294, 180, 2, muted, "Este dispositivo");
            label(474, 270, 310, 2, ink, view->target->name);
            label(474, 294, 310, 2, muted, view->target->host);
            if (view->verification_message[0]) label(36, 376, 782, 2, muted, view->verification_message);
            shortcut(saved_button, view->verification ? "B  Volver" : "B  Cancelar");
            return;
        } else {
            label(36, 148, 278, 2, ink, "Dispositivos cercanos");
            if (view->own_ip[0]) {
                snprintf(text, sizeof(text), "Wii U · %s:%u", view->own_ip, LAN_DEFAULT_PORT);
                label(537, 148, 281, 2, muted, text);
            }
            size_t first = visible_start(view->selected);
            for (size_t row = 0; row < ROWS_SHOWN && first + row < view->count; ++row) {
                size_t index = first + row;
                const LanServer *device = &view->devices[index];
                Rect rect = device_row(row);
                bool selected = index == view->selected;
                uint32_t fill = selected ? 0xF0E0D0FF : cream;
                card(rect, selected ? accent : border, fill);
                if (selected) focus_line(rect);
                device_icon(50, rect.y + 9, device->type, accent, fill);
                label(100, rect.y + 12, 435, 2, ink, device->name);
                if (link_known(view, device)) label(540, rect.y + 12, 112, 2, green, "Conectado");
                label(660, rect.y + 12, 145, 2, muted, device->host);
            }
            if (!view->count) {
                empty_panel((Rect){36,188,782,146},MASK(pattern_lan),MASK(empty_lan),
                            view->activity==UI_SCANNING ? "Buscando dispositivos…" : "Sin dispositivos",
                            "Abre Cream Cloud en Android o Windows.");
            }
        }

        if (view->notice && *view->notice) label(36, 382, 782, 2, muted, view->notice);
        if (view->activity == UI_SCANNING && !view->target)
            activity_line(641, 396, 177, OSGetSystemTime());
        if (active(view))
            shortcut(stop_button, "-  Apagar conexión");
        else
            shortcut(host_button, "ZL + +  Iniciar servidor");
        shortcut(lan_connections, "R  Conexiones");
        if (!view->target) shortcut(search_button, view->activity == UI_SCANNING ? "X  Cancelar" : "X  Buscar LAN");
    }
}

static void present(OSScreenID screen)
{
    const bool tv = screen == SCREEN_TV;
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
            for (unsigned y = 0; y < HEIGHT; ++y)
                memcpy(work + y * stride, canvas + y * WIDTH, WIDTH * sizeof(uint32_t));
        }
        DCFlushRange(work, frame_bytes);
    } else {
        OSScreenClearBufferEx(screen, background);
        for (unsigned y = 0; y < HEIGHT; ++y) {
            for (unsigned x = 0; x < WIDTH; ++x) {
                uint32_t color = canvas[y * WIDTH + x];
                if (color == background) continue;
                if (!tv) OSScreenPutPixelEx(screen, x, y, color);
                else for (unsigned dy = y * 4 / 3; dy < (y + 1) * 4 / 3; ++dy)
                    for (unsigned dx = x * 4 / 3; dx < (x + 1) * 4 / 3; ++dx)
                        OSScreenPutPixelEx(screen, dx + 71, dy + 40, color);
            }
        }
        DCFlushRange(frames[screen], frame_sizes[screen]);
    }
    OSScreenFlipBuffersEx(screen);
}

static void draw_dock(const UiView *view)
{
#ifndef CREAM_PERF_BASELINE
    if (!capture) motion_count = 0;
#endif
    pill((Rect){0,DOCK_TOP,WIDTH,DOCK_TRAVEL},0,0xBAAB9BFF);
    card((Rect){20,DOCK_TOP,WIDTH-40,438},accent,cream);
    draw_notch(view);
    shortcut(dock_previous,"L");
    shortcut(dock_next,"R");
    const char *tabs[] = {"Conexiones","Transferencias","Notificaciones"};
    const Icon icons[] = {ICON_LAN,ICON_SEND,ICON_BELL};
    const size_t counts[] = {view->link_count,view->queue->count,view->alert_count};
    for (unsigned i = 0; i < 3; ++i) {
        Rect rect = dock_tabs[i];
        glossy_button_state(rect,view->dock_tab == i);
        if (view->dock_focus == (int)i) focus_line(rect);
        action_icon(rect.x+10,rect.y+5,3,icons[i],accent);
        label(rect.x+39,rect.y+9,rect.w-77,2,ink,tabs[i]);
        char count[12];
        snprintf(count,sizeof(count),"%u",(unsigned)counts[i]);
        pill((Rect){rect.x+rect.w-35,rect.y+7,28,20},8,accent);
        label(rect.x+rect.w-31,rect.y+9,24,2,cream,count);
    }
    if (view->dock_tab == DOCK_LINKS) {
        char info[180];
        snprintf(info,sizeof(info),"LAN · %s · %u en línea",view->hosting ? "Host" : "Cliente",(unsigned)view->link_count);
        label(36,92,500,3,ink,info);
        snprintf(info,sizeof(info),"IP de Wii U: %s",view->own_ip && *view->own_ip ? view->own_ip : "Sin dirección");
        label(36,123,520,2,muted,info);
        size_t count = view->connection_count;
        size_t selected = count && view->dock_peer >= count ? count-1 : view->dock_peer;
        size_t first = visible_start(selected);
        for (size_t row = 0; row < ROWS_SHOWN && first+row < count; ++row) {
            size_t index = first+row;
            const UiConnection *link = &view->connections[index];
            Rect rect = queue_row(row);
            card(rect,index == selected ? accent : border,beige);
            device_icon(48,rect.y+10,link->device.type,accent,cream);
            label(90,rect.y+6,465,2,ink,link->device.name);
            snprintf(info,sizeof(info),"%s:%u · %s",link->device.host,link->device.port,link->device.type);
            label(90,rect.y+25,465,2,muted,info);
            label(580,rect.y+15,220,2,ink,link->status);
        }
        if (!count) empty_panel((Rect){36,152,782,150},MASK(pattern_lan),MASK(empty_lan),
                                "Sin dispositivos conectados","Los dispositivos de esta sesión aparecerán aquí.");
        if (count) {
            snprintf(info,sizeof(info),"Dispositivo %u de %u · ↑ / ↓ para recorrer",
                     (unsigned)selected+1,(unsigned)count);
            label(38,376,503,2,muted,info);
            const char *rules[]={"Preguntar","Aceptar","Rechazar"};
            snprintf(info,sizeof(info),"A  %s",rules[lan_device_rule(&view->connections[selected].device)]);
            shortcut(dock_permission,info);
        }
        shortcut(saved_button,"B  Cerrar");
        if (count) {
            shortcut(dock_drop,"X  Desconectar");
            shortcut(dock_drop_all,"Y  Todos");
        }
        if (view->hosting) shortcut(dock_stop,"Apagar servidor");
    } else if (view->dock_tab == DOCK_ALERTS) {
        label(36,95,300,3,ink,"Notificaciones");
        if (!view->alert_count) empty_panel((Rect){36,152,782,150},MASK(pattern_saves),MASK(empty_alerts),
                                            "Sin notificaciones","Aquí aparecerán los avisos y las solicitudes.");
        for (unsigned i = 0; i < view->alert_count; ++i) {
            Rect row = queue_row(i);
            bool selected = i == view->alert_selected;
            card(row,selected ? accent : border,selected ? beige : cream);
            action_icon(50,row.y+12,3,ICON_BELL,accent);
            label(83,row.y+15,712,2,ink,view->alerts[i]);
            if (selected) focus_line(row);
        }
        shortcut(saved_button,"B  Cerrar");
        if (view->alert_count) shortcut(dismiss_notice,"X  Eliminar aviso");
    } else draw_queue(view);
    if (view->offer_pending) shortcut(dock_offer,"R  Revisar solicitud");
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
    if (dock_target != view->queue_open) {
        dock_from = dock_offset(now);
        dock_target = view->queue_open;
        dock_to = dock_target ? 0 : DOCK_TRAVEL;
        dock_started = now;
        dock_under_valid = false;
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
    if (!dock_under) {
        if (dock_target) draw_dock(view);
        else draw_page(view);
        return;
    }
    if (!dock_under_valid) {
        draw_page(view);
        memcpy(dock_under,canvas,sizeof(canvas));
        dock_under_valid = true;
    }
    draw_dock(view);
    size_t visible = (size_t)(DOCK_TRAVEL-offset)*WIDTH;
    memmove(canvas+DOCK_TOP*WIDTH,canvas+(DOCK_TOP+offset)*WIDTH,visible*sizeof(uint32_t));
    memcpy(canvas+DOCK_TOP*WIDTH+visible,dock_under+DOCK_TOP*WIDTH+visible,
           (size_t)offset*WIDTH*sizeof(uint32_t));
#ifndef CREAM_PERF_BASELINE
    motion_count = 0;
#endif
}

static void draw_screen(const UiView *view)
{
    draw_scene(view);
    if (view->list_edge) {
        unsigned ms=(unsigned)OSTicksToMilliseconds(OSGetSystemTime()-view->list_edge);
        if (ms<160) {
            int width=120*(160-ms)/160;
            pill((Rect){427-width/2,395,width,4},2,accent);
        }
    }
    if (!view->delete_dialog) return;
    card((Rect){124,148,606,202},accent,cream);
    label(151,169,540,3,ink,"¿Eliminar elemento?");
    const char *messages[]={"","Se eliminará la selección multimedia de la SD.",
        "El respaldo de Drive se moverá a la papelera.","Se eliminará la copia local de Recibidos.",
        "El aviso se quitará del dock."};
    label(151,226,548,2,muted,messages[view->delete_dialog]);
    shortcut(delete_cancel,"B  Cancelar");
    shortcut(delete_accept,"A  Eliminar");
#ifndef CREAM_PERF_BASELINE
    motion_count=0;
#endif
}

static int page_id(const UiView *view)
{
    if (view->settings_open) return 21;
    if (view->home) return 50;
    if (view->history) return 51;
    if (view->transfer.page != TRANSFER_NONE) return 6 + view->transfer.page;
    if (view->saved) {
        if (view->save_search) return 5;
        if (!view->save_detail && saves_filter_busy()) return 13;
        return view->multi ? (view->save_detail ? 12 : 11) : view->save_detail ? 4 : 3;
    }
    if (view->cloud) {
        const DriveView *drive = drive_view();
        if (view->drive_rename_open) return 28;
        return drive->detail ? 29 : drive->pending ? 30 : 31 + (int)drive->page;
    }
    if (view->gallery) return 40 + media_captures();
    if (view->target) return 2;
    if (view->connections_open) return 14;
    return 0;
}

static size_t page_focus(const UiView *view, int page)
{
    if (page == 3 || page == 11) return view->game_selected;
    if (page == 4 || page == 12) return view->profile_selected;
    if (page == 5 || page == 28) return view->key_selected;
    if (page == 14) return view->connection_selected;
    if (page == 20) return view->queue_selected;
    if (page == 21) return view->settings_selected;
    return page == 0 ? view->selected : 0;
}

static unsigned transition_elapsed(OSTime now)
{
    return transition_start ? (unsigned)OSTicksToMilliseconds(now - transition_start) : 180;
}

bool ui_animating(const UiView *view)
{
    bool busy = (view->saved && (saves_loading() || saves_thumbnails_loading() || saves_filter_busy())) || (view->gallery && media_loading()) || (view->target && !view->verification) || view->activity == UI_SCANNING;
    OSTime now = OSGetSystemTime();
    unsigned interval = busy || transition_start || dock_started ? 24 : 65;
        bool transfer_animation = view->queue_open && view->dock_tab == DOCK_TRANSFERS &&
        (view->queue->active || (drive_view()->transfer && !drive_view()->percent));
    return (busy || transition_start || dock_started || transfer_animation) &&
           now - last_present >= (OSTime)OSMillisecondsToTicks(interval);
}

static void slide(unsigned elapsed)
{
    if (elapsed >= 180) return;
    int remaining = 180 - (int)elapsed;
    int distance = transition_cards ? 86 : 34;
    int shift = distance * remaining * remaining / (180 * 180);
    if (!shift) return;
    int left = transition_cards ? 94 : 0, width = transition_cards ? 664 : WIDTH;
    int top = transition_cards ? CAROUSEL_Y : 84;
    int bottom = transition_cards ? CAROUSEL_Y + CAROUSEL_H : HEIGHT;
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
    OSTime now = OSGetSystemTime();
    int page = page_id(view);
    size_t focus = page_focus(view, page);
    bool cards = page == last_page && (page == 3 || page == 4 || page == 11 || page == 12) && focus != last_focus;
    if (have_frame && (page != last_page || cards)) {
        if (!previous_canvas) previous_canvas = malloc(sizeof(canvas));
        if (!base_canvas) base_canvas = malloc(sizeof(canvas));
    }
    if (have_frame && previous_canvas && base_canvas && (page != last_page || cards)) {
        memcpy(previous_canvas, canvas, sizeof(canvas));
        transition_start = now;
        transition_cards = cards;
        transition_direction = (cards ? focus > last_focus : page > last_page) ? 1 : -1;
    } else if (!have_frame) {
        transition_start = 0;
    }
    last_page = page;
    last_focus = focus;
    const bool busy = (view->saved && (saves_loading() || saves_thumbnails_loading() || saves_filter_busy())) || (view->gallery && media_loading()) || (view->target && !view->verification) || view->activity == UI_SCANNING || view->queue->active;
    if (redraw || busy || dock_started) {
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
    if (renderer) {
        SDL_UpdateTexture(texture, NULL, canvas, WIDTH * (int)sizeof(uint32_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        OSTime before_present = OSGetSystemTime();
        SDL_RenderPresent(renderer);
        perf_frame(start, before_present, 1, 1);
        have_frame = true;
        last_present = OSGetSystemTime();
        return;
    }
    OSTime before_present = OSGetSystemTime();
    if (frames[SCREEN_DRC]) present(SCREEN_DRC);
    if (frames[SCREEN_TV] && (!frames[SCREEN_DRC] || !have_frame || settling ||
        (!busy && !transition_start) || now - last_tv_present >= (OSTime)OSMillisecondsToTicks(65))) {
        present(SCREEN_TV);
        last_tv_present = now;
    }
    perf_frame(start, before_present, 0, 0);
    have_frame = true;
    last_present = OSGetSystemTime();
}

#ifdef CREAM_PERF_BASELINE
bool ui_ready(void) {return true;}
void ui_draw(const UiView *view) { draw_frame(view, true); }
void ui_animate(const UiView *view) { draw_frame(view, false); }

void ui_idle(const UiView *view)
{
    (void)view;
    if (!renderer || !have_frame || !ProcUIInForeground()) return;
    if (OSGetSystemTime() - last_present < (OSTime)OSMillisecondsToTicks(32)) return;
    OSTime start = OSGetSystemTime();
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    OSTime before = OSGetSystemTime();
    SDL_RenderPresent(renderer);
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

static unsigned draw_motions(OSTime now)
{
    unsigned ms = (unsigned)OSTicksToMilliseconds(now);
    unsigned draws = 0;
    for (size_t i = 0; i < motion_count; ++i) {
        const Motion *m = &motion[i];
        SDL_Rect r = {m->area.x, m->area.y, m->area.w, m->area.h};
        if (m->kind == MOTION_SKELETON) {
            unsigned phase = ms % 1000;
            unsigned light = (phase < 500 ? phase : 1000 - phase) / 32;
            SDL_SetRenderDrawColor(renderer, 231 + light, 216 + light, 199 + light, 255);
            SDL_Rect body = {r.x + 3, r.y + 2, r.w - 6, r.h - 4};
            SDL_RenderFillRect(renderer, &body);
            ++draws;
            continue;
        }
        if (m->kind == MOTION_FOCUS) {
            unsigned elapsed = focus_start ? (unsigned)OSTicksToMilliseconds(now - focus_start) : 220;
            if (elapsed >= 220) continue;
            int expansion = r.w < 64 ? r.w : 64;
            r.w = 28 + (expansion - 28) * (int)elapsed / 220;
        } else if (m->kind == MOTION_BAR || m->kind == MOTION_NOTCH || m->kind == MOTION_SCAN) {
            unsigned length = m->kind == MOTION_BAR ? 58 : m->kind == MOTION_SCAN ? 80 : 44;
            r.x += (int)((ms % 1100) * (r.w - length) / 1100);
            r.w = (int)length;
        } else {
            unsigned phase = ms % 1200;
            if (m->kind == MOTION_PACKET_BACK) phase = 1199 - phase;
            r.x += (int)(phase * (r.w - 9) / 1200);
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

static unsigned copy_scene(OSTime now)
{
    if (!transition_start || !previous_texture) {
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        return 1;
    }
    unsigned elapsed = (unsigned)OSTicksToMilliseconds(now - transition_start);
    unsigned duration = transition_cards ? 165u : 240u;
    if (elapsed >= duration) {
        transition_start = 0;
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        return 1;
    }
    float t = (float)(duration - elapsed) / duration;
    int shift = (int)((transition_cards ? 86 : 34) * t * t * t);
    if (!shift) { SDL_RenderCopy(renderer, texture, NULL, NULL); return 1; }
    SDL_Rect zone = {transition_cards ? 94 : 0, transition_cards ? CAROUSEL_Y : 84,
                     transition_cards ? 664 : WIDTH, transition_cards ? CAROUSEL_H : HEIGHT - 84};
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
    SDL_RenderCopy(renderer, texture, &current, &current_dst);
    SDL_RenderCopy(renderer, previous_texture, &old, &old_dst);
    return draws;
}

static void gpu_frame(const UiView *view, bool redraw)
{
    OSTime start = OSGetSystemTime();
    if (!ProcUIInForeground()) return;
    if (needs_buffers) {
        needs_buffers = false;
        have_frame = false;
        redraw = true;
    }
#ifdef CREAM_PERF
    static OSTime next_overlay;
    if (perf_enabled() && start >= next_overlay) {
        next_overlay = start + OSMillisecondsToTicks(500);
        redraw = true;
    }
#endif
    if ((redraw || dock_started) && view) {
        int page = page_id(view);
        size_t focus = page_focus(view, page);
        bool cards = page == last_page && (page == 3 || page == 4 || page == 11 || page == 12) && focus != last_focus;
        bool library_switch = page != last_page && (page == 3 || last_page == 3 ||
            page == 13 || last_page == 13 || page == 40 || page == 41 || last_page == 40 || last_page == 41);
        if (library_switch) transition_start = 0;
        if (!library_switch && previous_texture && have_frame && (page != last_page || cards)) {
            SDL_Texture *swap = texture;
            texture = previous_texture;
            previous_texture = swap;
            transition_start = start;
            transition_cards = cards;
            transition_direction = (cards ? focus > last_focus : page > last_page) ? 1 : -1;
        } else if (!have_frame) transition_start = 0;
        if (page != last_page || focus != last_focus) focus_start = start;
        last_page = page;
        last_focus = focus;
        draw_screen(view);
#ifdef CREAM_PERF
        draw_perf();
#endif
        SDL_UpdateTexture(texture, NULL, canvas, WIDTH * (int)sizeof(uint32_t));
    }
    unsigned draws = copy_scene(start) + draw_motions(start);
    OSTime before_present = OSGetSystemTime();
    SDL_RenderPresent(renderer);
    perf_frame(start, before_present, draws, previous_texture ? 2 : 1);
    have_frame = true;
    last_present = OSGetSystemTime();
    if (!renderer_vsync) advance_frame(start);
}

void ui_draw(const UiView *view)
{
    if (renderer) gpu_frame(view, true);
    else draw_frame(view, true);
}

void ui_animate(const UiView *view)
{
    if (renderer) gpu_frame(view, false);
    else draw_frame(view, false);
}

void ui_idle(const UiView *view)
{
    // Keep presenting the cached scene so display pacing also works on static pages.
    if (renderer && (have_frame || needs_buffers) && ui_ready()) gpu_frame(view,false);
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
    const size_t bytes = CAPTURE_STRIDE * HEIGHT;
    capture = calloc(1, bytes);
    if (!capture) return false;
    draw_screen(view);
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

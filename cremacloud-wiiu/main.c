#include "lan.h"
#include "ui.h"
#include "drive.h"
#include "media.h"
#include "perf.h"
#include "saves.h"
#include "send_queue.h"
#include "audio.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>

#include <arpa/inet.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <curl/curl.h>
#include <nn/ac/ac_c.h>
#include <stdio.h>
#include <string.h>
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <proc_ui/procui.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>
#include <whb/sdcard.h>

enum { HEARTBEAT_MS = 5000 };
static unsigned char data[4097];

static const char *device_label(const LanServer *server)
{
    if (!strcmp(server->type, "windows_cemu")) return "PC";
    if (!strcmp(server->type, "android_cemu")) return "Android";
    if (!strcmp(server->type, "wiiu_app") || !strcmp(server->type, "wiiu_plugin")) return "Wii U";
    return "LAN";
}

static bool find_manual_host(LanServer *server, char *test_path, size_t path_size)
{
    const char *mount = WHBGetSdCardMountPath();
    char config_path[256];
    snprintf(config_path, sizeof(config_path), "%s/wiiu/apps/cremacloud/host.txt", mount);
    snprintf(test_path, path_size, "%s/wiiu/apps/cremacloud/prueba.txt", mount);

    FILE *config = fopen(config_path, "r");
    if (!config) return false;
    char host[64];
    bool read = fgets(host, sizeof(host), config) != NULL;
    fclose(config);
    if (!read) return false;

    struct in_addr address;
    host[strcspn(host, "\r\n")] = '\0';
    if (inet_pton(AF_INET, host, &address) != 1) {
        WHBLogPrint("host.txt debe contener una IPv4 valida.");
        return false;
    }

    inet_ntop(AF_INET, &address, server->host, sizeof(server->host));
    server->port = LAN_DEFAULT_PORT;
    strcpy(server->name, "IP de host.txt");
    return true;
}

static void show_selected(const LanServer *servers, size_t count, size_t selected)
{
    if (!count) return;
    const LanServer *server = &servers[selected];
    WHBLogPrintf("%u/%u: %s [%s] %s:%u", (unsigned)selected + 1, (unsigned)count,
                 server->name, device_label(server), server->host, server->port);
}

static struct {
    pthread_t thread;
    atomic_bool cancel, done;
    bool started;
    LanServer found[LAN_MAX_SERVERS];
    LanServer manual;
    size_t count;
} discovery;

static bool discovery_running(void)
{
    return !atomic_load(&discovery.cancel);
}

static size_t scan(LanServer *servers, const LanServer *manual)
{
    WHBLogPrint("Buscando servidores Cream Cloud en la red...");
    size_t count = lan_discover(servers, discovery_running);
    WHBLogPrintf("Servidores descubiertos: %u", (unsigned)count);
    bool manual_already_listed = false;
    for (size_t i = 0; manual && i < count; ++i) {
        if (servers[i].port == manual->port && !strcmp(servers[i].host, manual->host)) {
            manual_already_listed = true;
            break;
        }
    }
    if (manual && !manual_already_listed && count < LAN_MAX_SERVERS)
        servers[count++] = *manual;
    if (!count) WHBLogPrint("Inicia el servidor LAN en PC o Android y pulsa X.");
    show_selected(servers, count, 0);
    return count;
}

static void *scan_worker(void *unused)
{
    (void)unused;
    discovery.count = scan(discovery.found, discovery.manual.port ? &discovery.manual : NULL);
    atomic_store(&discovery.done, true);
    return NULL;
}

static bool start_scan(const LanServer *manual)
{
    if (discovery.started) return false;
    discovery.manual = manual ? *manual : (LanServer){0};
    atomic_store(&discovery.cancel, false);
    atomic_store(&discovery.done, false);
    discovery.started = pthread_create(&discovery.thread, NULL, scan_worker, NULL) == 0;
    return discovery.started;
}

static bool send_file(const LanServer *server, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        WHBLogPrint("No se pudo abrir prueba.txt en la SD.");
        return false;
    }
    size_t length = fread(data, 1, sizeof(data), file);
    int read_error = ferror(file);
    fclose(file);
    if (read_error || length == 0 || length > 4096) {
        WHBLogPrint("prueba.txt debe tener entre 1 y 4096 bytes.");
        return false;
    }
    return lan_send_file(server, data, length);
}

static bool start_network(bool *ac)
{
    if (!*ac) *ac = NNResult_IsSuccess(ACInitialize());
    if (*ac && NNResult_IsSuccess(ACConnect()) &&
        curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) return true;
    WHBLogPrint("Sin red. Revisa la conexion de Wii U y pulsa X para reintentar.");
    return false;
}

static bool start_host(char ip[16])
{
    if (!lan_host_start()) {
        WHBLogPrint("No se pudo abrir el host TCP 8765. Pulsa + para reintentar.");
        return false;
    }
    uint32_t assigned_ip = 0;
    ip[0] = '\0';
    if (NNResult_IsSuccess(ACGetAssignedAddress(&assigned_ip)) && assigned_ip) {
        struct in_addr address = { .s_addr = htonl(assigned_ip) };
        if (inet_ntop(AF_INET, &address, ip, 16)) {
            WHBLogPrintf("Host Wii U: http://%s:%u", ip, LAN_DEFAULT_PORT);
            return true;
        }
    }
    WHBLogPrint("Host activo en TCP 8765. Todavia no hay una IPv4 para mostrar.");
    return true;
}

static bool system_exit;
static FILE *diagnostic;
static size_t diagnostic_bytes;

static void write_diagnostic(const char *message)
{
    if (!diagnostic || diagnostic_bytes >= 512 * 1024) return;
    int written = fputs(message, diagnostic);
    if (written < 0) return;
    diagnostic_bytes += strlen(message);
    fflush(diagnostic);
}

static void stop_diagnostic(void)
{
    if (!diagnostic) return;
    WHBLogPrint("Fin de captura LAN.");
    WHBRemoveLogHandler(write_diagnostic);
    fclose(diagnostic);
    diagnostic = NULL;
}

static bool start_diagnostic(void)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/cream-cloud-lan.log", WHBGetSdCardMountPath());
    diagnostic = fopen(path, "a");
    if (!diagnostic) return false;
    if (fseek(diagnostic, 0, SEEK_END) != 0) {
        fclose(diagnostic);
        diagnostic = NULL;
        return false;
    }
    long offset = ftell(diagnostic);
    if (offset < 0 || offset >= 512 * 1024 || !WHBAddLogHandler(write_diagnostic)) {
        fclose(diagnostic);
        diagnostic = NULL;
        return false;
    }
    diagnostic_bytes = (size_t)offset;
    WHBLogPrint("\n--- Cream Cloud Wii U: inicio captura LAN ---");
    return true;
}

static uint32_t stick_navigation(float x, float y, uint32_t *previous)
{
    uint32_t direction = 0;
    float horizontal = x < 0 ? -x : x;
    float vertical = y < 0 ? -y : y;
    if (horizontal > vertical && horizontal > 0.58f)
        direction = x < 0 ? VPAD_BUTTON_LEFT : VPAD_BUTTON_RIGHT;
    else if (vertical > 0.58f)
        direction = y < 0 ? VPAD_BUTTON_DOWN : VPAD_BUTTON_UP;
    uint32_t pressed = direction & ~*previous;
    *previous = direction;
    return pressed;
}

static uint32_t controller_buttons(void)
{
    uint32_t buttons = 0;
    static uint32_t previous_stick[4];
    for (int channel = 0; channel < 4; ++channel) {
        KPADStatus pad;
        if (KPADRead((KPADChan)channel, &pad, 1) <= 0) continue;
        if (pad.extensionType == WPAD_EXT_PRO_CONTROLLER || pad.extensionType == WPAD_EXT_CLASSIC) {
            // KPAD Pro and Classic share the same button bit assignments.
            uint32_t in = pad.extensionType == WPAD_EXT_PRO_CONTROLLER ? pad.pro.trigger : pad.classic.trigger;
            float x = pad.extensionType == WPAD_EXT_PRO_CONTROLLER ? pad.pro.leftStick.x : pad.classic.leftStick.x;
            float y = pad.extensionType == WPAD_EXT_PRO_CONTROLLER ? pad.pro.leftStick.y : pad.classic.leftStick.y;
            buttons |= stick_navigation(x, y, &previous_stick[channel]);
            if (in & WPAD_PRO_BUTTON_ZL) buttons |= VPAD_BUTTON_ZL;
            if (in & WPAD_PRO_BUTTON_ZR) buttons |= VPAD_BUTTON_ZR;
            if (in & WPAD_PRO_BUTTON_MINUS) buttons |= VPAD_BUTTON_MINUS;
            if (in & WPAD_PRO_BUTTON_LEFT) buttons |= VPAD_BUTTON_LEFT;
            if (in & WPAD_PRO_BUTTON_RIGHT) buttons |= VPAD_BUTTON_RIGHT;
            if (in & WPAD_PRO_BUTTON_UP) buttons |= VPAD_BUTTON_UP;
            if (in & WPAD_PRO_BUTTON_DOWN) buttons |= VPAD_BUTTON_DOWN;
            if (in & WPAD_PRO_BUTTON_A) buttons |= VPAD_BUTTON_A;
            if (in & WPAD_PRO_BUTTON_B) buttons |= VPAD_BUTTON_B;
            if (in & WPAD_PRO_BUTTON_X) buttons |= VPAD_BUTTON_X;
            if (in & WPAD_PRO_BUTTON_Y) buttons |= VPAD_BUTTON_Y;
            if (in & WPAD_PRO_BUTTON_STICK_L) buttons |= VPAD_BUTTON_STICK_L;
            if (in & WPAD_PRO_BUTTON_PLUS) buttons |= VPAD_BUTTON_PLUS;
            if (in & WPAD_PRO_BUTTON_L) buttons |= VPAD_BUTTON_L;
            if (in & WPAD_PRO_BUTTON_R) buttons |= VPAD_BUTTON_R;
            const uint32_t reserved = WPAD_PRO_BUTTON_L | WPAD_PRO_BUTTON_DOWN | WPAD_PRO_BUTTON_MINUS;
            uint32_t held = pad.extensionType == WPAD_EXT_PRO_CONTROLLER ? pad.pro.hold : pad.classic.hold;
            if ((held & reserved) == reserved) buttons &= ~(VPAD_BUTTON_L | VPAD_BUTTON_DOWN | VPAD_BUTTON_MINUS);
        } else {
            uint32_t in = pad.trigger;
            if (in & WPAD_BUTTON_LEFT) buttons |= VPAD_BUTTON_LEFT;
            if (in & WPAD_BUTTON_RIGHT) buttons |= VPAD_BUTTON_RIGHT;
            if (in & WPAD_BUTTON_UP) buttons |= VPAD_BUTTON_UP;
            if (in & WPAD_BUTTON_DOWN) buttons |= VPAD_BUTTON_DOWN;
            if (in & WPAD_BUTTON_A) buttons |= VPAD_BUTTON_A;
            if (in & WPAD_BUTTON_B) buttons |= VPAD_BUTTON_B;
            if (in & WPAD_BUTTON_1) buttons |= VPAD_BUTTON_X;
            if (in & WPAD_BUTTON_2) buttons |= VPAD_BUTTON_Y;
            if (in & WPAD_BUTTON_MINUS) buttons |= VPAD_BUTTON_MINUS;
            if (in & WPAD_BUTTON_PLUS) buttons |= VPAD_BUTTON_PLUS;
        }
    }
    return buttons;
}

static bool process_running(void)
{
    if (system_exit) return false;
    system_exit = !WHBProcIsRunning();
    return !system_exit;
}

static UiView view;
static OSTime animation_start;
static LanServer visible_target;
static QueueView queue_view;

static bool network_pump(void)
{
    if (!process_running()) return false;
    if (!ProcUIInForeground()) {
        ui_suspend();
        return false;
    }
    return true;
}

static bool same_device(const LanServer *a, const LanServer *b)
{
    return a->port == b->port && strcmp(a->host, b->host) == 0;
}

static bool receiver(const LanServer *device)
{
    return device && device->port &&
        (!strncmp(device->type, "android", 7) || !strncmp(device->type, "windows", 7) ||
         !strncmp(device->type, "linux", 5) || !strncmp(device->type, "mac", 3) ||
         !strcmp(device->type, "wiiu_app"));
}

static bool includes_device(const LanServer *devices, size_t count, const LanServer *device)
{
    for (size_t i = 0; i < count; ++i)
        if (same_device(&devices[i], device)) return true;
    return false;
}

static void collect_receivers(const LanServer *nearby, size_t count)
{
    UiTransfer *t = &view.transfer;
    LanServer checked[QUEUE_MAX_TARGETS];
    size_t checked_count = 0;
    for (size_t i = 0; i < t->count; ++i)
        if (t->checked & (1u << i)) checked[checked_count++] = t->devices[i];
    t->count = t->checked = 0;
    for (size_t i = 0; i < view.link_count; ++i)
        if (receiver(&view.links[i])) t->devices[t->count++] = view.links[i];
    for (size_t i = 0; i < count; ++i)
        if (receiver(&nearby[i])) {
            bool listed = false;
            for (size_t j = 0; j < t->count; ++j)
                if (same_device(&t->devices[j], &nearby[i])) listed = true;
            if (!listed && t->count < QUEUE_MAX_TARGETS) t->devices[t->count++] = nearby[i];
        }
    for (size_t i = 0; i < t->count; ++i)
        if (includes_device(view.links, view.link_count, &t->devices[i]) &&
            includes_device(checked, checked_count, &t->devices[i])) t->checked |= 1u << i;
    if (t->selected >= t->count) t->selected = t->count ? t->count - 1 : 0;
}

static void notify_dock(const char *message)
{
    if (!message || !*message) return;
    if (view.alert_count && !strcmp(view.alerts[0],message)) return;
    memmove(view.alerts+1,view.alerts,3*sizeof(view.alerts[0]));
    snprintf(view.alerts[0],sizeof(view.alerts[0]),"%s",message);
    if (view.alert_count < 4) ++view.alert_count;
    view.alert_selected = 0;
    audio_play(SOUND_PROFILE);
}

static void transfer_feedback(SoundCue cue)
{
    static const uint8_t start[15] = {0xff,0xf0};
    static const uint8_t success[15] = {0xff,0,0xff,0xf0};
    static const uint8_t failure[15] = {0xff,0xff,0,0xff,0xff,0xc0};
    audio_play(cue);
    if (!ProcUIInForeground()) return;
    const uint8_t *pattern=cue==SOUND_START ? start : cue==SOUND_SUCCESS ? success : failure;
    unsigned bits=cue==SOUND_START ? 12 : cue==SOUND_SUCCESS ? 28 : cue==SOUND_ERROR ? 42 : 0;
    int strength=audio_level(2), duty=0;
    uint8_t scaled[15]={0};
    if (!strength) { VPADStopMotor(VPAD_CHAN_0); return; }
    for (unsigned i=0;i<bits;++i) {
        uint8_t mask=0x80>>(i%8);
        if (pattern[i/8]&mask) {
            duty+=strength;
            if (duty>=100) { scaled[i/8]|=mask; duty-=100; }
        }
    }
    if (bits) VPADControlMotor(VPAD_CHAN_0,scaled,bits);
}

static void enqueue_save(bool sd, bool local)
{
    UiTransfer *t = &view.transfer;
    const char *error = NULL;
    bool queued;
    if (t->multimedia) {
        if (t->media_many) {
            size_t enqueued = 0, total = media_mark_count();
            for (size_t i = 0; i < media_count(); ++i) if (media_marked(i)) {
                const MediaItem *item = media_item(i);
                if (!send_queue_add_media(item->path, item->name, t->devices, t->count, t->checked, &error)) break;
                media_toggle(i);
                ++enqueued;
            }
            queued = enqueued == total && enqueued;
            if (enqueued && !queued) {
                snprintf(t->message, sizeof(t->message), "%u de %u añadidos a la cola. Los demás siguen marcados.",
                         (unsigned)enqueued, (unsigned)total);
                error = t->message;
            }
        } else queued = send_queue_add_media(t->media_path, t->media_name, t->devices, t->count, t->checked, &error);
        if (!error) error = "Elige un archivo y un dispositivo.";
    } else if (t->received) {
        BackupInfo selection;
        bool partial = drive_get_selection(&selection);
        const char *path = drive_opened_path();
        queued = send_queue_add_file(path,drive_view()->backup.title,partial ? &selection : NULL,
                                     t->devices,t->count,t->checked,&error);
    } else queued = send_queue_add(sd ? WHBGetSdCardMountPath() : NULL, view.game_selected,
                       view.profile_selected, t->all, t->devices, t->count, t->checked,
                       t->selection && !view.save_detail ? view.marked_games : NULL,
                       t->selection && view.save_detail ? view.marked_profiles : NULL,
                       t->profile_backup, local, &error);
    if (queued) {
        t->page = TRANSFER_NONE;
        view.multi = false;
        view.marked = 0;
        audio_play(SOUND_START);
    } else {
        if (error != t->message) snprintf(t->message, sizeof(t->message), "%s", error ? error : "No se pudo iniciar.");
        t->page = TRANSFER_RESULT;
        transfer_feedback(SOUND_ERROR);
    }
}

static void open_section(int section)
{
    view.received_images = section == UI_RECEIVED_MEDIA;
    view.connections_open = section == UI_LOCAL;
    view.lan_action = 0;
    view.received_actions = view.received_picker = false;
    if ((section == UI_SAVED || section == UI_CLOUD || section == UI_RECEIVED) && !view.saved) saves_open();
    if (view.received_images || (section == UI_GALLERY && !view.gallery)) {
        if (view.received_images) media_list_received_images(); else media_list(false);
        view.media_delete[0] = 0;
        view.media_info = view.media_detail = view.media_multi = false;
    }
    view.home = section == UI_HOME;
    view.history = section == UI_HISTORY;
    view.saved = section == UI_SAVED;
    view.save_panel = false;
    view.save_control = 0;
    view.gallery = section == UI_GALLERY || section == UI_RECEIVED_MEDIA;
    view.cloud = section == UI_CLOUD || section == UI_RECEIVED || section == UI_RECEIVED_INCIDENTS;
    if (!view.cloud) view.drive_rename_open = false;
    if (section == UI_CLOUD) {
        view.cloud_source = true;
        drive_library(false);
    }
    if (section == UI_RECEIVED) drive_show_page(DRIVE_RECEIVED);
    if (section == UI_RECEIVED_INCIDENTS) drive_show_page(DRIVE_INCIDENTS);
    if (section == UI_LOCAL || section == UI_HOME) view.cloud_source = false;
}

static void return_to_service(void)
{
    open_section(view.cloud_source ? UI_CLOUD : UI_HOME);
}

static void toggle_mark(size_t index)
{
    uint8_t *selected = view.save_detail ? view.marked_profiles : view.marked_games;
    size_t count = view.save_detail ? saves_profile_count() : saves_game_count();
    if (index >= count) return;
    if (selected[index]) --view.marked;
    else ++view.marked;
    selected[index] ^= 1;
}

static void start_multi(size_t index)
{
    view.multi = true;
    view.marked = 0;
    memset(view.marked_games, 0, sizeof(view.marked_games));
    memset(view.marked_profiles, 0, sizeof(view.marked_profiles));
    toggle_mark(index);
    audio_play(SOUND_ACCEPT);
}

typedef struct {
    LanServer device;
    OSTime heartbeat;
    unsigned retries, misses;
    bool manual_test, disconnected;
    OSTime client_test_start;
} OutboundLink;

static size_t slot_for(OutboundLink *links, const LanServer *device)
{
    size_t free_slot = CONNECTION_LIMIT;
    size_t start = device->client_only ? LAN_MAX_SERVERS : 0;
    for (size_t i = start; i < start + LAN_MAX_SERVERS; ++i) {
        if (links[i].device.port && same_device(&links[i].device, device)) return i;
        if (!links[i].device.port && free_slot == CONNECTION_LIMIT) free_slot = i;
    }
    return free_slot;
}

typedef enum { CHECK_LINK, RECOVER_LINK, CONNECT_LINK, TEST_LINK, DISCONNECT_LINK } LinkOperation;
static struct {
    pthread_t thread;
    atomic_bool done, cancel;
    atomic_uint phase;
    bool active, success;
    size_t slot;
    LinkOperation operation;
    LanServer device;
    const char *failure;
} link_job;

static bool link_running(void) { return !atomic_load(&link_job.cancel); }

static void link_progress(LanVerifyPhase phase)
{
    atomic_store(&link_job.phase,phase);
}

static void *run_link(void *unused)
{
    (void)unused;
    if (link_job.operation == DISCONNECT_LINK) {
        lan_notify_disconnect(&link_job.device, link_running);
        atomic_store(&link_job.done, true);
        return NULL;
    }
    link_job.success = link_job.operation == CHECK_LINK ?
        lan_is_verified_background(&link_job.device, link_running) :
        lan_verify_background(&link_job.device, &link_job.failure, link_running,
                              link_job.operation == CONNECT_LINK || link_job.operation == TEST_LINK ? link_progress : NULL);
    atomic_store(&link_job.done, true);
    return NULL;
}

static bool start_link(LinkOperation operation, size_t slot, const LanServer *device)
{
    if (link_job.active) return false;
    link_job.operation = operation;
    link_job.slot = slot;
    link_job.device = *device;
    link_job.failure = NULL;
    atomic_store(&link_job.phase,LAN_VERIFY_PING);
    atomic_store(&link_job.done, false);
    atomic_store(&link_job.cancel, false);
    link_job.active = pthread_create(&link_job.thread, NULL, run_link, NULL) == 0;
    if (link_job.active && (operation == CONNECT_LINK || operation == TEST_LINK)) {
        view.verification_phase = LAN_VERIFY_PING;
        transfer_feedback(SOUND_START);
    }
    return link_job.active;
}

static void cancel_link(void)
{
    if (!link_job.active) return;
    atomic_store(&link_job.cancel, true);
    pthread_join(link_job.thread, NULL);
    link_job.active = false;
}

int main(int argc, char **argv)
{
    WHBProcInit();
    KPADInit();
    lan_set_pump(network_pump);
    BOOL sd = WHBMountSdCard();
    drive_init(sd ? WHBGetSdCardMountPath() : NULL, argc>0 ? argv[0] : NULL);
    saves_catalog_preferences(sd ? WHBGetSdCardMountPath() : NULL);
    media_init(sd ? WHBGetSdCardMountPath() : NULL);
    lan_permission_init(sd ? WHBGetSdCardMountPath() : NULL);
    const bool graphics = ui_init(sd ? WHBGetSdCardMountPath() : NULL);
    if (graphics) audio_init(sd ? WHBGetSdCardMountPath() : NULL);
    if (!graphics) {
        WHBLogConsoleInit();
        WHBLogPrint("X buscar | A verificar | Y guardados | + servidor | - apagar");
    }

    bool touched = false, touch_started_in_saves = false, long_touch = false, dirty = true;
    OSTime touch_begin = 0, a_begin = 0;
    bool a_pending = false, a_long = false;
    int touch_x = 0, touch_y = 0, last_touch_x = 0, last_touch_y = 0;
    char own_ip[16] = {0};
    char notice[120] = "Iniciando red local…";
    LanServer nearby[LAN_MAX_SERVERS] = {0};
    LanServer manual = {0};
    LanServer links[LAN_MAX_SERVERS * 2] = {0};
    LanServer visible[QUEUE_MAX_TARGETS] = {0};
    OutboundLink outbound[CONNECTION_LIMIT] = {0};
    LanServer closing[LAN_MAX_SERVERS] = {0};
    size_t closing_count = 0;
    unsigned test_ok = 0, test_failed = 0;
    bool test_batch = false;
    size_t nearby_count = 0;
    view = (UiView){.home = true, .notice = notice, .own_ip = own_ip, .devices = visible, .links = links, .queue = &queue_view};
    if (graphics) ui_draw(&view);

    char test_path[256] = {0};
    bool has_manual = sd && find_manual_host(&manual, test_path, sizeof(test_path));
    bool ac = false;
    bool network = start_network(&ac);
    // A phone can find this app even when it starts its search first.
    // The explicit host control still lets the user stop advertising and serving LAN.
    bool listener_ready = network && start_host(own_ip);
    bool lan_enabled = true;
    OSTime next_listener_retry = OSGetSystemTime() + OSMillisecondsToTicks(2000);
    bool search = false;
    bool audio_paused = false;
    uint32_t previous_vpad_stick = 0;

    while (process_running()) {
        if (!ProcUIInForeground()) {
            if (graphics) ui_suspend();
            if (!audio_paused) { VPADStopMotor(VPAD_CHAN_0); audio_suspend(); }
            audio_paused = true;
            dirty = true;
            OSSleepTicks(OSMillisecondsToTicks(16));
            continue;
        }
        if (audio_paused) audio_resume();
        audio_paused = false;
#ifdef CREAM_PERF
        OSTime logic_begin = OSGetSystemTime();
#endif
        if (lan_enabled && network && !listener_ready && OSGetSystemTime() >= next_listener_retry) {
            listener_ready = start_host(own_ip);
            next_listener_retry = OSGetSystemTime() + OSMillisecondsToTicks(2000);
        }
        lan_host_poll();
        bool receiving;
        int receive_progress=lan_progress(&receiving);
        if (view.lan_receive_progress!=receive_progress || view.lan_incoming!=receiving) {
            view.lan_receive_progress=receive_progress;
            view.lan_incoming=receiving;
            dirty=true;
        }
        const char *received_notice = lan_take_receive_notice();
        if (received_notice) {
            notify_dock(received_notice);
            transfer_feedback(!strncmp(received_notice,"Recibido",8) ? SOUND_SUCCESS : SOUND_ERROR);
            dirty = true;
        }
        const LanOffer *offer = lan_pending_offer();
        if (view.offer_pending != (offer != NULL)) {
            view.offer_pending = offer != NULL;
            if (offer) {
                view.offer = *offer;
                char incoming[128];
                snprintf(incoming,sizeof(incoming),"Solicitud · %.45s · %.60s",offer->device,offer->file);
                notify_dock(incoming);
                audio_play(SOUND_OPEN);
            }
            else view.offer_open = false;
            dirty = true;
        }
        if (link_job.active && (link_job.operation == CONNECT_LINK || link_job.operation == TEST_LINK)) {
            LanVerifyPhase phase = atomic_load(&link_job.phase);
            if (phase != view.verification_phase) {
                view.verification_phase = phase;
                if (!atomic_load(&link_job.done)) audio_play(SOUND_KEY);
                dirty = true;
            }
        }
        if (link_job.active && atomic_load(&link_job.done)) {
            pthread_join(link_job.thread, NULL);
            link_job.active = false;
            OutboundLink *link = &outbound[link_job.slot];
            const LinkOperation operation = link_job.operation;
            const bool checking = operation == CHECK_LINK;
            if (view.target && !view.verification && (operation == CONNECT_LINK || operation == TEST_LINK)) {
                visible_target = link_job.device;
                view.verification = link_job.success ? 1 : 2;
                snprintf(view.verification_message, sizeof(view.verification_message), "%s",
                         link_job.success ? "Ping y paquete verificados." : link_job.failure ? link_job.failure : "Sin respuesta.");
                view.activity = UI_IDLE;
                dirty = true;
            }
            if (operation != DISCONNECT_LINK && link_job.success) {
                link->misses = 0;
                if (!checking) {
                    lan_register_verified(&link_job.device);
                    *link = (OutboundLink){.device = link_job.device};
                    if (operation == TEST_LINK) ++test_ok;
                    snprintf(notice, sizeof(notice), operation == TEST_LINK ?
                        "Ping y SHA-256 correctos en %.65s." : "Conectado con %.75s.", link->device.name);
                    transfer_feedback(SOUND_SUCCESS);
                    dirty = true;
                }
            } else if (operation == TEST_LINK || operation == CONNECT_LINK) {
                if (operation == TEST_LINK) ++test_failed;
                if (operation == CONNECT_LINK || link->retries) {
                    link->device = link_job.device;
                    link->retries = 4;
                    lan_clear_verified(&link->device);
                }
                snprintf(notice, sizeof(notice), "%s Usa Probar para reconectar.",
                         link_job.failure ? link_job.failure : "No se pudo verificar.");
                transfer_feedback(SOUND_ERROR);
                notify_dock(notice);
                dirty = true;
            } else if ((checking && ++link->misses >= 2) || operation == RECOVER_LINK) {
                lan_clear_verified(&link->device);
                ++link->retries;
                if (link->retries == 1) transfer_feedback(SOUND_ERROR);
                snprintf(notice, sizeof(notice), link->retries <= 3 ?
                    "Reconectando con %.75s…" : "Sin respuesta de %.70s.", link->device.name);
                dirty = true;
            }
            if (operation == CONNECT_LINK && view.transfer.page == TRANSFER_TARGETS) {
                snprintf(view.transfer.message,sizeof(view.transfer.message),"%s", link_job.success ?
                    "Verificado. Pulsa A para marcar el dispositivo." :
                    link_job.failure ? link_job.failure : "No se pudo verificar el dispositivo.");
            }
            if (operation != DISCONNECT_LINK)
                link->heartbeat = OSGetSystemTime() + OSMillisecondsToTicks(link->retries ? 1800 * link->retries : HEARTBEAT_MS);
        }
        if (view.target && !view.verification)
            view.animation_ms = (unsigned)OSTicksToMilliseconds(OSGetSystemTime() - animation_start);

        LanServer remaining[CONNECTION_LIMIT] = {0};
        LanServer inbound[LAN_MAX_SERVERS];
        size_t inbound_count = lan_host_peers(inbound);
        size_t connected_count = 0;
        bool reconnecting = false;
        for (size_t i = 0; i < inbound_count; ++i) {
            size_t slot = slot_for(outbound, &inbound[i]);
            if (slot == CONNECTION_LIMIT) for (size_t j = LAN_MAX_SERVERS; j < CONNECTION_LIMIT; ++j) {
                if (!outbound[j].client_test_start && !outbound[j].manual_test && !outbound[j].disconnected &&
                    !lan_client_seen(&outbound[j].device)) { slot = j; break; }
            }
            if (slot < CONNECTION_LIMIT) outbound[slot].device = inbound[i];
        }
        UiConnection managed[CONNECTION_LIMIT] = {0};
        size_t managed_count = 0;
        OSTime now = OSGetSystemTime();
        for (size_t i = 0; i < CONNECTION_LIMIT; ++i) {
            OutboundLink *link = &outbound[i];
            if (!link->device.port) continue;
            bool client = link->device.client_only;
            uint64_t seen = client ? lan_client_seen(&link->device) : 0;
            bool connected = !link->disconnected && (client ? seen != 0 : link->retries == 0);
            bool running_test = !client && link_job.active && link_job.slot == i && link_job.operation == TEST_LINK;
            if (client && link->manual_test) {
                link->client_test_start = now;
                link->manual_test = false;
                transfer_feedback(SOUND_START);
                if (!seen) snprintf(notice, sizeof(notice), "Esperando a que %.55s vuelva a conectar.", link->device.name);
            }
            if (client && link->client_test_start) {
                if (seen >= (uint64_t)link->client_test_start || now - link->client_test_start >= (OSTime)OSSecondsToTicks(14)) {
                    if (seen >= (uint64_t)link->client_test_start) {
                        ++test_ok;
                        transfer_feedback(SOUND_SUCCESS);
                        snprintf(notice, sizeof(notice), "%.65s respondió desde la app cliente.", link->device.name);
                    } else {
                        ++test_failed;
                        transfer_feedback(SOUND_ERROR);
                        snprintf(notice, sizeof(notice), "%.63s no respondió. En su app, vuelve a conectar.", link->device.name);
                    }
                    link->client_test_start = 0;
                    dirty = true;
                }
            }
            bool duplicate = client && includes_device(remaining, connected_count, &link->device);
            for (size_t j = 0; client && j < managed_count; ++j)
                if (!strcmp(managed[j].device.host, link->device.host)) duplicate = true;
            if (duplicate) {
                bool direct_ready = false;
                for (size_t j = 0; j < connected_count; ++j)
                    if (!strcmp(remaining[j].host, link->device.host)) direct_ready = true;
                if (connected && !direct_ready) remaining[connected_count++] = link->device;
                continue;
            }
            reconnecting |= !client && link->retries && link->retries <= 3;
            if (connected) remaining[connected_count++] = link->device;
            managed[managed_count++] = (UiConnection){link->device,
                running_test || link->client_test_start || link->manual_test ? "Probando…" :
                link->disconnected ? "Desconectado" : connected ? (client ? "Cliente conectado" : "Conectado") :
                !client && link->retries <= 3 ? "Reconectando…" : "Sin respuesta"};
        }
        bool managed_changed = managed_count != view.connection_count;
        for (size_t i = 0; !managed_changed && i < managed_count; ++i) {
            const UiConnection *a = &view.connections[i], *b = &managed[i];
            managed_changed = !same_device(&a->device, &b->device) || strcmp(a->status, b->status) ||
                strcmp(a->device.name, b->device.name) || strcmp(a->device.type, b->device.type) ||
                a->device.client_only != b->device.client_only;
        }
        if (managed_changed) {
            memcpy(view.connections, managed, managed_count * sizeof(*managed));
            view.connection_count = managed_count;
            if (view.connection_selected >= managed_count) view.connection_selected = managed_count ? managed_count - 1 : 0;
            dirty = true;
        }
        if (test_batch) {
            bool pending = link_job.active && link_job.operation == TEST_LINK;
            for (size_t i = 0; i < CONNECTION_LIMIT; ++i)
                pending |= outbound[i].manual_test || outbound[i].client_test_start != 0;
            if (!pending) {
                snprintf(notice, sizeof(notice), "Prueba terminada · %u respondieron · %u sin respuesta.", test_ok, test_failed);
                test_batch = false;
                dirty = true;
            }
        }
        bool links_changed = connected_count != view.link_count ||
                             memcmp(links, remaining, connected_count * sizeof(*links)) != 0;
        if (links_changed) {
            memcpy(links, remaining, connected_count * sizeof(*links));
            view.link_count = connected_count;
            dirty = true;
        }
        view.peer = connected_count ? &links[0] : NULL;
        if (links_changed && view.transfer.page == TRANSFER_TARGETS) collect_receivers(nearby, nearby_count);
        bool active = view.hosting || connected_count || reconnecting || view.target;
        size_t old_sent = queue_view.sent, old_failed = queue_view.failed;
        if (send_queue_snapshot(&queue_view)) {
            if (queue_view.failed > old_failed) {
                transfer_feedback(SOUND_ERROR);
                for (size_t i = 0; i < queue_view.count; ++i) {
                    if (queue_view.rows[i].state != SEND_FAILED) continue;
                    char failure[128];
                    snprintf(failure,sizeof(failure),"Envío · %.38s · %.70s",
                             queue_view.rows[i].game, queue_view.rows[i].error);
                    notify_dock(failure);
                    break;
                }
            }
            else if (queue_view.sent > old_sent) transfer_feedback(SOUND_SUCCESS);
            if (view.queue_selected >= queue_view.count)
                view.queue_selected = queue_view.count ? queue_view.count - 1 : 0;
            dirty = true;
        }

        if (discovery.started && atomic_load(&discovery.done)) {
            pthread_join(discovery.thread, NULL);
            discovery.started = false;
            if (!atomic_load(&discovery.cancel)) {
                nearby_count = discovery.count;
                memcpy(nearby, discovery.found, nearby_count * sizeof(*nearby));
                if (view.transfer.page == TRANSFER_TARGETS) collect_receivers(nearby, nearby_count);
                if (nearby_count && !view.peer) snprintf(notice, sizeof(notice), "A  Verificar dispositivo");
            }
            if (view.activity == UI_SCANNING) view.activity = UI_IDLE;
            dirty = true;
        }

        LanServer combined[QUEUE_MAX_TARGETS];
        size_t visible_count = view.connections_open ? 0 : view.link_count;
        memcpy(combined, links, visible_count * sizeof(*combined));
        for (size_t i = 0; i < nearby_count; ++i) {
            bool registered = false;
            if (view.connections_open) for (size_t j = 0; j < view.connection_count; ++j)
                if (same_device(&view.connections[j].device,&nearby[i])) registered = true;
            if (!registered && !includes_device(combined,visible_count,&nearby[i])) combined[visible_count++] = nearby[i];
        }
        if (visible_count != view.count || memcmp(visible, combined, visible_count * sizeof(*visible)) != 0) {
            LanServer previous = view.selected < view.count ? visible[view.selected] : (LanServer){0};
            memcpy(visible, combined, visible_count * sizeof(*visible));
            view.count = visible_count;
            view.selected = 0;
            for (size_t i = 0; i < view.count; ++i)
                if (same_device(&visible[i], &previous)) view.selected = i;
            dirty = true;
        }

        VPADStatus pad;
        VPADReadError error;
        uint32_t buttons = controller_buttons();
#ifdef CREAM_PERF
        bool profile_modifier = (buttons & VPAD_BUTTON_B) != 0;
#endif
        int hit = UI_NONE;
        bool action_plus = false;
        if (VPADRead(VPAD_CHAN_0, &pad, 1, &error) > 0 && error == VPAD_READ_SUCCESS) {
#ifdef CREAM_PERF
            profile_modifier |= (pad.hold & VPAD_BUTTON_B) != 0;
#endif
            action_plus = (pad.hold & VPAD_BUTTON_ZL) != 0;
            buttons |= pad.trigger | stick_navigation(pad.leftStick.x, pad.leftStick.y, &previous_vpad_stick);
            const uint32_t aroma_combo = VPAD_BUTTON_L | VPAD_BUTTON_DOWN | VPAD_BUTTON_MINUS;
            static OSTime down_repeat;
            OSTime input_now = OSGetSystemTime();
            if (!(pad.hold & VPAD_BUTTON_DOWN)) down_repeat = 0;
            else if (pad.trigger & VPAD_BUTTON_DOWN) down_repeat = input_now + OSMillisecondsToTicks(350);
            else if (down_repeat && input_now >= down_repeat) {
                buttons |= VPAD_BUTTON_DOWN;
                down_repeat = input_now + OSMillisecondsToTicks(105);
            }
            if ((pad.hold & aroma_combo) == aroma_combo) buttons &= ~aroma_combo;
            bool can_hold = view.saved && !view.queue_open && !view.settings_open &&
                            !view.save_search && !view.multi && view.transfer.page == TRANSFER_NONE;
            if (can_hold && (pad.trigger & VPAD_BUTTON_A)) {
                a_pending = true;
                a_long = false;
                a_begin = OSGetSystemTime();
                buttons &= ~VPAD_BUTTON_A;
            }
            if (a_pending) {
                if (!(pad.hold & VPAD_BUTTON_A)) {
                    a_pending = false;
                    if (!a_long && can_hold) buttons |= VPAD_BUTTON_A;
                } else if (can_hold && OSGetSystemTime() - a_begin >= (OSTime)OSMillisecondsToTicks(525)) {
                    size_t count = view.save_detail ? saves_profile_count() : saves_game_count();
                    if (count) {
                        a_long = true;
                        start_multi(view.save_detail ? view.profile_selected : view.game_selected);
                        dirty = true;
                    }
                }
            }
            if (graphics && pad.tpNormal.touched) {
                VPADTouchData touch;
                VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_854X480, &touch, &pad.tpNormal);
                last_touch_x = touch.x;
                last_touch_y = touch.y;
                if (!touched) {
                    touch_started_in_saves = view.saved || view.queue_open || view.settings_open || view.cloud;
                    touch_begin = OSGetSystemTime();
                    long_touch = false;
                    touch_x = last_touch_x;
                    touch_y = last_touch_y;
                    if (!touch_started_in_saves) hit = ui_touch(touch_x, touch_y, &view);
                } else if (!long_touch && view.saved && !view.queue_open && !view.settings_open &&
                           !view.save_search && !view.multi && view.transfer.page == TRANSFER_NONE &&
                           abs(last_touch_x - touch_x) < 24 && abs(last_touch_y - touch_y) < 24 &&
                           OSGetSystemTime() - touch_begin >= (OSTime)OSMillisecondsToTicks(525)) {
                    int card_hit = ui_touch(touch_x, touch_y, &view);
                    if (card_hit >= 0) {
                        if (view.save_detail) view.profile_selected = (size_t)card_hit;
                        else view.game_selected = (size_t)card_hit;
                        start_multi((size_t)card_hit);
                        long_touch = true;
                        dirty = true;
                    }
                }
            } else if (graphics && touched && !long_touch && touch_started_in_saves && (view.saved || view.queue_open || view.settings_open || view.cloud)) {
                int dx = last_touch_x - touch_x;
                int dy = last_touch_y - touch_y;
                if ((view.cloud || view.queue_open || view.settings_open) && abs(dy)>=36 && abs(dy)>abs(dx))
                    buttons |= dy<0 ? VPAD_BUTTON_DOWN : VPAD_BUTTON_UP;
                else if (view.saved && !view.queue_open && !view.save_search && view.transfer.page == TRANSFER_NONE && touch_y >= 169 && touch_y <= 348 &&
                    (dx < -45 || dx > 45) && dy > -75 && dy < 75)
                    hit = dx < 0 ? UI_NEXT : UI_PREVIOUS;
                else if (dx > -28 && dx < 28 && dy > -28 && dy < 28)
                    hit = ui_touch(touch_x, touch_y, &view);
            }
            touched = pad.tpNormal.touched != 0;
        }

        if (!link_job.active && closing_count &&
            start_link(DISCONNECT_LINK, 0, &closing[closing_count - 1])) --closing_count;
        if (!link_job.active) for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) {
            OutboundLink *link = &outbound[i];
            if (!link->device.port || !link->manual_test) continue;
            if (start_link(TEST_LINK, i, &link->device)) {
                link->manual_test = false;
                if (!test_batch && view.connections_open && !view.target) {
                    visible_target = link->device;
                    view.target = &visible_target;
                    view.verification = 0;
                    view.verification_message[0] = 0;
                    animation_start = OSGetSystemTime();
                    dirty = true;
                }
            }
            break;
        }
        if (!link_job.active && !view.target) for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) {
            OutboundLink *link = &outbound[i];
            if (!link->device.port || link->retries > 3 || OSGetSystemTime() < link->heartbeat) continue;
            if (!start_link(link->retries ? RECOVER_LINK : CHECK_LINK, i, &link->device))
                link->heartbeat = OSGetSystemTime() + OSMillisecondsToTicks(HEARTBEAT_MS);
            break;
        }

        if ((buttons & VPAD_BUTTON_PLUS) && !action_plus && !view.save_search && !view.drive_rename_open) {
            view.offer_open = view.queue_open = view.settings_open = false;
            view.target = NULL;
            view.connections_open = false;
            view.transfer.page = TRANSFER_NONE;
            open_section(UI_HOME);
            dirty = true;
            hit = UI_NONE;
            buttons = 0;
        }
        if ((buttons & VPAD_BUTTON_MINUS) && !view.offer_open) {
            hit = UI_QUEUE;
            buttons &= ~VPAD_BUTTON_MINUS;
        }
        bool inbox = ui_received_tab(&view)==0;
        if (view.offer_pending && !view.offer_open &&
            (hit == UI_OFFER_REVIEW || (inbox && !view.queue_open && (buttons & VPAD_BUTTON_Y)) || (view.queue_open && (buttons & VPAD_BUTTON_R)))) {
            view.offer_open = true;
            view.offer_selected = 0;
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.offer_open) {
            if (buttons & VPAD_BUTTON_UP) view.offer_selected = (view.offer_selected + 3) % 4;
            if (buttons & VPAD_BUTTON_DOWN) view.offer_selected = (view.offer_selected + 1) % 4;
            if (hit <= UI_OFFER_ONCE && hit >= UI_OFFER_DENY) view.offer_selected = (unsigned)(UI_OFFER_ONCE - hit);
            if (buttons & VPAD_BUTTON_B) view.offer_open = false;
            if ((buttons & VPAD_BUTTON_A) || (hit <= UI_OFFER_ONCE && hit >= UI_OFFER_DENY)) {
                const LanPermission choices[] = {LAN_ONCE, LAN_SESSION, LAN_ALWAYS, LAN_DENY};
                lan_resolve_offer(choices[view.offer_selected]);
                view.offer_open = false;
            }
            if (buttons || hit != UI_NONE) dirty = true;
            hit = UI_NONE;
            buttons = 0;
        }
        if (view.target && !view.saved && !view.cloud && !view.gallery &&
            !view.queue_open && !view.settings_open && (hit == UI_VERIFY_BACK || (buttons & VPAD_BUTTON_B))) {
            if (!view.verification && link_job.active &&
                (link_job.operation == CONNECT_LINK || link_job.operation == TEST_LINK)) cancel_link();
            view.target = NULL;
            view.activity = UI_IDLE;
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.target && !view.saved && !view.cloud && !view.gallery &&
            !view.queue_open && !view.settings_open && hit != UI_QUEUE && !(buttons & VPAD_BUTTON_ZR)) {
            buttons &= VPAD_BUTTON_MINUS;
            hit = UI_NONE;
        }
        if (view.delete_dialog) {
            if (hit == UI_DRIVE_REMOVE || (buttons & VPAD_BUTTON_A)) {
                switch (view.delete_dialog) {
                    case 1: {
                        size_t removed = media_delete_selection();
                        snprintf(notice,sizeof(notice),"%u archivos eliminados de la SD.",(unsigned)removed);
                        view.media_multi = view.media_detail = view.media_info = false;
                        break;
                    }
                    case 2: drive_trash(); break;
                    case 3: drive_confirm_delete(); break;
                    case 4:
                        for (unsigned i=0;i<view.alert_count;++i) {
                            if (strcmp(view.delete_notice,view.alerts[i])) continue;
                            memmove(view.alerts+i,view.alerts+i+1,(view.alert_count-i-1)*sizeof(view.alerts[0]));
                            --view.alert_count;
                            if (view.alert_selected && view.alert_selected >= view.alert_count) --view.alert_selected;
                            break;
                        }
                        break;
                }
                audio_play(SOUND_ACCEPT);
                view.delete_dialog = 0;
                dirty = true;
            } else if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                view.delete_dialog = 0;
                dirty = true;
            }
            hit = UI_NONE;
            buttons = 0;
        }
        if (!view.target && !view.queue_open && !view.settings_open &&
            !view.drive_rename_open && !(view.saved && view.save_search) && view.transfer.page == TRANSFER_NONE) {
            int section = UI_NONE;
            if (view.home && (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT | VPAD_BUTTON_UP | VPAD_BUTTON_DOWN))) {
                unsigned row = view.home_selected / 2, column = view.home_selected % 2;
                if (buttons & VPAD_BUTTON_UP) row = (row + 2) % 3;
                else if (buttons & VPAD_BUTTON_DOWN) row = (row + 1) % 3;
                else column ^= 1;
                view.home_selected = row * 2 + column;
                buttons = 0;
                dirty = true;
            }
            if (view.home && (buttons & VPAD_BUTTON_A)) {
                const int choices[] = {UI_LOCAL, UI_CLOUD, UI_SAVED, UI_GALLERY, UI_RECEIVED, UI_SETTINGS};
                section = choices[view.home_selected];
            }
            if (hit == UI_HOME || hit == UI_HISTORY || hit == UI_RECEIVED || hit == UI_SAVED ||
                hit == UI_GALLERY || hit == UI_LOCAL || hit == UI_CLOUD ||
                hit == UI_RECEIVED_MEDIA || hit == UI_RECEIVED_INCIDENTS) section = hit;
            int received_tab=ui_received_tab(&view);
            if (received_tab>=0 && (buttons & (VPAD_BUTTON_L|VPAD_BUTTON_R))) {
                const int tabs[]={UI_RECEIVED,UI_RECEIVED_MEDIA,UI_RECEIVED_INCIDENTS};
                section=tabs[(received_tab+((buttons & VPAD_BUTTON_L) ? 2 : 1))%3];
            }
            if (received_tab<0 && !view.home && !view.history && !view.saved && !view.gallery && !view.connections_open) {
                bool ready = view.cloud ? (drive_view()->linked || drive_view()->page == DRIVE_RECEIVED) && !drive_view()->detail && !drive_view()->pending : view.link_count != 0;
                bool library = view.cloud && drive_view()->page == DRIVE_CLOUD;
                if (ready && library && (buttons & (VPAD_BUTTON_RIGHT|VPAD_BUTTON_LEFT)))
                    section = drive_cloud_media() ? UI_SAVED : UI_GALLERY;
                if (ready && !view.cloud && (buttons & VPAD_BUTTON_L)) section = UI_SAVED;
                if (ready && (buttons & VPAD_BUTTON_Y) && (!view.cloud || drive_view()->page != DRIVE_CLOUD)) section = UI_GALLERY;
            }
            if ((view.history || (!view.saved && !view.gallery && !view.cloud && !view.connections_open && !view.home)) &&
                (buttons & VPAD_BUTTON_B)) section = UI_HOME;
            if (view.history && (buttons & VPAD_BUTTON_A)) section = UI_RECEIVED;
            if (view.history && (buttons & VPAD_BUTTON_Y)) section = UI_GALLERY;
            if (view.history && (buttons & VPAD_BUTTON_X)) hit = UI_QUEUE;
            if (view.cloud && drive_view()->page == DRIVE_CLOUD && drive_view()->linked &&
                !drive_view()->detail && !drive_view()->pending &&
                (section == UI_SAVED || section == UI_GALLERY)) {
                bool media = section == UI_GALLERY;
                drive_library(media);
                section = UI_NONE;
                hit = UI_NONE;
                buttons = 0;
                dirty = true;
            }
            if (view.cloud && drive_view()->page == DRIVE_RECEIVED && section == UI_SAVED) {
                section = UI_NONE; buttons = 0; hit = UI_NONE;
            }
            if (section == UI_SETTINGS) { hit = UI_SETTINGS; section = UI_NONE; }
            if (section != UI_NONE) {
                open_section(section);
                audio_play(SOUND_TAB);
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (view.home || view.history) {
                if (hit != UI_QUEUE && hit != UI_SETTINGS && !(buttons & (VPAD_BUTTON_ZR | VPAD_BUTTON_ZL))) {
                    buttons = 0;
                    hit = UI_NONE;
                }
            }
        }
        if (view.gallery && view.transfer.page == TRANSFER_NONE && !view.queue_open && !view.settings_open &&
            hit != UI_QUEUE && hit != UI_SETTINGS && !(buttons & VPAD_BUTTON_ZR)) {
            size_t count = media_count(), selected = media_selected();
            if (view.media_delete[0] && view.media_delete_revision != media_revision()) view.media_delete[0] = 0;
            if (view.received_images) {
                if (buttons & VPAD_BUTTON_X) hit = UI_MEDIA_TRASH;
                if (buttons & VPAD_BUTTON_Y) hit = UI_MEDIA_INFO;
                buttons &= ~(VPAD_BUTTON_X|VPAD_BUTTON_Y|VPAD_BUTTON_ZL);
                if (hit == UI_MEDIA_MARK || hit == UI_MEDIA_SEND || hit == UI_MEDIA_CLOUD) hit = UI_NONE;
            }
            bool mark = hit == UI_MEDIA_MARK || (buttons & VPAD_BUTTON_ZL);
            bool erase = hit == UI_MEDIA_TRASH || (buttons & VPAD_BUTTON_MINUS);
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                if (view.media_delete[0]) view.media_delete[0] = 0;
                else if (view.media_info) view.media_info = false;
                else if (view.media_detail) view.media_detail = false;
                else if (view.media_multi) { view.media_multi = false; media_clear_marks(); }
                else if (view.received_images) open_section(UI_HOME);
                else return_to_service();
                audio_play(SOUND_BACK);
            } else if (!view.received_images && (hit == UI_MEDIA_RECEIVED || (buttons & VPAD_BUTTON_L)) && !view.media_detail) {
                media_list(false);
                view.media_multi = false;
                audio_play(SOUND_TAB);
            } else if (!view.received_images && (hit == UI_MEDIA_CAPTURES || (buttons & VPAD_BUTTON_R)) && !view.media_detail) {
                media_list(true);
                view.media_multi = false;
                audio_play(SOUND_TAB);
            } else if (hit == UI_SEARCH || (!count && (buttons & VPAD_BUTTON_X))) {
                if (view.received_images) media_list_received_images(); else media_list(media_captures());
            } else if (count && erase) {
                if (drive_view()->transfer) snprintf(notice,sizeof(notice),"Espera a que termine la transferencia de Drive.");
                else view.delete_dialog = 1;
            } else if (count && mark) {
                view.media_multi = true;
                media_toggle(selected);
                view.media_delete[0] = 0;
                audio_play(SOUND_MARK);
            } else if (count && (hit == UI_MEDIA_INFO || (view.media_detail && (buttons & VPAD_BUTTON_A)))) {
                view.media_info = !view.media_info;
            } else if (count && (hit == UI_MEDIA_CLOUD || ((buttons & VPAD_BUTTON_Y) && drive_view()->linked))) {
                if (!drive_upload_media(selected,media_mark_count() != 0))
                    snprintf(notice,sizeof(notice),"Vincula Drive, selecciona hasta 64 archivos o espera a la subida anterior.");
                else snprintf(notice,sizeof(notice),"Subiendo multimedia a Drive.");
            } else if (count && (hit == UI_MEDIA_SEND || (buttons & VPAD_BUTTON_X))) {
                const MediaItem *item = media_item(selected);
                view.transfer = (UiTransfer){.page = TRANSFER_TARGETS, .multimedia = true, .media_many = media_mark_count() != 0};
                snprintf(view.transfer.media_name, sizeof(view.transfer.media_name), "%s", item->name);
                snprintf(view.transfer.media_path, sizeof(view.transfer.media_path), "%s", item->path);
                collect_receivers(nearby, nearby_count);
                audio_play(SOUND_OPEN);
            } else if (count && (hit >= 0 || hit == UI_PREVIOUS || hit == UI_NEXT ||
                                 (buttons & (VPAD_BUTTON_A | VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT)))) {
                if (hit >= 0) {
                    media_select((size_t)hit);
                    if (view.media_multi) media_toggle((size_t)hit);
                    else view.media_detail = true;
                } else if (buttons & VPAD_BUTTON_A) {
                    if (view.media_multi) media_toggle(selected);
                    else view.media_detail = true;
                } else media_select((selected + count + ((hit == UI_PREVIOUS || (buttons & VPAD_BUTTON_LEFT)) ? count - 1 : 1)) % count);
                view.media_delete[0] = 0;
                audio_play(SOUND_MOVE);
            }
            if (hit != UI_NONE || buttons) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.connections_open && !view.target && !view.queue_open && !view.settings_open &&
            hit != UI_QUEUE && hit != UI_SETTINGS && !(buttons & (VPAD_BUTTON_ZR|VPAD_BUTTON_ZL))) {
            size_t count = view.connection_count, total = count + view.count;
            if (hit >= 0 && (size_t)hit < total) { view.connection_selected = (size_t)hit; view.lan_action = 0; }
            if (view.connection_selected >= total) view.connection_selected = total ? total-1 : 0;
            if (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT)) {
                unsigned step = buttons & VPAD_BUTTON_LEFT ? 4 : 1;
                view.lan_action = (view.lan_action+step)%5;
                if (view.lan_action == 3 && view.connection_selected >= count) view.lan_action = (view.lan_action+step)%5;
            }
            if (buttons & (VPAD_BUTTON_UP|VPAD_BUTTON_DOWN)) {
                if (view.lan_action) view.lan_action = 0;
                else if (total) view.connection_selected = (view.connection_selected + total +
                    ((buttons & VPAD_BUTTON_UP) ? total-1 : 1)) % total;
            }
            if ((buttons & VPAD_BUTTON_A) && view.lan_action) {
                const int actions[] = {UI_NONE,UI_SEARCH,UI_TEST_ALL,UI_DROP_LINK,active ? UI_STOP : UI_HOST};
                hit = actions[view.lan_action];
                buttons &= ~VPAD_BUTTON_A;
            }
            bool select_device = !view.lan_action && ((buttons & VPAD_BUTTON_A) || hit >= 0);
            if (select_device && view.connection_selected >= count && view.connection_selected < total) {
                LanServer device = view.devices[view.connection_selected-count];
                size_t slot = slot_for(outbound,&device);
                if (slot < CONNECTION_LIMIT && !link_job.active && start_link(CONNECT_LINK,slot,&device)) {
                    lan_allow_peer(&device);
                    outbound[slot].disconnected = false;
                    visible_target = device;
                    view.target = &visible_target;
                    view.verification = 0;
                    view.verification_message[0] = 0;
                    view.activity = UI_VERIFYING;
                    animation_start = OSGetSystemTime();
                } else snprintf(notice,sizeof(notice),"No se pudo iniciar la verificación.");
                select_device = false;
                dirty = true;
            }
            if (count && !test_batch && (hit == UI_TEST_ALL || (buttons & VPAD_BUTTON_X))) {
                test_ok = test_failed = 0;
                for (size_t i = 0; i < count; ++i) {
                    size_t slot = slot_for(outbound, &view.connections[i].device);
                    if (slot < CONNECTION_LIMIT && !outbound[slot].disconnected) outbound[slot].manual_test = true;
                }
                test_batch = true;
                audio_play(SOUND_SEARCH);
                snprintf(notice, sizeof(notice), "Probando todas las conexiones…");
            } else if (view.connection_selected < count && (hit == UI_TEST_LINK || select_device)) {
                size_t slot = slot_for(outbound, &view.connections[view.connection_selected].device);
                if (slot < CONNECTION_LIMIT && !outbound[slot].client_test_start &&
                    !(link_job.active && link_job.slot == slot && link_job.operation == TEST_LINK)) {
                    if (outbound[slot].disconnected) {
                        lan_allow_peer(&outbound[slot].device);
                        outbound[slot].disconnected = false;
                    }
                    outbound[slot].manual_test = true;
                    audio_play(SOUND_SEARCH);
                    snprintf(notice, sizeof(notice), "Prueba en espera para %.65s.", outbound[slot].device.name);
                }
            } else if (view.connection_selected < count && hit == UI_DROP_LINK) {
                LanServer device = view.connections[view.connection_selected].device;
                if (link_job.active && link_job.operation != DISCONNECT_LINK &&
                    !strcmp(link_job.device.host, device.host)) cancel_link();
                if (view.target && !strcmp(view.target->host, device.host)) view.target = NULL;
                for (size_t i = 0; i < CONNECTION_LIMIT; ++i) {
                    if (strcmp(outbound[i].device.host, device.host)) continue;
                    outbound[i] = (OutboundLink){.device = outbound[i].device, .retries = 4, .disconnected = true};
                }
                lan_forget_peer(&device);
                audio_play(SOUND_DISCONNECT);
                if (!device.client_only && closing_count < LAN_MAX_SERVERS) closing[closing_count++] = device;
                snprintf(notice, sizeof(notice), "%.69s desconectado de la Wii U.", device.name);
            } else if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                open_section(UI_HOME);
                audio_play(SOUND_BACK);
            }
            if (hit != UI_NONE || buttons) dirty = true;
            if ((buttons & VPAD_BUTTON_X) && hit == UI_NONE && !count) hit = UI_SEARCH;
            buttons = 0;
            if (hit != UI_SEARCH && hit != UI_STOP && hit != UI_HOST) hit = UI_NONE;
        }

        if ((hit == UI_SETTINGS || (buttons & VPAD_BUTTON_ZL && !view.saved && !(view.cloud && (drive_view()->detail || drive_can_browse_save())))) && !view.queue_open) {
            view.settings_open = !view.settings_open;
            if (view.settings_open) {
                view.music_count = audio_list_tracks();
                view.settings_selected = 0;
                view.settings_page = view.cache_page = 0;
                view.settings_notice[0] = 0;
            }
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.settings_open && !view.queue_open && hit != UI_QUEUE && !(buttons & VPAD_BUTTON_ZR)) {
            size_t elements = view.cache_page == 1 ? 4 : view.cache_page == 2 ? 1 :
                view.cache_page == 3 ? 1 : ui_settings_count(&view);
            if (hit >= 0 && (size_t)hit < elements) view.settings_selected = (size_t)hit;
            if (buttons & VPAD_BUTTON_UP && view.settings_selected) --view.settings_selected;
            if (buttons & VPAD_BUTTON_DOWN) {
                if (view.settings_selected+1<elements) ++view.settings_selected;
                else if (elements && !view.list_edge) { view.list_edge=OSGetSystemTime(); audio_play(SOUND_KEY); }
            }
            bool level = view.settings_page==2 && view.settings_selected>=3 && view.settings_selected<=5;
            if (view.settings_page==2 && !level && (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))) {
                size_t first=view.settings_selected<3 ? 0 : 6, n=first ? 2 : 3;
                view.settings_selected=first+(view.settings_selected-first+((buttons & VPAD_BUTTON_LEFT) ? n-1 : 1))%n;
            }
            if (elements && (hit >= 0 || (buttons & VPAD_BUTTON_A) || (level && (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))))) {
                size_t index = view.settings_selected;
                if (!view.settings_page && !view.cache_page && index == 1) {
                    view.cache_page = 1;
                    saves_cache_inventory(&view.cache);
                    view.settings_selected = 0;
                    view.settings_notice[0] = 0;
                } else if (view.cache_page == 1) {
                    view.cache_group = index;
                    view.cache_page = index == 3 ? 3 : 2;
                    view.settings_selected = 0;
                    view.settings_notice[0] = 0;
                } else if (view.cache_page == 2) {
                    view.cache_page = 3;
                    view.settings_selected = 0;
                } else if (view.cache_page == 3) {
                    const unsigned kinds[] = {SAVE_CACHE_GAMES,SAVE_CACHE_MIIS,SAVE_CACHE_INDEX,SAVE_CACHE_IMAGES};
                    bool ok = saves_cache_clear(kinds[view.cache_group]);
                    saves_cache_inventory(&view.cache);
                    view.cache_page = 1;
                    view.settings_selected = view.cache_group;
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? "Limpieza completada." :
                             "Limpieza incompleta. Comprueba la SD o espera a que termine la carga.");
                    audio_play(ok ? SOUND_ACCEPT : SOUND_ERROR);
                } else if (!view.settings_page) {
                    view.settings_page = index==0 ? 1 : index==2 ? 2 : 5;
                    view.settings_selected=0; view.settings_notice[0]=0;
                } else if (view.settings_page==5) {
                    if (!lan_cycle_rule()) snprintf(view.settings_notice,sizeof(view.settings_notice),"No se pudo guardar la regla en la SD.");
                } else if (view.settings_page==1) {
                    bool ok=ui_toggle_tv_hd(sd ? WHBGetSdCardMountPath() : NULL);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? "Reabre Cream Cloud para aplicar la resolución." : "No se pudo guardar la resolución.");
                } else if (view.settings_page==3) {
                    bool ok=audio_import(index);
                    view.music_count=audio_list_tracks(); view.settings_page=2; view.settings_selected=7;
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? "Pista agregada a la biblioteca." : "La pista ya existe o no se pudo copiar.");
                } else if (level) {
                    int direction=(buttons & VPAD_BUTTON_LEFT) ? -1 : 1;
                    if (hit>=0 || (buttons & VPAD_BUTTON_A)) direction=audio_level(index-3)==100 ? -10 : 1;
                    bool ok=audio_adjust(index-3,direction);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? "" : "Nivel aplicado. No se pudo guardar en la SD.");
                    if (index==5) transfer_feedback(SOUND_START); else audio_play(SOUND_KEY);
                } else if (view.settings_page==2 && index==7) {
                    view.music_count=audio_import_choices(); view.settings_page=3; view.settings_selected=0; view.settings_notice[0]=0;
                } else if (view.settings_page==2 && index==6) {
                    view.settings_page=4; view.settings_selected=0; view.settings_notice[0]=0;
                } else {
                    bool ok=view.settings_page==4 ? audio_set_music(index ? audio_track(index-1) : NULL,false) :
                        index==1 ? audio_toggle_music() : audio_skip_track(index==0 ? -1 : 1);
                    snprintf(view.settings_notice,sizeof(view.settings_notice),"%s",ok ? "Preferencia aplicada." : "No se pudo abrir la pista.");
                }
            }
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                if (view.settings_page) {
                    unsigned previous=view.settings_page;
                    view.settings_page=previous==3 || previous==4 ? 2 : 0;
                    view.settings_selected=previous==3 ? 7 : previous==4 ? 6 : previous==5 ? 3 : previous==2 ? 2 : 0;
                    view.music_count=audio_list_tracks(); view.settings_notice[0]=0;
                } else if (!view.cache_page) view.settings_open = false;
                else {
                    view.cache_page = view.cache_page == 1 ? 0 : view.cache_page == 3 && view.cache_group < 3 ? 2 : 1;
                    view.settings_selected = view.cache_page == 2 ? 0 :
                                             view.cache_page == 1 ? view.cache_group : 1;
                    view.settings_notice[0] = 0;
                }
            }
            if (buttons || hit != UI_NONE) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
#ifdef CREAM_PERF
        if (profile_modifier && (buttons & VPAD_BUTTON_ZR)) {
            perf_toggle(sd ? WHBGetSdCardMountPath() : NULL, ui_backend());
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
#endif
        if (hit == UI_QUEUE || (buttons & VPAD_BUTTON_ZR)) {
            view.queue_open = !view.queue_open;
            view.queue_detail = false;
            view.queue_notice[0] = 0;
            if (view.queue_open) {
                view.dock_tab = DOCK_LINKS;
                view.dock_focus = -1;
                view.dock_peer = 0;
                view.queue_selected = 0;
                for (size_t i = 0; i < queue_view.count; ++i) {
                    SendState state = queue_view.rows[i].state;
                    if (state == PACKING || state == UPLOADING || state == QUEUED) {
                        view.queue_selected = i;
                        break;
                    }
                }
            }
            audio_play(view.queue_open ? SOUND_OPEN : SOUND_BACK);
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.queue_open && (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT))) {
            int from = view.dock_focus < 0 ? (int)view.dock_tab : view.dock_focus;
            view.dock_focus = (from + ((buttons & VPAD_BUTTON_LEFT) ? 2 : 1)) % 3;
            buttons &= ~(VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT);
            dirty = true;
        }
        if (view.queue_open && view.dock_focus >= 0) {
            if (buttons & VPAD_BUTTON_A) {
                const int tabs[] = {UI_DOCK_LINKS,UI_DOCK_QUEUE,UI_DOCK_ALERTS};
                hit = tabs[view.dock_focus];
            } else if (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_DOWN)) {
                view.dock_focus = -1;
                dirty = true;
            }
        }
        if (view.queue_open && (hit == UI_DOCK_ALERTS || hit == UI_DOCK_LINKS || hit == UI_DOCK_QUEUE ||
                                hit == UI_DOCK_PREVIOUS || hit == UI_DOCK_NEXT || (buttons & (VPAD_BUTTON_L | VPAD_BUTTON_R)))) {
            view.dock_focus = -1;
            view.dock_tab = hit == UI_DOCK_ALERTS ? DOCK_ALERTS : hit == UI_DOCK_LINKS ? DOCK_LINKS :
                hit == UI_DOCK_QUEUE ? DOCK_TRANSFERS : (view.dock_tab + ((hit == UI_DOCK_PREVIOUS || (buttons & VPAD_BUTTON_L)) ? 2 : 1)) % 3;
            view.queue_detail = false;
            dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.queue_open && view.dock_tab != DOCK_TRANSFERS) {
            if (view.dock_tab == DOCK_ALERTS) {
                if (hit >= 0 && (unsigned)hit < view.alert_count) view.alert_selected = (unsigned)hit;
                if ((buttons & VPAD_BUTTON_UP) && view.alert_selected) --view.alert_selected;
                if ((buttons & VPAD_BUTTON_DOWN) && view.alert_selected + 1 < view.alert_count) ++view.alert_selected;
                if (view.alert_count && (hit == UI_DOCK_DISMISS || (buttons & VPAD_BUTTON_X))) {
                    view.delete_dialog = 4;
                    snprintf(view.delete_notice,sizeof(view.delete_notice),"%s",view.alerts[view.alert_selected]);
                }
                if (hit != UI_NONE || buttons) dirty = true;
            }
            if (view.dock_tab == DOCK_LINKS) {
                if ((hit==UI_SETTINGS || (buttons & VPAD_BUTTON_A)) && view.dock_peer<view.connection_count) {
                    bool saved=lan_cycle_device_rule(&view.connections[view.dock_peer].device);
                    audio_play(saved ? SOUND_ACCEPT : SOUND_ERROR);
                    dirty=true;
                }
                if (hit>=0 && (size_t)hit<view.connection_count) { view.dock_peer=(size_t)hit; dirty=true; }
                if ((hit==UI_DROP_LINK || (buttons & VPAD_BUTTON_X)) && view.dock_peer<view.connection_count) {
                    LanServer device=view.connections[view.dock_peer].device;
                    if (link_job.active && !strcmp(link_job.device.host,device.host)) cancel_link();
                    for (size_t i=0;i<CONNECTION_LIMIT;++i)
                        if (!strcmp(outbound[i].device.host,device.host))
                            outbound[i]=(OutboundLink){.device=outbound[i].device,.retries=4,.disconnected=true};
                    lan_forget_peer(&device);
                    if (!device.client_only && closing_count<LAN_MAX_SERVERS) closing[closing_count++]=device;
                    audio_play(SOUND_DISCONNECT); dirty=true;
                }
                if (hit==UI_ALL || (buttons & VPAD_BUTTON_Y)) {
                    cancel_link(); view.target=NULL;
                    for (size_t i=0;i<view.connection_count;++i) {
                        LanServer device=view.connections[i].device;
                        lan_forget_peer(&device);
                        if (!device.client_only && closing_count<LAN_MAX_SERVERS) closing[closing_count++]=device;
                    }
                    for (size_t i=0;i<CONNECTION_LIMIT;++i) if (outbound[i].device.port)
                        outbound[i]=(OutboundLink){.device=outbound[i].device,.retries=4,.disconnected=true};
                    audio_play(SOUND_DISCONNECT); dirty=true;
                }
                if (hit==UI_STOP && view.hosting) {
                    lan_host_stop(); lan_enabled=false; listener_ready=false; view.hosting=false; dirty=true;
                }
                if ((buttons & VPAD_BUTTON_UP) && view.dock_peer) { --view.dock_peer; dirty = true; }
                if ((buttons & VPAD_BUTTON_DOWN) && view.dock_peer + 1 < view.connection_count) {
                    ++view.dock_peer;
                    dirty = true;
                }
            }
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) { view.queue_open = false; dirty = true; }
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.queue_open && view.dock_tab == DOCK_TRANSFERS) {
            bool previous = (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_LEFT)) || hit == UI_PREVIOUS;
            bool next = (buttons & (VPAD_BUTTON_DOWN | VPAD_BUTTON_RIGHT)) || hit == UI_NEXT;
            if (!view.queue_detail) {
                if (hit >= 0 && (size_t)hit < queue_view.count) view.queue_selected = (size_t)hit;
                if (previous && view.queue_selected) --view.queue_selected;
                if (next && view.queue_selected+1<queue_view.count) ++view.queue_selected;
                else if (next && queue_view.count && !view.list_edge) { view.list_edge=OSGetSystemTime(); audio_play(SOUND_KEY); }
            }
            if (view.queue_selected < queue_view.count) {
                const SendRow *row = &queue_view.rows[view.queue_selected];
                if (hit == UI_QUEUE_DETAIL || (buttons & VPAD_BUTTON_A)) {
                    view.queue_detail = true;
                    view.queue_notice[0] = 0;
                }
                if ((buttons & VPAD_BUTTON_X) || hit == UI_SEND) {
                    if (row->state == SEND_FAILED) {
                        bool ok = send_queue_retry(row->batch, row->target);
                        snprintf(view.queue_notice, sizeof(view.queue_notice), "%s",
                                 ok ? "Reintento añadido a la cola." : "El envío ya cambió de estado.");
                    } else send_queue_cancel(row->batch, row->target);
                }
                if ((buttons & VPAD_BUTTON_PLUS) || hit == UI_QUEUE_LOG) {
                    bool ok = send_queue_save_log(sd ? WHBGetSdCardMountPath() : NULL, row);
                    snprintf(view.queue_notice, sizeof(view.queue_notice), "%s", ok ?
                             "Guardado en cream-cloud-envios.log." : "No se pudo guardar el log en la SD.");
                    audio_play(ok ? SOUND_SUCCESS : SOUND_ERROR);
                }
            }
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B)) {
                if (view.queue_detail) view.queue_detail = false;
                else view.queue_open = false;
                view.queue_notice[0] = 0;
                audio_play(SOUND_BACK);
            } else if (previous || next || hit >= 0) audio_play(SOUND_MOVE);
            if (buttons || hit != UI_NONE) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.saved && view.save_panel && !view.queue_open && view.transfer.page == TRANSFER_NONE) {
            if (buttons & VPAD_BUTTON_UP) view.save_panel_choice = (view.save_panel_choice + 3) % 4;
            if (buttons & VPAD_BUTTON_DOWN) view.save_panel_choice = (view.save_panel_choice + 1) % 4;
            if (hit == UI_SAVE_PANEL_PROFILES) view.save_panel_choice = 0;
            if (hit == UI_SEND_LAN) view.save_panel_choice = 1;
            if (hit == UI_DRIVE_UPLOAD) view.save_panel_choice = 2;
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_B) || ((buttons & VPAD_BUTTON_A) && view.save_panel_choice == 3)) {
                view.save_panel = false;
                view.game_selected = saves_refresh_view_order(view.game_selected);
            } else if (!saves_loading() && ((buttons & VPAD_BUTTON_A) || hit == UI_SAVE_PANEL_PROFILES ||
                       hit == UI_SEND_LAN || hit == UI_DRIVE_UPLOAD)) {
                if (!view.save_panel_choice) {
                    view.save_detail = true;
                    view.profile_selected = 0;
                } else if (view.save_panel_choice == 1) {
                    view.transfer = (UiTransfer){.page=TRANSFER_TARGETS,.all=true};
                    collect_receivers(nearby,nearby_count);
                } else if (!drive_view()->linked) {
                    open_section(UI_CLOUD);
                    drive_link_for_upload();
                } else if (drive_upload_save(view.game_selected,0,true,NULL,NULL,false)) {
                    open_section(UI_CLOUD);
                    audio_play(SOUND_START);
                } else {
                    notify_dock("Drive · No se pudo preparar el guardado.");
                    transfer_feedback(SOUND_ERROR);
                }
                view.save_panel = false;
            }
            if (buttons || hit != UI_NONE) dirty = true;
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.saved && !view.save_panel && !view.save_search && !view.queue_open &&
            !view.multi && view.transfer.page == TRANSFER_NONE) {
            if (buttons & VPAD_BUTTON_DOWN) { view.save_control = 1; buttons = 0; dirty = true; }
            if (buttons & VPAD_BUTTON_UP) { view.save_control = 0; buttons = 0; dirty = true; }
            if (view.save_control) {
                unsigned last = view.save_detail ? 1 :
                    saves_game_count() ? 4 : 3;
                if (buttons & VPAD_BUTTON_LEFT) { view.save_control = view.save_control > 1 ? view.save_control-1 : last; dirty = true; }
                if (buttons & VPAD_BUTTON_RIGHT) { view.save_control = view.save_control < last ? view.save_control+1 : 1; dirty = true; }
                if (buttons & VPAD_BUTTON_A) {
                    const int controls[] = {UI_SAVE_ORDER,UI_SAVE_FAVORITES,UI_SAVE_FAVORITE};
                    if (!view.save_detail && view.save_control==last) {
                        open_section(UI_CLOUD);
                        audio_play(SOUND_OPEN);
                        dirty=true;
                    } else hit = view.save_detail ? UI_PROFILE_BACKUP : controls[view.save_control-1];
                }
                buttons &= ~(VPAD_BUTTON_A | VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT);
            }
        }
        if (view.saved && !view.save_panel && !view.save_search && view.transfer.page == TRANSFER_NONE) {
            size_t index = view.save_detail ? view.profile_selected : view.game_selected;
            size_t count = view.save_detail ? saves_profile_count() : saves_game_count();
            uint32_t id = 0;
            const char *name = NULL;
            bool backup = view.save_detail && !view.multi &&
                hit == UI_PROFILE_BACKUP &&
                saves_export_profile(index, &id, &name) && id;
            if (!view.multi && count && (hit == UI_MARK || (buttons & VPAD_BUTTON_ZL))) {
                start_multi(index);
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (backup) {
                view.transfer = (UiTransfer){.page = TRANSFER_ACTIONS, .profile_backup = true};
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            } else if ((view.multi && view.marked) || (!view.multi && view.save_detail && count)) {
                if (hit == UI_TRANSFER || (buttons & VPAD_BUTTON_X) ||
                    (view.multi && (hit == UI_COPY || (buttons & VPAD_BUTTON_PLUS)))) {
                    view.transfer = (UiTransfer){.page = view.multi ? TRANSFER_ACTIONS : TRANSFER_SCOPE,
                        .selection = view.multi};
                    buttons = 0;
                    hit = UI_NONE;
                    audio_play(SOUND_OPEN);
                    dirty = true;
                }
            }
        }
        if (view.transfer.page != TRANSFER_NONE) {
            UiTransfer *t = &view.transfer;
            const bool back = hit == UI_BACK || (buttons & VPAD_BUTTON_B);
            const bool accept = (buttons & VPAD_BUTTON_A) != 0;
            const bool previous = (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_UP)) != 0;
            const bool next = (buttons & (VPAD_BUTTON_RIGHT | VPAD_BUTTON_DOWN)) != 0;
            if (t->page == TRANSFER_SCOPE) {
                if (back) {
                    t->page = TRANSFER_NONE;
                    audio_play(SOUND_BACK);
                } else if (accept || hit == UI_ONE || hit == UI_ALL) {
                    if (hit == UI_ONE || hit == UI_ALL) t->all = hit == UI_ALL;
                    t->page = TRANSFER_ACTIONS;
                    audio_play(SOUND_OPEN);
                } else if (previous || next) {
                    t->all = next;
                    audio_play(SOUND_MOVE);
                }
                if (back || accept || hit == UI_ONE || hit == UI_ALL || previous || next) dirty = true;
            } else if (t->page == TRANSFER_ACTIONS) {
                if (previous || next) {
                    t->action = (t->action + (previous ? 2 : 1)) % 3;
                    audio_play(SOUND_MOVE);
                }
                bool choose = accept || hit == UI_COPY || hit == UI_SEND_LAN || hit == UI_DRIVE_UPLOAD;
                if (hit == UI_COPY) t->action = 0;
                if (hit == UI_SEND_LAN) t->action = 1;
                if (hit == UI_DRIVE_UPLOAD) t->action = 2;
                if (back) {
                    t->page = t->selection || t->profile_backup ? TRANSFER_NONE : TRANSFER_SCOPE;
                    audio_play(SOUND_BACK);
                } else if (choose) {
                    if (t->action == 0) enqueue_save(sd, true);
                    else if (t->action == 1) {
                        t->page = TRANSFER_TARGETS;
                        collect_receivers(nearby, nearby_count);
                        audio_play(SOUND_OPEN);
                    } else {
                        const DriveView *drive = drive_view();
                        if (!drive->linked) {
                            open_section(UI_CLOUD);
                            t->page = TRANSFER_NONE;
                            drive_link_for_upload();
                        } else if (drive_upload_save(view.game_selected, view.profile_selected, t->all,
                            t->selection && !view.save_detail ? view.marked_games : NULL,
                            t->selection && view.save_detail ? view.marked_profiles : NULL, t->profile_backup)) {
                            open_section(UI_CLOUD);
                            t->page = TRANSFER_NONE;
                            audio_play(SOUND_START);
                        } else {
                            snprintf(t->message, sizeof(t->message), "%s", drive->busy ?
                                "Espera a que termine la operación de Drive." : "No se pudo preparar la subida. Revisa la SD y la selección.");
                            t->page = TRANSFER_RESULT;
                            audio_play(SOUND_ERROR);
                        }
                    }
                }
                if (back || choose || previous || next) dirty = true;
            } else if (t->page == TRANSFER_TARGETS) {
                if (t->count && (previous || next)) {
                    t->selected = previous ? (t->selected + t->count - 1) % t->count :
                                  (t->selected + 1) % t->count;
                    audio_play(SOUND_MOVE);
                    dirty = true;
                }
                if (back) {
                    t->page = t->received || t->multimedia ? TRANSFER_NONE : TRANSFER_ACTIONS;
                    audio_play(SOUND_BACK);
                    dirty = true;
                } else if (t->checked && (hit == UI_SEND || (buttons & VPAD_BUTTON_R))) {
                    enqueue_save(sd, false);
                    dirty = true;
                } else if (t->count && (accept || (hit >= 0 && (size_t)hit < t->count))) {
                    if (hit >= 0) t->selected = (size_t)hit;
                    const LanServer *device = &t->devices[t->selected];
                    if (includes_device(view.links, view.link_count, device)) {
                        t->checked ^= 1u << t->selected;
                        t->message[0] = 0;
                        audio_play(SOUND_ACCEPT);
                    } else {
                        const size_t slot = slot_for(outbound, device);
                        if (slot < CONNECTION_LIMIT && !link_job.active && start_link(CONNECT_LINK, slot, device)) {
                            lan_allow_peer(device);
                            outbound[slot].disconnected = false;
                            snprintf(t->message,sizeof(t->message),"Verificando %.70s…",device->name);
                        } else snprintf(t->message,sizeof(t->message),"%s",link_job.active ?
                            "Hay otra verificación en curso." : "No se pudo iniciar la verificación.");
                    }
                    dirty = true;
                } else if ((hit == UI_SEARCH || (buttons & VPAD_BUTTON_X)) && !discovery.started) {
                    if (!network) network = start_network(&ac);
                    if (network && start_scan(has_manual ? &manual : NULL)) {
                        view.activity = UI_SCANNING;
                        audio_play(SOUND_START);
                        dirty = true;
                    }
                }
            } else if (t->page == TRANSFER_RESULT && (back || accept)) {
                t->page = t->received || t->multimedia ? TRANSFER_TARGETS : TRANSFER_ACTIONS;
                audio_play(SOUND_BACK);
                dirty = true;
            }
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.saved && !view.save_detail && !view.save_search && saves_filter_step()) {
            audio_play(saves_game_count() ? SOUND_RESULTS : SOUND_BACK);
            dirty = true;
        }
        if (view.saved && !view.multi && !view.save_detail && !view.save_search &&
            (hit == UI_FIND_GAME || (buttons & VPAD_BUTTON_X))) {
            if (!saves_filter_busy() && !saves_game_count()) view.query[0] = 0;
            view.save_search = true;
            audio_play(SOUND_OPEN);
            view.numeric_keys = false;
            view.key_selected = 0;
            buttons = 0;
            hit = UI_NONE;
            dirty = true;
        }
        if (view.saved && !view.save_search && !view.save_detail && !view.multi &&
            !view.queue_open && view.transfer.page == TRANSFER_NONE) {
            if (hit == UI_SAVE_ORDER) {
                saves_cycle_order(view.query);
                view.game_selected = 0;
                dirty = true;
            } else if (hit == UI_SAVE_FAVORITES) {
                saves_switch_favorites(view.query);
                view.game_selected = 0;
                dirty = true;
            } else if (hit == UI_SAVE_FAVORITE || (buttons & VPAD_BUTTON_Y)) {
                if (saves_game_count() && !saves_toggle_favorite(view.game_selected,view.query)) {
                    notify_dock("No se pudo guardar el favorito en la SD.");
                    transfer_feedback(SOUND_ERROR);
                }
                if (saves_favorites_only()) view.game_selected = 0;
                dirty = true;
            }
        }
        if ((view.saved && view.save_search) || (view.cloud && view.drive_rename_open)) {
            const bool rename_slot = view.drive_rename_open;
            int dx = !!(buttons & VPAD_BUTTON_RIGHT) - !!(buttons & VPAD_BUTTON_LEFT);
            int dy = !!(buttons & VPAD_BUTTON_DOWN) - !!(buttons & VPAD_BUTTON_UP);
            size_t focus = ui_move_key(&view,dx,dy);
            if (hit >= 0 && hit < UI_KEY_COUNT) focus = (size_t)hit;
            if (focus != view.key_selected) {
                view.key_selected = focus;
                dirty = true;
            }
            if (hit >= 0 || (buttons & VPAD_BUTTON_A)) {
                bool submit = view.key_selected == UI_KEY_COUNT - 1;
                if (rename_slot && submit) {
                    drive_rename(view.rename);
                    view.drive_rename_open = false;
                } else ui_edit_query(&view, view.key_selected);
                audio_play(submit ? (rename_slot ? SOUND_ACCEPT : SOUND_SEARCH) : SOUND_KEY);
                dirty = true;
            }
            if (buttons & VPAD_BUTTON_Y) {
                ui_edit_query(&view, UI_KEY_COUNT - 2);
                dirty = true;
            }
            if (buttons & VPAD_BUTTON_B) {
                ui_edit_query(&view, UI_KEY_COUNT - 3);
                dirty = true;
            }
            if (hit == UI_BACK || (buttons & VPAD_BUTTON_PLUS)) {
                if (rename_slot && (buttons & VPAD_BUTTON_PLUS)) drive_rename(view.rename);
                view.save_search = view.drive_rename_open = false;
                audio_play(rename_slot ? SOUND_BACK : SOUND_SEARCH);
                dirty = true;
            }
            if (!rename_slot && !view.save_search) {
                saves_set_filter(view.query);
                view.game_selected = 0;
            }
            buttons = 0;
            hit = UI_NONE;
        }
        if (view.saved && !view.save_search && !view.save_panel) {
            const size_t entries = view.save_detail ? saves_profile_count() : saves_game_count();
            size_t *cursor = view.save_detail ? &view.profile_selected : &view.game_selected;
            bool previous = hit == UI_PREVIOUS || (buttons & (VPAD_BUTTON_LEFT | VPAD_BUTTON_UP));
            bool next = hit == UI_NEXT || (buttons & (VPAD_BUTTON_RIGHT | VPAD_BUTTON_DOWN));
            if (entries && previous && *cursor > 0) {
                --*cursor;
                audio_play(SOUND_MOVE);
                dirty = true;
            } else if (entries && next && *cursor + 1 < entries) {
                ++*cursor;
                audio_play(SOUND_MOVE);
                dirty = true;
            }
            if (entries && hit >= 0 && (size_t)hit < entries) {
                *cursor = (size_t)hit;
                dirty = true;
            }
            if (view.multi && entries && (hit >= 0 || (buttons & VPAD_BUTTON_A))) {
                toggle_mark(*cursor);
                bool marked = view.save_detail ? view.marked_profiles[*cursor] : view.marked_games[*cursor];
                audio_play(marked ? SOUND_MARK : SOUND_UNMARK);
                dirty = true;
            } else if (view.multi && (hit == UI_BACK || (buttons & VPAD_BUTTON_B))) {
                view.multi = false;
                view.marked = 0;
                dirty = true;
            } else if (!view.save_detail && entries && (hit >= 0 || (buttons & VPAD_BUTTON_A))) {
                if (saves_select_game(view.game_selected)) {
                    audio_play(SOUND_PROFILE);
                    view.save_panel = true;
                    view.save_panel_choice = 0;
                    view.save_panel_start = OSGetSystemTime();
                    view.save_control = 0;
                    dirty = true;
                }
            } else if (view.save_detail && (hit == UI_BACK || (buttons & VPAD_BUTTON_B))) {
                view.save_detail = false;
                view.save_control = 0;
                view.game_selected = saves_refresh_view_order(view.game_selected);
                audio_play(SOUND_BACK);
                dirty = true;
            } else if (buttons & VPAD_BUTTON_B) {
                return_to_service();
                dirty = true;
            }
        }
        if (view.saved) {
            buttons = 0;
            hit = UI_NONE;
        }
        if (!view.cloud && view.count &&
            (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_DOWN | VPAD_BUTTON_LEFT | VPAD_BUTTON_RIGHT))) {
            bool previous = (buttons & (VPAD_BUTTON_UP | VPAD_BUTTON_LEFT)) != 0;
            view.selected = previous ? (view.selected + view.count - 1) % view.count
                                     : (view.selected + 1) % view.count;
            show_selected(view.devices, view.count, view.selected);
            audio_play(SOUND_MOVE);
            dirty = true;
        }
        if (!view.settings_open && !view.saved && !view.cloud && active && (hit == UI_STOP || (buttons & VPAD_BUTTON_MINUS))) {
            cancel_link();
            view.target = NULL;
            for (size_t i = 0; i < LAN_MAX_SERVERS && closing_count < LAN_MAX_SERVERS; ++i)
                if (outbound[i].device.port && !outbound[i].disconnected) closing[closing_count++] = outbound[i].device;
            memset(outbound, 0, sizeof(outbound));
            lan_host_stop();
            test_batch = false;
            listener_ready = false;
            lan_enabled = false;
            search = false;
            atomic_store(&discovery.cancel, true);
            view.hosting = false;
            view.link_count = 0;
            view.peer = NULL;
            reconnecting = active = false;
            view.activity = UI_IDLE;
            own_ip[0] = 0;
            snprintf(notice, sizeof(notice), "Conexión apagada.");
            audio_play(SOUND_BACK);
            dirty = true;
        } else if (!view.settings_open && !view.saved && !view.cloud && !active && (hit == UI_HOST || (buttons & VPAD_BUTTON_PLUS))) {
            if (!network) network = start_network(&ac);
            lan_enabled = true;
            if (network) listener_ready = start_host(own_ip);
            view.hosting = listener_ready;
            audio_play(listener_ready ? SOUND_START : SOUND_ERROR);
            snprintf(notice, sizeof(notice), "%s", view.hosting ? "Servidor listo para recibir una conexión."
                                                               : "No se pudo iniciar el servidor.");
            dirty = true;
        } else if (!view.queue_open && !view.settings_open && !view.saved && !view.cloud &&
                   (search || hit == UI_SEARCH || ((buttons & VPAD_BUTTON_X) && !(buttons & VPAD_BUTTON_B)))) {
            search = false;
            if (discovery.started) {
                atomic_store(&discovery.cancel, true);
                view.activity = UI_IDLE;
                snprintf(notice, sizeof(notice), "Búsqueda cancelada.");
                audio_play(SOUND_BACK);
            } else {
                lan_enabled = true;
                if (!network) network = start_network(&ac);
                if (network) {
                    listener_ready = start_host(own_ip);
                    if (start_scan(has_manual ? &manual : NULL)) {
                        view.activity = UI_SCANNING;
                        snprintf(notice, sizeof(notice), "Buscando dispositivos…");
                        audio_play(SOUND_START);
                    } else {
                        snprintf(notice, sizeof(notice), "No se pudo iniciar la búsqueda.");
                    }
                } else {
                    snprintf(notice, sizeof(notice), "Sin red. Pulsa X para reintentar.");
                }
            }
            dirty = true;
        } else if (!view.queue_open && !view.settings_open && !view.saved && !view.cloud && network && view.count &&
                   (hit >= 0 || ((buttons & VPAD_BUTTON_A) && !(buttons & VPAD_BUTTON_B)))) {
            if (hit >= 0) view.selected = (size_t)hit;
            LanServer target = view.devices[view.selected];
            size_t slot = slot_for(outbound, &target);
            if (includes_device(links, view.link_count, &target)) {
                snprintf(notice, sizeof(notice), "%.80s ya está conectado.", target.name);
            } else if (slot == CONNECTION_LIMIT) {
                snprintf(notice, sizeof(notice), "Se alcanzó el límite de conexiones salientes.");
            } else if (!view.target) {
                if (link_job.active && link_job.operation == CHECK_LINK) cancel_link();
                if (start_link(CONNECT_LINK, slot, &target)) {
                    lan_allow_peer(&target);
                    outbound[slot].disconnected = false;
                    visible_target = target;
                    view.target = &visible_target;
                    view.verification = 0;
                    view.verification_message[0] = 0;
                    view.activity = UI_VERIFYING;
                    animation_start = OSGetSystemTime();
                } else {
                    snprintf(notice, sizeof(notice), link_job.active ? "Hay otra verificación en curso." : "No se pudo iniciar la conexión.");
                }
            }
            dirty = true;
        }
        if (graphics && (buttons & VPAD_BUTTON_B) && (buttons & VPAD_BUTTON_PLUS) && view.cloud && sd) {
            char path[256];
            snprintf(path, sizeof(path), "%s/cream-cloud-captura.bmp", WHBGetSdCardMountPath());
            WHBLogPrint(ui_save_capture(path, &view) ? "Captura guardada." : "No se pudo guardar la captura.");
        }
        if (!view.cloud && (buttons & VPAD_BUTTON_B) && (buttons & VPAD_BUTTON_A) && view.peer && sd) {
            snprintf(notice, sizeof(notice), "%s",
                     send_file(view.peer, test_path) ? "prueba.txt enviado." : "No se pudo enviar prueba.txt.");
            dirty = true;
        }
        if ((buttons & VPAD_BUTTON_B) && (buttons & VPAD_BUTTON_X)) {
            if (diagnostic) stop_diagnostic();
            else if (sd) start_diagnostic();
        }

        if (!view.target && view.activity != UI_SCANNING) {
            bool recovering = false;
            for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) recovering |= outbound[i].retries && outbound[i].retries <= 3;
            UiActivity state = recovering && !view.link_count ? UI_RECONNECTING : UI_IDLE;
            if (view.activity != state) dirty = true;
            view.activity = state;
        }
        if (!view.queue_open && !view.settings_open && view.cloud && view.transfer.page == TRANSFER_NONE) {
            const DriveView *drive = drive_view();
            const bool detail = drive->detail;
            const bool incidents = drive->page == DRIVE_INCIDENTS;
            if ((hit == UI_BACK || (buttons & VPAD_BUTTON_B)) && !detail && !drive->slot_source &&
                !drive->busy && !drive->transfer && (drive->page != DRIVE_CLOUD || !drive->folder[0]) && !drive->pending) {
                open_section(UI_HOME);
                audio_play(SOUND_BACK);
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (!detail || drive->review) view.received_actions = view.received_picker = false;
            if (detail && !drive->review && !drive->busy && (view.received_actions || view.received_picker ||
                hit == UI_RECEIVED_ACTIONS || (buttons & VPAD_BUTTON_A))) {
                uint32_t ids[12];
                char names[12][64];
                size_t accounts = saves_accounts(ids,names);
                if (view.received_picker) {
                    if (accounts && (hit == UI_NEXT || (buttons & VPAD_BUTTON_RIGHT))) view.received_user = (view.received_user+1)%accounts;
                    if (accounts && (hit == UI_PREVIOUS || (buttons & VPAD_BUTTON_LEFT))) view.received_user = (view.received_user+accounts-1)%accounts;
                    if (hit == UI_DRIVE_BACK || (buttons & VPAD_BUTTON_B)) view.received_picker = false;
                    else if (accounts && (hit == UI_RECEIVED_APPLY || (buttons & VPAD_BUTTON_A)) &&
                             drive_set_target(ids[view.received_user],names[view.received_user])) {
                        drive_prepare_restore();
                        if (drive->review) view.received_actions = view.received_picker = false;
                    }
                } else if (view.received_actions) {
                    if (hit == UI_RECEIVED_MORE || (buttons & (VPAD_BUTTON_LEFT|VPAD_BUTTON_RIGHT))) {
                        view.received_more = !view.received_more;
                        view.received_choice = 0;
                    }
                    if (buttons & VPAD_BUTTON_UP) view.received_choice = (view.received_choice+3)%4;
                    if (buttons & VPAD_BUTTON_DOWN) view.received_choice = (view.received_choice+1)%4;
                    if (hit == UI_DRIVE_BACK || (buttons & VPAD_BUTTON_B)) view.received_actions = false;
                    else if (view.received_more && ((buttons & VPAD_BUTTON_A) || hit == UI_DRIVE_SLOT ||
                             hit == UI_DRIVE_EXPORT || hit == UI_DRIVE_STORAGE || hit == UI_DRIVE_REMOVE)) {
                        unsigned choice = hit == UI_DRIVE_SLOT ? 0 : hit == UI_DRIVE_EXPORT ? 1 :
                            hit == UI_DRIVE_STORAGE ? 2 : hit == UI_DRIVE_REMOVE ? 3 : view.received_choice;
                        if (choice == 0) drive_pick_slot_source();
                        else if (choice == 1) drive_export_opened();
                        else if (choice == 2) drive_storage();
                        else view.delete_dialog = 3;
                        if (choice != 2) view.received_actions = false;
                    }
                    else if ((buttons & VPAD_BUTTON_A) || hit == UI_RECEIVED_PICK || hit == UI_DRIVE_SEND ||
                             hit == UI_DRIVE_UPLOAD || hit == UI_DRIVE_MATCH) {
                        unsigned choice = hit == UI_RECEIVED_PICK ? 0 : hit == UI_DRIVE_MATCH ? 1 :
                            hit == UI_DRIVE_SEND ? 2 : hit == UI_DRIVE_UPLOAD ? 3 : view.received_choice;
                        if (choice == 0 && accounts && drive->backup.profiles[drive->profile].id) {
                            view.received_user = 0;
                            view.received_picker = true;
                        } else if (choice == 1) {
                            drive_match_profiles();
                            drive_prepare_restore();
                            view.received_actions = false;
                        } else if (choice == 2 && drive_opened_path()) {
                            view.transfer = (UiTransfer){.page=TRANSFER_TARGETS,.received=true};
                            collect_receivers(nearby,nearby_count);
                            view.received_actions = false;
                        } else if (choice == 3 && drive->linked) {
                            drive_upload_opened();
                            view.received_actions = false;
                        }
                    }
                } else {
                    view.received_actions = true;
                    view.received_more = false;
                    view.received_choice = 0;
                    view.received_start = OSGetSystemTime();
                }
                dirty = true;
                hit = UI_NONE;
                buttons = 0;
            }
            if (hit == UI_DRIVE_CONTENTS || (view.cloud && (buttons & VPAD_BUTTON_ZL) && drive_can_browse_save())) {
                drive_browse_save();
                dirty = true;
            }
            if (hit == UI_DRIVE_GAME || (detail && (buttons & VPAD_BUTTON_R))) {
                drive_next_game();
                dirty = true;
            }
            if (hit == UI_DRIVE_EXPORT || (detail && drive->backup.game_count < 2 && (buttons & VPAD_BUTTON_R))) {
                drive_export_opened();
                dirty = true;
            }
            if (hit == UI_DRIVE_SEND || (detail && (buttons & VPAD_BUTTON_Y))) {
                if (drive_opened_path()) {
                    view.transfer = (UiTransfer){.page=TRANSFER_TARGETS,.received=true};
                    collect_receivers(nearby,nearby_count);
                    dirty = true;
                }
            }
            if (hit == UI_DRIVE_UPLOAD || (detail && (buttons & VPAD_BUTTON_X) && (buttons & VPAD_BUTTON_ZL))) {
                drive_upload_opened();
                buttons &= ~VPAD_BUTTON_X;
                dirty = true;
            }
            if (hit == UI_DRIVE_SLOT || (drive->page == DRIVE_LOCAL && (buttons & VPAD_BUTTON_PLUS))) {
                if (drive->slot_review) drive_replace_slot();
                else drive_pick_slot_source();
                buttons &= ~VPAD_BUTTON_PLUS;
                dirty = true;
            }
            if (drive->slot_review && (buttons & VPAD_BUTTON_PLUS)) {
                drive_replace_slot();
                buttons &= ~VPAD_BUTTON_PLUS;
                dirty = true;
            }
            if (!drive_cloud_media() && drive_name_available() && (hit == UI_DRIVE_RENAME || (buttons & VPAD_BUTTON_PLUS))) {
                view.drive_rename_open = true;
                view.rename[0] = 0;
                view.numeric_keys = false;
            view.key_selected = 0;
                buttons = 0;
                hit = UI_NONE;
                dirty = true;
            }
            if (hit == UI_DRIVE_TRASH || (drive->page == DRIVE_CLOUD && (buttons & VPAD_BUTTON_Y))) {
                if (drive_name_available()) view.delete_dialog = 2;
                dirty = true;
            }
            bool received_list=!detail && (drive->page==DRIVE_RECEIVED || incidents);
            if (hit==UI_DRIVE_PAGE || (!received_list && (buttons & VPAD_BUTTON_RIGHT) && drive->page!=DRIVE_CLOUD)) {
                drive_page(1); dirty=true;
            }
            if (!received_list && (buttons & VPAD_BUTTON_LEFT) && drive->page!=DRIVE_CLOUD) { drive_page(-1); dirty=true; }
            if (hit == UI_DRIVE_BACK || hit == UI_BACK || (buttons & VPAD_BUTTON_B && (detail || incidents || drive->slot_source || drive->transfer || drive->folder[0]))) {
                drive_back(); dirty = true;
            }
            if (hit == UI_DRIVE_TARGET) { drive_target(1); dirty = true; }
            if (hit == UI_DRIVE_CLONE_ALL || (detail && (buttons & VPAD_BUTTON_L) && (buttons & VPAD_BUTTON_X))) {
                drive_clone_all();
                buttons &= ~(VPAD_BUTTON_L | VPAD_BUTTON_X);
                dirty = true;
            }
            if (hit == UI_DRIVE_MATCH || (detail && (buttons & VPAD_BUTTON_L))) { drive_match_profiles(); dirty = true; }
            if (hit == UI_DRIVE_STORAGE || (detail && (buttons & VPAD_BUTTON_ZL))) { drive_storage(); dirty = true; }
            if (hit == UI_DRIVE_UNLINK || hit == UI_DRIVE_REMOVE || (buttons & VPAD_BUTTON_MINUS) ||
                (incidents && (buttons & VPAD_BUTTON_Y))) {
                if (detail) view.delete_dialog = 3;
                else if (incidents) drive_incident_discard();
                else drive_unlink();
                dirty = true;
            }
            if (hit == UI_DRIVE_LOG || (buttons & VPAD_BUTTON_PLUS) || (incidents && (buttons & VPAD_BUTTON_X))) {
                if (detail) drive_prepare_restore();
                else if (incidents) drive_incident_log();
                dirty = true;
            }
            if (hit >= 0) {
                drive_choose((size_t)hit);
                if (!detail && drive->page == DRIVE_CLOUD && !drive->busy) hit = UI_DRIVE;
                dirty = true;
            }
            if ((buttons & VPAD_BUTTON_UP) || (received_list && (buttons & VPAD_BUTTON_LEFT))) { drive_select(-1); dirty = true; }
            if ((buttons & VPAD_BUTTON_DOWN) || (received_list && (buttons & VPAD_BUTTON_RIGHT))) {
                size_t count=detail ? drive->backup.count : drive->count;
                size_t selected=detail ? drive->profile : drive->selected;
                if (count && selected+1<count) drive_select(1);
                else if (count && !view.list_edge) {
                    view.list_edge=OSGetSystemTime();
                    audio_play(SOUND_KEY);
                }
                dirty=true;
            }
            if (hit == UI_DRIVE_REFRESH || (!incidents && (buttons & VPAD_BUTTON_X))) {
                if (detail) drive_toggle_profile();
                else drive_refresh();
                dirty = true;
            }
            if (hit == UI_DRIVE || (buttons & VPAD_BUTTON_A && !(buttons & VPAD_BUTTON_B))) {
                if (!detail && drive->page < DRIVE_RECEIVED && !network) network = start_network(&ac);
                if (detail && !drive->review) drive_prepare_restore();
                else if (network || drive->page >= DRIVE_RECEIVED) drive_action();
                dirty = true;
            }
        }
        if (view.list_edge) {
            if (OSGetSystemTime()-view.list_edge >= OSMillisecondsToTicks(160)) view.list_edge=0;
            dirty=true;
        }
        if (drive_tick()) dirty = true;
        int upload_result = drive_take_upload_result();
        if (upload_result) {
            transfer_feedback(upload_result > 0 ? SOUND_SUCCESS : SOUND_ERROR);
            if (upload_result < 0) notify_dock(drive_view()->status);
            dirty = true;
        }
        if (view.save_panel && OSGetSystemTime()-view.save_panel_start < OSMillisecondsToTicks(220)) dirty = true;
        if (view.received_actions && OSGetSystemTime()-view.received_start < OSMillisecondsToTicks(220)) dirty = true;
        if (drive_take_media() && view.cloud && view.transfer.page == TRANSFER_NONE) {
            dirty = true;
        }
        if (media_tick() && view.gallery) dirty = true;
        if (saves_poll_loading() && (view.saved || view.cloud)) dirty = true;
        if (saves_poll_icons() && (view.saved || view.cloud) && !saves_filter_busy()) dirty = true;
#ifdef CREAM_PERF
        perf_logic(logic_begin, (unsigned)discovery.started + link_job.active +
                   saves_loading() + saves_thumbnails_loading() + (queue_view.active != 0));
#endif
        if (graphics && dirty && ui_ready()) {
            ui_draw(&view);
            dirty = false;
        } else if (graphics && !dirty && ui_ready() && ui_animating(&view)) {
            ui_animate(&view);
        } else if (graphics) {
            if (!dirty) ui_idle(&view);
        } else {
            WHBLogConsoleDraw();
        }
#ifdef CREAM_PERF_BASELINE
        OSSleepTicks(OSMillisecondsToTicks(8));
#else
        if (!graphics || !ui_accelerated()) OSSleepTicks(OSMillisecondsToTicks(2));
        else if (!ui_ready()) OSSleepTicks(OSMillisecondsToTicks(1));
#endif
    }

#ifdef CREAM_PERF
    if (perf_enabled()) perf_toggle(sd ? WHBGetSdCardMountPath() : NULL, ui_backend());
#endif
    if (discovery.started) {
        atomic_store(&discovery.cancel, true);
        pthread_join(discovery.thread, NULL);
    }
    cancel_link();
    send_queue_shutdown();
    drive_shutdown();
    media_shutdown();
    saves_close();
    lan_host_stop();
    if (network) curl_global_cleanup();
    if (ac) ACFinalize();
    stop_diagnostic();
    if (graphics) {
        VPADStopMotor(VPAD_CHAN_0);
        audio_shutdown();
        ui_shutdown();
    }
    else WHBLogConsoleFree();
    if (sd) WHBUnmountSdCard();
    KPADShutdown();
    WHBProcShutdown();
    return 0;
}

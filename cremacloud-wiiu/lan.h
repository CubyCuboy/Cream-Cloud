#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>

enum { LAN_DEFAULT_PORT = 8765, LAN_MAX_SERVERS = 8 };

typedef struct {
    char host[16];
    unsigned short port;
    char name[80];
    char type[24];
    bool client_only;
} LanServer;

size_t lan_discover(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void));
typedef enum { LAN_VERIFY_PING, LAN_VERIFY_PACKET, LAN_VERIFY_CONFIRM } LanVerifyPhase;
bool lan_verify_background(LanServer *server, const char **failure, bool (*running)(void),
                           void (*progress)(LanVerifyPhase));
void lan_register_verified(const LanServer *server);
void lan_clear_verified(const LanServer *server);
bool lan_is_verified_background(const LanServer *server, bool (*running)(void));
void lan_forget_peer(const LanServer *server);
void lan_allow_peer(const LanServer *server);
void lan_notify_disconnect(const LanServer *server, bool (*running)(void));
uint64_t lan_client_seen(const LanServer *server);
bool lan_upload_file(const LanServer *server, FILE *zip, const char *name, const char *mime,
                    void (*progress)(unsigned), bool (*running)(void), char *error, size_t error_size, bool *offered, char offer_id[48]);
int lan_offer_result(const char *id);
bool lan_send_file(const LanServer *server, const void *data, size_t size);

bool lan_host_start(void);
void lan_host_poll(void);
void lan_host_stop(void);

size_t lan_host_peers(LanServer devices[LAN_MAX_SERVERS]);

void lan_set_pump(bool (*callback)(void));

typedef struct { char device[80], address[16], file[160]; } LanOffer;
typedef enum { LAN_DENY, LAN_ONCE, LAN_SESSION, LAN_ALWAYS } LanPermission;
int lan_progress(bool *incoming);
unsigned lan_global_rule(void);
bool lan_cycle_rule(void);
unsigned lan_device_rule(const LanServer *server);
bool lan_cycle_device_rule(const LanServer *server);
void lan_permission_init(const char *mount);
const LanOffer *lan_pending_offer(void);
const char *lan_take_receive_notice(void);
void lan_resolve_offer(LanPermission permission);

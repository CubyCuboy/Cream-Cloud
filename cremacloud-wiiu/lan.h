#pragma once

enum { PROBE_LEG_MS = 850, PROBE_HOLD_MS = 650, PROBE_TAIL_MS = 120 };

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include "lan_slot_scope.h"

enum { LAN_DEFAULT_PORT = 8765, LAN_MAX_SERVERS = 8 };

typedef struct {
    char host[16];
    unsigned short port;
    char name[80];
    char type[24];
    bool client_only;
} LanServer;

size_t lan_discover(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void));
/* Same discovery; omit IPs, subnet and peer identifiers from workspace diagnostics. */
size_t lan_discover_private(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void));
typedef enum { LAN_VERIFY_PING, LAN_VERIFY_PACKET, LAN_VERIFY_CONFIRM } LanVerifyPhase;
bool lan_verify_background(LanServer *server, const char **failure, bool (*running)(void),
                           void (*progress)(LanVerifyPhase), int *ping_ms, bool deliberate);
void lan_register_verified(const LanServer *server);
void lan_clear_verified(const LanServer *server);
enum { LAN_PROBE_ID_CAP=65 };
typedef enum { LAN_PROBE_NONE, LAN_PROBE_RUNNING, LAN_PROBE_MEASURED, LAN_PROBE_FAILED } LanProbePhase;
typedef struct {
    LanProbePhase phase;
    bool requested_by_host;
    unsigned revision;
    int ms;
    char id[LAN_PROBE_ID_CAP];
} LanHostedProbe;
bool lan_recovery_peer_matches(const LanServer *peer,bool (*running)(void));
bool lan_is_verified_background(const LanServer *server, bool (*running)(void));
bool lan_poll_probe_request(const LanServer *server,char id[LAN_PROBE_ID_CAP],bool (*running)(void), int *status_ms);
enum { LAN_RECENT_MAX=6 };
typedef struct { char name[160],state[16];uint64_t bytes,total; } LanRecentEntry;
size_t lan_peer_recent(const LanServer *server,LanRecentEntry entries[LAN_RECENT_MAX]);
bool lan_measure_probe(const LanServer *server,bool (*running)(void),int *ms);
bool lan_report_probe_result(const LanServer *server,const char *id,int ms,bool (*running)(void));
bool lan_take_closed_peer(LanServer *out);
bool lan_peer_excluded(const LanServer *peer);
void lan_forget_peer(const LanServer *server);
void lan_allow_peer(const LanServer *server);
void lan_notify_disconnect(const LanServer *server, bool (*running)(void));
uint64_t lan_client_seen(const LanServer *server);
bool lan_host_probe_begin(const LanServer *server);
bool lan_host_probe_state(const LanServer *server, LanHostedProbe *probe);
void lan_host_probe_expire(const LanServer *server);
typedef enum { TRANSFER_PAUSE, TRANSFER_RESUME, TRANSFER_CANCEL, TRANSFER_PRIORITIZE } TransferControl;
typedef struct { char id[33],sha[65]; long offset; } LanResumeSend;
bool lan_upload_file(const LanServer *server, FILE *zip, const char *name, const char *mime,
                    void (*progress)(unsigned), bool (*running)(void), char *error, size_t error_size, bool *offered, char offer_id[48], void (*reconnecting)(bool), LanResumeSend *resume, bool (*checkpoint)(void));
int lan_offer_result(const char *id);
/* Main-loop only: withdraw exactly one unpublished/download-id offer. */
bool lan_withdraw_offer(const char *id);
bool lan_send_file(const LanServer *server, const void *data, size_t size);
bool lan_slot_scope_hash(const CcSlotScope *scope,char hash[65]);
CcSlotLookup lan_slot_query(const LanServer *server,const CcSlotScope *scope,bool (*running)(void));

bool lan_host_start(void);
void lan_host_poll(void);
void lan_host_stop(void);
void lan_dispose_partials(void);

size_t lan_host_peers(LanServer devices[LAN_MAX_SERVERS]);

void lan_set_pump(bool (*callback)(void));

typedef struct { char device[80], address[16], file[160]; uint64_t bytes; bool save; unsigned serial; } LanOffer;
typedef enum { LAN_DENY, LAN_ONCE, LAN_SESSION, LAN_ALWAYS } LanPermission;
int lan_progress(bool *incoming);
const char *lan_incoming_name(void);
bool lan_incoming_reconnecting(void);
typedef struct { char name[160],sender[80],host[16],type[24];uint64_t bytes,elapsed_ms,key;unsigned progress;bool paused,priority,can_pause,can_priority,reconnecting,deferred; } LanReceiveInfo;
size_t lan_receive_count(void);
bool lan_receive_at(size_t row,LanReceiveInfo *info);
bool lan_receive_key_control(uint64_t key,TransferControl action);
bool lan_receive_info(LanReceiveInfo *info);
bool lan_receive_control_available(TransferControl action);
bool lan_receive_control(TransferControl action);
bool lan_receive_paused(void);
bool lan_transfer_active(void);
unsigned lan_global_rule(void);
void lan_read_connection_prefs(bool *private_ips,bool *live);
bool lan_save_connection_prefs(bool private_ips,bool live);
typedef enum { LAN_NETWORK_NONE, LAN_NETWORK_WIFI, LAN_NETWORK_ETHERNET } LanNetworkKind;
typedef struct { LanNetworkKind kind; char name[40]; } LanNetworkInfo;
void lan_network_info(LanNetworkInfo *info);
const char *lan_network_transport(LanNetworkKind kind);
size_t lan_saved_permissions(void);
bool lan_saved_peer(size_t index,LanServer *peer);
/* A display-name group is only a visual index: trust remains keyed by address AND name. */
size_t lan_permission_groups(void);
size_t lan_permission_group_size(size_t group);
bool lan_permission_group_peer(size_t group,size_t ordinal,LanServer *peer);
bool lan_cycle_rule(void);
unsigned lan_device_rule(const LanServer *server);
bool lan_cycle_device_rule(const LanServer *server);
void lan_permission_init(const char *mount);
const LanOffer *lan_pending_offer(void);
typedef struct {uint32_t peer;char sender[80],name[160],sha[65];bool stored;} LanNoticeObject;
const char *lan_take_receive_notice(void);
const LanNoticeObject *lan_last_notice_object(void);
void lan_resolve_offer(LanPermission permission);

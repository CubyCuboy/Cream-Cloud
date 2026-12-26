#include "archive.h"
#include "file_browser.h"
#include "home_menu.h"
#include "cream_paths.h"
#include "lan.h"
#include "drive.h"
#include "media.h"
#include "third_party/cJSON.h"
#include <pthread.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

#include <arpa/inet.h>
#include <coreinit/time.h>
#include <coreinit/thread.h>
#include <curl/curl.h>
#include <ctype.h>
#include <stdatomic.h>
#include <errno.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha256.h>
#include <nn/ac/ac_c.h>
#include <nsysnet/netconfig.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <whb/log.h>

enum { DISCOVERY_PORT = 8766, DISCOVERY_MS = 2380 };
// This identifier is part of protocol v1 and is independent of the launcher title.
#define LAN_PROTOCOL_APP "Crema Cloud"

static const char discovery_request[] = "CREMA_CLOUD_DISCOVER_V1";
static bool (*pump)(void);
static _Atomic uint32_t verified_remote_ips[LAN_MAX_SERVERS];
static LanServer verified_remote_identity[LAN_MAX_SERVERS];
static void resume_clear_address(uint32_t address);

static bool remote_verified(uint32_t ip)
{
    if (!ip) return false;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (verified_remote_ips[i] == ip) return true;
    return false;
}

static void add_verified(uint32_t ip,const LanServer *identity)
{
    if(!ip)return;
    for(size_t i=0;i<LAN_MAX_SERVERS;++i)if(verified_remote_ips[i]==ip){
        if(strcmp(verified_remote_identity[i].name,identity->name)||strcmp(verified_remote_identity[i].type,identity->type))
            resume_clear_address(ip);
        verified_remote_identity[i]=*identity;return;
    }
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) {
        if (verified_remote_ips[i]) continue;
        verified_remote_identity[i]=*identity;
        verified_remote_ips[i] = ip;
        return;
    }
}

static void remove_verified(uint32_t ip)
{
    if (!ip) return;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (verified_remote_ips[i] == ip) verified_remote_ips[i] = 0;
}
static _Atomic uint32_t recent_requesters[LAN_MAX_SERVERS];
static size_t next_requester;

static void remember_requester(uint32_t address)
{
    if (!address) return;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (recent_requesters[i] == address) return;
    recent_requesters[next_requester] = address;
    next_requester = (next_requester + 1) % LAN_MAX_SERVERS;
}

void lan_set_pump(bool (*callback)(void))
{
    pump = callback;
}

static bool keep_running(void)
{
    return !pump || pump();
}

typedef struct {
    char text[4096];
    size_t size;
} LanResponse;

/* The JVM status response puts a nested peers array before the probe fields.
 * Match root-object keys only, without relying on the order of the fields. */
static const char *json_field(const char *json, const char *key)
{
    size_t length = strlen(key);
    unsigned depth = 0;
    bool field_start = false;
    const char *p=json;
    while (isspace((unsigned char)*p)) ++p;
    if (*p!='{') return NULL;
    for (; *p; ++p) {
        if (*p=='"') {
            const char *start = ++p;
            for (; *p && *p!='"'; ++p) {
                if (*p=='\\' && p[1]) ++p;
            }
            if (!*p) return NULL;
            if (depth==1 && field_start && (size_t)(p-start)==length && !memcmp(start,key,length)) {
                const char *value=p+1;
                while (isspace((unsigned char)*value)) ++value;
                if (*value++!=':') return NULL;
                while (isspace((unsigned char)*value)) ++value;
                return value;
            }
            field_start = false;
        } else if (*p=='{' || *p=='[') {
            ++depth;
            field_start = depth==1;
        } else if (*p=='}' || *p==']') {
            if (depth<=1) return NULL;
            --depth;
            field_start = false;
        } else if (*p==',') {
            field_start = depth==1;
        } else if (!isspace((unsigned char)*p)) {
            field_start = false;
        }
    }
    return NULL;
}

static bool json_string(const char *json, const char *key, char *out, size_t capacity)
{
    const char *p = json_field(json, key);
    if (!p || *p++ != '"') return false;
    size_t size = 0;
    for (; *p && *p != '"'; ++p) {
        unsigned char c = *p;
        if (c == '\\') {
            if (!*++p) return false;
            c = *p;
            if (c == 'u') {
                for (int i = 0; i < 4; ++i) {
                    if (!isxdigit((unsigned char)*++p)) return false;
                }
                c = '?';
            } else if (c != '"' && c != '\\' && c != '/') {
                c = ' ';
            }
        }
        if (size + 1 < capacity) out[size++] = c < 32 ? ' ' : (char)c;
    }
    out[size] = '\0';
    return *p == '"';
}

static bool json_matches(const char *json, const char *key, const char *expected)
{
    const char *value = json_field(json, key);
    if (!value) return false;
    if (*value == '"') {
        char decoded[128];
        return json_string(json, key, decoded, sizeof(decoded)) && !strcmp(decoded, expected);
    }
    size_t n = strlen(expected);
    return !strncmp(value, expected, n)
        && (value[n] == ',' || value[n] == '}' || isspace((unsigned char)value[n]));
}

static bool compatible(const char *json)
{
    return (json_matches(json, "app", LAN_PROTOCOL_APP) ||
            json_matches(json, "app", "Cream Cloud"))
        && json_matches(json, "protocol_version", "1");
}

/* The SSID may be arbitrary bytes. Keep well-formed UTF-8, do not pass controls
 * (including bidi overrides) to the UI, and never split a sequence. */
static void lan_display_ssid(char *out,size_t capacity,const unsigned char *ssid,size_t length)
{
    if(!capacity)return;
    size_t at=0;
    while(length && at+1<capacity) {
        const unsigned c=ssid[0];
        unsigned n=c<0x80?1:c>=0xc2 && c<=0xdf?2:c>=0xe0&&c<=0xef?3:c>=0xf0&&c<=0xf4?4:0;
        bool valid=n>0 && n<=length;
        unsigned code=c & (n==1?127:n==2?31:n==3?15:7);
        for(unsigned i=1;valid && i<n;++i) {
            valid=(ssid[i]&0xc0)==0x80;
            code=(code<<6)|(ssid[i]&63);
        }
        if(valid && ((n==2 && code<0x80) || (n==3 && code<0x800) || (n==4 && code<0x10000) ||
           (code>=0xd800 && code<=0xdfff) || code>0x10ffff))valid=false;
        if(!valid || code<32 || (code>=0x7f && code<=0x9f) ||
           (code>=0x202a && code<=0x202e) || (code>=0x2066 && code<=0x2069)) {
            const unsigned skip=valid?n:1;
            out[at++]='?';ssid+=skip;length-=skip;
            continue;
        }
        if(at+n>=capacity)break;
        memcpy(out+at,ssid,n);at+=n;ssid+=n;length-=n;
    }
    out[at]=0;
}

const char *lan_network_transport(LanNetworkKind kind)
{
    return kind==LAN_NETWORK_WIFI?"Wi-Fi":kind==LAN_NETWORK_ETHERNET?"Ethernet":"Sin conexión local";
}

void lan_network_info(LanNetworkInfo *info)
{
    if(!info)return;
    *info=(LanNetworkInfo){0};
    if(netconf_init()!=0)return;
    uint32_t ip=0;
    if(netconf_get_assigned_address(NET_CONF_INTERFACE_TYPE_ETHERNET,&ip)==0 && ip)
        info->kind=LAN_NETWORK_ETHERNET;
    else if(netconf_get_assigned_address(NET_CONF_INTERFACE_TYPE_WIFI,&ip)==0 && ip) {
        info->kind=LAN_NETWORK_WIFI;
        NetConfWifiConfig wifi={0};
        if(netconf_get_wifi_cfg(&wifi)==0 && wifi.config.ssidlength) {
            size_t n=wifi.config.ssidlength;
            if(n>sizeof(wifi.config.ssid))n=sizeof(wifi.config.ssid);
            lan_display_ssid(info->name,sizeof(info->name),(const unsigned char *)wifi.config.ssid,n);
        }
        /* NetConf returns credentials alongside the SSID; keep no credential bytes. */
        volatile unsigned char *clear=(volatile unsigned char *)&wifi;
        for(size_t i=0;i<sizeof(wifi);++i)clear[i]=0;
    }
    netconf_close();
}
static void local_network(uint32_t *address, uint32_t *mask)
{
    const NetConfInterfaceType interfaces[] = {
        NET_CONF_INTERFACE_TYPE_WIFI, NET_CONF_INTERFACE_TYPE_ETHERNET
    };
    if (netconf_init() == 0) {
        for (size_t i = 0; i < sizeof(interfaces) / sizeof(interfaces[0]); ++i) {
            uint32_t ip = 0, subnet = 0;
            if (netconf_get_assigned_address(interfaces[i], &ip) == 0 && ip &&
                netconf_get_assigned_subnet(interfaces[i], &subnet) == 0 && subnet) {
                *address = ip;
                *mask = subnet;
                break;
            }
        }
        netconf_close();
    }
    if (!*address) ACGetAssignedAddress(address);
}

static size_t discover_udp(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void),bool private_log)
{
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) {
        WHBLogPrint("No se pudo abrir la busqueda UDP.");
        return 0;
    }
    uint32_t own_ip = 0, subnet = 0;
    local_network(&own_ip, &subnet);
    int enabled = 1;
    struct sockaddr_in local = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY)
    };
    if (setsockopt(fd, SOL_SOCKET, SO_NONBLOCK, &enabled, sizeof(enabled)) < 0 ||
        bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0) {
        WHBLogPrintf("No se pudo configurar el socket UDP de busqueda (%d).", errno);
        close(fd);
        return 0;
    }
    char address_text[INET_ADDRSTRLEN] = "?";
    inet_ntop(AF_INET, &own_ip, address_text, sizeof(address_text));
    if(!private_log)WHBLogPrintf("UDP: IPv4 propia=%s, destino=%u", address_text, DISCOVERY_PORT);

    struct sockaddr_in destination = {
        .sin_family = AF_INET,
        .sin_port = htons(DISCOVERY_PORT),
        .sin_addr.s_addr = htonl(INADDR_BROADCAST)
    };
    const bool can_broadcast = setsockopt(fd, SOL_SOCKET, SO_BROADCAST,
                                          &enabled, sizeof(enabled)) == 0;
    unsigned sent_broadcast = 0;
    OSTime next_broadcast = 0;
    uint32_t local_mask = ntohl(subnet) | 0xffffff00u;
    unsigned sent_direct = 0, failed_direct = 0, datagrams = 0, invalid = 0;
    int send_error = 0, receive_error = 0;
    size_t count = 0;
    uint32_t own = ntohl(own_ip);
    uint32_t next = own & local_mask;
    uint32_t final = next | ~local_mask;
    unsigned sweeps = 0;
    bool local_sweep = (own >> 24) == 10 || (own >> 16) == 0xc0a8 ||
                       (own & 0xfff00000u) == 0xac100000u;
    OSTime deadline = OSGetSystemTime() + OSMillisecondsToTicks(DISCOVERY_MS);
    while (count < LAN_MAX_SERVERS && running()) {
        OSTime remaining = deadline - OSGetSystemTime();
        if (remaining <= 0) break;
        OSTime now = OSGetSystemTime();
        if (can_broadcast && now >= next_broadcast) {
            destination.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            if (sendto(fd, discovery_request, sizeof(discovery_request) - 1, 0,
                       (struct sockaddr *)&destination, sizeof(destination)) >= 0) ++sent_broadcast;
            if (own_ip && subnet && subnet != UINT32_MAX) {
                destination.sin_addr.s_addr = own_ip | ~subnet;
                if (sendto(fd, discovery_request, sizeof(discovery_request) - 1, 0,
                           (struct sockaddr *)&destination, sizeof(destination)) >= 0) ++sent_broadcast;
            }
            next_broadcast = now + OSMillisecondsToTicks(650);
        }
        if (next > final && sweeps == 0) {
            // Retry once after the first pass has populated the router/console ARP caches.
            next = own & local_mask;
            ++sweeps;
        }
        // Pace directed datagrams so ARP and inbound replies can drain between bursts.
        for (int burst = 0; local_sweep && burst < 4 && next <= final; ++burst, ++next) {
            if (next == own) continue;
            destination.sin_addr.s_addr = htonl(next);
            if (sendto(fd, discovery_request, sizeof(discovery_request) - 1, 0,
                       (struct sockaddr *)&destination, sizeof(destination)) < 0) {
                ++failed_direct;
                send_error = errno;
            } else ++sent_direct;
        }

        struct sockaddr_in source = {0};
        socklen_t source_size = sizeof(source);
        char reply[1024];
        ssize_t received = recvfrom(fd, reply, sizeof(reply) - 1, 0,
                                    (struct sockaddr *)&source, &source_size);
        if (received <= 0) {
            if (received < 0 && errno != EWOULDBLOCK && errno != EAGAIN) receive_error = errno;
            OSSleepTicks(OSMillisecondsToTicks(12));
            continue;
        }
        ++datagrams;
        if (received == sizeof(reply) - 1 || source.sin_family != AF_INET ||
            (own_ip && source.sin_addr.s_addr == own_ip)) continue;
        reply[received] = '\0';
        if (!compatible(reply)) { ++invalid; continue; }

        const char *port_field = json_field(reply, "http_port");
        if (!port_field || !isdigit((unsigned char)*port_field)) continue;
        char *port_end;
        long port = strtol(port_field, &port_end, 10);
        if (port < 1 || port > 65535 || (*port_end != ',' && *port_end != '}' &&
                                        !isspace((unsigned char)*port_end))) continue;

        LanServer candidate = { .port = (unsigned short)port };
        if (!inet_ntop(AF_INET, &source.sin_addr, candidate.host, sizeof(candidate.host))) continue;
        if (!json_string(reply, "device_name", candidate.name, sizeof(candidate.name)) ||
            !json_string(reply, "device_type", candidate.type, sizeof(candidate.type))) continue;
        bool duplicate = false;
        for (size_t i = 0; i < count; ++i) {
            if (servers[i].port == candidate.port && !strcmp(servers[i].host, candidate.host)) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            servers[count++] = candidate;
            if(!private_log)WHBLogPrintf("UDP: servidor compatible %s:%u tipo=%s", candidate.host, candidate.port, candidate.type);
        }
    }
    WHBLogPrintf("UDP: broadcast=%u directos=%u fallidos=%u errno_envio=%d recibidos=%u incompatibles=%u errno_rx=%d",
                 sent_broadcast, sent_direct, failed_direct, send_error, datagrams, invalid, receive_error);
    close(fd);
    return count;
}

static size_t read_response(char *data, size_t size, size_t count, void *context)
{
    LanResponse *response = context;
    size_t length = size * count;
    if (length >= sizeof(response->text) - response->size) return 0;
    memcpy(response->text + response->size, data, length);
    response->size += length;
    response->text[response->size] = '\0';
    return length;
}

enum { HTTP_PROBE_SLOTS = 16, HTTP_PROBE_TIMEOUT_MS = 950 };

typedef struct {
    CURL *easy;
    LanServer server;
    LanResponse response;
    char url[64];
} DiscoveryProbe;

static bool private_ipv4(uint32_t ip)
{
    return (ip >> 24) == 10 || (ip >> 16) == 0xc0a8 ||
           (ip & 0xfff00000u) == 0xac100000u;
}

static bool already_found(const LanServer *servers, size_t count, const LanServer *candidate)
{
    for (size_t i = 0; i < count; ++i) {
        if (servers[i].port == candidate->port && !strcmp(servers[i].host, candidate->host))
            return true;
    }
    return false;
}

static void start_probe(CURLM *pool, DiscoveryProbe *probe, uint32_t ip)
{
    struct in_addr address = { .s_addr = htonl(ip) };
    probe->server = (LanServer){ .port = LAN_DEFAULT_PORT };
    if (!inet_ntop(AF_INET, &address, probe->server.host, sizeof(probe->server.host))) return;
    probe->response.size = 0;
    probe->response.text[0] = '\0';
    CURL *easy = curl_easy_init();
    if (!easy) return;
    snprintf(probe->url, sizeof(probe->url), "http://%s:%u/api/v1/ping",
             probe->server.host, LAN_DEFAULT_PORT);
    curl_easy_setopt(easy, CURLOPT_URL, probe->url);
    curl_easy_setopt(easy, CURLOPT_PROXY, "");
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT_MS, (long)HTTP_PROBE_TIMEOUT_MS);
    curl_easy_setopt(easy, CURLOPT_TIMEOUT_MS, (long)HTTP_PROBE_TIMEOUT_MS);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, read_response);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, &probe->response);
    curl_easy_setopt(easy, CURLOPT_PRIVATE, probe);

    if (curl_multi_add_handle(pool, easy) == CURLM_OK)
        probe->easy = easy;
    else
        curl_easy_cleanup(easy);
}

static size_t discover_http(LanServer servers[LAN_MAX_SERVERS], size_t count, bool (*running)(void),bool private_log)
{
    uint32_t assigned = 0;
    if (count == LAN_MAX_SERVERS) return count;
    uint32_t subnet = 0;
    local_network(&assigned, &subnet);
    uint32_t mask = subnet ? ntohl(subnet) : 0xffffff00u;
    uint32_t own = ntohl(assigned);
    bool sweep = private_ipv4(own) && mask != UINT32_MAX;
    uint32_t local_mask = mask | 0xffffff00u;
    uint32_t first = own & local_mask;
    uint32_t last = first | ~local_mask;
    if (mask >= 0xffffff00u && mask != 0xfffffffeu) {
        ++first;
        --last;
    }

    CURLM *pool = curl_multi_init();
    if (!pool) return count;
    struct curl_slist *headers = curl_slist_append(NULL, "X-Crema-Discovery: 1");
    // Keep response buffers off the main thread stack.
    DiscoveryProbe *probes = calloc(HTTP_PROBE_SLOTS, sizeof(*probes));
    if (!probes) {
        curl_slist_free_all(headers);
        curl_multi_cleanup(pool);
        return count;
    }

    uint32_t next = first;
    size_t priority = 0;
    unsigned attempted = 0, completed = 0, timed_out = 0, connect_errors = 0, other_errors = 0;
    unsigned http_ok = 0, http_other = 0;
    bool multi_failed = false;
    if(!private_log)WHBLogPrintf("HTTP: puerto=%u barrido=%d IPv4=%08lx mascara=%08lx",
                 LAN_DEFAULT_PORT, sweep, (unsigned long)own, (unsigned long)mask);
    OSTime deadline = OSGetSystemTime() + OSSecondsToTicks(60);
    while (count < LAN_MAX_SERVERS && OSGetSystemTime() < deadline && running()) {
        for (size_t i = 0; i < HTTP_PROBE_SLOTS; ++i) {
            if (probes[i].easy) continue;
            uint32_t target = 0;
            while (!target && priority < LAN_MAX_SERVERS) {
                uint32_t address = ntohl(recent_requesters[priority++]);
                if (address != own && private_ipv4(address)) target = address;
            }
            if (!target && sweep) {
                if (next == own) ++next;
                if (next <= last) target = next++;
            }
            if (!target) break;
            ++attempted;
            start_probe(pool, &probes[i], target);
            if (probes[i].easy) curl_easy_setopt(probes[i].easy, CURLOPT_HTTPHEADER, headers);
        }

        int running;
        if (curl_multi_perform(pool, &running) != CURLM_OK) { multi_failed = true; break; }
        int pending;
        CURLMsg *message;
        while ((message = curl_multi_info_read(pool, &pending))) {
            if (message->msg != CURLMSG_DONE) continue;
            CURL *easy = message->easy_handle;
            DiscoveryProbe *probe = NULL;
            char *context = NULL;
            long status = 0;
            curl_easy_getinfo(easy, CURLINFO_PRIVATE, &context);
            probe = (DiscoveryProbe *)context;
            curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status);
            ++completed;
            switch (message->data.result) {
                case CURLE_OK:
                    if (status == 200) ++http_ok; else ++http_other;
                    break;
                case CURLE_OPERATION_TIMEDOUT: ++timed_out; break;
                case CURLE_COULDNT_CONNECT: ++connect_errors; break;
                default: ++other_errors; break;
            }
            const char *json = probe->response.text;
            if (count < LAN_MAX_SERVERS && message->data.result == CURLE_OK && status == 200 &&
                compatible(json) && json_matches(json, "status", "ok") &&
                json_string(json, "device_name", probe->server.name, sizeof(probe->server.name)) &&
                json_string(json, "device_type", probe->server.type, sizeof(probe->server.type)) &&
                !already_found(servers, count, &probe->server)) {
                servers[count++] = probe->server;
                if(!private_log)WHBLogPrintf("HTTP: servidor compatible %s:%u tipo=%s", probe->server.host,
                             probe->server.port, probe->server.type);
            }
            curl_multi_remove_handle(pool, easy);
            curl_easy_cleanup(easy);
            probe->easy = NULL;
        }
        if (!running && priority == LAN_MAX_SERVERS && (!sweep || next > last)) break;
        if (running) {
            int ready = 0;
            if (curl_multi_wait(pool, NULL, 0, 16, &ready) != CURLM_OK) { multi_failed = true; break; }
            if (!ready) OSSleepTicks(OSMillisecondsToTicks(8));
        }
    }
    for (size_t i = 0; i < HTTP_PROBE_SLOTS; ++i) {
        if (probes[i].easy) {
            curl_multi_remove_handle(pool, probes[i].easy);
            curl_easy_cleanup(probes[i].easy);
        }
    }
    WHBLogPrintf("HTTP: intentos=%u completos=%u espera_agotada=%u sin_conexion=%u otros_errores=%u HTTP200=%u otros_HTTP=%u error_multi=%d",
                 attempted, completed, timed_out, connect_errors, other_errors, http_ok, http_other, multi_failed);
    free(probes);
    curl_slist_free_all(headers);
    curl_multi_cleanup(pool);
    return count;
}

static size_t lan_discover_mode(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void),bool private_log)
{
    size_t udp_count = discover_udp(servers, running,private_log);
    size_t total = running() ? discover_http(servers, udp_count, running,private_log) : udp_count;
    WHBLogPrintf("Busqueda LAN: UDP %u, HTTP %u.", (unsigned)udp_count, (unsigned)(total - udp_count));
    return total;
}
size_t lan_discover(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void)){return lan_discover_mode(servers,running,false);}
size_t lan_discover_private(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void)){return lan_discover_mode(servers,running,true);}

static CURLcode run_request(CURL *curl, long *status, bool (*running)(void), bool poll_host)
{
    CURLcode result = CURLE_FAILED_INIT;
    CURLM *multi = curl_multi_init();
    if (multi && curl_multi_add_handle(multi, curl) == CURLM_OK) {
        int pending_handles = 0;
        while (running() && curl_multi_perform(multi, &pending_handles) == CURLM_OK && pending_handles) {
            if (poll_host) lan_host_poll();
            int ready = 0;
            if (curl_multi_wait(multi, NULL, 0, 16, &ready) != CURLM_OK) break;
            if (!ready) OSSleepTicks(OSMillisecondsToTicks(8));
        }
        int pending;
        CURLMsg *message;
        while ((message = curl_multi_info_read(multi, &pending))) {
            if (message->msg == CURLMSG_DONE) result = message->data.result;
        }
        curl_multi_remove_handle(multi, curl);
    }
    if (multi) curl_multi_cleanup(multi);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, status);
    return running() ? result : CURLE_ABORTED_BY_CALLBACK;
}

typedef struct {LanServer device; OSTime when; int ms;} QualitySample;
static QualitySample quality_sample[LAN_MAX_SERVERS];
static pthread_mutex_t quality_lock=PTHREAD_MUTEX_INITIALIZER;
static bool request_with_pump(const LanServer *server, const char *path, const void *body, size_t size,
                              long expected_status, LanResponse *response, bool show_error,
                              bool (*running)(void), bool poll_host)
{
    CURL *curl = curl_easy_init();
    if (!curl) return false;
    response->size = 0;
    response->text[0] = '\0';
    char url[112];
    snprintf(url, sizeof(url), "http://%s:%u%s", server->host, server->port, path);
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 2500L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, read_response);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, response);
    const bool heartbeat=!body && !strcmp(path,"/api/v1/verify-status");
    const OSTime began=OSGetSystemTime();
    struct curl_slist *headers = NULL;
    if(heartbeat){
        char sample[64]={0};pthread_mutex_lock(&quality_lock);
        for(unsigned i=0;i<LAN_MAX_SERVERS;i++){QualitySample *q=&quality_sample[i];
            if(q->when && began-q->when<=OSSecondsToTicks(12) && q->device.port==server->port &&
               !strcmp(q->device.host,server->host)&&!strcmp(q->device.name,server->name)&&!strcmp(q->device.type,server->type)){
                snprintf(sample,sizeof(sample),"X-Crema-Live-Rtt-Ms: %d",q->ms);break;
            }
        }
        pthread_mutex_unlock(&quality_lock);
        if(sample[0]){headers=curl_slist_append(NULL,sample);curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);}
    }
    if (body) {
        headers = curl_slist_append(NULL, expected_status == 201
            ? "Content-Type: application/octet-stream" : "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)size);
    }

    long status = 0;
    CURLcode result = run_request(curl, &status, running, poll_host);
    if(heartbeat){
        const OSTime end=OSGetSystemTime();
        bool valid=result==CURLE_OK&&status==expected_status&&json_matches(response->text,"mutual_verified","true")&&
            json_matches(response->text,"server_name",server->name)&&json_matches(response->text,"server_device_type",server->type);
        pthread_mutex_lock(&quality_lock);
        unsigned chosen=0;
        for(unsigned i=0;i<LAN_MAX_SERVERS;i++){
            if(quality_sample[i].device.port==server->port&&!strcmp(quality_sample[i].device.host,server->host)){chosen=i;break;}
            if(quality_sample[i].when<quality_sample[chosen].when)chosen=i;
        }
        quality_sample[chosen]=(QualitySample){.device=*server,.when=valid?end:0,.ms=(int)OSTicksToMilliseconds(end-began)};
        pthread_mutex_unlock(&quality_lock);
    }
    curl_easy_cleanup(curl);
    curl_slist_free_all(headers);
    if (show_error) {
        if (result != CURLE_OK) WHBLogPrintf("Error LAN: %s", curl_easy_strerror(result));
        else if (status != expected_status) WHBLogPrintf("El servidor respondio HTTP %ld.", status);
    }
    return result == CURLE_OK && status == expected_status;
}

static bool request(const LanServer *server, const char *path, const void *body, size_t size,
                    long expected_status, LanResponse *response, bool show_error)
{
    return request_with_pump(server, path, body, size, expected_status, response,
                             show_error, keep_running, true);
}

/* Retire only a close reported by this exact linked peer, never a generic
 * ping failure or the closure flag of a different device at a recycled IP. */
static void record_remote_close(const LanServer *server);
static bool peer_reports_close(const LanServer *server,const char *response)
{
    return json_matches(response,"closed_by_server","true") &&
        json_matches(response,"server_name",server->name) &&
        json_matches(response,"server_device_type",server->type);
}
static bool verified(const LanServer *server, bool (*running)(void), bool poll_host)
{
    LanResponse response;
    if(!request_with_pump(server, "/api/v1/verify-status", NULL, 0, 200, &response,
                         false, running, poll_host))return false;
    if(peer_reports_close(server,response.text)){record_remote_close(server);return false;}
    return json_matches(response.text, "mutual_verified", "true") &&
           json_matches(response.text,"server_name",server->name) &&
           json_matches(response.text,"server_device_type",server->type);
}

bool lan_verify_background(LanServer *server, const char **failure, bool (*running)(void),
                           void (*progress)(LanVerifyPhase), int *ping_ms,bool deliberate)
{
    LanResponse response;
    OSTime started = OSGetTime();
    if(ping_ms)*ping_ms=-1;
    *failure = "El dispositivo no respondió al ping.";
    if (!request_with_pump(server, "/api/v1/ping", NULL, 0, 200, &response, true, running, false)) return false;
    if (!compatible(response.text) || !json_matches(response.text, "status", "ok")) {
        *failure = "La respuesta del dispositivo no es compatible.";
        WHBLogPrint("El destino no respondio con el protocolo Cream Cloud v1.");
        return false;
    }
    char name[sizeof(server->name)],type[sizeof(server->type)];
    if (!json_string(response.text,"device_name",name,sizeof(name)) || !name[0] ||
        !json_string(response.text,"device_type",type,sizeof(type)) || !type[0] ||
        (server->type[0] && (strcmp(type,server->type) || strcmp(name,server->name)))) {
        *failure="El dispositivo no coincide con el enlace.";
        return false;
    }
    snprintf(server->name,sizeof(server->name),"%s",name);
    snprintf(server->type,sizeof(server->type),"%s",type);
    int ping=(int)OSTicksToMilliseconds(OSGetTime()-started);
    WHBLogPrintf("Ping OK (%d ms)",ping);

    char challenge[64]="", challenge_json[104]="";
    /* A legacy host may not implement the extra field. A current host will
       require its current closure challenge before permitting a new link. */
    if(request_with_pump(server,"/api/v1/verify-status",NULL,0,200,&response,false,running,false) &&
        peer_reports_close(server,response.text)){
        if(!deliberate || !json_string(response.text,"reconnect_challenge",challenge,sizeof(challenge)) ||
           !challenge[0] || strspn(challenge,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=strlen(challenge)){
            record_remote_close(server);*failure="El dispositivo cerró la conexión.";return false;
        }
        snprintf(challenge_json,sizeof(challenge_json),",\"reconnect_challenge\":\"%s\"",challenge);
    }
    if(!running())return false;
    if (progress) progress(LAN_VERIFY_PACKET);
    static atomic_uint sequence;
    char id[48];
    snprintf(id, sizeof(id), "wiiu-%llx-%u", (unsigned long long)OSGetTime(), atomic_fetch_add(&sequence, 1));
    char packet[640];
    /* Fixed test payload "hello", encoded as Base64 with its SHA-256. */
    snprintf(packet, sizeof(packet),
             "{\"packet_id\":\"%s\",\"sender_name\":\"Wii U\",\"sender_device_type\":\"wiiu_app\","
             "\"message\":\"Prueba LAN desde Wii U\",\"payload_base64\":\"aGVsbG8=\","
             "\"payload_size_bytes\":5,\"sha256\":"
             "\"2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824\"%s}", id,challenge_json);
    started = OSGetTime();
    *failure = "El dispositivo no confirmó el paquete de prueba.";
    if (!request_with_pump(server, "/api/v1/test-packet", packet, strlen(packet), 200, &response, true, running, false) ||
        !json_matches(response.text, "status", "ack") ||
        !json_matches(response.text, "packet_id", id) ||
        !json_matches(response.text, "verified_sha256", "true") ||
        !json_matches(response.text, "payload_size_bytes", "5") ||
        !json_matches(response.text, "echo_message", "Prueba LAN desde Wii U")) {
        WHBLogPrint("No llego un ACK valido para el paquete de prueba.");
        return false;
    }
    WHBLogPrintf("Paquete OK, SHA-256 y eco confirmados (%lu ms)",
                 (unsigned long)OSTicksToMilliseconds(OSGetTime() - started));
    if (progress) progress(LAN_VERIFY_CONFIRM);
    *failure = "El dispositivo no confirmó el enlace mutuo.";
    if (!verified(server, running, false)) {
        const char report[] = "{\"success\":true,\"name\":\"Wii U\",\"type\":\"wiiu_app\"}";
        if (!request_with_pump(server, "/api/v1/verify-report", report, sizeof(report) - 1, 200, &response, true, running, false) ||
            !verified(server, running, false)) return false;
    }
    *failure = NULL;
    if(ping_ms)*ping_ms=ping;
    return true;
}

void lan_register_verified(const LanServer *server)
{
    struct in_addr address;
    if (inet_pton(AF_INET, server->host, &address) == 1) add_verified(address.s_addr,server);
}

void lan_clear_verified(const LanServer *server)
{
    struct in_addr address;
    if (inet_pton(AF_INET, server->host, &address) == 1) remove_verified(address.s_addr);
}

bool lan_recovery_peer_matches(const LanServer *s,bool (*running)(void)){
    LanResponse response;char name[80],type[24];
    return s && *s->name && *s->type && !lan_peer_excluded(s) && request_with_pump(s,"/api/v1/ping",NULL,0,200,&response,false,running,false) && compatible(response.text) && json_string(response.text,"device_name",name,sizeof(name)) && json_string(response.text,"device_type",type,sizeof(type)) && !strcmp(name,s->name) && !strcmp(type,s->type) && verified(s,running,false);
}
bool lan_slot_scope_hash(const CcSlotScope *scope,char hash[65]){
    char text[CC_SLOT_TEXT_CAP];unsigned char digest[32];
    if(!hash||!cc_lan_slot_text(scope,text))return false;
    if(mbedtls_sha256_ret((const unsigned char*)text,strlen(text),digest,0))return false;
    for(unsigned i=0;i<32;i++)snprintf(hash+i*2,3,"%02x",digest[i]);
    return true;
}

CcSlotLookup lan_slot_query(const LanServer *server,const CcSlotScope *scope,bool (*running)(void)){
    CcSlotLookup unknown={CC_SLOT_UNAVAILABLE,0};char hash[65],request_body[140];
    if(!server||server->client_only||!running||!running()||!lan_slot_scope_hash(scope,hash)||
        !lan_recovery_peer_matches(server,running))return unknown;
    snprintf(request_body,sizeof request_body,"{\"schema\":1,\"scope\":\"%s\"}",hash);
    OSTime start=OSGetSystemTime();
    while(running()&&OSGetSystemTime()-start<OSSecondsToTicks(9)){
        LanResponse response;
        if(!request_with_pump(server,"/api/v1/backup-slots/query",request_body,strlen(request_body),200,&response,false,running,false))return unknown;
        cJSON *json=cJSON_Parse(response.text);const cJSON *schema=cJSON_GetObjectItemCaseSensitive(json,"schema"),
            *key=cJSON_GetObjectItemCaseSensitive(json,"scope"),*status=cJSON_GetObjectItemCaseSensitive(json,"status"),
            *matches=cJSON_GetObjectItemCaseSensitive(json,"matches");
        bool valid=cJSON_IsNumber(schema)&&schema->valuedouble==1&&cJSON_IsString(key)&&!strcmp(key->valuestring,hash)&&
            cJSON_IsString(status)&&cJSON_IsNumber(matches)&&matches->valuedouble>=0&&matches->valuedouble<=CC_SLOT_SCAN_CAP&&
            matches->valuedouble==(unsigned)matches->valuedouble;
        unsigned n=valid?(unsigned)matches->valuedouble:0;const char *state=valid?status->valuestring:"";
        CcSlotStatus result=!strcmp(state,"complete")?(n?CC_SLOT_MATCH:CC_SLOT_NONE):
            !strcmp(state,"partial")?CC_SLOT_PARTIAL:!strcmp(state,"pending")?CC_SLOT_PENDING:CC_SLOT_UNAVAILABLE;
        cJSON_Delete(json);
        if(result!=CC_SLOT_PENDING)return (CcSlotLookup){result,n};
        OSSleepTicks(OSMillisecondsToTicks(250));
    }
    return unknown;
}
bool lan_is_verified_background(const LanServer *server, bool (*running)(void))
{
    return verified(server, running, false);
}

static bool dock_probe_id_valid(const char *value)
{
    size_t length=strnlen(value,LAN_PROBE_ID_CAP);
    if(!length || length>=LAN_PROBE_ID_CAP)return false;
    for(size_t i=0;i<length;++i) {
        unsigned char c=value[i];
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return false;
    }
    return true;
}

typedef struct {
    LanServer server;
    LanRecentEntry entries[LAN_RECENT_MAX];
    size_t count;
    OSTime checked;
} RecentPeer;
static RecentPeer recent_peers[LAN_MAX_SERVERS];
static pthread_mutex_t recent_lock=PTHREAD_MUTEX_INITIALIZER;

static void update_peer_recent(const LanServer *server,const char *json)
{
    RecentPeer value={.server=*server,.checked=OSGetSystemTime()};
    cJSON *root=json?cJSON_Parse(json):NULL;
    cJSON *rows=root?cJSON_GetObjectItemCaseSensitive(root,"recent_activity"):NULL;
    cJSON *row;
    cJSON_ArrayForEach(row,rows){
        if(value.count==LAN_RECENT_MAX)break;
        const char *name=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(row,"name"));
        const char *state=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(row,"state"));
        const cJSON *bytes=cJSON_GetObjectItemCaseSensitive(row,"bytes"),*total=cJSON_GetObjectItemCaseSensitive(row,"total");
        if(!name||!*name||!state||(strcmp(state,"partial")&&strcmp(state,"received")&&strcmp(state,"delivered"))||
           !cJSON_IsNumber(bytes)||!cJSON_IsNumber(total)||bytes->valuedouble<0||total->valuedouble<=0||
           bytes->valuedouble>total->valuedouble||total->valuedouble>2147483647.0)continue;
        LanRecentEntry *entry=&value.entries[value.count++];
        snprintf(entry->name,sizeof(entry->name),"%.159s",name);
        snprintf(entry->state,sizeof(entry->state),"%.15s",state);
        entry->bytes=(uint64_t)bytes->valuedouble;
        entry->total=(uint64_t)total->valuedouble;
    }
    cJSON_Delete(root);
    pthread_mutex_lock(&recent_lock);
    size_t slot=0;
    for(size_t i=0;i<LAN_MAX_SERVERS;++i){
        if(!strcmp(recent_peers[i].server.host,server->host)&&recent_peers[i].server.port==server->port){slot=i;break;}
        if(recent_peers[i].checked<recent_peers[slot].checked)slot=i;
    }
    recent_peers[slot]=value;
    pthread_mutex_unlock(&recent_lock);
}
size_t lan_peer_recent(const LanServer *server,LanRecentEntry entries[LAN_RECENT_MAX])
{
    size_t count=0;
    if(!server||server->client_only)return 0;
    pthread_mutex_lock(&recent_lock);
    for(size_t i=0;i<LAN_MAX_SERVERS;++i){
        const RecentPeer *r=&recent_peers[i];
        if(r->server.port==server->port&&!strcmp(r->server.host,server->host)&&
           !strcmp(r->server.name,server->name)&&!strcmp(r->server.type,server->type)&&
           OSGetSystemTime()-r->checked<=OSSecondsToTicks(20)){
            count=r->count;memcpy(entries,r->entries,count*sizeof(*entries));break;
        }
    }
    pthread_mutex_unlock(&recent_lock);return count;
}

bool lan_poll_probe_request(const LanServer *server,char id[LAN_PROBE_ID_CAP],bool (*running)(void), int *status_ms)
{
    LanResponse response;
    id[0]=0;
    const OSTime started=OSGetSystemTime();
    bool received=request_with_pump(server,"/api/v1/verify-status",NULL,0,200,&response,false,running,false);
    if(received && peer_reports_close(server,response.text)){
        if(status_ms)*status_ms=-1;record_remote_close(server);id[0]=0;return false;
    }
    bool ok=received && json_matches(response.text,"mutual_verified","true")
        && json_matches(response.text,"server_name",server->name)
        && json_matches(response.text,"server_device_type",server->type);
    if(status_ms)*status_ms=ok?(int)OSTicksToMilliseconds(OSGetSystemTime()-started):-1;
    update_peer_recent(server,ok?response.text:NULL);
    char requested[192];
    if(ok && json_matches(response.text,"dock_probe_phase","RUNNING") &&
       json_matches(response.text,"dock_measure_here","true") &&
       json_string(response.text,"dock_request_id",requested,sizeof(requested)) && dock_probe_id_valid(requested)) {
        snprintf(id,LAN_PROBE_ID_CAP,"%s",requested);
        return true;
    }
    id[0]=0;
    return ok;
}

/* The PC has already verified this Wii U. Measure its ping route rather than
 * recreating the pairing or posting a new test packet while it waits for us. */
bool lan_measure_probe(const LanServer *server, bool (*running)(void), int *ms)
{
    LanResponse response;
    const OSTime started=OSGetSystemTime();
    *ms=-1;
    char type[sizeof(server->type)], name[sizeof(server->name)];
    if (!request_with_pump(server, "/api/v1/ping", NULL, 0, 200, &response, false, running, false) ||
        !compatible(response.text) || !json_matches(response.text,"status","ok") ||
        !json_string(response.text,"device_type",type,sizeof(type)) || strcmp(type,server->type) ||
        !json_string(response.text,"device_name",name,sizeof(name)) || strcmp(name,server->name)) return false;
    const uint64_t elapsed=OSTicksToMilliseconds(OSGetSystemTime()-started);
    if (elapsed>60000) return false;
    *ms=(int)elapsed;
    return true;
}

bool lan_report_probe_result(const LanServer *server,const char *id,int ms,bool (*running)(void))
{
    if(!dock_probe_id_valid(id) || !running())return false;
    char body[222],latency[14]="null";
    const bool measured=ms>=0 && ms<=60000;
    if(measured)snprintf(latency,sizeof(latency),"%d",ms);
    snprintf(body,sizeof(body),"{\"name\":\"Wii U\",\"type\":\"wiiu_app\",\"dock_probe_phase\":\"%s\","
        "\"dock_probe_ms\":%s,\"dock_request_id\":\"%s\"}",!measured?"FAILED":ms<=60?"STABLE":"WEAK",latency,id);
    LanResponse response;
    return request_with_pump(server,"/api/v1/verify-report",body,strlen(body),200,&response,false,running,false)
        && json_matches(response.text,"ok","true");
}

void lan_notify_disconnect(const LanServer *server, bool (*running)(void))
{
    LanResponse response;
    if (!server->client_only) request_with_pump(server, "/api/v1/connection/close", "{}", 2,
        200, &response, false, running, false);
}

bool lan_send_file(const LanServer *server, const void *data, size_t size)
{
    LanResponse response;
    return request(server, "/wiiu/test", data, size, 201, &response, true);
}

static size_t upload_read(char *buffer, size_t size, size_t count, void *context)
{
    FILE *file = context;
    size_t bytes = fread(buffer, 1, size * count, file);
    return ferror(file) ? CURL_READFUNC_ABORT : bytes;
}

typedef struct {
    void (*progress)(unsigned);
} UploadProgress;

static int upload_progress(void *context, curl_off_t down_total, curl_off_t down_now,
                           curl_off_t up_total, curl_off_t up_now)
{
    (void)down_total;
    (void)down_now;
    UploadProgress *upload = context;
    if (up_total > 0) upload->progress((unsigned)(up_now * 100 / up_total));
    return 0;
}

enum { LAN_ZIP_LIMIT = 0x7fffffff, OUTBOX_LIMIT = 16 };
typedef struct {
    uint32_t address;
    OSTime expires;
    bool receipt_error;
    long size;
    char id[48], filename[160], path[480], hash[65], created[32], mime[48];
} OutboxFile;
static OutboxFile offers[OUTBOX_LIMIT];
static pthread_mutex_t outbox_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t client_ips[LAN_MAX_SERVERS];
/* Explicit drops outlive a host stop/restart. Only a new connection choice clears them. */
#include "lan_close_session.h"
static LanClosedSessions retired_peers;
static pthread_mutex_t retired_lock=PTHREAD_MUTEX_INITIALIZER;
static _Atomic uint32_t remote_closed[LAN_MAX_SERVERS*2];
static atomic_bool remote_close_pending;
static unsigned outbox_epochs[LAN_MAX_SERVERS];
static size_t outbox_peer_slot(uint32_t ip){size_t i=0;while(i<LAN_MAX_SERVERS&&client_ips[i]!=ip)++i;return i;}
static char delivered_offers[128][48];
static uint32_t delivered_addresses[128];
static char delivered_sha[128][65];
static bool declined_offers[128];
static unsigned delivered_cursor;

int lan_offer_result(const char *id)
{
    int state=2;
    pthread_mutex_lock(&outbox_lock);
    for (size_t i=0;i<OUTBOX_LIMIT;++i)
        if (offers[i].address && !strcmp(offers[i].id,id)) state=offers[i].receipt_error?4:0;
    for (size_t i=0;i<128;++i)
        if (!strcmp(delivered_offers[i],id)) state=declined_offers[i]?3:1;
    pthread_mutex_unlock(&outbox_lock);
    return state;
}
static atomic_uint outbox_sequence;

static bool disconnected(uint32_t address)
{
    pthread_mutex_lock(&retired_lock);
    bool closed=lan_closed_find(&retired_peers,address)!=NULL;
    pthread_mutex_unlock(&retired_lock);return closed;
}
static void exclude_peer(uint32_t address,const LanServer *server)
{
    pthread_mutex_lock(&retired_lock);
    lan_closed_remember(&retired_peers,address,server->name,server->type,(uint64_t)OSGetSystemTime());
    pthread_mutex_unlock(&retired_lock);
}
static void closure_challenge(uint32_t address,char out[64]){
    out[0]=0;pthread_mutex_lock(&retired_lock);
    LanClosedSession *session=lan_closed_find(&retired_peers,address);
    if(session)snprintf(out,64,"%s",session->challenge);
    pthread_mutex_unlock(&retired_lock);
}
static bool consume_closure(uint32_t address,const char *name,const char *type,const char *challenge){
    pthread_mutex_lock(&retired_lock);
    bool ok=lan_closed_reopen(&retired_peers,address,name,type,challenge);
    pthread_mutex_unlock(&retired_lock);return ok;
}
static void record_remote_close(const LanServer *server){
    struct in_addr ip;
    if(inet_pton(AF_INET,server->host,&ip)!=1)return;
    exclude_peer(ip.s_addr,server);
    for(size_t i=0;i<sizeof(remote_closed)/sizeof(remote_closed[0]);++i){
        uint32_t expected=0;
        if(atomic_compare_exchange_strong(&remote_closed[i],&expected,ip.s_addr)||expected==ip.s_addr){
            atomic_store(&remote_close_pending,true);break;
        }
    }
}
bool lan_peer_excluded(const LanServer *server){
    struct in_addr ip;
    return server && inet_pton(AF_INET,server->host,&ip)==1 && disconnected(ip.s_addr);
}
bool lan_take_closed_peer(LanServer *out){
    if(!out||!atomic_load_explicit(&remote_close_pending,memory_order_acquire))return false;
    atomic_store(&remote_close_pending,false);
    for(size_t i=0;i<sizeof(remote_closed)/sizeof(remote_closed[0]);++i){
        if(!atomic_load_explicit(&remote_closed[i],memory_order_relaxed))continue;
        struct in_addr ip={.s_addr=atomic_exchange(&remote_closed[i],0)};
        if(!ip.s_addr)continue;
        *out=(LanServer){.port=LAN_DEFAULT_PORT};
        if(inet_ntop(AF_INET,&ip,out->host,sizeof(out->host))){atomic_store(&remote_close_pending,true);return true;}
    }
    return false;
}
void lan_allow_peer(const LanServer *server)
{
    struct in_addr ip;
    if(inet_pton(AF_INET,server->host,&ip)!=1)return;
    pthread_mutex_lock(&retired_lock);
    LanClosedSession *session=lan_closed_find(&retired_peers,ip.s_addr);
    if(session)memset(session,0,sizeof(*session));
    pthread_mutex_unlock(&retired_lock);
}

static bool ready_client(uint32_t address)
{
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (client_ips[i] == address) return true;
    return false;
}

/* A human decision has no countdown. Only reap abandoned, unobserved spools;
 * a verified peer's normal heartbeat keeps its private, bounded outbox alive. */
static void refresh_offer_lease(uint32_t address)
{
    pthread_mutex_lock(&outbox_lock);
    for(size_t i=0;i<OUTBOX_LIMIT;++i) if(offers[i].address==address)
        offers[i].expires=OSGetSystemTime()+OSSecondsToTicks(900);
    pthread_mutex_unlock(&outbox_lock);
}
static void expire_offers(void)
{
    OSTime now = OSGetSystemTime();
    for (size_t i = 0; i < OUTBOX_LIMIT; ++i) {
        if (!offers[i].address || now < offers[i].expires) continue;
        remove(offers[i].path);
        offers[i].address = 0;
    }
}

static bool offer_zip(const LanServer *server, FILE *zip, const char *name, const char *mime, long size, const char *hash,
                      void (*progress)(unsigned), bool (*running)(void), char *error, size_t capacity, char offer_id[48])
{
    struct in_addr ip;
    if (inet_pton(AF_INET, server->host, &ip) != 1 || !ip.s_addr) return false;
    pthread_mutex_lock(&outbox_lock);
    bool allowed = ready_client(ip.s_addr);
    size_t peer_index=outbox_peer_slot(ip.s_addr);
    unsigned epoch=peer_index<LAN_MAX_SERVERS?outbox_epochs[peer_index]:0;
    pthread_mutex_unlock(&outbox_lock);
    if (!allowed) {
        if (server->client_only) snprintf(error, capacity, "El cliente debe volver a conectar con la Wii U.");
        return false;
    }
    if (size > LAN_ZIP_LIMIT) {
        snprintf(error, capacity, "El ZIP supera el tamaño admitido por Wii U.");
        return false;
    }
    OutboxFile item = {.address = ip.s_addr, .size = size};
    snprintf(item.id, sizeof(item.id), "wiiu-%llx-%u", (unsigned long long)OSGetTime(),
             atomic_fetch_add(&outbox_sequence, 1));
    if (!drive_lan_temporary(item.path, sizeof(item.path))) {
        snprintf(error, capacity, "La tarjeta SD no está disponible para preparar el envío.");
        return false;
    }
    char *base = strrchr(item.path, '/');
    if (!base) return false;
    snprintf(base + 1, sizeof(item.path) - (size_t)(base + 1 - item.path), ".out-%s.part", item.id);
    snprintf(item.filename, sizeof(item.filename), "%s", name);
    snprintf(item.hash, sizeof(item.hash), "%s", hash);
    snprintf(item.mime, sizeof(item.mime), "%s", mime);
    time_t now = time(NULL);
    struct tm utc;
    if (gmtime_r(&now, &utc)) strftime(item.created, sizeof(item.created), "%Y-%m-%dT%H:%M:%SZ", &utc);
    snprintf(error, capacity, "No se pudo preparar el envío en la tarjeta SD.");
    if (fseek(zip, 0, SEEK_SET) != 0) return false;
    FILE *file = fopen(item.path, "wb");
    if (!file) return false;
    long copied = 0;
    char block[8192];
    while (copied < size && running()) {
        size_t n = fread(block, 1, sizeof(block), zip);
        if (!n || fwrite(block, 1, n, file) != n) break;
        copied += (long)n;
        if (progress) progress((unsigned)((uint64_t)copied * 100 / (uint64_t)size));
    }
    bool saved = fclose(file) == 0 && copied == size && running();
    if (saved) {
        item.expires = OSGetSystemTime() + OSSecondsToTicks(900);
        pthread_mutex_lock(&outbox_lock);
        expire_offers();
        size_t slot = 0;
        while (slot < OUTBOX_LIMIT && offers[slot].address) ++slot;
        saved = slot < OUTBOX_LIMIT && peer_index<LAN_MAX_SERVERS && outbox_epochs[peer_index]==epoch && client_ips[peer_index]==ip.s_addr;
        if (saved) { offers[slot] = item; strcpy(offer_id,item.id); }
        else snprintf(error, capacity, "La bandeja está llena o el cliente se desconectó.");
        pthread_mutex_unlock(&outbox_lock);
    }
    if (!saved) remove(item.path);
    else error[0] = 0;
    return saved;
}

enum { RESUME_BLOCK = 256 * 1024, RESUME_MAX = 64 * 1024 * 1024 };
#define RESUME_PATH "/api/v1/test-files/resume"

static void hex_digest(char output[65],const unsigned char digest[32])
{
    for (size_t i=0;i<32;++i) snprintf(output+i*2,3,"%02x",digest[i]);
}

/* Probe only before sending bytes. Only an explicit legacy 404/405 permits
 * falling back; interrupted negotiated sessions are never re-uploaded whole. */
static int resume_capability(const LanServer *server,bool (*running)(void))
{
    CURL *curl=curl_easy_init();
    if(!curl)return -1;
    char url[112]; LanResponse response={0}; long status=0;
    snprintf(url,sizeof(url),"http://%s:%u%s",server->host,server->port,RESUME_PATH);
    curl_easy_setopt(curl,CURLOPT_URL,url);
    curl_easy_setopt(curl,CURLOPT_PROXY,"");
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,2500L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,5000L);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,read_response);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&response);
    CURLcode result=run_request(curl,&status,running,false);
    curl_easy_cleanup(curl);
    if(result!=CURLE_OK)return -1;
    if(status==404||status==405)return 0;
    return status==200 && json_matches(response.text,"resume_version","1") ? 1:-1;
}

static bool resume_upload(const LanServer *server,FILE *zip,long size,const char *filename,
    const char *mime,const char *sha,void (*progress)(unsigned),bool (*running)(void),
    void (*reconnecting)(bool),char *error,size_t capacity,LanResumeSend *resume,bool (*checkpoint)(void))
{
    unsigned char *block=malloc(RESUME_BLOCK);
    if(!block){snprintf(error,capacity,"No hay memoria para el bloque LAN.");return false;}
    static _Atomic unsigned generation;
    const char *full_sha=sha+strlen("X-Crema-Sha256: ");
    if(resume->id[0]&&(strcmp(resume->sha,full_sha)||resume->offset<0||resume->offset>=size)){
        snprintf(error,capacity,"El archivo ya no coincide con el punto de reanudacion.");
        free(block);return false;
    }
    if(!resume->id[0]){
        unsigned serial=atomic_fetch_add(&generation,1)+1;
        *resume=(LanResumeSend){0};
        snprintf(resume->id,sizeof(resume->id),"%016llx%08x%.8s",(unsigned long long)OSGetSystemTime(),serial,full_sha);
        strcpy(resume->sha,full_sha);
    }
    progress((unsigned)((uint64_t)resume->offset*100/(uint64_t)size));
    char url[112],id_header[64],total_header[64],mime_header[160];
    snprintf(url,sizeof(url),"http://%s:%u%s",server->host,server->port,RESUME_PATH);
    snprintf(id_header,sizeof(id_header),"X-Crema-Resume-Id: %s",resume->id);
    snprintf(total_header,sizeof(total_header),"X-Crema-Total: %ld",size);
    snprintf(mime_header,sizeof(mime_header),"X-Crema-Mime: %s",mime);
    bool ok=false;
    for(long offset=resume->offset; offset<size && running() && (!checkpoint||checkpoint());){
        size_t len=(size-offset)>RESUME_BLOCK?RESUME_BLOCK:(size_t)(size-offset);
        if(fseek(zip,offset,SEEK_SET)||fread(block,1,len,zip)!=len)break;
        unsigned char digest[32];
        if(mbedtls_sha256_ret(block,len,digest,0)!=0)break;
        char hash[65],block_header[96],offset_header[64];
        hex_digest(hash,digest);
        snprintf(block_header,sizeof(block_header),"X-Crema-Block-Sha256: %s",hash);
        snprintf(offset_header,sizeof(offset_header),"X-Crema-Offset: %ld",offset);
        const char *lines[]={filename,mime_header,sha,"X-Crema-Sender: Wii%20U",
            "X-Crema-Device-Type: wiiu_app","X-Crema-Pause-Version: 1",id_header,total_header,block_header,offset_header,
            "Content-Type: application/octet-stream","Expect:"};
        long status=0; bool accepted=false; LanResponse response={0};
        for(unsigned attempt=0;attempt<5&&running();++attempt){
            CURL *curl=curl_easy_init();
            if(!curl)break;
            struct curl_slist *headers=NULL; bool complete=true;
            for(size_t i=0;i<sizeof(lines)/sizeof(lines[0]);++i){
                struct curl_slist *next=curl_slist_append(headers,lines[i]);
                if(!next){complete=false;break;} headers=next;
            }
            memset(&response,0,sizeof(response));
            if(!complete){curl_slist_free_all(headers);curl_easy_cleanup(curl);break;}
            curl_easy_setopt(curl,CURLOPT_URL,url);
            curl_easy_setopt(curl,CURLOPT_PROXY,"");
            curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,5000L);
            curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,offset+(long)len==size?110000L:20000L);
            curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
            curl_easy_setopt(curl,CURLOPT_POSTFIELDS,block);
            curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)len);
            curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,read_response);
            curl_easy_setopt(curl,CURLOPT_WRITEDATA,&response);
            status=0;
            CURLcode code=run_request(curl,&status,running,false);
            curl_easy_cleanup(curl);curl_slist_free_all(headers);
            if(code==CURLE_OK&&status>=200&&status<300){accepted=true;break;}
            if(code==CURLE_OK&&status==423&&json_matches(response.text,"status","paused")){
                if(reconnecting)reconnecting(true);
                bool keep=true;
                for(unsigned n=0;n<100&&running();++n){
                    if(checkpoint&&!checkpoint()){keep=false;break;}
                    OSSleepTicks(OSMillisecondsToTicks(20));
                }
                if(!keep)break;
                --attempt; /* remote has explicitly paused; not a failed attempt */
                continue;
            }
            if(code==CURLE_OK&&status!=502&&status!=503&&status!=504){
                snprintf(error,capacity,"HTTP %ld - %.150s",status,response.text);
                /* Keep the identity/acknowledged offset for retry, even on a
                   rejected checkpoint. Never silently restart a partial file. */
                break;
            }
            if(reconnecting)reconnecting(true);
            snprintf(error,capacity,"Conexion LAN interrumpida; %ld/%ld bytes verificados.",offset,size);
            if(attempt<4)for(unsigned n=0;n<75*(attempt+1)&&running();++n)
                OSSleepTicks(OSMillisecondsToTicks(10));
        }
        if(reconnecting)reconnecting(false);
        if(!accepted)break;
        long next=offset+(long)len;
        if(next==size){
            ok=json_matches(response.text,"status","stored")&&json_matches(response.text,"verified_sha256","true");
            if(ok){progress(100);error[0]=0;*resume=(LanResumeSend){0};}
            else snprintf(error,capacity,"El receptor no confirmo un archivo verificado.");
            break;
        }
        char expected[32];snprintf(expected,sizeof(expected),"%ld",next);
        if(!json_matches(response.text,"status","partial")||!json_matches(response.text,"offset",expected)){
            snprintf(error,capacity,"Limite de reanudacion no valido.");break;
        }
        offset=next;
        resume->offset=next;
        progress((unsigned)((uint64_t)offset*100/(uint64_t)size));
    }
    free(block);
    return ok;
}

bool lan_upload_file(const LanServer *server, FILE *zip, const char *name, const char *mime,
                    void (*progress)(unsigned), bool (*running)(void), char *error, size_t error_size, bool *offered, char offer_id[48], void (*reconnecting)(bool),LanResumeSend *resume,bool (*checkpoint)(void))
{
    offer_id[0]=0;
    *offered = false;
    struct in_addr ip;
    if (inet_pton(AF_INET, server->host, &ip) == 1 && disconnected(ip.s_addr)) {
        snprintf(error, error_size, "El dispositivo se desconectó. Reconéctalo desde el menú Conexiones.");
        return false;
    }
    clearerr(zip);
    snprintf(error, error_size, "No se pudo leer el ZIP temporal.");
    if (fseek(zip, 0, SEEK_END) != 0) return false;
    long size = ftell(zip);
    if (size <= 0 || fseek(zip, 0, SEEK_SET) != 0) return false;
    if (size > LAN_ZIP_LIMIT) {
        snprintf(error, error_size, "El ZIP supera el tamaño admitido por Wii U.");
        return false;
    }

    mbedtls_sha256_context hash;
    mbedtls_sha256_init(&hash);
    unsigned char digest[32], buffer[8192];
    bool hashed = mbedtls_sha256_starts_ret(&hash, 0) == 0;
    size_t bytes;
    while (hashed && (bytes = fread(buffer, 1, sizeof(buffer), zip)) != 0) {
        hashed = running() && mbedtls_sha256_update_ret(&hash, buffer, bytes) == 0;
    }
    hashed = hashed && !ferror(zip) && mbedtls_sha256_finish_ret(&hash, digest) == 0;
    mbedtls_sha256_free(&hash);
    if (!hashed || fseek(zip, 0, SEEK_SET) != 0) {
        snprintf(error, error_size, "No se pudo leer o calcular SHA-256 del ZIP (%ld bytes).", size);
        return false;
    }
    snprintf(error, error_size, "libcurl no pudo preparar la solicitud.");

    CURL *curl = curl_easy_init();
    if (!curl) return false;
    char *encoded = curl_easy_escape(curl, name, 0);
    if (!encoded) {
        curl_easy_cleanup(curl);
        return false;
    }
    char url[112], filename[512], sha[96] = "X-Crema-Sha256: ";
    snprintf(url, sizeof(url), "http://%s:%u/api/v1/test-files/upload", server->host, server->port);
    snprintf(filename, sizeof(filename), "X-Crema-Filename: %s", encoded);
    curl_free(encoded);
    const size_t prefix = strlen(sha);
    for (size_t i = 0; i < sizeof(digest); ++i) snprintf(sha + prefix + i * 2, 3, "%02x", digest[i]);

    if (server->client_only) {
        curl_easy_cleanup(curl);
        *offered = offer_zip(server, zip, name, mime, size, sha + prefix, progress, running, error, error_size, offer_id);
        return *offered;
    }

    if (size <= RESUME_MAX) {
        int capability=resume_capability(server,running);
        if(capability==1){
            curl_easy_cleanup(curl);
            return resume_upload(server,zip,size,filename,mime,sha,progress,running,reconnecting,error,error_size,resume,checkpoint);
        }
        if(capability<0 || (capability==0 && resume->id[0])){
            curl_easy_cleanup(curl);
            snprintf(error,error_size,"No se pudo negociar una transferencia LAN segura.");
            return false;
        }
    }
    char content_type[96], mime_header[96];
    snprintf(content_type, sizeof(content_type), "Content-Type: %s", mime);
    snprintf(mime_header, sizeof(mime_header), "X-Crema-Mime: %s", mime);
    const char *lines[] = {filename, sha, content_type, mime_header,
                           "X-Crema-Sender: Wii%20U", "X-Crema-Device-Type: wiiu_app", "Expect:"};
    struct curl_slist *headers = NULL;
    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); ++i) {
        struct curl_slist *next = curl_slist_append(headers, lines[i]);
        if (!next) {
            curl_slist_free_all(headers);
            curl_easy_cleanup(curl);
            return false;
        }
        headers = next;
    }
    LanResponse response = {0};
    UploadProgress upload = {progress};
    char curl_error[CURL_ERROR_SIZE] = {0};
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, curl_error);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 512L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 110L);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)size);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_READFUNCTION, upload_read);
    curl_easy_setopt(curl, CURLOPT_READDATA, zip);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, read_response);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, upload_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &upload);
    long status = 0;
    CURLcode result = run_request(curl, &status, running, false);
    long socket_error = 0;
    curl_off_t sent = 0;
    curl_easy_getinfo(curl, CURLINFO_OS_ERRNO, &socket_error);
    curl_easy_getinfo(curl, CURLINFO_SIZE_UPLOAD_T, &sent);
    if (running() && !sent && !status &&
        (result == CURLE_COULDNT_CONNECT || result == CURLE_OPERATION_TIMEDOUT) && fseek(zip, 0, SEEK_SET) == 0) {
        result = run_request(curl, &status, running, false);
        curl_easy_getinfo(curl, CURLINFO_OS_ERRNO, &socket_error);
        curl_easy_getinfo(curl, CURLINFO_SIZE_UPLOAD_T, &sent);
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (result != CURLE_OK) {
        snprintf(error, error_size, "Curl %d / errno %ld · %lld/%ld bytes · %.110s", (int)result,
                 socket_error, (long long)sent, size, curl_error[0] ? curl_error : curl_easy_strerror(result));
        if (running() && !sent && !status &&
            (result == CURLE_COULDNT_CONNECT || result == CURLE_OPERATION_TIMEDOUT)) {
            *offered = offer_zip(server, zip, name, mime, size, sha + prefix, progress, running, error, error_size, offer_id);
            if (*offered) return true;
        }
        return false;
    }
    if (status < 200 || status >= 300) {
        char reason[140];
        if (!json_string(response.text, "error", reason, sizeof(reason)) &&
            !json_string(response.text, "message", reason, sizeof(reason)))
            snprintf(reason, sizeof(reason), "%s", status == 404 ?
                "El receptor no ofrece la ruta de subida de archivos." : "El servidor rechazó el ZIP.");
        snprintf(error, error_size, "HTTP %ld · %.139s", status, reason);
        return false;
    }
    if (!json_matches(response.text, "status", "stored") ||
        !json_matches(response.text, "verified_sha256", "true")) {
        snprintf(error, error_size, "HTTP %ld sin confirmación de guardado y SHA-256. Revisa el historial del destino antes de reintentar.", status);
        return false;
    }
    error[0] = 0;
    return true;
}

/* Host mode handles one bounded, nonblocking HTTP request at a time. */
enum { MAX_TEST_BYTES = 1024 * 1024, HTTP_HEADER_CAP = 4096,
       HTTP_REQUEST_CAP = 4 * ((MAX_TEST_BYTES + 2) / 3) + 8192 };
static int host_udp = -1;
static int host_tcp = -1;
static int host_client = -1;
static uint32_t client_address;
static OSTime client_deadline;
static char incoming[HTTP_REQUEST_CAP + 1];
static unsigned char decoded[MAX_TEST_BYTES];
static char outgoing[16384];
static size_t received, sent, response_size;
static size_t upload_remaining, upload_total;
static int upload_socket = -1;
/* -2: final payload held privately pending a negotiated asynchronous decision.
 * No HTTP worker or active request is held open while the user decides. */
#define CONSENT_DETACHED (-2)
static bool upload_busy(void){return upload_socket!=-1;}
static char upload_consent_id[33];
typedef struct {uint32_t address; char id[33],body[256]; int status; OSTime seen;} ConsentReply;
static ConsentReply consent_replies[16];
static unsigned consent_cursor;
static ConsentReply *active_consent;
static int consent_ack_socket=-1;
static char consent_ack_buf[256];
static size_t consent_ack_offset,consent_ack_size;
static OSTime consent_ack_until;
static void serve_consent(const char *id,bool cancel);
static void close_consent_ack(void){if(consent_ack_socket>=0)close(consent_ack_socket);consent_ack_socket=-1;}
static uint32_t upload_address;
static OSTime upload_deadline,upload_started;
static char upload_buffer[32768], upload_response[512];
static size_t upload_response_size, upload_response_sent;
static FILE *incoming_zip;
static char incoming_zip_path[380], incoming_name[160], incoming_sender[80], incoming_sha[65];
static mbedtls_sha256_context incoming_hash;

typedef struct {
    uint32_t address;
    bool ping;
    bool ready;
    LanServer device;
    OSTime seen, probe_started;
    LanHostedProbe probe;
} LanPeer;
static LanPeer peers[LAN_MAX_SERVERS];
static unsigned hosted_revision;
static struct {
    int socket;
    FILE *file;
    uint32_t address;
    OSTime deadline;
    size_t sent, size;
    long remaining, total, base_offset, segment;
    bool chunked,receipt_required;
    char id[48];
    char buffer[16384];
} download;

static void close_download(void)
{
    if (!download.file) return;
    fclose(download.file);
    close(download.socket);
    download.file = NULL;
}

bool lan_withdraw_offer(const char *id){
    if(!id||!id[0])return false;
    bool ok=false;
    pthread_mutex_lock(&outbox_lock);
    for(unsigned i=0;i<OUTBOX_LIMIT;++i)if(offers[i].address&&!strcmp(offers[i].id,id)){
        if(download.file&&!strcmp(download.id,id))break; /* Do not abort an active read. */
        if(remove(offers[i].path)==0||errno==ENOENT){offers[i].address=0;ok=true;}
        break;
    }
    pthread_mutex_unlock(&outbox_lock);return ok;
}
static void poll_download(void)
{
    if (!download.file) return;
    OSTime now = OSGetSystemTime();
    if (now >= download.deadline) { close_download(); return; }
    if (download.sent == download.size) {
        size_t bytes = download.remaining < (long)sizeof(download.buffer) ?
                       (size_t)download.remaining : sizeof(download.buffer);
        if (!bytes) { close_download(); return; }
        download.size = fread(download.buffer, 1, bytes, download.file);
        if (!download.size) { close_download(); return; }
        download.sent = 0;
        download.remaining -= (long)download.size;
    }
    ssize_t n = send(download.socket, download.buffer + download.sent, download.size - download.sent, 0);
    if (n > 0) {
        download.sent += (size_t)n;
        download.deadline = now + OSSecondsToTicks(15);
        if (!download.remaining && download.sent == download.size) {
            close_download();
            // Legacy endpoints retain their former semantics. A negotiated block
            // transfer is delivered only by the verified full-file ACK.
            if(!download.chunked&&!download.receipt_required){
                pthread_mutex_lock(&outbox_lock);
                for (size_t i=0;i<OUTBOX_LIMIT;++i) {
                    if (!offers[i].address || strcmp(offers[i].id,download.id)) continue;
                    unsigned slot=delivered_cursor++%128;
                    declined_offers[slot]=false;strcpy(delivered_offers[slot],offers[i].id);
                    delivered_addresses[slot]=offers[i].address;
                    strcpy(delivered_sha[slot],offers[i].hash);
                    remove(offers[i].path);
                    offers[i].address=0;
                    break;
                }
                pthread_mutex_unlock(&outbox_lock);
            }
        }
    } else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) close_download();
}

static void resume_clear_address(uint32_t address);
static void close_upload(void);
static void detach_receives(uint32_t address);
static void clear_client(uint32_t address)
{
    detach_receives(address);
    if(upload_busy()&&(!address||upload_address==address))close_upload();
    for(size_t i=0;i<16;i++)if(!address||consent_replies[i].address==address)consent_replies[i]=(ConsentReply){0};
    if (download.file && (!address || download.address == address)) close_download();
    pthread_mutex_lock(&outbox_lock);
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (!address || client_ips[i] == address){++outbox_epochs[i];client_ips[i]=0;}
    for (size_t i = 0; i < OUTBOX_LIMIT; ++i) {
        if (!offers[i].address || (address && offers[i].address != address)) continue;
        remove(offers[i].path);
        offers[i].address = 0;
    }
    pthread_mutex_unlock(&outbox_lock);
}

static LanPeer *find_peer(uint32_t address, bool create)
{
    OSTime now = OSGetSystemTime();
    LanPeer *oldest = &peers[0];
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) {
        LanPeer *peer = &peers[i];
        if (peer->address && now - peer->seen > (OSTime)OSSecondsToTicks(60)) {
            pthread_mutex_lock(&outbox_lock);
            client_ips[i] = 0;
            pthread_mutex_unlock(&outbox_lock);
            memset(peer, 0, sizeof(*peer));
        }
        if (peer->address && peer->address == address) return peer;
        if (!peer->address || peer->seen < oldest->seen) oldest = peer;
    }
    if (!create) return NULL;
    pthread_mutex_lock(&outbox_lock);
    client_ips[oldest - peers] = 0;
    pthread_mutex_unlock(&outbox_lock);
    *oldest = (LanPeer){ .address = address, .seen = now };
    return oldest;
}

static void http_reply(int status, const char *reason, const char *body)
{
    int length = snprintf(outgoing, sizeof(outgoing),
        "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\n"
        "Content-Length: %u\r\nConnection: close\r\n\r\n%s",
        status, reason, (unsigned)strlen(body), body);
    if (length < 0 || (size_t)length >= sizeof(outgoing)) {
        response_size = 0;
        client_deadline = 0;
        return;
    }
    response_size = (size_t)length;
}

void lan_forget_peer(const LanServer *server)
{
    struct in_addr ip;
    if (inet_pton(AF_INET, server->host, &ip) != 1) return;
    exclude_peer(ip.s_addr,server);
    remove_verified(ip.s_addr);
    LanPeer *peer = find_peer(ip.s_addr, false);
    if (peer) memset(peer, 0, sizeof(*peer));
    clear_client(ip.s_addr);
}

uint64_t lan_client_seen(const LanServer *server)
{
    struct in_addr ip;
    if (inet_pton(AF_INET, server->host, &ip) != 1) return false;
    const LanPeer *peer = find_peer(ip.s_addr, false);
    return peer && peer->ready && !strcmp(peer->device.name,server->name) &&
        !strcmp(peer->device.type,server->type)?(uint64_t)peer->seen:0;
}

static LanPeer *host_probe_peer(const LanServer *server)
{
    struct in_addr ip;
    if (inet_pton(AF_INET, server->host, &ip) != 1 || disconnected(ip.s_addr)) return NULL;
    LanPeer *peer=find_peer(ip.s_addr,false);
    return peer && peer->ready && !strcmp(peer->device.name,server->name) &&
        !strcmp(peer->device.type,server->type)?peer:NULL;
}

bool lan_host_probe_begin(const LanServer *server)
{
    LanPeer *peer=host_probe_peer(server);
    if(!peer || !peer->seen) return false;
    peer->probe=(LanHostedProbe){.phase=LAN_PROBE_RUNNING,.requested_by_host=true,
        .revision=++hosted_revision,.ms=-1};
    peer->probe_started=OSGetSystemTime();
    snprintf(peer->probe.id,sizeof(peer->probe.id),"wiiu-%llx-%u",(unsigned long long)peer->probe_started,hosted_revision);
    return true;
}

bool lan_host_probe_state(const LanServer *server,LanHostedProbe *probe)
{
    const LanPeer *peer=host_probe_peer(server);
    if(!peer || !peer->probe.revision)return false;
    *probe=peer->probe;
    return true;
}

void lan_host_probe_expire(const LanServer *server)
{
    LanPeer *peer=host_probe_peer(server);
    if(peer && peer->probe.phase==LAN_PROBE_RUNNING && peer->probe.requested_by_host) {
        peer->probe.phase=LAN_PROBE_FAILED;
        peer->probe.revision=++hosted_revision;
    }
}

static bool read_upload_header(const char *key,char *out,size_t capacity,bool decode);
static void host_outbox(const char *id)
{
    LanPeer *peer = find_peer(client_address, false);
    if (disconnected(client_address) || ((!peer || !peer->ready) && !remote_verified(client_address))) {
        http_reply(403, "Forbidden", "{\"error\":\"Conexion sin verificar\"}");
        return;
    }
    if (peer) peer->seen = OSGetSystemTime();
    refresh_offer_lease(client_address);
    pthread_mutex_lock(&outbox_lock);
    expire_offers();
    if (!id) {
        cJSON *root = cJSON_CreateObject();
        cJSON *files = root ? cJSON_AddArrayToObject(root, "files") : NULL;
        for (size_t i = 0; files && i < OUTBOX_LIMIT; ++i) {
            const OutboxFile *item = &offers[i];
            if (item->address != client_address) continue;
            cJSON *entry = cJSON_CreateObject();
            if (!entry) break;
            cJSON_AddItemToArray(files, entry);
            cJSON_AddStringToObject(entry, "id", item->id);
            cJSON_AddStringToObject(entry, "filename", item->filename);
            cJSON_AddStringToObject(entry, "mime_type", item->mime);
            cJSON_AddNumberToObject(entry, "size_bytes", item->size);
            cJSON_AddStringToObject(entry, "sha256", item->hash);
            cJSON_AddStringToObject(entry, "created_at", item->created);
            cJSON_AddNumberToObject(entry,"receipt_version",1);
        }
        pthread_mutex_unlock(&outbox_lock);
        char *body = files ? cJSON_PrintUnformatted(root) : NULL;
        if (body && strlen(body) + 160 < sizeof(outgoing)) http_reply(200, "OK", body);
        else http_reply(503, "Service Unavailable", "{}");
        cJSON_free(body);
        cJSON_Delete(root);
        return;
    }

    if (download.file) {
        pthread_mutex_unlock(&outbox_lock);
        http_reply(503, "Service Unavailable", "{\"error\":\"Hay otra descarga en curso\"}");
        return;
    }
    for (size_t i = 0; i < OUTBOX_LIMIT; ++i) {
        const OutboxFile *item = &offers[i];
        if (item->address != client_address || strcmp(item->id, id)) continue;
        home_menu_protect();
        download.file = fopen(item->path, "rb");
        if (!download.file) break;
        download.socket = host_client;
        download.address = client_address;
        download.sent = 0;
        download.total = download.remaining = item->size;
        download.segment=item->size;download.base_offset=0;download.chunked=false;
        char version[8];download.receipt_required=read_upload_header("X-Crema-Receipt-Version",version,sizeof(version),false)&&!strcmp(version,"1");
        strcpy(download.id,item->id);
        download.deadline = OSGetSystemTime() + OSSecondsToTicks(15);
        download.size = (size_t)snprintf(download.buffer, sizeof(download.buffer),
            "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\nConnection: close\r\n\r\n", item->mime, item->size);
        host_client = -1;
        pthread_mutex_unlock(&outbox_lock);
        return;
    }
    pthread_mutex_unlock(&outbox_lock);
    http_reply(404, "Not Found", "{\"error\":\"Archivo no disponible\"}");
}

static const char *packet_field(cJSON *packet, const char *key)
{
    const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(packet, key));
    return value ? value : "";
}

/* Only consume measurements from the already verified identity. Once a
 * request has an ID, a delayed report or initial legacy snapshot cannot finish it. */
static bool hosted_probe_update(LanHostedProbe *previous,const char *id,LanProbePhase phase,int ms)
{
    const bool active=previous->phase==LAN_PROBE_RUNNING;
    if(phase==LAN_PROBE_RUNNING) {
        if(!id[0] || active || (previous->id[0] && !strcmp(previous->id,id)))return false;
    } else if(id[0]) {
        if(!active || strcmp(previous->id,id))return false;
    } else if(active) return false;
    if(phase==LAN_PROBE_MEASURED && (ms<0 || ms>60000))return false;
    const bool requested=active && previous->requested_by_host;
    *previous=(LanHostedProbe){.phase=phase,.requested_by_host=requested,.revision=++hosted_revision,.ms=ms};
    snprintf(previous->id,sizeof(previous->id),"%s",id);
    return true;
}

static void handle_host_verify_report(const char *body)
{
    cJSON *root=cJSON_Parse(body);
    const cJSON *probe=root?cJSON_GetObjectItemCaseSensitive(root,"dock_probe_phase"):NULL;
    if(!probe) { cJSON_Delete(root); bool closed=disconnected(client_address);http_reply(closed?403:200,closed?"Forbidden":"OK",closed?"{\"closed_by_server\":true}":"{\"ok\":true}"); return; }
    LanPeer *peer=find_peer(client_address,false);
    bool ready=peer && peer->ready && !disconnected(client_address) &&
        !strcmp(peer->device.name,packet_field(root,"name")) &&
        !strcmp(peer->device.type,packet_field(root,"type"));
    const cJSON *id_field=cJSON_GetObjectItemCaseSensitive(root,"dock_request_id");
    const cJSON *ms_field=cJSON_GetObjectItemCaseSensitive(root,"dock_probe_ms");
    const char *id=id_field && !cJSON_IsNull(id_field)?cJSON_GetStringValue(id_field):"";
    const char *wire_phase=cJSON_GetStringValue(probe);
    LanProbePhase phase=LAN_PROBE_NONE;
    int ms=-1;
    if(wire_phase) {
        if(!strcmp(wire_phase,"RUNNING"))phase=LAN_PROBE_RUNNING;
        else if(!strcmp(wire_phase,"STABLE") || !strcmp(wire_phase,"WEAK"))phase=LAN_PROBE_MEASURED;
        else if(!strcmp(wire_phase,"FAILED") || !strcmp(wire_phase,"TIMED_OUT") ||
            !strcmp(wire_phase,"UNAVAILABLE"))phase=LAN_PROBE_FAILED;
    }
    if(cJSON_IsNumber(ms_field) && ms_field->valuedouble>=0 && ms_field->valuedouble<=60000 &&
        ms_field->valueint==ms_field->valuedouble)ms=ms_field->valueint;
    if(ready && peer->probe.phase==LAN_PROBE_RUNNING && !peer->probe.requested_by_host &&
        OSGetSystemTime()-peer->probe_started>OSSecondsToTicks(14))peer->probe.phase=LAN_PROBE_FAILED;
    const bool accepted=ready && id && (!id[0] || dock_probe_id_valid(id)) && phase!=LAN_PROBE_NONE &&
        hosted_probe_update(&peer->probe,id,phase,ms);
    if(accepted) {
        peer->seen=OSGetSystemTime();
        if(phase==LAN_PROBE_RUNNING)peer->probe_started=peer->seen;
    }
    cJSON_Delete(root);
    http_reply(accepted?200:409,accepted?"OK":"Conflict",accepted?"{\"ok\":true}":"{\"ok\":false}");
}

static void handle_host_packet(const char *body)
{
    cJSON *packet = cJSON_ParseWithOpts(body, NULL, true);
    const char *base64 = packet_field(packet, "payload_base64");
    const char *id = packet_field(packet, "packet_id");
    const char *message = packet_field(packet, "message");
    const char *sha = packet_field(packet, "sha256");
    const cJSON *length = cJSON_GetObjectItemCaseSensitive(packet, "payload_size_bytes");
    size_t bytes = 0;
    unsigned char hash[32];
    char expected[65] = "";
    bool valid = *id && strlen(id) <= 128 && strlen(message) <= 2048 &&
        cJSON_IsNumber(length) && length->valuedouble >= 0 && length->valuedouble <= MAX_TEST_BYTES &&
        strlen(sha) == 64 &&
        mbedtls_base64_decode(decoded, sizeof(decoded), &bytes, (const unsigned char *)base64, strlen(base64)) == 0 &&
        (double)bytes == length->valuedouble && mbedtls_sha256_ret(decoded, bytes, hash, 0) == 0;
    if (valid)
        for (size_t i = 0; i < sizeof(hash); ++i) snprintf(expected + i * 2, 3, "%02x", hash[i]);
    if (!valid || strcasecmp(expected, sha)) {
        cJSON_Delete(packet);
        http_reply(400, "Bad Request", "{\"error\":\"Paquete o SHA-256 invalido\"}");
        return;
    }

    const char *challenge=packet_field(packet,"reconnect_challenge");
    const char *sender_name=packet_field(packet,"sender_name"),*sender_kind=packet_field(packet,"sender_device_type");
    bool retired=disconnected(client_address);
    if((retired && !consume_closure(client_address,sender_name,sender_kind,challenge)) || (!retired && challenge[0])){
        cJSON_Delete(packet);http_reply(403,"Forbidden","{\"closed_by_server\":true}");return;
    }
    LanPeer *peer = find_peer(client_address, retired);
    if(retired && peer)peer->ping=true;
    if (peer && peer->ping) {
        struct in_addr ip = { .s_addr = client_address };
        inet_ntop(AF_INET, &ip, peer->device.host, sizeof(peer->device.host));
        peer->device.port = LAN_DEFAULT_PORT;
        peer->device.client_only = true;
        const char *sender = packet_field(packet, "sender_name"), *sender_type=packet_field(packet,"sender_device_type");
        if (strcmp(peer->device.name,sender) || strcmp(peer->device.type,sender_type)) {
            peer->probe=(LanHostedProbe){0};
            peer->probe_started=0;
        }
        snprintf(peer->device.name, sizeof(peer->device.name), "%s", *sender ? sender : "Dispositivo LAN");
        snprintf(peer->device.type, sizeof(peer->device.type), "%s", sender_type);
        peer->ready = true;
        pthread_mutex_lock(&outbox_lock);
        client_ips[peer - peers] = client_address;
        pthread_mutex_unlock(&outbox_lock);
        peer->seen = OSGetSystemTime();
    }
    cJSON *ack = cJSON_CreateObject();
    if (ack) {
        cJSON_AddStringToObject(ack, "packet_id", id);
        cJSON_AddStringToObject(ack, "status", "ack");
        cJSON_AddBoolToObject(ack, "verified_sha256", true);
        cJSON_AddNumberToObject(ack, "payload_size_bytes", bytes);
        cJSON_AddStringToObject(ack, "server_name", "Wii U");
        cJSON_AddStringToObject(ack, "server_device_type", "wiiu_app");
        cJSON_AddStringToObject(ack, "echo_message", message);
    }
    char *json = ack ? cJSON_PrintUnformatted(ack) : NULL;
    if (json) http_reply(200, "OK", json);
    else http_reply(503, "Service Unavailable", "{}");
    cJSON_free(json);
    cJSON_Delete(ack);
    cJSON_Delete(packet);
}

static bool read_upload_header(const char *key,char *out,size_t capacity,bool decode);
static bool decimal_size(const char *value,size_t *out);
/* The receiver could not store this offer. This is not consent, a cancellation
   or a delivery receipt: keep the same staged bytes available for a retry. */
static void host_receipt_error(const char *id){
    LanPeer *p=find_peer(client_address,false);char sha[65];
    if(disconnected(client_address)||(!(p&&p->ready)&&!remote_verified(client_address))){http_reply(403,"Forbidden","{}");return;}
    if(!id||!*id||strlen(id)>=sizeof(offers[0].id)||!read_upload_header("X-Crema-Sha256",sha,sizeof(sha),false)
      ||strlen(sha)!=64||strspn(sha,"0123456789abcdefABCDEF")!=64){http_reply(400,"Bad Request","{}");return;}
    pthread_mutex_lock(&outbox_lock);expire_offers();
    bool found=false;
    for(unsigned i=0;i<OUTBOX_LIMIT;++i)if(offers[i].address==client_address&&!strcmp(id,offers[i].id)&&!strcasecmp(sha,offers[i].hash)){
        offers[i].receipt_error=true;found=true;break;
    }
    pthread_mutex_unlock(&outbox_lock);
    http_reply(found?200:404,found?"OK":"Not Found","{}");
}
static void host_decline_offer(const char *id)
{
    LanPeer *peer=find_peer(client_address,false);char sha[65];
    if(disconnected(client_address)||(!(peer&&peer->ready)&&!remote_verified(client_address))||
       !read_upload_header("X-Crema-Sha256",sha,sizeof(sha),false)){http_reply(403,"Forbidden","{}");return;}
    bool found=false;
    pthread_mutex_lock(&outbox_lock);
    for(size_t i=0;i<OUTBOX_LIMIT&&!found;i++){
        OutboxFile *row=&offers[i];
        if(row->address!=client_address||strcmp(row->id,id)||strcasecmp(row->hash,sha))continue;
        if(download.file&&!strcmp(download.id,id))break;
        if(remove(row->path)!=0 && errno!=ENOENT)break;
        unsigned j=delivered_cursor++%128;declined_offers[j]=true;
        strcpy(delivered_offers[j],row->id);delivered_addresses[j]=row->address;strcpy(delivered_sha[j],row->hash);
        row->address=0;found=true;
    }
    if(!found)for(size_t j=0;j<128;++j)
        if(declined_offers[j]&&delivered_addresses[j]==client_address&&!strcmp(id,delivered_offers[j])&&!strcasecmp(sha,delivered_sha[j]))found=true;
    pthread_mutex_unlock(&outbox_lock);
    http_reply(found?200:404,found?"OK":"Not Found",found?"{\"declined\":true}":"{}");
}
static void host_outbox_block(const char *id,bool ack)
{
    LanPeer *peer=find_peer(client_address,false);
    if(disconnected(client_address)||(!remote_verified(client_address)&&(!peer||!peer->ready))){
        http_reply(403,"Forbidden","{}");return;
    }
    if(peer)peer->seen=OSGetSystemTime();
    char sha[65];
    if(!read_upload_header("X-Crema-Sha256",sha,sizeof(sha),false)||strlen(sha)!=64||
       strspn(sha,"0123456789abcdefABCDEF")!=64){http_reply(400,"Bad Request","{}");return;}
    pthread_mutex_lock(&outbox_lock);
    expire_offers();
    OutboxFile *item=NULL;
    for(size_t i=0;i<OUTBOX_LIMIT;++i)
        if(offers[i].address==client_address&&!strcmp(offers[i].id,id)&&!strcasecmp(offers[i].hash,sha)){item=&offers[i];break;}
    if(ack){
        bool found=false;
        if(item){
            unsigned slot=delivered_cursor++%128;
            declined_offers[slot]=false;strcpy(delivered_offers[slot],item->id);
            delivered_addresses[slot]=item->address;
            strcpy(delivered_sha[slot],item->hash);
            remove(item->path);item->address=0;found=true;
        }else for(size_t i=0;i<128;++i)if(!declined_offers[i]&&delivered_addresses[i]==client_address&&
            !strcmp(delivered_offers[i],id)&&!strcasecmp(delivered_sha[i],sha)){found=true;break;}
        pthread_mutex_unlock(&outbox_lock);
        http_reply(found?200:404,found?"OK":"Not Found",found?"{\"stored\":true}":"{}");
        return;
    }
    char arg[32];size_t offset;
    if(!item||item->size>RESUME_MAX||!read_upload_header("X-Crema-Offset",arg,sizeof(arg),false)||
       !decimal_size(arg,&offset)||offset>=(size_t)item->size||offset%RESUME_BLOCK){
        pthread_mutex_unlock(&outbox_lock);http_reply(item?409:404,item?"Conflict":"Not Found","{}");return;
    }
    if(download.file){pthread_mutex_unlock(&outbox_lock);http_reply(503,"Service Unavailable","{}");return;}
    size_t length=(size_t)item->size-offset;
    if(length>RESUME_BLOCK)length=RESUME_BLOCK;
    FILE *f=fopen(item->path,"rb");
    bool ok=f&&fseek(f,(long)offset,SEEK_SET)==0;
    mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    ok=ok&&mbedtls_sha256_starts_ret(&hash,0)==0;
    unsigned char buffer[4096],digest[32];char block_hash[65];
    size_t remaining=length;
    while(ok&&remaining){
        size_t n=remaining>sizeof(buffer)?sizeof(buffer):remaining;
        ok=fread(buffer,1,n,f)==n&&mbedtls_sha256_update_ret(&hash,buffer,n)==0;
        remaining-=n;
    }
    ok=ok&&mbedtls_sha256_finish_ret(&hash,digest)==0;
    mbedtls_sha256_free(&hash);
    if(!ok||fseek(f,(long)offset,SEEK_SET)){
        if(f)fclose(f);pthread_mutex_unlock(&outbox_lock);http_reply(500,"Internal Server Error","{}");return;
    }
    hex_digest(block_hash,digest);
    home_menu_protect();
    download.file=f;download.socket=host_client;download.address=client_address;
    download.sent=0;download.total=item->size;download.remaining=download.segment=(long)length;
    download.base_offset=(long)offset;download.chunked=true;
    strcpy(download.id,item->id);
    download.deadline=OSGetSystemTime()+OSSecondsToTicks(15);
    download.size=(size_t)snprintf(download.buffer,sizeof(download.buffer),
        "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\n"
        "X-Crema-Offset: %u\r\nX-Crema-Block-Sha256: %s\r\nConnection: close\r\n\r\n",
        (unsigned)length,(unsigned)offset,block_hash);
    item->expires=OSGetSystemTime()+OSSecondsToTicks(900);
    host_client=-1;pthread_mutex_unlock(&outbox_lock);
}
static void append_resume_recent(cJSON *status,uint32_t address,const LanServer *identity);
static void handle_slot_lookup(const char *body);
static void handle_host_request(const char *body)
{
    char method[8], path[96];
    if (sscanf(incoming, "%7s %95s", method, path) != 2) {
        http_reply(400, "Bad Request", "{}");
        return;
    }
    WHBLogPrintf("Host HTTP: %s %s", method, path);
    if (!strcmp(method, "GET") && !strcmp(path, "/api/v1/ping")) {
        // HTTP discovery can reveal a LAN peer even when broadcast is filtered.
        remember_requester(client_address);
        bool discovery_ping = false;
        char *headers_end = strstr(incoming, "\r\n\r\n");
        for (char *line = strstr(incoming, "\r\n") + 2; line < headers_end;) {
            char *end = strstr(line, "\r\n");
            if (!strncasecmp(line, "X-Crema-Discovery:", sizeof("X-Crema-Discovery:") - 1)) {
                discovery_ping = true;
                break;
            }
            line = end + 2;
        }
        if (!discovery_ping && !disconnected(client_address)) {
            LanPeer *peer = find_peer(client_address, true);
            peer->ping = true;
            peer->seen = OSGetSystemTime();
        }
        http_reply(200, "OK", "{\"app\":\"" LAN_PROTOCOL_APP "\",\"protocol_version\":1,"
                   "\"device_name\":\"Wii U\",\"device_type\":\"wiiu_app\",\"status\":\"ok\"}");
    } else if (!strcmp(method,"POST") && !strcmp(path,"/api/v1/backup-slots/query")) {
        handle_slot_lookup(body);
    } else if (!strcmp(method, "POST") && !strcmp(path, "/api/v1/test-packet")) {
        handle_host_packet(body);
    } else if (!strcmp(method, "GET") && !strcmp(path, "/api/v1/verify-status")) {
        LanPeer *peer = find_peer(client_address, false);
        bool ready = !disconnected(client_address) && ((peer && peer->ready) || remote_verified(client_address));
        if (peer && ready) peer->seen = OSGetSystemTime();
        if (ready) refresh_offer_lease(client_address);
        char status[512],dock[155]="",challenge[64]="";
        closure_challenge(client_address,challenge);
        if(ready && peer && peer->probe.requested_by_host && peer->probe.phase==LAN_PROBE_RUNNING) {
            snprintf(dock,sizeof(dock),",\"dock_probe_phase\":\"RUNNING\",\"dock_measure_here\":true,"
                "\"dock_request_id\":\"%s\"",peer->probe.id);
        }
        snprintf(status, sizeof(status),
            "{\"mutual_verified\":%s,\"reported_ready\":false,\"server_name\":\"Wii U\","
            "\"server_device_type\":\"wiiu_app\",\"peers\":[],\"closed_by_server\":%s,\"reconnect_challenge\":\"%s\"%s}",
            ready ? "true" : "false",challenge[0]?"true":"false",challenge,dock);
        cJSON *root=cJSON_Parse(status);
        const LanServer *identity=peer&&peer->ready?&peer->device:NULL;
        if(!identity&&ready)for(size_t i=0;i<LAN_MAX_SERVERS;++i)
            if(verified_remote_ips[i]==client_address){identity=&verified_remote_identity[i];break;}
        if(root&&ready&&identity)append_resume_recent(root,client_address,identity);
        char *rich=root?cJSON_PrintUnformatted(root):NULL;
        http_reply(200,"OK",rich?rich:status);
        cJSON_free(rich);cJSON_Delete(root);
    } else if (!strcmp(method, "POST") && !strcmp(path, "/api/v1/verify-report")) {
        handle_host_verify_report(body);
    } else if ((!strcmp(method,"GET")||!strcmp(method,"POST")) && !strncmp(path,"/api/v1/test-files/consent/",27)) {
        serve_consent(path+27,!strcmp(method,"POST"));
    } else if(!strcmp(method,"POST")&&!strncmp(path,"/api/v1/test-files/outbox-deny/",31)){
        host_decline_offer(path+31);
    } else if (!strcmp(method,"GET") && !strcmp(path,RESUME_PATH)) {
        http_reply(200,"OK","{\"resume_version\":1}");
    } else if (!strcmp(method,"GET") && !strncmp(path,"/api/v1/test-files/outbox-block/",sizeof("/api/v1/test-files/outbox-block/")-1)) {
        host_outbox_block(path+sizeof("/api/v1/test-files/outbox-block/")-1,false);
    } else if (!strcmp(method,"POST") && !strncmp(path,"/api/v1/test-files/outbox-error/",sizeof("/api/v1/test-files/outbox-error/")-1)) {
        host_receipt_error(path+sizeof("/api/v1/test-files/outbox-error/")-1);
    } else if (!strcmp(method,"POST") && !strncmp(path,"/api/v1/test-files/outbox-ack/",sizeof("/api/v1/test-files/outbox-ack/")-1)) {
        host_outbox_block(path+sizeof("/api/v1/test-files/outbox-ack/")-1,true);
    } else if (!strcmp(method, "GET") && !strcmp(path, "/api/v1/test-files/outbox")) {
        host_outbox(NULL);
    } else if (!strcmp(method, "GET") && !strncmp(path, "/api/v1/test-files/outbox/", sizeof("/api/v1/test-files/outbox/")-1)) {
        host_outbox(path + sizeof("/api/v1/test-files/outbox/")-1);
    } else if (!strcmp(method, "POST") && !strcmp(path, "/api/v1/connection/close")) {
        LanPeer *peer=find_peer(client_address,false);
        bool linked=(peer&&peer->ready)||remote_verified(client_address);
        if(linked){
            /* Only a peer with a current link can retire that link. A stale
               close from an already-removed peer does not affect discovery. */
            struct in_addr address={.s_addr=client_address};
            LanServer closed={.port=LAN_DEFAULT_PORT};
            if(peer&&peer->ready)closed=peer->device;
            else for(size_t i=0;i<LAN_MAX_SERVERS;++i)
                if(verified_remote_ips[i]==client_address){closed=verified_remote_identity[i];break;}
            if(inet_ntop(AF_INET,&address,closed.host,sizeof(closed.host))){
                record_remote_close(&closed);lan_forget_peer(&closed);
            }
        }
        http_reply(200, "OK", "{\"closed\":true}");
    } else {
        http_reply(404, "Not Found", "{\"error\":\"Canal disponible para pruebas LAN\"}");
    }
}

static void reset_incoming_zip(void)
{
    if (incoming_zip) {
        fclose(incoming_zip);
        incoming_zip = NULL;
        mbedtls_sha256_free(&incoming_hash);
    }
    if (*incoming_zip_path) remove(incoming_zip_path);
    *incoming_zip_path = 0;
    upload_total = upload_remaining = 0;
}

static bool read_upload_header(const char *key, char *out, size_t capacity, bool decode)
{
    size_t key_size = strlen(key);
    char *headers_end = strstr(incoming, "\r\n\r\n");
    for (char *line = strstr(incoming, "\r\n") + 2; line < headers_end;) {
        char *end = strstr(line, "\r\n");
        if ((size_t)(end-line) > key_size && !strncasecmp(line,key,key_size) && line[key_size]==':') {
            char *value = line + key_size + 1;
            while (value < end && (*value == ' ' || *value == '\t')) ++value;
            size_t n = (size_t)(end-value);
            if (!n || n >= 512) return false;
            if (!decode) {
                if (n >= capacity) return false;
                memcpy(out,value,n);
                out[n] = 0;
                return true;
            }
            char encoded[512];
            memcpy(encoded, value, n);
            for (size_t i = 0; i < n; ++i) if (encoded[i] == '+') encoded[i] = ' ';
            encoded[n] = 0;
            int decoded_len = 0;
            char *decoded = curl_easy_unescape(NULL, encoded, (int)n, &decoded_len);
            bool valid = decoded && decoded_len > 0 && (size_t)decoded_len < capacity;
            if (valid) {
                for (int i = 0; i < decoded_len; ++i)
                    if ((unsigned char)decoded[i] < 32) valid = false;
                if (valid) memcpy(out, decoded, decoded_len + 1);
            }
            curl_free(decoded);
            return valid;
        }
        line = end + 2;
    }
    return false;
}

static LanOffer pending_offer;
static char receive_mount[128];
static bool awaiting_permission;
static char pending_digest[65], permission_path[360], global_path[360];
static unsigned global_rule;
static char connection_prefs[360];
static bool private_ips_pref,live_pref;

void lan_read_connection_prefs(bool *private_ips,bool *live)
{
    *private_ips=private_ips_pref;*live=live_pref;
}
bool lan_save_connection_prefs(bool private_ips,bool live)
{
    private_ips_pref=private_ips;live_pref=live;
    FILE *file=*connection_prefs?fopen(connection_prefs,"w"):NULL;
    if(!file)return false;
    bool ok=fprintf(file,"%u %u\n",(unsigned)private_ips,(unsigned)live)>0;
    return fclose(file)==0 && ok;
}

unsigned lan_global_rule(void) { return global_rule; }

bool lan_cycle_rule(void)
{
    unsigned next=(global_rule+1)%3;
    FILE *file=*global_path ? fopen(global_path,"w") : NULL;
    if (!file) return false;
    bool written=fprintf(file,"%u\n",next)>0;
    if (fclose(file) || !written) return false;
    global_rule=next;
    return true;
}

static int resume_incoming_progress(const char **name,bool *reconnecting);
bool lan_transfer_active(void)
{
    return download.file != NULL || upload_busy();
}

const char *lan_incoming_name(void)
{
    const char *name=NULL;
    if(resume_incoming_progress(&name,NULL)>=0 && name)return name;
    return incoming_name[0] ? incoming_name : "LAN · Recepción";
}

int lan_progress(bool *incoming)
{
    *incoming = upload_busy() && upload_total && !upload_response_size;
    if (*incoming) return (int)((uint64_t)(upload_total-upload_remaining)*100/upload_total);
    int partial=resume_incoming_progress(NULL,NULL);
    if(partial>=0){*incoming=true;return partial;}
    if (download.file && download.total>0)
        return (int)((uint64_t)(download.base_offset+download.segment-download.remaining)*100/download.total);
    return -1;
}
static bool incoming_tree;
typedef struct { char address[16], sender[80]; unsigned rule; } TrustedSender;
static TrustedSender temporary_trust[16], saved_trust[16];
static size_t temporary_count, saved_count;

size_t lan_saved_permissions(void){return saved_count;}
bool lan_saved_peer(size_t index,LanServer *peer)
{
    if(index>=saved_count || !peer)return false;
    *peer=(LanServer){0};
    snprintf(peer->name,sizeof(peer->name),"%s",saved_trust[index].sender);
    snprintf(peer->host,sizeof(peer->host),"%s",saved_trust[index].address);
    return true;
}

static bool permission_first_name(size_t index)
{
    for(size_t i=0;i<index;++i)
        if(!strcmp(saved_trust[i].sender,saved_trust[index].sender))return false;
    return true;
}

static size_t permission_group_index(size_t group)
{
    for(size_t i=0;i<saved_count;++i)
        if(permission_first_name(i) && !group--)return i;
    return saved_count;
}

size_t lan_permission_groups(void)
{
    size_t count=0;
    for(size_t i=0;i<saved_count;++i)if(permission_first_name(i))++count;
    return count;
}

size_t lan_permission_group_size(size_t group)
{
    const size_t first=permission_group_index(group);
    if(first==saved_count)return 0;
    size_t count=0;
    for(size_t i=first;i<saved_count;++i)
        if(!strcmp(saved_trust[i].sender,saved_trust[first].sender))++count;
    return count;
}

bool lan_permission_group_peer(size_t group,size_t ordinal,LanServer *peer)
{
    const size_t first=permission_group_index(group);
    if(first==saved_count)return false;
    for(size_t i=first;i<saved_count;++i)
        if(!strcmp(saved_trust[i].sender,saved_trust[first].sender) && !ordinal--)
            return lan_saved_peer(i,peer);
    return false;
}

static size_t permission_slot(const char *address,const char *sender)
{
    for (size_t i=0;i<saved_count;++i)
        if (!strcmp(saved_trust[i].address,address) && !strcmp(saved_trust[i].sender,sender)) return i;
    return saved_count;
}

static bool save_permission(const char *address,const char *sender,unsigned rule,bool append)
{
    size_t index=permission_slot(address,sender);
    if (index>=16 || !*sender || strlen(sender)>=sizeof(saved_trust[0].sender) || strpbrk(sender,"\t\r\n")) return false;
    if (append) {
        FILE *file=*permission_path ? fopen(permission_path,"a") : NULL;
        if (!file) return false;
        bool written=fprintf(file,"%s\t%u\t%s\n",address,rule,sender)>0;
        if (fclose(file) || !written) return false;
    }
    snprintf(saved_trust[index].address,sizeof(saved_trust[index].address),"%s",address);
    snprintf(saved_trust[index].sender,sizeof(saved_trust[index].sender),"%s",sender);
    saved_trust[index].rule=rule;
    if (index==saved_count) ++saved_count;
    return true;
}

unsigned lan_device_rule(const LanServer *server)
{
    size_t index=permission_slot(server->host,server->name);
    return index<saved_count ? saved_trust[index].rule : 0;
}

bool lan_cycle_device_rule(const LanServer *server)
{
    if (!save_permission(server->host,server->name,(lan_device_rule(server)+1)%3,true)) return false;
    for (size_t i=0;i<temporary_count;++i)
        if (!strcmp(temporary_trust[i].address,server->host) && !strcmp(temporary_trust[i].sender,server->name))
            temporary_trust[i].address[0]=0;
    return true;
}

void lan_permission_init(const char *mount)
{
    if (!mount || !*mount) return;
    snprintf(receive_mount, sizeof(receive_mount), "%s", mount);
    snprintf(permission_path, sizeof(permission_path), "%s" CREAM_CONFIG_DIR "/lan-permisos.txt", mount);
    snprintf(global_path,sizeof(global_path),"%s" CREAM_CONFIG_DIR "/lan-reglas.txt",mount);
    snprintf(connection_prefs,sizeof(connection_prefs),"%s" CREAM_CONFIG_DIR "/lan-vista.txt",mount);
    FILE *prefs=fopen(connection_prefs,"r");
    if(prefs) {
        unsigned ips,live;
        if(fscanf(prefs,"%u %u",&ips,&live)==2 && ips<=1 && live<=1) {
            private_ips_pref=ips!=0;live_pref=live!=0;
        }
        fclose(prefs);
    }
    FILE *rules=fopen(global_path,"r");
    if (rules) {
        unsigned value;
        if (fscanf(rules,"%u",&value)==1 && value<3) global_rule=value;
        fclose(rules);
    }
    FILE *file = fopen(permission_path, "r");
    if (!file) return;
    char line[128];
    while (fgets(line, sizeof(line), file)) {
        char *separator = strchr(line, '\t');
        if (!separator) continue;
        *separator++ = 0;
        separator[strcspn(separator, "\r\n")] = 0;
        struct in_addr ip;
        if (inet_pton(AF_INET,line,&ip)!=1) continue;
        unsigned rule=1;
        if (separator[0]>='0' && separator[0]<='2' && separator[1]=='\t') {
            rule=separator[0]-'0'; separator+=2;
        }
        save_permission(line,separator,rule,false);
    }
    fclose(file);
}

static bool allow_sender(void)
{
    size_t index=permission_slot(pending_offer.address,incoming_sender);
    if (index<saved_count && saved_trust[index].rule) return saved_trust[index].rule==1;
    for (size_t i = 0; i < temporary_count; ++i)
        if (!strcmp(temporary_trust[i].address, pending_offer.address) && !strcmp(temporary_trust[i].sender, incoming_sender)) return true;
    return false;
}

#include "lan_slot_scan.inc"
static unsigned consent_sequence;
const LanOffer *lan_pending_offer(void) { return awaiting_permission ? &pending_offer : NULL; }

static void resume_result(bool stored);
static void close_upload(void)
{
    if(awaiting_permission)resume_result(false);
    if(active_consent){active_consent->status=410;strcpy(active_consent->body,"{}");active_consent=NULL;}
    upload_consent_id[0]=0;
    awaiting_permission = false;
    reset_incoming_zip();
    if (upload_socket >= 0) close(upload_socket);
    upload_socket = -1;
    upload_address = 0;
    upload_response_size = upload_response_sent = 0;
}

static void reply_to_upload(int status, const char *reason, const char *body)
{
    if(upload_socket==CONSENT_DETACHED && active_consent){
        active_consent->status=status;
        snprintf(active_consent->body,sizeof(active_consent->body),"%s",body);
        active_consent->seen=OSGetSystemTime();active_consent=NULL;
        close_upload();return;
    }
    int length = snprintf(upload_response, sizeof(upload_response),
        "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\n"
        "Content-Length: %u\r\nConnection: close\r\n\r\n%s",
        status, reason, (unsigned)strlen(body), body);
    if (length < 0 || (size_t)length >= sizeof(upload_response)) { close_upload(); return; }
    upload_response_size = (size_t)length;
    upload_response_sent = 0;
    upload_deadline = OSGetSystemTime() + OSSecondsToTicks(5);
}

static char receive_notice[128];
static bool receive_notice_pending;
static LanNoticeObject notice_object;
const LanNoticeObject *lan_last_notice_object(void){return &notice_object;}
static void stamp_receipt(bool stored){
    notice_object=(LanNoticeObject){.peer=upload_busy()?upload_address:client_address,.stored=stored};
    snprintf(notice_object.name,sizeof(notice_object.name),"%s",incoming_name);
    snprintf(notice_object.sender,sizeof(notice_object.sender),"%s",incoming_sender);
    if(strlen(incoming_sha)==64)for(size_t j=0;j<64;++j)
        notice_object.sha[j]=(char)tolower((unsigned char)incoming_sha[j]);
}

const char *lan_take_receive_notice(void)
{
    if (!receive_notice_pending) return NULL;
    receive_notice_pending = false;
    return receive_notice;
}

static void receive_error(const char *message)
{
    snprintf(receive_notice,sizeof(receive_notice),"%.57s · %.67s",message,incoming_name);
    stamp_receipt(false);receive_notice_pending = true;
}

/* Bounded connection-scoped receiver spool. Only acknowledge complete SHA-256 blocks. */
enum { RESUME_SLOTS=8 };
typedef struct {
    uint32_t address;
    char id[33],name[160],sender[80],mime[96],type[24],sha[65],path[380],last_hash[65];
    size_t total,offset,last_offset;
    OSTime updated,started,priority_seen;
    int64_t completed_epoch;
    uint64_t key,rank;
    mbedtls_sha256_context digest;
    bool hash_active,done,denied,paused,pause_capable,detached,verified_spool;
} ResumeReceive;
static ResumeReceive resume_slots[RESUME_SLOTS];
static ResumeReceive *resolving_resume;
static uint64_t receive_generation,receive_rank;
static bool receive_live(const ResumeReceive *r){return r->address&&!r->done&&!r->detached&&r->total>0;}
static bool legacy_receiving(void){return !resolving_resume&&upload_busy()&&upload_total&&!upload_response_size;}
/* Legacy single POST has no block checkpoint. A serialized sender cannot
   advance a second file while its own first request is waiting, either. */
static bool receive_can_prioritize(const ResumeReceive *chosen){
    if(!chosen||!chosen->pause_capable||chosen==resolving_resume||legacy_receiving())return false;
    bool competition=false;
    for(size_t i=0;i<RESUME_SLOTS;++i){
        const ResumeReceive *r=&resume_slots[i];
        if(r==chosen||!receive_live(r)||r->paused)continue;
        if(!r->pause_capable||r==resolving_resume||chosen->address==r->address)return false;
        competition=true;
    }
    return competition;
}
static ResumeReceive *receive_owner(void){
    ResumeReceive *best=NULL;OSTime now=OSGetSystemTime();
    for(size_t i=0;i<RESUME_SLOTS;++i){ResumeReceive *r=&resume_slots[i];
        /* A disappeared peer may not starve the others indefinitely. */
        if(receive_live(r)&&!r->paused&&r->rank&&now-r->priority_seen<=OSSecondsToTicks(8)&&
           (!best||r->rank>best->rank))best=r;
    }
    return best;
}
static bool receive_deferred(ResumeReceive *r){
    ResumeReceive *owner=receive_owner();
    return r->pause_capable&&owner&&owner!=r&&owner->address!=r->address;
}
static ResumeReceive *receive_nth(size_t row){
    ResumeReceive *ordered[RESUME_SLOTS];size_t count=0;
    for(size_t i=0;i<RESUME_SLOTS;++i){ResumeReceive *r=&resume_slots[i];if(!receive_live(r))continue;
        size_t k=count++;while(k){ResumeReceive *p=ordered[k-1];
            if(p->paused!=r->paused?!p->paused:p->rank!=r->rank?p->rank>r->rank:p->key<r->key)break;
            ordered[k]=p;--k;
        }ordered[k]=r;
    }
    return row<count?ordered[row]:NULL;
}
size_t lan_receive_count(void){
    size_t n=legacy_receiving()?1u:0u;
    for(size_t i=0;i<RESUME_SLOTS;++i)n+=receive_live(&resume_slots[i])?1u:0u;
    return n;
}

static ResumeReceive *latest_resume(void)
{
    ResumeReceive *latest=NULL;
    for(size_t i=0;i<RESUME_SLOTS;++i){
        ResumeReceive *r=&resume_slots[i];
        if(receive_live(r)&&(!latest||r->updated>latest->updated))latest=r;
    }
    return latest;
}
static int resume_incoming_progress(const char **name,bool *reconnecting)
{
    ResumeReceive *latest=latest_resume();
    if(!latest)return -1;
    if(name)*name=latest->name;
    if(reconnecting)*reconnecting=!latest->paused&&OSGetSystemTime()-latest->updated>OSSecondsToTicks(3)&&latest!=resolving_resume;
    return (int)((uint64_t)latest->offset*100/latest->total);
}
bool lan_incoming_reconnecting(void)
{
    bool reconnecting=false;
    resume_incoming_progress(NULL,&reconnecting);
    return reconnecting;
}

static void resume_clear(ResumeReceive *r)
{
    if(r->hash_active)mbedtls_sha256_free(&r->digest);
    if(r->path[0])remove(r->path);
    if(resolving_resume==r)resolving_resume=NULL;
    memset(r,0,sizeof(*r));
}
static void append_resume_recent(cJSON *status,uint32_t address,const LanServer *identity)
{
    cJSON *rows=cJSON_AddArrayToObject(status,"recent_activity");
    if(!rows)return;
    unsigned count=0;
    for(size_t i=0;i<RESUME_SLOTS&&count<LAN_RECENT_MAX;++i){
        ResumeReceive *r=&resume_slots[i];
        if(r->address!=address||strcmp(r->sender,identity->name)||strcmp(r->type,identity->type)||r->denied||
           !r->total||OSGetSystemTime()-r->updated>OSSecondsToTicks(900))continue;
        cJSON *item=cJSON_CreateObject();if(!item)break;
        cJSON_AddStringToObject(item,"name",r->name);
        cJSON_AddStringToObject(item,"state",r->done?"received":"partial");
        cJSON_AddNumberToObject(item,"bytes",r->offset);cJSON_AddNumberToObject(item,"total",r->total);
        cJSON_AddItemToArray(rows,item);++count;
    }
}

static void resume_expire(void)
{
    OSTime now=OSGetSystemTime();
    for(size_t i=0;i<RESUME_SLOTS;++i)
        if(resume_slots[i].address && &resume_slots[i]!=resolving_resume &&
           !resume_slots[i].paused && !receive_deferred(&resume_slots[i]) && now-resume_slots[i].updated>OSSecondsToTicks(900))resume_clear(&resume_slots[i]);
}
static void resume_clear_address(uint32_t address)
{
    for(size_t i=0;i<RESUME_SLOTS;++i)
        if(resume_slots[i].address && (!address||resume_slots[i].address==address))resume_clear(&resume_slots[i]);
}
static void detach_receives(uint32_t address){
    for(size_t i=0;i<RESUME_SLOTS;++i){
        ResumeReceive *r=&resume_slots[i];if(!receive_live(r)||(address&&r->address!=address))continue;
        /* A verified final block can be awaiting human permission. Return its
           private spool to this session before close_upload resets globals.
           Reconnection must revalidate identity and ask permission again. */
        if(r==resolving_resume&&incoming_zip_path[0]){
            snprintf(r->path,sizeof(r->path),"%s",incoming_zip_path);incoming_zip_path[0]=0;
            resolving_resume=NULL;r->verified_spool=true;awaiting_permission=false;
        }
        r->paused=false;r->rank=0;r->detached=true;r->updated=OSGetSystemTime();
    }
}
void lan_dispose_partials(void){resume_clear_address(0);}
static uint64_t legacy_receive_key(void){return (UINT64_C(1)<<59)|((uint64_t)upload_started&((UINT64_C(1)<<59)-1));}
bool lan_receive_at(size_t row,LanReceiveInfo *info)
{
    if(!info||row>=lan_receive_count())return false;
    *info=(LanReceiveInfo){0};
    ResumeReceive *r=receive_nth(row);
    if(r){
        snprintf(info->name,sizeof(info->name),"%s",r->name);
        snprintf(info->sender,sizeof(info->sender),"%s",r->sender);
        snprintf(info->type,sizeof(info->type),"%s",r->type);
        struct in_addr addr={.s_addr=r->address};inet_ntop(AF_INET,&addr,info->host,sizeof(info->host));
        info->bytes=r->total;info->key=r->key;
        info->elapsed_ms=r->started?OSTicksToMilliseconds(OSGetSystemTime()-r->started):0;
        info->progress=(unsigned)((uint64_t)r->offset*100/r->total);info->paused=r->paused;
        info->deferred=receive_deferred(r);info->can_pause=r->pause_capable&&r!=resolving_resume;info->priority=r==receive_owner();
        info->can_priority=(!info->priority||r->paused)&&receive_can_prioritize(r);
        info->reconnecting=!r->paused&&!receive_deferred(r)&&r!=resolving_resume&&OSGetSystemTime()-r->updated>OSSecondsToTicks(3);
        return true;
    }
    if(!legacy_receiving())return false;
    snprintf(info->name,sizeof(info->name),"%s",incoming_name);snprintf(info->sender,sizeof(info->sender),"%s",incoming_sender);
    struct in_addr addr={.s_addr=upload_address};inet_ntop(AF_INET,&addr,info->host,sizeof(info->host));
    info->bytes=upload_total;info->key=legacy_receive_key();
    info->progress=(unsigned)((uint64_t)(upload_total-upload_remaining)*100/upload_total);
    info->elapsed_ms=upload_started?OSTicksToMilliseconds(OSGetSystemTime()-upload_started):0;
    return true;
}
bool lan_receive_info(LanReceiveInfo *info){return lan_receive_at(0,info);}
bool lan_receive_paused(void){LanReceiveInfo i;return lan_receive_info(&i)&&i.paused;}
bool lan_receive_control_available(TransferControl action){
    LanReceiveInfo i;if(!lan_receive_info(&i))return false;
    return action==TRANSFER_CANCEL||(action==TRANSFER_PRIORITIZE?i.can_priority:i.can_pause&&(action==TRANSFER_PAUSE?!i.paused:i.paused));
}
bool lan_receive_key_control(uint64_t key,TransferControl action){
    ResumeReceive *r=NULL;
    for(size_t i=0;i<RESUME_SLOTS;++i)if(receive_live(&resume_slots[i])&&resume_slots[i].key==key){r=&resume_slots[i];break;}
    if(!key||(!r&&(!legacy_receiving()||key!=legacy_receive_key())))return false;
    if(action==TRANSFER_PRIORITIZE){
        if(!receive_can_prioritize(r))return false;
        ResumeReceive *previous=receive_owner();if(!previous){for(size_t j=0;j<RESUME_SLOTS;++j){
            ResumeReceive *q=&resume_slots[j];if(q!=r&&receive_live(q)&&!q->paused&&(!previous||q->updated>previous->updated))previous=q;
        }}
        if(previous&&previous!=r){previous->rank=++receive_rank;previous->priority_seen=OSGetSystemTime();}
        r->rank=++receive_rank;r->priority_seen=OSGetSystemTime();r->paused=false;return true;
    }
    if(action==TRANSFER_PAUSE||action==TRANSFER_RESUME){
        if(!r||!r->pause_capable||r==resolving_resume||r->paused==(action==TRANSFER_PAUSE))return false;
        r->paused=action==TRANSFER_PAUSE;r->updated=OSGetSystemTime();return true;
    }
    if(action!=TRANSFER_CANCEL)return false;
    if(r&&r!=resolving_resume){
        if(r->hash_active){mbedtls_sha256_free(&r->digest);r->hash_active=false;}
        if(r->path[0]){remove(r->path);r->path[0]=0;}
        r->done=r->denied=true;r->paused=false;r->updated=OSGetSystemTime();
        return true;
    }
    if(awaiting_permission){lan_resolve_offer(LAN_DENY);return true;}
    if(upload_socket>=0&&!upload_response_size){
        reset_incoming_zip();
        reply_to_upload(403,"Forbidden","{\"error\":\"Recepcion cancelada\"}");
        return true;
    }
    return false;
}
bool lan_receive_control(TransferControl action){
    LanReceiveInfo i;return lan_receive_info(&i)&&lan_receive_key_control(i.key,action);
}


static void resume_result(bool stored)
{
    if(!resolving_resume)return;
    resolving_resume->done=true;
    resolving_resume->denied=!stored;
    resolving_resume->completed_epoch=stored?(int64_t)time(NULL):0;
    resolving_resume->updated=OSGetSystemTime();
    resolving_resume=NULL;
}

static void commit_offer(void)
{
    char source[100];
    const uint64_t elapsed=upload_started?(uint64_t)OSTicksToMilliseconds(OSGetSystemTime()-upload_started):0;
    snprintf(source, sizeof(source), "%.60s · %s", incoming_sender, pending_offer.address);
    int save;
    if (incoming_tree) {
        char path[420], title[160];
        snprintf(path,sizeof(path),"%s.restore",incoming_zip_path);
        snprintf(title,sizeof(title),"%.150s.zip",incoming_name);
        save = save_tree_to_zip(incoming_zip_path,path) ? drive_lan_received(path,title,pending_digest,source,elapsed) : -1;
        remove(path);
    } else save = drive_lan_received(incoming_zip_path, incoming_name, pending_digest, source,elapsed);
    bool stored = save > 0 || (!incoming_tree && !save && media_store(incoming_zip_path,incoming_name,pending_digest,source,"LAN",elapsed));
    snprintf(receive_notice,sizeof(receive_notice),"%s · %.35s · %.67s",
             stored ? (save > 0 ? "Recibido: partida" : "Recibido") :
                      incoming_tree ? "No se pudo importar la partida" : "Error al guardar en SD",
             incoming_sender,incoming_name);
    stamp_receipt(stored);receive_notice_pending = true;
    resume_result(stored);
    if (stored) {
        char response[160];
        snprintf(response, sizeof(response), "{\"id\":\"%s\",\"status\":\"stored\",\"verified_sha256\":true,\"received_epoch\":%lld}", pending_digest,(long long)time(NULL));
        reply_to_upload(201, "Created", response);
    } else reply_to_upload(422, "Unprocessable Entity", incoming_tree ?
        "{\"error\":\"Wii U no pudo validar o guardar la partida en Recibidos\"}" :
        "{\"error\":\"No se pudo guardar el archivo en la SD\"}");
    reset_incoming_zip();
}

void lan_resolve_offer(LanPermission permission)
{
    if (!awaiting_permission) return;
    awaiting_permission = false;
    if (permission == LAN_SESSION || permission == LAN_ALWAYS) {
        TrustedSender sender = {0};
        strcpy(sender.address, pending_offer.address);
        snprintf(sender.sender, sizeof(sender.sender), "%s", incoming_sender);
        if (temporary_count < 16) temporary_trust[temporary_count++] = sender;
        if (permission==LAN_ALWAYS) save_permission(sender.address,sender.sender,1,true);
    }
    if (permission != LAN_DENY) commit_offer();
    else {
        resume_result(false);
        reset_incoming_zip();
        reply_to_upload(403, "Forbidden", "{\"error\":\"Recepción rechazada o sin confirmar en la Wii U\"}");
    }
}

static void serve_consent(const char *id,bool cancel)
{
    if(strlen(id)!=32||strspn(id,"0123456789abcdef")!=32||disconnected(client_address)){
        http_reply(404,"Not Found","{}");return;
    }
    LanPeer *peer=find_peer(client_address,false);
    if(!(peer&&peer->ready)&&!remote_verified(client_address)){http_reply(403,"Forbidden","{}");return;}
    for(size_t i=0;i<16;i++){
        ConsentReply *row=&consent_replies[i];
        if(row->address!=client_address||strcmp(row->id,id)||
           (!row->status && row!=active_consent))continue;
        if(row!=active_consent && OSGetSystemTime()-row->seen>OSSecondsToTicks(900))continue;
        if(peer)peer->seen=OSGetSystemTime();
        row->seen=OSGetSystemTime();
        if(cancel&&row==active_consent&&awaiting_permission)lan_resolve_offer(LAN_DENY);
        if(row==active_consent)http_reply(202,"Accepted","{\"status\":\"awaiting_consent\"}");
        else http_reply(row->status,row->status<300?"OK":"Not Accepted",row->body);
        return;
    }
    http_reply(404,"Not Found","{}");
}

static void read_consent_id(void)
{
    upload_consent_id[0]=0;
    if(!read_upload_header("X-Crema-Consent-Id",upload_consent_id,sizeof(upload_consent_id),false)||
       strlen(upload_consent_id)!=32||strspn(upload_consent_id,"0123456789abcdef")!=32)
        upload_consent_id[0]=0;
}

static void begin_consent_wait(void)
{
    pending_offer.serial=++consent_sequence; awaiting_permission=true;
    if(!upload_consent_id[0])return; /* legacy: retain the single socket until decision/disconnect */
    close_consent_ack();
    ConsentReply *row=&consent_replies[consent_cursor++%16];
    *row=(ConsentReply){.address=upload_address,.seen=OSGetSystemTime()};
    strcpy(row->id,upload_consent_id);active_consent=row;
    const char *msg="{\"status\":\"awaiting_consent\"}";
    consent_ack_size=(size_t)snprintf(consent_ack_buf,sizeof(consent_ack_buf),
        "HTTP/1.1 202 Accepted\r\nContent-Type: application/json\r\nContent-Length: %u\r\nConnection: close\r\n\r\n%s",(unsigned)strlen(msg),msg);
    consent_ack_socket=upload_socket;upload_socket=CONSENT_DETACHED;consent_ack_offset=0;
    consent_ack_until=OSGetSystemTime()+OSSecondsToTicks(5);
}
static void receive_zip_bytes(const char *data, size_t size)
{
    if (size > upload_remaining || fwrite(data, 1, size, incoming_zip) != size ||
        mbedtls_sha256_update_ret(&incoming_hash,(const unsigned char *)data,size) != 0) {
        receive_error("No se pudo escribir en la SD");
        reset_incoming_zip();
        reply_to_upload(507, "Insufficient Storage", "{\"error\":\"No se pudo escribir el archivo en la SD\"}");
        return;
    }
    upload_remaining -= size;
    upload_deadline = OSGetSystemTime() + OSSecondsToTicks(15);
    if (upload_remaining) return;
    unsigned char hash[32];
    char digest[65] = "";
    bool ok = mbedtls_sha256_finish_ret(&incoming_hash,hash) == 0;
    mbedtls_sha256_free(&incoming_hash);
    if (ok) for (size_t i = 0; i < sizeof(hash); ++i) snprintf(digest+i*2,3,"%02x",hash[i]);
    ok = fclose(incoming_zip) == 0 && ok;
    incoming_zip = NULL;
    if (!ok || strcasecmp(incoming_sha,digest)) {
        receive_error("Falló la verificación SHA-256");
        reply_to_upload(422,"Unprocessable Entity","{\"error\":\"SHA-256 invalido\"}");
    } else {
        struct in_addr ip = {.s_addr = upload_address};
        inet_ntop(AF_INET, &ip, pending_offer.address, sizeof(pending_offer.address));
        snprintf(pending_offer.device, sizeof(pending_offer.device), "%s", incoming_sender);
        snprintf(pending_offer.file, sizeof(pending_offer.file), "%s", incoming_name);
        pending_offer.bytes = upload_total;
        pending_offer.save = incoming_tree;
        strcpy(pending_digest, digest);
        size_t rule=permission_slot(pending_offer.address,incoming_sender);
        if (global_rule==2 || (global_rule==0 && rule<saved_count && saved_trust[rule].rule==2)) {
            reset_incoming_zip();
            reply_to_upload(403,"Forbidden","{\"error\":\"Recepción rechazada por la regla global\"}");
            return;
        }
        if (global_rule==1 || allow_sender()) { commit_offer(); return; }
        begin_consent_wait();
        return;
    }
    reset_incoming_zip();
}

static void poll_upload(void)
{
    OSTime now=OSGetSystemTime();
    if(consent_ack_socket>=0){
        ssize_t n=send(consent_ack_socket,consent_ack_buf+consent_ack_offset,consent_ack_size-consent_ack_offset,0);
        if(n>0)consent_ack_offset+=(size_t)n;
        if(consent_ack_offset==consent_ack_size||now>=consent_ack_until||
           (n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))close_consent_ack();
    }
    if(!upload_busy())return;
    if(disconnected(upload_address)){
        if (!upload_response_size) receive_error("Se perdió la conexión LAN");
        close_upload();return;
    }
    if(awaiting_permission){
        if(active_consent){
            /* Lease monitors liveness, never elapsed human decision time. */
            if(now-active_consent->seen>OSSecondsToTicks(180))close_upload();
        }else{
            char c;ssize_t n=recv(upload_socket,&c,1,MSG_PEEK);
            if(n==0||(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))close_upload();
        }
        return;
    }
    if(now>=upload_deadline){
        if(upload_remaining)receive_error("La recepción LAN agotó el tiempo");
        close_upload();return;
    }
    if (incoming_zip) {
        size_t bytes = upload_remaining < sizeof(upload_buffer) ? upload_remaining : sizeof(upload_buffer);
        ssize_t n = recv(upload_socket, upload_buffer, bytes, 0);
        if (n > 0) receive_zip_bytes(upload_buffer, (size_t)n);
        else if (!n || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) close_upload();
    }
    if (upload_socket >= 0 && upload_response_size) {
        ssize_t n = send(upload_socket, upload_response + upload_response_sent,
                         upload_response_size - upload_response_sent, 0);
        if (n > 0) upload_response_sent += (size_t)n;
        if (upload_response_sent == upload_response_size ||
            (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) close_upload();
    }
}

static bool start_zip_receive(size_t body_size)
{
    if (upload_busy()) {
        http_reply(503, "Service Unavailable", "{\"error\":\"La Wii U ya está recibiendo otro archivo\"}");
        return false;
    }
    LanPeer *peer = find_peer(client_address,false);
    if (disconnected(client_address) || (!remote_verified(client_address) && (!peer || !peer->ready))) {
        http_reply(403,"Forbidden","{\"error\":\"Verifica la conexion LAN antes de enviar\"}");
        return false;
    }
    incoming_sender[0]=0;
    if (!body_size || body_size > LAN_ZIP_LIMIT ||
        !read_upload_header("X-Crema-Filename",incoming_name,sizeof(incoming_name),true) ||
        !read_upload_header("X-Crema-Sha256",incoming_sha,sizeof(incoming_sha),false) ||
        strlen(incoming_sha)!=64 || strspn(incoming_sha,"0123456789abcdefABCDEF")!=64) {
        http_reply(400,"Bad Request","{\"error\":\"Nombre, longitud o SHA-256 del archivo no valido\"}");
        return false;
    }
    char mime[96];
    incoming_tree = read_upload_header("X-Crema-Mime",mime,sizeof(mime),false) && !strcmp(mime,SAVE_TREE_MIME);
    if (incoming_tree) {
        char component[160];
        archive_component(component, sizeof(component), incoming_name);
        snprintf(incoming_name, sizeof(incoming_name), "%s", !component[0] || component[0] == '.' ? "Partida Wii U" : component);
    }
    if (*incoming_name == '.' || strpbrk(incoming_name, "/\\:*?\"<>|")) {
        receive_error("Nombre de archivo inválido");
        http_reply(400, "Bad Request", "{\"error\":\"Nombre de archivo inválido\"}");
        return false;
    }
    if (!read_upload_header("X-Crema-Sender",incoming_sender,sizeof(incoming_sender),true))
        snprintf(incoming_sender,sizeof(incoming_sender),"%s",peer && *peer->device.name ? peer->device.name : "Dispositivo");
    uint64_t free_bytes;
    uint64_t needed = (uint64_t)body_size * (incoming_tree ? 3 : 1) + 65536;
    if (sd_free_space(receive_mount, &free_bytes) && needed > free_bytes) {
        receive_error("Espacio insuficiente en la SD");
        http_reply(507, "Insufficient Storage", "{\"error\":\"Espacio insuficiente en la SD de Wii U\"}");
        return false;
    }
    home_menu_protect();
    if (!drive_lan_temporary(incoming_zip_path,sizeof(incoming_zip_path)) ||
        !(incoming_zip = fopen(incoming_zip_path,"wb"))) {
        receive_error("No se pudo abrir la SD para recibir");
        http_reply(507,"Insufficient Storage","{\"error\":\"La SD no esta disponible\"}");
        return false;
    }
    mbedtls_sha256_init(&incoming_hash);
    if (mbedtls_sha256_starts_ret(&incoming_hash,0) != 0) {
        reset_incoming_zip();
        http_reply(500,"Internal Server Error","{}");
        return false;
    }
    upload_total = upload_remaining = body_size;
    read_consent_id(); upload_started=OSGetSystemTime();
    upload_socket = host_client;
    upload_address = client_address;
    upload_deadline = OSGetSystemTime() + OSSecondsToTicks(15);
    host_client = -1;
    return true;
}

static bool decimal_size(const char *value,size_t *out)
{
    if(!value[0]||strspn(value,"0123456789")!=strlen(value))return false;
    unsigned long n=strtoul(value,NULL,10);
    if(n>RESUME_MAX)return false;
    *out=(size_t)n;return true;
}

static void resume_receive(const char *block,size_t size)
{
    LanPeer *peer=find_peer(client_address,false);
    if(disconnected(client_address)||(!remote_verified(client_address)&&(!peer||!peer->ready))){
        http_reply(403,"Forbidden","{\"error\":\"Verifica la conexion LAN antes de reanudar\"}");return;
    }
    char id[33],name[160],mime[96],type[24],sender[80],sha[65],block_hash[65],arg[32];
    size_t offset,total;
    if(!read_upload_header("X-Crema-Resume-Id",id,sizeof(id),false)||strlen(id)!=32||strspn(id,"0123456789abcdef")!=32||
       !read_upload_header("X-Crema-Offset",arg,sizeof(arg),false)||!decimal_size(arg,&offset)||
       !read_upload_header("X-Crema-Total",arg,sizeof(arg),false)||!decimal_size(arg,&total)||
       !total||offset>=total||offset%RESUME_BLOCK||size!=(total-offset>RESUME_BLOCK?RESUME_BLOCK:total-offset)||
       !read_upload_header("X-Crema-Filename",name,sizeof(name),true)||*name=='.'||strpbrk(name,"/\\:*?\"<>|")||
       !read_upload_header("X-Crema-Mime",mime,sizeof(mime),false)||
       !read_upload_header("X-Crema-Device-Type",type,sizeof(type),false)||
       !read_upload_header("X-Crema-Sender",sender,sizeof(sender),true)||
       !read_upload_header("X-Crema-Sha256",sha,sizeof(sha),false)||strlen(sha)!=64||strspn(sha,"0123456789abcdefABCDEF")!=64||
       !read_upload_header("X-Crema-Block-Sha256",block_hash,sizeof(block_hash),false)||strlen(block_hash)!=64||
       strspn(block_hash,"0123456789abcdefABCDEF")!=64){
        http_reply(400,"Bad Request","{\"error\":\"Metadatos de bloque invalidos\"}");return;
    }
    const LanServer *identity=peer&&peer->ready?&peer->device:NULL;
    if(!identity)for(size_t i=0;i<LAN_MAX_SERVERS;++i)
        if(verified_remote_ips[i]==client_address){identity=&verified_remote_identity[i];break;}
    if(!identity||(identity->name[0]&&strcmp(identity->name,sender))||
       (identity->type[0]&&strcmp(identity->type,type))){
        http_reply(403,"Forbidden","{\"error\":\"Identidad LAN distinta\"}");return;
    }
    if(peer)peer->seen=OSGetSystemTime();
    unsigned char digest[32];char verified[65];
    if(mbedtls_sha256_ret((const unsigned char*)block,size,digest,0)!=0){
        http_reply(500,"Internal Server Error","{}");return;
    }
    hex_digest(verified,digest);
    if(strcasecmp(verified,block_hash)){
        http_reply(422,"Unprocessable Entity","{\"error\":\"SHA-256 del bloque invalido\"}");return;
    }
    resume_expire();
    ResumeReceive *slot=NULL,*empty=NULL;
    size_t reserved=0;
    for(size_t i=0;i<RESUME_SLOTS;++i){
        ResumeReceive *r=&resume_slots[i];
        if(!r->address){if(!empty)empty=r;continue;}
        if(!r->done)reserved+=r->total-r->offset;
        if(!strcmp(r->id,id)){slot=r;break;}
    }
    if(!slot){
        if(offset||!empty){http_reply(offset?409:503,offset?"Conflict":"Service Unavailable","{}");return;}
        uint64_t free_bytes;
        if(!sd_free_space(receive_mount,&free_bytes)|| free_bytes<(uint64_t)reserved+3*(uint64_t)total+1024*1024){
            http_reply(507,"Insufficient Storage","{\"error\":\"Espacio insuficiente en SD\"}");return;
        }
        struct in_addr ip={.s_addr=client_address};char address[16];
        inet_ntop(AF_INET,&ip,address,sizeof(address));
        size_t rule=permission_slot(address,sender);
        if(global_rule==2||(global_rule==0&&rule<saved_count&&saved_trust[rule].rule==2)){
            http_reply(403,"Forbidden","{\"error\":\"Recepcion rechazada por regla global\"}");return;
        }
        slot=empty;
        char base[380];
        if(!drive_lan_temporary(base,sizeof(base))||
           snprintf(slot->path,sizeof(slot->path),"%s.%s",base,id)>=(int)sizeof(slot->path)){
            memset(slot,0,sizeof(*slot));http_reply(507,"Insufficient Storage","{}");return;
        }
        FILE *f=fopen(slot->path,"wb");
        if(!f){resume_clear(slot);http_reply(507,"Insufficient Storage","{}");return;}
        fclose(f);
        mbedtls_sha256_init(&slot->digest);
        slot->hash_active=true;
        if(mbedtls_sha256_starts_ret(&slot->digest,0)!=0){resume_clear(slot);http_reply(500,"Internal Server Error","{}");return;}
        slot->address=client_address;slot->total=total;slot->last_offset=(size_t)-1;
        slot->started=OSGetSystemTime();slot->key=++receive_generation;
        char pause_version[8];
        slot->pause_capable=read_upload_header("X-Crema-Pause-Version",pause_version,sizeof(pause_version),false)&&!strcmp(pause_version,"1");
        strcpy(slot->id,id);strcpy(slot->name,name);strcpy(slot->sender,sender);strcpy(slot->mime,mime);
        strcpy(slot->type,type);strcpy(slot->sha,sha);
    }
    if(slot->address!=client_address||slot->total!=total||strcmp(slot->name,name)||strcmp(slot->sender,sender)||
       strcmp(slot->mime,mime)||strcmp(slot->type,type)||strcasecmp(slot->sha,sha)){
        http_reply(403,"Forbidden","{\"error\":\"Identidad de reanudacion distinta\"}");return;
    }
    slot->updated=OSGetSystemTime();
    bool duplicate=offset==slot->last_offset&&!strcasecmp(slot->last_hash,block_hash);
    if(slot==resolving_resume){
        char key[33];if(duplicate && active_consent &&
           read_upload_header("X-Crema-Consent-Id",key,sizeof(key),false)&&!strcmp(key,active_consent->id)){
            active_consent->seen=OSGetSystemTime();http_reply(202,"Accepted","{\"status\":\"awaiting_consent\"}");
        }else http_reply(503,"Service Unavailable","{\"error\":\"Esperando confirmacion\"}");return;
    }
    if(slot->done){
        if(slot->denied){http_reply(403,"Forbidden","{\"error\":\"Recepcion rechazada o fallida\"}");return;}
        if(!duplicate){http_reply(409,"Conflict","{}");return;}
        char response[160];
        snprintf(response,sizeof(response),"{\"id\":\"%s\",\"status\":\"stored\",\"verified_sha256\":true,\"received_epoch\":%lld}",slot->sha,(long long)slot->completed_epoch);
        http_reply(200,"OK",response);return;
    }
    if(slot->detached){
        if(!duplicate&&offset!=slot->offset){http_reply(409,"Conflict","{}");return;}
        if(slot->verified_spool&&!duplicate){http_reply(409,"Conflict","{}");return;}
        slot->detached=false;
    }
    if(slot->paused||receive_deferred(slot)){http_reply(423,"Locked","{\"status\":\"paused\"}");return;}
    if(slot->rank)slot->priority_seen=OSGetSystemTime();
    if(!duplicate){
        if(offset!=slot->offset){http_reply(409,"Conflict","{\"error\":\"Limite de reanudacion invalido\"}");return;}
        if(offset+size==total&&upload_busy()){http_reply(503,"Service Unavailable","{}");return;}
        FILE *f=fopen(slot->path,"r+b");
        bool ok=f&&fseek(f,(long)offset,SEEK_SET)==0&&fwrite(block,1,size,f)==size&&fflush(f)==0;
        if(f)ok=fclose(f)==0&&ok;
        if(!ok||mbedtls_sha256_update_ret(&slot->digest,(const unsigned char*)block,size)!=0){
            resume_clear(slot);http_reply(507,"Insufficient Storage","{}");return;
        }
        slot->offset+=size;slot->last_offset=offset;strcpy(slot->last_hash,block_hash);
    }
    if(slot->offset<slot->total){
        char response[96];
        snprintf(response,sizeof(response),"{\"status\":\"partial\",\"offset\":%u}",(unsigned)slot->offset);
        http_reply(200,"OK",response);return;
    }
    if(upload_busy()){http_reply(503,"Service Unavailable","{}");return;}
    if(!slot->verified_spool){
        bool ok=mbedtls_sha256_finish_ret(&slot->digest,digest)==0;
        mbedtls_sha256_free(&slot->digest);slot->hash_active=false;
        hex_digest(verified,digest);
        if(!ok||strcasecmp(verified,slot->sha)){resume_clear(slot);http_reply(422,"Unprocessable Entity","{}");return;}
    }else{
        snprintf(verified,sizeof(verified),"%s",slot->sha);
    }
    home_menu_protect();
    strcpy(incoming_zip_path,slot->path);slot->path[0]=0;
    strcpy(incoming_name,name);strcpy(incoming_sender,sender);strcpy(incoming_sha,verified);
    incoming_tree=!strcmp(mime,SAVE_TREE_MIME);
    upload_total=total;upload_remaining=0;
    read_consent_id();upload_started=slot->started;upload_socket=host_client;host_client=-1;upload_address=client_address;
    struct in_addr ip={.s_addr=upload_address};
    inet_ntop(AF_INET,&ip,pending_offer.address,sizeof(pending_offer.address));
    snprintf(pending_offer.device,sizeof(pending_offer.device),"%s",sender);
    snprintf(pending_offer.file,sizeof(pending_offer.file),"%s",name);
    pending_offer.bytes=total;pending_offer.save=incoming_tree;
    strcpy(pending_digest,verified);resolving_resume=slot;
    size_t rule=permission_slot(pending_offer.address,sender);
    if(global_rule==2||(global_rule==0&&rule<saved_count&&saved_trust[rule].rule==2)){
        resume_result(false);reset_incoming_zip();reply_to_upload(403,"Forbidden","{\"error\":\"Recepcion rechazada\"}");return;
    }
    if(global_rule==1||allow_sender()){commit_offer();return;}
    begin_consent_wait();
}

static void close_host_client(void)
{
    if (host_client >= 0) close(host_client);
    host_client = -1;
}

static void consume_host_request(void)
{
    incoming[received] = '\0';
    char *headers_end = strstr(incoming, "\r\n\r\n");
    if (!headers_end) {
        if (received >= HTTP_HEADER_CAP) http_reply(431, "Headers Too Large", "{}");
        return;
    }
    size_t offset = (size_t)(headers_end + 4 - incoming);
    if (offset > HTTP_HEADER_CAP) {
        http_reply(431, "Headers Too Large", "{}");
        return;
    }

    bool upload = !strncmp(incoming, "POST /api/v1/test-files/upload ", sizeof("POST /api/v1/test-files/upload ")-1);
    size_t body_size = 0;
    bool has_length = false;
    for (char *line = strstr(incoming, "\r\n") + 2; line < headers_end;) {
        char *end = strstr(line, "\r\n");
        if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
            http_reply(400, "Bad Request", "{}");
            return;
        }
        if (!strncasecmp(line, "Content-Length:", 15)) {
            char *value = line + 15;
            while (value < end && (*value == ' ' || *value == '\t')) ++value;
            char *tail;
            unsigned long length = strtoul(value, &tail, 10);
            if (has_length || !isdigit((unsigned char)*value) || tail != end ||
                length > (upload ? LAN_ZIP_LIMIT : HTTP_REQUEST_CAP - offset)) {
                http_reply(400, "Bad Request", "{}");
                return;
            }
            body_size = length;
            has_length = true;
        }
        line = end + 2;
    }
    if (upload) {
        if (start_zip_receive(body_size) && received > offset)
            receive_zip_bytes(incoming + offset, received - offset);
        return;
    }
    if (received - offset >= body_size) {
        if(!strncmp(incoming,"POST " RESUME_PATH " ",sizeof("POST " RESUME_PATH " ")-1)){
            if(received-offset!=body_size||!has_length){http_reply(400,"Bad Request","{}");return;}
            resume_receive(incoming+offset,body_size);
        } else {
            incoming[offset + body_size] = '\0';
            handle_host_request(incoming + offset);
        }
    }
}

static int open_host_socket(int type, unsigned short port)
{
    int fd = socket(AF_INET, type, 0);
    if (fd < 0) {
        WHBLogPrintf("Host puerto %u: socket error=%d", port, errno);
        return -1;
    }
    int enabled = 1;
    struct sockaddr_in local = { .sin_family = AF_INET, .sin_port = htons(port) };
    if (type == SOCK_STREAM) setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
    if (setsockopt(fd, SOL_SOCKET, SO_NONBLOCK, &enabled, sizeof(enabled)) < 0 ||
        bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0 ||
        (type == SOCK_STREAM && listen(fd, 4) < 0)) {
        WHBLogPrintf("Host puerto %u: configuracion error=%d", port, errno);
        close(fd);
        return -1;
    }
    return fd;
}

bool lan_host_start(void)
{
    if (host_tcp < 0) host_tcp = open_host_socket(SOCK_STREAM, LAN_DEFAULT_PORT);
    if (host_tcp >= 0 && host_udp < 0) host_udp = open_host_socket(SOCK_DGRAM, DISCOVERY_PORT);
    WHBLogPrintf("Host: TCP %u=%s UDP %u=%s", LAN_DEFAULT_PORT, host_tcp >= 0 ? "activo" : "error",
                 DISCOVERY_PORT, host_udp >= 0 ? "activo" : "error");
    if (host_tcp >= 0 && host_udp < 0) WHBLogPrint("Host disponible por IP; UDP 8766 no disponible.");
    return host_tcp >= 0;
}

void lan_host_stop(void)
{
    slot_host_shutdown();
    close_host_client();
    clear_client(0);close_consent_ack();
    close_upload();
    if (host_tcp >= 0) close(host_tcp);
    if (host_udp >= 0) close(host_udp);
    host_tcp = host_udp = -1;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) verified_remote_ips[i] = 0;
    memset(peers, 0, sizeof(peers));
}

void lan_host_poll(void)
{
    poll_download();
    poll_upload();
    static OSTime next_cleanup;
    OSTime now = OSGetSystemTime();
    if (now >= next_cleanup) {
        next_cleanup = now + OSSecondsToTicks(5);
        resume_expire();
        pthread_mutex_lock(&outbox_lock);
        expire_offers();
        pthread_mutex_unlock(&outbox_lock);
    }
    if (host_udp >= 0) {
        struct sockaddr_in source = {0};
        socklen_t size = sizeof(source);
        char probe[64];
        ssize_t n = recvfrom(host_udp, probe, sizeof(probe), 0,
                             (struct sockaddr *)&source, &size);
        if (n == sizeof(discovery_request) - 1 && !memcmp(probe, discovery_request, (size_t)n)) {
            remember_requester(source.sin_addr.s_addr);
            const char reply[] = "{\"app\":\"" LAN_PROTOCOL_APP "\",\"protocol_version\":1,"
                                 "\"device_name\":\"Wii U\",\"device_type\":\"wiiu_app\",\"http_port\":8765}";
            ssize_t sent = sendto(host_udp, reply, sizeof(reply) - 1, 0, (struct sockaddr *)&source, size);
            int send_result = sent < 0 ? errno : 0;
            char address[INET_ADDRSTRLEN] = "?";
            inet_ntop(AF_INET, &source.sin_addr, address, sizeof(address));
            WHBLogPrintf("Host UDP: consulta de %s:%u respuesta=%ld errno=%d",
                         address, ntohs(source.sin_port), (long)sent, send_result);
        }
    }

    if (host_tcp < 0) return;
    if (host_client < 0) {
        struct sockaddr_in source = {0};
        socklen_t size = sizeof(source);
        host_client = accept(host_tcp, (struct sockaddr *)&source, &size);
        if (host_client < 0) return;
        int nonblocking = 1;
        if (setsockopt(host_client, SOL_SOCKET, SO_NONBLOCK, &nonblocking, sizeof(nonblocking)) < 0) {
            WHBLogPrintf("Host TCP: no se pudo configurar el cliente, errno=%d", errno);
            close_host_client();
            return;
        }
        client_address = source.sin_addr.s_addr;
        remember_requester(client_address);
        char address[INET_ADDRSTRLEN] = "?";
        inet_ntop(AF_INET, &source.sin_addr, address, sizeof(address));
        WHBLogPrintf("Host TCP: entrada desde %s", address);
        client_deadline = OSGetSystemTime() + OSSecondsToTicks(3);
        received = sent = response_size = 0;
    }

    if (OSGetSystemTime() >= client_deadline) {
        WHBLogPrintf("Host TCP: tiempo agotado, recibidos=%u enviados=%u", (unsigned)received, (unsigned)sent);
        close_host_client();
        return;
    }
    if (!response_size) {
        size_t available = HTTP_REQUEST_CAP - received;
        if (available > 32768) available = 32768;
        ssize_t n = recv(host_client, incoming + received, available, 0);
        if (n > 0) {
            received += (size_t)n;
            client_deadline = OSGetSystemTime() + OSSecondsToTicks(5);
            consume_host_request();
        } else if (!n || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            WHBLogPrintf("Host TCP: lectura terminó, recv=%ld errno=%d bytes=%u",
                         (long)n, n < 0 ? errno : 0, (unsigned)received);
            close_host_client();
        }
    }
    if (host_client >= 0 && response_size) {
        ssize_t n = send(host_client, outgoing + sent, response_size - sent, 0);
        if (n > 0) sent += (size_t)n;
        if (sent == response_size || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            WHBLogPrintf("Host HTTP: respuesta bytes=%u/%u errno=%d",
                         (unsigned)sent, (unsigned)response_size, n < 0 ? errno : 0);
            close_host_client();
        }
    }
}

size_t lan_host_peers(LanServer devices[LAN_MAX_SERVERS])
{
    OSTime now = OSGetSystemTime();
    size_t count = 0;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) {
        const LanPeer *peer = &peers[i];
        if (peer->ready && now - peer->seen <= (OSTime)OSSecondsToTicks(60))
            devices[count++] = peer->device;
    }
    return count;
}

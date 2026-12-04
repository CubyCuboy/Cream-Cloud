#include "lan.h"
#include "drive.h"
#include "media.h"
#include "third_party/cJSON.h"
#include <pthread.h>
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

static bool remote_verified(uint32_t ip)
{
    if (!ip) return false;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (verified_remote_ips[i] == ip) return true;
    return false;
}

static void add_verified(uint32_t ip)
{
    if (!ip || remote_verified(ip)) return;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) {
        if (verified_remote_ips[i]) continue;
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

/* Read a flat response field, stopping before any nested objects or arrays. */
static const char *json_field(const char *json, const char *key)
{
    size_t length = strlen(key);
    bool field_start = false;
    for (const char *p = json; *p; ++p) {
        if (*p == '{' || *p == ',') {
            field_start = true;
        } else if (*p == '[' || *p == '}') {
            break;
        } else if (*p == '"') {
            const char *start = ++p;
            for (; *p && *p != '"'; ++p) {
                if (*p == '\\' && p[1]) ++p;
            }
            if (!*p) break;
            if (field_start && (size_t)(p - start) == length && !memcmp(start, key, length)) {
                const char *value = p + 1;
                while (isspace((unsigned char)*value)) ++value;
                if (*value++ != ':') return NULL;
                while (isspace((unsigned char)*value)) ++value;
                return value;
            }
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

static size_t discover_udp(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void))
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
    WHBLogPrintf("UDP: IPv4 propia=%s, destino=%u", address_text, DISCOVERY_PORT);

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
            WHBLogPrintf("UDP: servidor compatible %s:%u tipo=%s", candidate.host, candidate.port, candidate.type);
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

static size_t discover_http(LanServer servers[LAN_MAX_SERVERS], size_t count, bool (*running)(void))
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
    WHBLogPrintf("HTTP: puerto=%u barrido=%d IPv4=%08lx mascara=%08lx",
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
                WHBLogPrintf("HTTP: servidor compatible %s:%u tipo=%s", probe->server.host,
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

size_t lan_discover(LanServer servers[LAN_MAX_SERVERS], bool (*running)(void))
{
    size_t udp_count = discover_udp(servers, running);
    size_t total = running() ? discover_http(servers, udp_count, running) : udp_count;
    WHBLogPrintf("Busqueda LAN: UDP %u, HTTP %u.", (unsigned)udp_count, (unsigned)(total - udp_count));
    return total;
}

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
    struct curl_slist *headers = NULL;
    if (body) {
        headers = curl_slist_append(NULL, expected_status == 201
            ? "Content-Type: application/octet-stream" : "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)size);
    }

    long status = 0;
    CURLcode result = run_request(curl, &status, running, poll_host);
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

static bool verified(const LanServer *server, bool (*running)(void), bool poll_host)
{
    LanResponse response;
    return request_with_pump(server, "/api/v1/verify-status", NULL, 0, 200, &response,
                             false, running, poll_host) &&
           json_matches(response.text, "mutual_verified", "true");
}

bool lan_verify_background(LanServer *server, const char **failure, bool (*running)(void),
                           void (*progress)(LanVerifyPhase))
{
    LanResponse response;
    OSTime started = OSGetTime();
    *failure = "El dispositivo no respondió al ping.";
    if (!request_with_pump(server, "/api/v1/ping", NULL, 0, 200, &response, true, running, false)) return false;
    if (!compatible(response.text) || !json_matches(response.text, "status", "ok")) {
        *failure = "La respuesta del dispositivo no es compatible.";
        WHBLogPrint("El destino no respondio con el protocolo Cream Cloud v1.");
        return false;
    }
    json_string(response.text, "device_name", server->name, sizeof(server->name));
    json_string(response.text, "device_type", server->type, sizeof(server->type));
    WHBLogPrintf("Ping OK (%lu ms)", (unsigned long)OSTicksToMilliseconds(OSGetTime() - started));

    if (progress) progress(LAN_VERIFY_PACKET);
    static atomic_uint sequence;
    char id[48];
    snprintf(id, sizeof(id), "wiiu-%llx-%u", (unsigned long long)OSGetTime(), atomic_fetch_add(&sequence, 1));
    char packet[512];
    /* Fixed test payload "hello", encoded as Base64 with its SHA-256. */
    snprintf(packet, sizeof(packet),
             "{\"packet_id\":\"%s\",\"sender_name\":\"Wii U\",\"sender_device_type\":\"wiiu_app\","
             "\"message\":\"Prueba LAN desde Wii U\",\"payload_base64\":\"aGVsbG8=\","
             "\"payload_size_bytes\":5,\"sha256\":"
             "\"2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824\"}", id);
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
    return true;
}

void lan_register_verified(const LanServer *server)
{
    struct in_addr address;
    if (inet_pton(AF_INET, server->host, &address) == 1) add_verified(address.s_addr);
}

void lan_clear_verified(const LanServer *server)
{
    struct in_addr address;
    if (inet_pton(AF_INET, server->host, &address) == 1) remove_verified(address.s_addr);
}

bool lan_is_verified_background(const LanServer *server, bool (*running)(void))
{
    return verified(server, running, false);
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

enum { LAN_ZIP_LIMIT = 256 * 1024 * 1024, OUTBOX_LIMIT = 16 };
typedef struct {
    uint32_t address;
    OSTime expires;
    long size;
    char id[48], filename[160], path[480], hash[65], created[32], mime[48];
} OutboxFile;
static OutboxFile offers[OUTBOX_LIMIT];
static pthread_mutex_t outbox_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t client_ips[LAN_MAX_SERVERS];
static _Atomic uint32_t disconnected_ips[LAN_MAX_SERVERS * 2];
static unsigned outbox_epoch;
static char delivered_offers[128][48];
static unsigned delivered_cursor;

int lan_offer_result(const char *id)
{
    int state=2;
    pthread_mutex_lock(&outbox_lock);
    for (size_t i=0;i<OUTBOX_LIMIT;++i)
        if (offers[i].address && !strcmp(offers[i].id,id)) state=0;
    for (size_t i=0;i<128;++i)
        if (!strcmp(delivered_offers[i],id)) state=1;
    pthread_mutex_unlock(&outbox_lock);
    return state;
}
static atomic_uint outbox_sequence;

static bool disconnected(uint32_t address)
{
    if (!address) return false;
    for (size_t i = 0; i < sizeof(disconnected_ips) / sizeof(disconnected_ips[0]); ++i)
        if (disconnected_ips[i] == address) return true;
    return false;
}

void lan_allow_peer(const LanServer *server)
{
    struct in_addr ip;
    if (inet_pton(AF_INET, server->host, &ip) != 1) return;
    for (size_t i = 0; i < sizeof(disconnected_ips) / sizeof(disconnected_ips[0]); ++i)
        if (disconnected_ips[i] == ip.s_addr) disconnected_ips[i] = 0;
}

static bool ready_client(uint32_t address)
{
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (client_ips[i] == address) return true;
    return false;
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
    unsigned epoch = outbox_epoch;
    pthread_mutex_unlock(&outbox_lock);
    if (!allowed) {
        if (server->client_only) snprintf(error, capacity, "El cliente debe volver a conectar con la Wii U.");
        return false;
    }
    if (size > LAN_ZIP_LIMIT) {
        snprintf(error, capacity, "El ZIP supera 256 MiB para enviar a un cliente conectado.");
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
        saved = slot < OUTBOX_LIMIT && epoch == outbox_epoch && ready_client(ip.s_addr);
        if (saved) { offers[slot] = item; strcpy(offer_id,item.id); }
        else snprintf(error, capacity, "La bandeja está llena o el cliente se desconectó.");
        pthread_mutex_unlock(&outbox_lock);
    }
    if (!saved) remove(item.path);
    else error[0] = 0;
    return saved;
}

bool lan_upload_file(const LanServer *server, FILE *zip, const char *name, const char *mime,
                    void (*progress)(unsigned), bool (*running)(void), char *error, size_t error_size, bool *offered, char offer_id[48])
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
        snprintf(error, error_size, "El ZIP supera el límite LAN de 256 MiB.");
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
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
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
static uint32_t upload_address;
static OSTime upload_deadline;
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
    OSTime seen;
} LanPeer;
static LanPeer peers[LAN_MAX_SERVERS];
static struct {
    int socket;
    FILE *file;
    uint32_t address;
    OSTime deadline;
    size_t sent, size;
    long remaining, total;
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
            pthread_mutex_lock(&outbox_lock);
            for (size_t i=0;i<OUTBOX_LIMIT;++i) {
                if (!offers[i].address || strcmp(offers[i].id,download.id)) continue;
                strcpy(delivered_offers[delivered_cursor++%128],offers[i].id);
                remove(offers[i].path);
                offers[i].address=0;
                break;
            }
            pthread_mutex_unlock(&outbox_lock);
        }
    } else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) close_download();
}

static void clear_client(uint32_t address)
{
    if (download.file && (!address || download.address == address)) close_download();
    pthread_mutex_lock(&outbox_lock);
    ++outbox_epoch;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i)
        if (!address || client_ips[i] == address) client_ips[i] = 0;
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
    if (!disconnected(ip.s_addr)) {
        for (size_t i = 0; i < sizeof(disconnected_ips) / sizeof(disconnected_ips[0]); ++i) {
            if (disconnected_ips[i]) continue;
            disconnected_ips[i] = ip.s_addr;
            break;
        }
    }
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
    return peer && peer->ready ? (uint64_t)peer->seen : 0;
}

static void host_outbox(const char *id)
{
    LanPeer *peer = find_peer(client_address, false);
    if (disconnected(client_address) || ((!peer || !peer->ready) && !remote_verified(client_address))) {
        http_reply(403, "Forbidden", "{\"error\":\"Conexion sin verificar\"}");
        return;
    }
    if (peer) peer->seen = OSGetSystemTime();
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
        download.file = fopen(item->path, "rb");
        if (!download.file) break;
        download.socket = host_client;
        download.address = client_address;
        download.sent = 0;
        download.total = download.remaining = item->size;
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

static void handle_host_packet(const char *body)
{
    if (disconnected(client_address)) {
        http_reply(403, "Forbidden", "{\"error\":\"Dispositivo desconectado desde Wii U\"}");
        return;
    }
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

    LanPeer *peer = find_peer(client_address, false);
    if (peer && peer->ping) {
        struct in_addr ip = { .s_addr = client_address };
        inet_ntop(AF_INET, &ip, peer->device.host, sizeof(peer->device.host));
        peer->device.port = LAN_DEFAULT_PORT;
        peer->device.client_only = true;
        const char *sender = packet_field(packet, "sender_name");
        snprintf(peer->device.name, sizeof(peer->device.name), "%s", *sender ? sender : "Dispositivo LAN");
        snprintf(peer->device.type, sizeof(peer->device.type), "%s", packet_field(packet, "sender_device_type"));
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
    } else if (!strcmp(method, "POST") && !strcmp(path, "/api/v1/test-packet")) {
        handle_host_packet(body);
    } else if (!strcmp(method, "GET") && !strcmp(path, "/api/v1/verify-status")) {
        LanPeer *peer = find_peer(client_address, false);
        bool ready = !disconnected(client_address) && ((peer && peer->ready) || remote_verified(client_address));
        if (peer && ready) peer->seen = OSGetSystemTime();
        char status[160];
        snprintf(status, sizeof(status),
            "{\"mutual_verified\":%s,\"reported_ready\":false,\"server_name\":\"Wii U\","
            "\"server_device_type\":\"wiiu_app\",\"peers\":[]}", ready ? "true" : "false");
        http_reply(200, "OK", status);
    } else if (!strcmp(method, "POST") && !strcmp(path, "/api/v1/verify-report")) {
        http_reply(200, "OK", "{\"ok\":true}");
    } else if (!strcmp(method, "GET") && !strcmp(path, "/api/v1/test-files/outbox")) {
        host_outbox(NULL);
    } else if (!strcmp(method, "GET") && !strncmp(path, "/api/v1/test-files/outbox/", sizeof("/api/v1/test-files/outbox/")-1)) {
        host_outbox(path + sizeof("/api/v1/test-files/outbox/")-1);
    } else if (!strcmp(method, "POST") && !strcmp(path, "/api/v1/connection/close")) {
        clear_client(client_address);
        remove_verified(client_address);
        LanPeer *peer = find_peer(client_address, false);
        if (peer) {
            memset(peer, 0, sizeof(*peer));
            WHBLogPrint("Un dispositivo cerro la conexion con Wii U.");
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
static bool awaiting_permission;
static char pending_digest[65], permission_path[360], global_path[360];
static unsigned global_rule;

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

int lan_progress(bool *incoming)
{
    *incoming = upload_socket >= 0 && upload_total && !upload_response_size;
    if (*incoming) return (int)((uint64_t)(upload_total-upload_remaining)*100/upload_total);
    if (download.file && download.total>0)
        return (int)((uint64_t)(download.total-download.remaining)*100/download.total);
    return -1;
}
static bool incoming_tree;
typedef struct { char address[16], sender[80]; unsigned rule; } TrustedSender;
static TrustedSender temporary_trust[16], saved_trust[16];
static size_t temporary_count, saved_count;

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
    snprintf(permission_path, sizeof(permission_path), "%s/creamcloud-lan-permisos.txt", mount);
    snprintf(global_path,sizeof(global_path),"%s/creamcloud-lan-reglas.txt",mount);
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

const LanOffer *lan_pending_offer(void) { return awaiting_permission ? &pending_offer : NULL; }

static void close_upload(void)
{
    awaiting_permission = false;
    reset_incoming_zip();
    if (upload_socket >= 0) close(upload_socket);
    upload_socket = -1;
    upload_address = 0;
    upload_response_size = upload_response_sent = 0;
}

static void reply_to_upload(int status, const char *reason, const char *body)
{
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

const char *lan_take_receive_notice(void)
{
    if (!receive_notice_pending) return NULL;
    receive_notice_pending = false;
    return receive_notice;
}

static void commit_offer(void)
{
    char source[100];
    snprintf(source, sizeof(source), "%.60s · %s", incoming_sender, pending_offer.address);
    int save;
    if (incoming_tree) {
        char path[420], title[160];
        snprintf(path,sizeof(path),"%s.restore",incoming_zip_path);
        snprintf(title,sizeof(title),"%.150s.zip",incoming_name);
        save = save_tree_to_zip(incoming_zip_path,path) ? drive_lan_received(path,title,pending_digest,source) : -1;
        remove(path);
    } else save = drive_lan_received(incoming_zip_path, incoming_name, pending_digest, source);
    bool stored = save > 0 || (!save && media_store(incoming_zip_path,incoming_name,pending_digest,source,"LAN"));
    snprintf(receive_notice,sizeof(receive_notice),"%s · %.35s · %.67s",
             stored ? "Recibido" : "Error al recibir",incoming_sender,incoming_name);
    receive_notice_pending = true;
    if (stored) {
        char response[160];
        snprintf(response, sizeof(response), "{\"id\":\"%s\",\"status\":\"stored\",\"verified_sha256\":true}", pending_digest);
        reply_to_upload(201, "Created", response);
    } else reply_to_upload(422, "Unprocessable Entity", "{\"error\":\"No se pudo guardar el archivo en la SD\"}");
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
        reset_incoming_zip();
        reply_to_upload(403, "Forbidden", "{\"error\":\"Recepción rechazada o sin confirmar en la Wii U\"}");
    }
}

static void receive_zip_bytes(const char *data, size_t size)
{
    if (size > upload_remaining || fwrite(data, 1, size, incoming_zip) != size ||
        mbedtls_sha256_update_ret(&incoming_hash,(const unsigned char *)data,size) != 0) {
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
        reply_to_upload(422,"Unprocessable Entity","{\"error\":\"SHA-256 invalido\"}");
    } else {
        struct in_addr ip = {.s_addr = upload_address};
        inet_ntop(AF_INET, &ip, pending_offer.address, sizeof(pending_offer.address));
        snprintf(pending_offer.device, sizeof(pending_offer.device), "%s", incoming_sender);
        snprintf(pending_offer.file, sizeof(pending_offer.file), "%s", incoming_name);
        strcpy(pending_digest, digest);
        size_t rule=permission_slot(pending_offer.address,incoming_sender);
        if (global_rule==2 || (global_rule==0 && rule<saved_count && saved_trust[rule].rule==2)) {
            reset_incoming_zip();
            reply_to_upload(403,"Forbidden","{\"error\":\"Recepción rechazada por la regla global\"}");
            return;
        }
        if (global_rule==1 || allow_sender()) { commit_offer(); return; }
        awaiting_permission = true;
        upload_deadline = OSGetSystemTime() + OSSecondsToTicks(16);
        return;
    }
    reset_incoming_zip();
}

static void poll_upload(void)
{
    if (upload_socket < 0) return;
    if (disconnected(upload_address)) { close_upload(); return; }
    if (OSGetSystemTime() >= upload_deadline) {
        if (awaiting_permission) lan_resolve_offer(LAN_DENY);
        else { close_upload(); return; }
    }
    if (awaiting_permission) return;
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
    if (upload_socket >= 0) {
        http_reply(503, "Service Unavailable", "{\"error\":\"La Wii U ya está recibiendo otro archivo\"}");
        return false;
    }
    LanPeer *peer = find_peer(client_address,false);
    if (disconnected(client_address) || (!remote_verified(client_address) && (!peer || !peer->ready))) {
        http_reply(403,"Forbidden","{\"error\":\"Verifica la conexion LAN antes de enviar\"}");
        return false;
    }
    if (!body_size || body_size > LAN_ZIP_LIMIT ||
        !read_upload_header("X-Crema-Filename",incoming_name,sizeof(incoming_name),true) ||
        !read_upload_header("X-Crema-Sha256",incoming_sha,sizeof(incoming_sha),false) ||
        strlen(incoming_sha)!=64 || strspn(incoming_sha,"0123456789abcdefABCDEF")!=64) {
        http_reply(400,"Bad Request","{\"error\":\"Nombre, longitud o SHA-256 del archivo no valido\"}");
        return false;
    }
    char mime[96];
    incoming_tree = read_upload_header("X-Crema-Mime",mime,sizeof(mime),false) && !strcmp(mime,SAVE_TREE_MIME);
    if (*incoming_name == '.' || strpbrk(incoming_name, "/\\:*?\"<>|")) {
        http_reply(400, "Bad Request", "{\"error\":\"Nombre de archivo inválido\"}");
        return false;
    }
    if (!read_upload_header("X-Crema-Sender",incoming_sender,sizeof(incoming_sender),true))
        snprintf(incoming_sender,sizeof(incoming_sender),"%s",peer && *peer->device.name ? peer->device.name : "Dispositivo");
    if (!drive_lan_temporary(incoming_zip_path,sizeof(incoming_zip_path)) ||
        !(incoming_zip = fopen(incoming_zip_path,"wb"))) {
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
    upload_socket = host_client;
    upload_address = client_address;
    upload_deadline = OSGetSystemTime() + OSSecondsToTicks(15);
    host_client = -1;
    return true;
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
        incoming[offset + body_size] = '\0';
        handle_host_request(incoming + offset);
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
    close_host_client();
    close_upload();
    clear_client(0);
    if (host_tcp >= 0) close(host_tcp);
    if (host_udp >= 0) close(host_udp);
    host_tcp = host_udp = -1;
    for (size_t i = 0; i < LAN_MAX_SERVERS; ++i) verified_remote_ips[i] = 0;
    for (size_t i = 0; i < sizeof(disconnected_ips) / sizeof(disconnected_ips[0]); ++i) disconnected_ips[i] = 0;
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

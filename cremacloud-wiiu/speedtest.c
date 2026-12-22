#include "speedtest.h"
#include "cream_paths.h"
#include <curl/curl.h>
#include <coreinit/thread.h>
#include <nsysnet/netconfig.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { DOWN_BYTES=2*1024*1024, UP_BYTES=512*1024 };
extern unsigned char drive_ca_begin[],drive_ca_end[];
static atomic_int stage,progress,error,latency,down,up;
static atomic_bool cancel,finished;
static bool running;
static pthread_t worker;
static SpeedView visible;
static unsigned char payload[UP_BYTES];
static CcSpeedHistory history;
static CcSpeedSample attempt_network;
static uint64_t active_key;
static unsigned history_position;
static bool connected;
static char history_path[512];
static const char *history_status="";

static bool identify_network(CcSpeedSample *sample)
{
    *sample=(CcSpeedSample){0};
    if(netconf_init()!=0)return false;
    uint32_t addr=0;
    NetConfInterfaceType type=NET_CONF_INTERFACE_TYPE_ETHERNET;
    bool found=netconf_get_assigned_address(type,&addr)==0 && addr;
    if(!found){
        type=NET_CONF_INTERFACE_TYPE_WIFI;
        found=netconf_get_assigned_address(type,&addr)==0 && addr;
    }
    if(found) {
        sample->network_kind=type==NET_CONF_INTERFACE_TYPE_WIFI?1:2;
        const int slot=netconf_get_startup_profile_id();
        if(slot>=NET_CONF_PROFILE_0 && slot<=NET_CONF_PROFILE_5)sample->profile=(unsigned)slot+1;
        uint32_t gateway=0,subnet=0;
        if(netconf_get_assigned_gateway(type,&gateway)!=0)gateway=0;
        if(netconf_get_assigned_subnet(type,&subnet)!=0)subnet=0;
        NetConfWifiConfig wifi={0};
        size_t length=0;
        if(sample->network_kind==1 && netconf_get_wifi_cfg(&wifi)==0) {
            length=wifi.config.ssidlength;
            if(length>sizeof(wifi.config.ssid))length=sizeof(wifi.config.ssid);
        }
        sample->key=cc_network_key(sample->network_kind,sample->profile,
            (const unsigned char *)wifi.config.ssid,length,gateway,subnet);
        /* NetConf returns the credentials alongside the SSID. Neither leave this
           buffer behind nor put credentials/address data into the history record. */
        volatile unsigned char *clear=(volatile unsigned char *)&wifi;
        for(size_t i=0;i<sizeof(wifi);++i)clear[i]=0;
    }
    netconf_close();
    return found;
}

void speed_open(const char *mount)
{
    int n=mount?snprintf(history_path,sizeof(history_path),"%s" CREAM_CONFIG_DIR "/velocidad-v1.txt",mount):-1;
    if(n<0 || (size_t)n>=sizeof(history_path))history_path[0]=0;
    CcSpeedHistory saved={0};
    if(!history.count && cc_speed_load(history_path,&saved))history=saved;
    CcSpeedSample sample;
    connected=identify_network(&sample);
    active_key=sample.key;
    if(!running) {
        history_status="";
        atomic_store(&stage,SPEED_IDLE);
        atomic_store(&progress,0);
        visible=(SpeedView){.stage=SPEED_IDLE,.latency_ms=-1,.download_kbps=-1,.upload_kbps=-1};
    }
    history_position=!running && !connected && history.count?1:0;
}

bool speed_has_network(void){return connected;}
size_t speed_history_count(void){return history.count;}
unsigned speed_history_position(void){return history_position;}
const char *speed_cache_status(void){return history_status;}
const CcSpeedSample *speed_history_sample(void)
{
    if(history_position && history_position<=history.count)return &history.entries[history_position-1];
    for(size_t i=0;i<history.count;++i)if(history.entries[i].key==active_key)return &history.entries[i];
    return NULL;
}
bool speed_history_is_current_network(void)
{
    const CcSpeedSample *sample=speed_history_sample();
    return connected && active_key && sample && sample->key==active_key;
}
bool speed_move_history(int direction)
{
    if(running || !history.count || !direction)return false;
    const unsigned pages=(unsigned)history.count+1;
    history_position=(history_position+(direction<0?pages-1:1))%pages;
    return true;
}

static size_t discard(char *data,size_t unit,size_t count,void *unused)
{
    (void)data;(void)unused;
    return unit*count;
}
static int report(void *context,curl_off_t dt,curl_off_t dn,curl_off_t ut,curl_off_t un)
{
    (void)context;(void)dt;(void)ut;
    const int phase=atomic_load(&stage);
    const curl_off_t done=phase==SPEED_DOWNLOAD?dn:un, limit=phase==SPEED_DOWNLOAD?DOWN_BYTES:UP_BYTES;
    if(phase==SPEED_UPLOAD || phase==SPEED_DOWNLOAD)
        atomic_store(&progress,done>limit?100:(int)(done*100/limit));
    return atomic_load(&cancel);
}
static bool sample(CURL *curl,SpeedStage phase,const char *url)
{
    curl_easy_reset(curl);
    struct curl_blob trust={drive_ca_begin,(size_t)((uintptr_t)drive_ca_end-(uintptr_t)drive_ca_begin),CURL_BLOB_NOCOPY};
    if(curl_easy_setopt(curl,CURLOPT_CAINFO_BLOB,&trust)!=CURLE_OK){atomic_store(&error,-3);return false;}
    curl_easy_setopt(curl,CURLOPT_URL,url);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(curl,CURLOPT_PROXY,"");
    curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,5000L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,14000L);
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,discard);
    curl_easy_setopt(curl,CURLOPT_MAXFILESIZE_LARGE,(curl_off_t)(DOWN_BYTES+65536));
    curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,report);
    if(phase==SPEED_UPLOAD) {
        curl_easy_setopt(curl,CURLOPT_POST,1L);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDS,payload);
        curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,(long)UP_BYTES);
    }
    atomic_store(&progress,0);
    atomic_store(&stage,phase);
    CURLcode rc=curl_easy_perform(curl);
    long status=0;
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
    if(rc!=CURLE_OK || status<200 || status>=300) {
        atomic_store(&error,rc?-(int)rc:(int)status);
        return false;
    }
    curl_off_t first=0,pre=0,total=0,bytes=0;
    curl_easy_getinfo(curl,CURLINFO_PRETRANSFER_TIME_T,&pre);
    curl_easy_getinfo(curl,CURLINFO_STARTTRANSFER_TIME_T,&first);
    curl_easy_getinfo(curl,CURLINFO_TOTAL_TIME_T,&total);
    if(phase==SPEED_LATENCY) {
        atomic_store(&latency,first>=pre && first>0?(int)((first-pre+500)/1000):-1);
    } else {
        curl_easy_getinfo(curl,phase==SPEED_UPLOAD?CURLINFO_SIZE_UPLOAD_T:CURLINFO_SIZE_DOWNLOAD_T,&bytes);
        curl_off_t interval=total-(phase==SPEED_DOWNLOAD?first:pre);
        if(bytes!=(phase==SPEED_UPLOAD?UP_BYTES:DOWN_BYTES) || interval<=0) {
            atomic_store(&error,-2);
            return false;
        }
        int kbps=(int)(8*bytes*1000/interval);
        atomic_store(phase==SPEED_UPLOAD?&up:&down,kbps);
    }
    return true;
}
static void *measure(void *unused)
{
    (void)unused;
    OSSetThreadAffinity(OSGetCurrentThread(),OS_THREAD_ATTRIB_AFFINITY_ANY);
    /* Test bytes only; no files, device name, network name or account details are sent. */
    uint32_t state=0x4D335441;
    for(size_t i=0;i<sizeof(payload);++i) {
        state^=state<<13;state^=state>>17;state^=state<<5;payload[i]=(unsigned char)state;
    }
    CURL *curl=curl_easy_init();
    if(!curl)atomic_store(&error,-1);
    bool ok=curl && sample(curl,SPEED_LATENCY,"https://speed.cloudflare.com/__down?bytes=0") &&
        !atomic_load(&cancel) && sample(curl,SPEED_DOWNLOAD,"https://speed.cloudflare.com/__down?bytes=2097152") &&
        !atomic_load(&cancel) && sample(curl,SPEED_UPLOAD,"https://speed.cloudflare.com/__up");
    if(curl)curl_easy_cleanup(curl);
    atomic_store(&stage,atomic_load(&cancel)?SPEED_CANCELLED:ok?SPEED_DONE:SPEED_ERROR);
    atomic_store(&finished,true);
    return NULL;
}
bool speed_start(void)
{
    if(running)return false;
    connected=identify_network(&attempt_network);
    active_key=attempt_network.key;
    if(!connected)return false;
    history_position=0;
    history_status="";
    atomic_store(&cancel,false);atomic_store(&finished,false);
    atomic_store(&stage,SPEED_LATENCY);atomic_store(&progress,0);atomic_store(&error,0);
    atomic_store(&latency,-1);atomic_store(&down,-1);atomic_store(&up,-1);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr,192*1024);
    running=pthread_create(&worker,&attr,measure,NULL)==0;
    pthread_attr_destroy(&attr);
    if(!running){atomic_store(&error,-1);atomic_store(&stage,SPEED_ERROR);}
    return running;
}
bool speed_tick(void)
{
    if(running && atomic_load(&finished)){
        pthread_join(worker,NULL);
        running=false;
        if(atomic_load(&stage)==SPEED_DONE) {
            CcSpeedSample current;
            connected=identify_network(&current);
            active_key=current.key;
            if(!attempt_network.key || !active_key || active_key!=attempt_network.key) {
                history_status="No se guardó: cambió la red o no se pudo identificar.";
            } else {
                const time_t now=time(NULL);
                attempt_network.date=now>0?(int64_t)now:0;
                attempt_network.latency_ms=atomic_load(&latency);
                attempt_network.download_kbps=atomic_load(&down);
                attempt_network.upload_kbps=atomic_load(&up);
                const bool recorded=cc_speed_record(&history,attempt_network);
                if(recorded && cc_speed_save(history_path,&history))history_status="Resultado guardado en esta conexión.";
                else history_status="Resultado disponible solo en esta sesión.";
            }
        }
    }
    const SpeedView next={atomic_load(&stage),atomic_load(&progress),atomic_load(&latency),
        atomic_load(&down),atomic_load(&up),atomic_load(&error)};
    const bool changed=visible.stage!=next.stage || visible.progress!=next.progress ||
        visible.latency_ms!=next.latency_ms || visible.download_kbps!=next.download_kbps ||
        visible.upload_kbps!=next.upload_kbps || visible.error!=next.error;
    visible=next;
    return changed;
}
void speed_cancel(void){if(running)atomic_store(&cancel,true);}
void speed_shutdown(void){if(running){speed_cancel();pthread_join(worker,NULL);running=false;}}
const SpeedView *speed_view(void){return &visible;}

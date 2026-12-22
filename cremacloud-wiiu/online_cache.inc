#include "cream_paths.h"
#include <errno.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>

// Only cache console-wide online files. Never cache account.dat, profiles or saves.
#define CERT_ROOT "mlc01/sys/title/0005001b/10054000/content"
enum { ONLINE_MAX = 4*1024*1024, ONLINE_HEADER = 28 };
typedef struct { unsigned char *data; size_t size; } OnlineCache;

static void release_online(OnlineCache *cache)
{
    if (cache->data) {
        mbedtls_platform_zeroize(cache->data,cache->size);
        free(cache->data);
    }
    *cache=(OnlineCache){0};
}

static bool online_path(const char *mount, char out[420])
{
    if (!mount || !*mount) return false;
    int n=snprintf(out,420,"%s" CREAM_CONFIG_DIR "/cache/online-v1.cache",mount);
    return n>0 && n<420;
}

bool archive_clear_online_cache(const char *mount)
{
    char path[420], part[432];
    if (!online_path(mount,path) || pthread_mutex_trylock(&archive_lock)!=0) return false;
    snprintf(part,sizeof(part),"%s.part",path);
    bool ok=remove(part)==0 || errno==ENOENT;
    if (remove(path)!=0 && errno!=ENOENT) ok=false;
    pthread_mutex_unlock(&archive_lock);
    return ok;
}

// Separate keys for the content-derived nonce and authenticated encryption.
// A different console cannot authenticate this SD cache.
static bool online_crypt(const WiiUConsoleOTP *otp, unsigned char *header, const unsigned char *in,
                         unsigned char *out, size_t size, bool encrypt)
{
    const mbedtls_md_info_t *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md) return false;
    unsigned char key[32], nonce_key[32], digest[32];
    const unsigned char *secret=(const unsigned char *)otp;
    const unsigned char label[]="CreamCloud online cache v1";
    const unsigned char nonce_label[]="CreamCloud online nonce v1";
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    bool ok=mbedtls_md_hmac(md,secret,sizeof(*otp),label,sizeof(label),key)==0 &&
            mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,key,256)==0;
    if (ok && encrypt) {
        ok=mbedtls_md_hmac(md,secret,sizeof(*otp),nonce_label,sizeof(nonce_label),nonce_key)==0 &&
           mbedtls_md_hmac(md,nonce_key,sizeof(nonce_key),in,size,digest)==0;
        if (ok) {
            memcpy(header,digest,12);
            ok=mbedtls_gcm_crypt_and_tag(&gcm,MBEDTLS_GCM_ENCRYPT,size,header,12,label,sizeof(label),
                                         in,out,16,header+12)==0;
        }
    } else if (ok) {
        ok=mbedtls_gcm_auth_decrypt(&gcm,size,header,12,label,sizeof(label),header+12,16,in,out)==0;
    }
    mbedtls_gcm_free(&gcm);
    mbedtls_platform_zeroize(key,sizeof(key));
    mbedtls_platform_zeroize(nonce_key,sizeof(nonce_key));
    mbedtls_platform_zeroize(digest,sizeof(digest));
    return ok;
}

static bool online_entry(const char *name)
{
    return !strcmp(name,"otp.bin") || !strcmp(name,"seeprom.bin") ||
           !strncmp(name,CERT_ROOT "/",sizeof(CERT_ROOT));
}

static bool unpack_online(OnlineCache *cache, Writer *w, const WiiUConsoleOTP *otp, bool *certs)
{
    size_t offset=0;
    unsigned count=0;
    while (offset<cache->size) {
        if (cache->size-offset<5) return false;
        uint32_t size;
        memcpy(&size,cache->data+offset,4);
        offset+=4;
        const char *name=(const char *)cache->data+offset;
        size_t length=strnlen(name,cache->size-offset);
        if (length>=cache->size-offset || !length || length>=MAX_PATH ||
            !online_entry(name) || strstr(name,"..") || strchr(name,'\\')) return false;
        offset+=length+1;
        if (size>cache->size-offset) return false;
        const unsigned char *data=cache->data+offset;
        if (count==0 && (strcmp(name,"otp.bin") || size!=sizeof(*otp) || memcmp(data,otp,size))) return false;
        if (count==1 && (strcmp(name,"seeprom.bin") || size!=SEEPROM_BYTES)) return false;
        if (count>=2 && strncmp(name,CERT_ROOT "/",sizeof(CERT_ROOT))) return false;
        if (w && !add_memory_file(w,name,data,size)) return false;
        offset+=size;
        ++count;
    }
    *certs=count>2;
    return count>=2;
}

static bool load_online(const char *mount, const WiiUConsoleOTP *otp, OnlineCache *cache)
{
    char path[420];
    struct stat st;
    if (!online_path(mount,path) || stat(path,&st)!=0 || st.st_size<=ONLINE_HEADER ||
        st.st_size>ONLINE_MAX+ONLINE_HEADER) return false;
    FILE *file=fopen(path,"rb");
    if (!file) return false;
    size_t length=(size_t)st.st_size;
    unsigned char *blob=malloc(length);
    bool ok=blob && fread(blob,1,length,file)==length && fgetc(file)==EOF && !ferror(file);
    fclose(file);
    if (ok) {
        cache->size=length-ONLINE_HEADER;
        cache->data=malloc(cache->size);
        bool certs=false;
        ok=cache->data && online_crypt(otp,blob,blob+ONLINE_HEADER,cache->data,cache->size,false) &&
           unpack_online(cache,NULL,otp,&certs);
    }
    free(blob);
    if (!ok) release_online(cache);
    return ok;
}

static void store_online(const char *mount, Writer *w)
{
    char path[420], part[432];
    if (!online_path(mount,path) || w->error || w->count<2 ||
        w->entries[0].size!=sizeof(WiiUConsoleOTP) || w->entries[1].size!=SEEPROM_BYTES) return;
    OnlineCache cache={0};
    for (size_t i=0;i<w->count;++i) {
        Entry *e=&w->entries[i];
        if (e->directory || !online_entry(e->name)) continue;
        size_t block=5+strlen(e->name)+e->size;
        if (block>ONLINE_MAX-cache.size) return;
        cache.size+=block;
    }
    long end=ftell(w->zip);
    if (end<0 || !cache.size) return;
    cache.data=malloc(cache.size);
    if (!cache.data) return;
    size_t offset=0;
    bool ok=true;
    WiiUConsoleOTP otp;
    for (size_t i=0;ok && i<w->count;++i) {
        Entry *e=&w->entries[i];
        if (e->directory || !online_entry(e->name)) continue;
        size_t length=strlen(e->name);
        memcpy(cache.data+offset,&e->size,4);
        memcpy(cache.data+offset+4,e->name,length+1);
        offset+=5+length;
        ok=fseek(w->zip,e->start+30+length,SEEK_SET)==0 &&
           fread(cache.data+offset,1,e->size,w->zip)==e->size &&
           crc32(0,cache.data+offset,e->size)==e->crc;
        if (!i && ok) memcpy(&otp,cache.data+offset,sizeof(otp));
        offset+=e->size;
    }
    clearerr(w->zip);
    if (fseek(w->zip,end,SEEK_SET)!=0) {
        w->error="No se pudo continuar el respaldo.";
        ok=false;
    }
    unsigned char *blob=ok ? malloc(cache.size+ONLINE_HEADER) : NULL;
    if (blob && online_crypt(&otp,blob,cache.data,blob+ONLINE_HEADER,cache.size,true)) {
        snprintf(part,sizeof(part),"%s.part",path);
        FILE *file=fopen(part,"wb");
        if (file) {
            size_t total=cache.size+ONLINE_HEADER;
            bool saved=fwrite(blob,1,total,file)==total;
            if (fclose(file)!=0 || !saved || rename(part,path)!=0) remove(part);
        }
    }
    mbedtls_platform_zeroize(&otp,sizeof(otp));
    free(blob);
    release_online(&cache);
}

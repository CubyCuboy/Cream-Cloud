/* Read the bounded central directory of a previously received account ZIP.
 * No account.dat or online credential bytes are read. A match is advisory only. */
static uint16_t slot_u16(const unsigned char *p){return p[0]|(uint16_t)p[1]<<8;}
static uint32_t slot_u32(const unsigned char *p){return slot_u16(p)|(uint32_t)slot_u16(p+2)<<16;}
static bool slot_read(FILE *f,long offset,void *p,size_t n){return offset>=0&&!fseek(f,offset,SEEK_SET)&&fread(p,1,n,f)==n;}
static bool slot_account_zip(const char *path,CcSlotScope *s){
    FILE *f=fopen(path,"rb");if(!f)return false;
    long end=fseek(f,0,SEEK_END)?-1:ftell(f);
    if(end<22||end>128L*1024*1024){fclose(f);return false;}
    size_t ts=end<65557?(size_t)end:65557;unsigned char *tail=malloc(ts);
    if(!tail){fclose(f);return false;}
    uint32_t pos=0,stop=0;unsigned entries=0;
    if(slot_read(f,end-(long)ts,tail,ts))for(long i=(long)ts-22;i>=0;i--){
        if(slot_u32(tail+i)!=0x06054b50||i+22+slot_u16(tail+i+20)!=(long)ts)continue;
        if(slot_u16(tail+i+4)||slot_u16(tail+i+6)||slot_u16(tail+i+8)!=slot_u16(tail+i+10))break;
        entries=slot_u16(tail+i+10);pos=slot_u32(tail+i+16);uint32_t size=slot_u32(tail+i+12);
        stop=(uint32_t)(end-(long)ts+i);if((uint64_t)pos+size!=stop)entries=0;break;
    }
    free(tail);
    CcSlotScope found={.kind=CC_SLOT_ACCOUNT};bool ok=entries>0&&entries<=8192,manifest=false,otp=false,seeprom=false;
    uint32_t start=pos;
    for(unsigned i=0;ok&&i<entries;++i){
        unsigned char h[46],local[30];char name[480],lname[480];
        if(pos>stop||stop-pos<46||!slot_read(f,pos,h,46)||slot_u32(h)!=0x02014b50){ok=false;break;}
        uint16_t n=slot_u16(h+28),flags=slot_u16(h+8),method=slot_u16(h+10);
        uint32_t len=slot_u32(h+24),packed=slot_u32(h+20),offset=slot_u32(h+42);
        uint64_t next=(uint64_t)pos+46+n+slot_u16(h+30)+slot_u16(h+32);
        if(!n||n>=sizeof(name)||next>stop||offset>=start||flags&~0x080eu||(method!=0&&method!=8)||
           slot_u16(h+34)||!slot_read(f,pos+46,name,n)||memchr(name,0,n)||
           !slot_read(f,offset,local,30)||slot_u32(local)!=0x04034b50||slot_u16(local+6)!=flags||
           slot_u16(local+8)!=method||slot_u16(local+26)!=n||!slot_read(f,offset+30,lname,n)||memcmp(name,lname,n)||
           (uint64_t)offset+30+n+slot_u16(local+28)+packed>start){ok=false;break;}
        name[n]=0;pos=(uint32_t)next;
        if(name[0]=='/'||strstr(name,"../")||strpbrk(name,"\\:\r\n")){ok=false;break;}
        if(!strcmp(name,"creamcloud-account.json")){manifest=true;continue;}
        const char *base=strrchr(name,'/');base=base?base+1:name;
        if(!strcmp(base,"otp.bin"))otp=true;
        if(!strcmp(base,"seeprom.bin"))seeprom=true;
        const char *prefix="mlc01/usr/save/system/act/";const char *a=strstr(name,prefix);
        if(a){a+=strlen(prefix);
            if(strlen(a)==8+1+11&&!strcmp(a+8,"/account.dat")&&strspn(a,"0123456789abcdefABCDEF")==8&&len>0){
                char id[9];memcpy(id,a,8);id[8]=0;
                if(!cc_slot_add(&found,(uint32_t)strtoul(id,NULL,16)))ok=false;
            }
        }
    }
    fclose(f);found.online=otp&&seeprom;
    if(!ok||pos!=stop||!manifest||!found.count||otp!=seeprom)return false;
    *s=found;return true;
}
static bool slot_zip_scope(const char *path,CcSlotScope *s){
    BackupInfo info;
    if(backup_read(path,&info,NULL,NULL)){
        if(info.game_count!=1||info.multiple_games||!info.title_id||!info.count)return false;
        *s=(CcSlotScope){.kind=CC_SLOT_GAME,.title=info.title_id};
        for(size_t i=0;i<info.count;i++)if(!cc_slot_add(s,info.profiles[i].id))return false;
        return true;
    }
    return slot_account_zip(path,s);
}
static bool slot_basename(const char *name){
    size_t n=strlen(name);
    return n>4&&n<300&&name[0]!='.'&&!strpbrk(name,"/\\:\r\n")&&!strcasecmp(name+n-4,".zip");
}
static bool slot_read_origin(const char *path,const char *expected,bool media){
    char line[256]={0};FILE *f=fopen(path,"r");if(!f)return false;bool ok=true;
    if(media){ok=fgets(line,sizeof line,f)!=NULL;line[strcspn(line,"\r\n")]=0;ok=ok&&!strcmp(line,"LAN");}
    ok=ok&&fgets(line,sizeof line,f)!=NULL;
    if(ok){line[strcspn(line,"\r\n")]=0;ok=!strcmp(line,expected);}
    fclose(f);return ok;
}
static int slot_match_path(const char *path,const char *scope){
    struct stat st;if(stat(path,&st)||!S_ISREG(st.st_mode)||st.st_size<=0)return -1;
    CcSlotScope s;char hash[65];if(!slot_zip_scope(path,&s)||!lan_slot_scope_hash(&s,hash))return -1;return !strcmp(scope,hash);
}
typedef struct {char mount[128],scope[65],address[16],peer[80],type[24];CcSlotLookup result;} SlotHostJob;
static SlotHostJob slot_host_job;
static pthread_t slot_host_thread;
static bool slot_host_joinable;
static atomic_bool slot_host_done,slot_host_cancel;
static OSTime slot_host_completed;
static void *slot_host_scan(void *unused){
    (void)unused;SlotHostJob *j=&slot_host_job;unsigned matches=0,scanned=0,visited=0;bool partial=false,limited=false;
    char root[300],folder[390],path[700],meta[700],origin[130],media_origin[120];
    snprintf(media_origin,sizeof media_origin,"%.60s · %s",j->peer,j->address);
    snprintf(origin,sizeof origin,"%.80s · Red local",media_origin);
    snprintf(root,sizeof root,"%s" CREAM_RECEIVED_DIR,j->mount);
    DIR *d=opendir(root);struct dirent *e;if(!d&&errno!=ENOENT)partial=true;
    if(d){while(!atomic_load(&slot_host_cancel)&&(e=readdir(d))){
        if(++visited>2048){partial=limited=true;break;}
        if(!cc_slot_hex64(e->d_name))continue;
        snprintf(folder,sizeof folder,"%s/%s",root,e->d_name);snprintf(meta,sizeof meta,"%s/origen.txt",folder);
        if(!slot_read_origin(meta,origin,false))continue;
        DIR *files=opendir(folder);struct dirent *f;if(!files){partial=true;continue;}
        while(!atomic_load(&slot_host_cancel)&&(f=readdir(files))){
            if(++visited>2048){partial=limited=true;break;}
            if(!slot_basename(f->d_name))continue;
            if(scanned>=CC_SLOT_SCAN_CAP){partial=limited=true;break;}
            ++scanned;snprintf(path,sizeof path,"%s/%s",folder,f->d_name);int m=slot_match_path(path,j->scope);if(m<0)partial=true;else matches+=(unsigned)m;
        }
        closedir(files);if(limited)break;
    }closedir(d);}
    snprintf(root,sizeof root,"%s" CREAM_MEDIA_DIR,j->mount);
    d=opendir(root);if(!d&&errno!=ENOENT)partial=true;
    if(d){while(!atomic_load(&slot_host_cancel)&&!limited&&(e=readdir(d))){
        if(++visited>2048){partial=limited=true;break;}
        if(!slot_basename(e->d_name)||strlen(e->d_name)<69||e->d_name[64]!='_')continue;
        char digest[65];memcpy(digest,e->d_name,64);digest[64]=0;if(!cc_slot_hex64(digest))continue;
        snprintf(meta,sizeof meta,"%s/.receipts/%s",root,e->d_name);
        if(!slot_read_origin(meta,media_origin,true))continue;
        if(scanned>=CC_SLOT_SCAN_CAP){partial=limited=true;break;}
        ++scanned;snprintf(path,sizeof path,"%s/%s",root,e->d_name);int m=slot_match_path(path,j->scope);if(m<0)partial=true;else matches+=(unsigned)m;
    }closedir(d);}
    j->result=(CcSlotLookup){atomic_load(&slot_host_cancel)?CC_SLOT_UNAVAILABLE:partial?CC_SLOT_PARTIAL:matches?CC_SLOT_MATCH:CC_SLOT_NONE,matches};
    slot_host_completed=OSGetSystemTime();atomic_store(&slot_host_done,true);return NULL;
}
static void slot_host_shutdown(void){
    if(slot_host_joinable){atomic_store(&slot_host_cancel,true);pthread_join(slot_host_thread,NULL);slot_host_joinable=false;}
    memset(&slot_host_job,0,sizeof slot_host_job);slot_host_completed=0;
}
static bool slot_lookup_allowed(const LanServer *peer){
    /* Counts only for explicitly trusted, currently verified peers, and only
       their own prior confirmed receipts. Never disclose console saves. */
    if(global_rule==2)return false;
    size_t n=permission_slot(peer->host,peer->name);
    if(n<saved_count&&saved_trust[n].rule)return saved_trust[n].rule==1;
    for(size_t i=0;i<temporary_count;i++)if(!strcmp(temporary_trust[i].address,peer->host)&&!strcmp(temporary_trust[i].sender,peer->name))return true;
    return false;
}
static void handle_slot_lookup(const char *body){
    LanServer who={0};LanPeer *peer=find_peer(client_address,false);
    if(disconnected(client_address)||!((peer&&peer->ready)||remote_verified(client_address))){http_reply(403,"Forbidden","{}");return;}
    if(peer&&peer->ready)who=peer->device;else for(size_t i=0;i<LAN_MAX_SERVERS;i++)if(verified_remote_ips[i]==client_address){who=verified_remote_identity[i];break;}
    struct in_addr addr={.s_addr=client_address};
    if(!inet_ntop(AF_INET,&addr,who.host,sizeof who.host)||!who.name[0]||!slot_lookup_allowed(&who)||!receive_mount[0]){http_reply(403,"Forbidden","{}");return;}
    cJSON *q=body?cJSON_Parse(body):NULL;const cJSON *scope=cJSON_GetObjectItemCaseSensitive(q,"scope");
    const cJSON *ver=cJSON_GetObjectItemCaseSensitive(q,"schema");
    if(!cJSON_IsNumber(ver)||ver->valuedouble!=1||!cJSON_IsString(scope)||!cc_slot_hex64(scope->valuestring)){cJSON_Delete(q);http_reply(400,"Bad Request","{}");return;}
    const char *hash=scope->valuestring;
    const bool same=!strcmp(slot_host_job.scope,hash)&&!strcmp(slot_host_job.address,who.host)&&!strcmp(slot_host_job.peer,who.name)&&!strcmp(slot_host_job.type,who.type);
    bool complete=slot_host_joinable&&atomic_load(&slot_host_done);
    if(complete){pthread_join(slot_host_thread,NULL);slot_host_joinable=false;}
    bool cached=same&&atomic_load(&slot_host_done)&&slot_host_completed&&OSGetSystemTime()-slot_host_completed<OSSecondsToTicks(15);
    if(!slot_host_joinable&&!cached){
        memset(&slot_host_job,0,sizeof slot_host_job);snprintf(slot_host_job.mount,sizeof slot_host_job.mount,"%s",receive_mount);
        snprintf(slot_host_job.scope,sizeof slot_host_job.scope,"%s",hash);snprintf(slot_host_job.address,sizeof slot_host_job.address,"%s",who.host);
        snprintf(slot_host_job.peer,sizeof slot_host_job.peer,"%s",who.name);snprintf(slot_host_job.type,sizeof slot_host_job.type,"%s",who.type);
        atomic_store(&slot_host_done,false);atomic_store(&slot_host_cancel,false);
        if(!pthread_create(&slot_host_thread,NULL,slot_host_scan,NULL))slot_host_joinable=true;
        else {cJSON_Delete(q);http_reply(503,"Unavailable","{}");return;}
    }else if(slot_host_joinable&&!same){cJSON_Delete(q);http_reply(503,"Busy","{}");return;}
    char result[220];const CcSlotLookup r=cached?slot_host_job.result:(CcSlotLookup){CC_SLOT_PENDING,0};
    snprintf(result,sizeof result,"{\"schema\":1,\"scope\":\"%s\",\"status\":\"%s\",\"matches\":%u}",hash,
        r.status==CC_SLOT_PENDING?"pending":r.status==CC_SLOT_PARTIAL?"partial":r.status==CC_SLOT_UNAVAILABLE?"unavailable":"complete",r.matches);
    cJSON_Delete(q);http_reply(200,"OK",result);
}

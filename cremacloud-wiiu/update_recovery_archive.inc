/* Permanent previous bundles are raw verified WUHB bytes, kept outside Aroma's
 * app tree. Only the former deterministic archive names and the exact boot
 * journal emergency sibling are candidates. No recursive scan or user data. */
static bool recovery_directory(char out[352])
{
    char parent[352];struct stat st;
    const int p=snprintf(parent,sizeof(parent),"%s" CREAM_SD_DIR,mount_path);
    const int d=snprintf(out,352,"%s/" CC_UPDATE_ARCHIVE_DIR,mount_path);
    if(!mount_path[0]||p<=0||p>=(int)sizeof(parent)||d<=0||d>=352)return false;
    if(mkdir(parent,0777)!=0&&errno!=EEXIST)return false;
    if(probe_path(parent,&st)!=0||!S_ISDIR(st.st_mode))return false;
    if(mkdir(out,0777)!=0&&errno!=EEXIST)return false;
    return probe_path(out,&st)==0&&S_ISDIR(st.st_mode);
}
static bool recovery_field(FILE *f,char *out,size_t capacity)
{
    if(!cc_policy_field(f,out,capacity))return false;
    size_t len=strlen(out);if(len&&out[len-1]=='\r')out[len-1]=0;
    return true;
}
static bool recovery_receipt(const char *path,UpdateOffer *identity)
{
    char magic[20],version[34],size[32],digest[75]="sha256:",end[8];
    if(!apply_file(path))return false;
    FILE *f=fopen(path,"rb");if(!f)return false;
    bool ok=recovery_field(f,magic,sizeof(magic))&&!strcmp(magic,"CCRECOVERY1")&&
        recovery_field(f,version,sizeof(version))&&recovery_field(f,size,sizeof(size))&&
        recovery_field(f,digest+7,sizeof(digest)-7)&&recovery_field(f,end,sizeof(end))&&
        !strcmp(end,"END")&&fgetc(f)==EOF;
    fclose(f);Version parsed;UpdateOffer found={0};
    if(!ok||!parse_version(version,&parsed)||!parse_digest(digest,found.sha)||!*size)return false;
    uint64_t n=0;
    for(const char *p=size;*p;p++){
        if(*p<'0'||*p>'9'||n>(UPDATE_MAX_ASSET-(unsigned)(*p-'0'))/10u)return false;
        n=n*10u+(unsigned)(*p-'0');
    }
    if(n<UPDATE_MIN_ASSET||n>UPDATE_MAX_ASSET)return false;
    found.bytes=n;snprintf(found.version,sizeof(found.version),"%s",version);
    *identity=found;return true;
}
static bool recovery_write_receipt(const char *path,const UpdateOffer *identity)
{
    int fd=exclusive_file(path);if(fd<0)return false;
    FILE *record=fdopen(fd,"wb");if(!record){close(fd);return false;}
    bool ok=fprintf(record,"CCRECOVERY1\n%s\n%llu\n",identity->version,(unsigned long long)identity->bytes)>0;
    for(unsigned i=0;i<32&&ok;i++)ok=fprintf(record,"%02x",identity->sha[i])==2;
    ok=ok&&fprintf(record,"\nEND\n")>0&&flush_file(record);
    if(fclose(record)!=0)ok=false;
    return ok;
}
/* The receipt serves only to identify updater-owned archive bytes locally.
 * Actual recovery still requires an exact official release SHA over HTTPS. */
static bool recovery_identity(const char *path,const char *receipt,const UpdateCatalog *catalog,UpdateOffer *identity)
{
    if(recovery_receipt(receipt,identity)&&apply_verify(path,identity))return true;
    if(catalog)for(unsigned i=0;i<catalog->count&&!atomic_load(&canceled);i++){
        const CatalogRelease *entry=catalog_at(catalog,i);
        if(entry&&entry->asset.bytes&&apply_verify(path,(void *)&entry->asset)){
            *identity=entry->asset;return true;
        }
    }
    return false;
}
static void migrate_archive(const char *source,const char *hidden,const UpdateCatalog *catalog)
{
    char from[768],to[768],receipt[800],dest_receipt[800],expected[128];UpdateOffer identity;
    if(atomic_load(&canceled)||!strcmp(source,hidden))return;
    const bool old=cc_update_backup_path(source)&&cc_update_archive_path(source,expected,sizeof(expected));
    const bool sibling=!strcmp(source,migration_sibling)&&cc_update_sibling_archive(migration_target,source,expected,sizeof(expected));
    if((!old&&!sibling)||strcmp(expected,hidden)||!strcmp(source,migration_target))return;
    int n=snprintf(from,sizeof(from),"%s/%s",mount_path,source),m=snprintf(to,sizeof(to),"%s/%s",mount_path,hidden);
    if(n<=0||n>=(int)sizeof(from)||m<=0||m>=(int)sizeof(to)||!strcmp(from,running_app))return;
    if(snprintf(receipt,sizeof(receipt),"%s.meta",from)>=(int)sizeof(receipt)||
       snprintf(dest_receipt,sizeof(dest_receipt),"%s.meta",to)>=(int)sizeof(dest_receipt))return;
    /* Power loss after the payload move may leave its receipt; repair only
       after re-verifying the hidden original, never guessing from the name. */
    if(apply_absent(from)){
        char dir[352];
        if(recovery_directory(dir)&&apply_file(to)&&apply_absent(dest_receipt)&&recovery_receipt(receipt,&identity)&&apply_verify(to,&identity))
            rename(receipt,dest_receipt);
        return;
    }
    if(!recovery_identity(from,receipt,catalog,&identity)||atomic_load(&canceled))return;
    char dir[352];if(!recovery_directory(dir))return;
    /* A collision is never overwritten. A verified byte-identical duplicate
       can safely be retired; unrelated files are left untouched. */
    if(!apply_absent(to)){
        if(apply_file(to)&&apply_verify(to,&identity)&&!atomic_load(&canceled)){
            if(apply_absent(dest_receipt))recovery_write_receipt(dest_receipt,&identity);
            UpdateOffer existing;
            if(recovery_receipt(dest_receipt,&existing)&&existing.bytes==identity.bytes&&
               !strcmp(existing.version,identity.version)&&!memcmp(existing.sha,identity.sha,sizeof(identity.sha))&&
               !atomic_load(&canceled)&&apply_verify(from,&identity))unlink(from);
        }
        return;
    }
    if(!apply_absent(dest_receipt))return;
    const CcUpdateFs fs={apply_file,apply_absent,apply_verify,rename};
    if(!cc_update_hide_backup(&fs,from,to,&identity))return;
    UpdateOffer recorded;
    if(recovery_receipt(receipt,&recorded)&&recorded.bytes==identity.bytes&&
       !strcmp(recorded.version,identity.version)&&!memcmp(recorded.sha,identity.sha,sizeof(identity.sha))){
        if(apply_absent(dest_receipt))rename(receipt,dest_receipt);
    }else if(apply_absent(dest_receipt))recovery_write_receipt(dest_receipt,&identity);
}
static void migrate_recovery(const UpdateCatalog *catalog)
{
    if(!mount_path[0]||atomic_load(&canceled))return;
    char folder[512];struct stat st;
    int n=snprintf(folder,sizeof(folder),"%s/" CC_UPDATE_LEGACY_DIR,mount_path);
    if(n>0&&n<(int)sizeof(folder)&&probe_path(folder,&st)==0&&S_ISDIR(st.st_mode)){
        DIR *dir=opendir(folder);
        if(dir){
            struct dirent *entry;
            while(!atomic_load(&canceled)&&(entry=readdir(dir))!=NULL){
                char name[64],source[128],hidden[128];
                size_t len=strlen(entry->d_name);
                if(len>=sizeof(name))continue;
                memcpy(name,entry->d_name,len+1);
                if(len>5&&!strcmp(name+len-5,".meta"))name[len-5]=0;
                snprintf(source,sizeof(source),CC_UPDATE_LEGACY_DIR "/%s",name);
                if(!cc_update_archive_path(source,hidden,sizeof(hidden)))continue;
                migrate_archive(source,hidden,catalog);
            }
            closedir(dir);
        }
    }
    char hidden[128];
    if(migration_sibling[0]&&cc_update_sibling_archive(migration_target,migration_sibling,hidden,sizeof(hidden)))
        migrate_archive(migration_sibling,hidden,catalog);
}

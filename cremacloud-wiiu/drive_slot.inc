/* Read-only discovery and explicitly versioned publication for console backups.
 * Included in drive.c after the existing SHA-256 and Drive HTTP helpers. */
static const char *slot_kind(void){return console_upload.account?"account":"save";}
static bool slot_origin(unsigned char out[32])
{
    char path[400],tmp[410];
    if(!mount_path[0])return false;
    int n=snprintf(path,sizeof(path),"%s" CREAM_CONFIG_DIR "/cloud-slot-origin-v1.bin",mount_path);
    if(n<=0||(size_t)n>=sizeof(path))return false;
    FILE *f=fopen(path,"rb");
    if(f){bool good=fread(out,1,32,f)==32&&fgetc(f)==EOF&&!ferror(f);fclose(f);return good;}
    if(errno!=ENOENT)return false;
    /* Non-secret installation namespace, not authentication or cryptographic
       randomness. Bind scope across this installation, never raw console IDs. */
    uint64_t seed[]={ (uint64_t)OSGetTime(),(uint64_t)OSGetSystemTime(),(uint64_t)OSGetTick() };
    if(mbedtls_sha256_ret((const unsigned char*)seed,sizeof(seed),out,0)!=0)return false;
    snprintf(tmp,sizeof(tmp),"%s.tmp",path);f=fopen(tmp,"wb");if(!f)return false;
    bool good=fwrite(out,1,32,f)==32;if(fclose(f))good=false;
    if(!good||rename(tmp,path)){remove(tmp);return false;}return true;
}
static int slot_u32_cmp(const void *a,const void *b){uint32_t x=*(const uint32_t*)a,y=*(const uint32_t*)b;return x<y?-1:x>y;}
static int slot_game_cmp(const void *a,const void *b){const SaveExport *x=a,*y=b;
    return x->title_id<y->title_id?-1:x->title_id>y->title_id?1:(int)x->usb-(int)y->usb;}
static void slot_encode_u64(unsigned char *p,uint64_t n){for(unsigned i=0;i<8;i++)p[i]=(unsigned char)(n>>(56-i*8));}
static bool slot_build_scope(char out[65])
{
    out[0]=0;const ConsoleUpload *u=&console_upload;size_t games=u->game_count?u->game_count:u->account?0:1;
    /* An implicit all-profiles multi-game archive can contain orphaned save
       accounts. Don't claim exact compatibility for this legacy shape. */
    if(!u->count||u->count>ARCHIVE_PROFILES||games>1024||(!u->account&&u->game_count&&u->count!=1)||
       (u->account&&u->game_count&&u->all_accounts))return false;
    unsigned net=0;if(u->account){if(!account_online_valid(u->account_online))return false;
        if(!strcmp(u->network,"pretendo"))net=1;else if(!strcmp(u->network,"protarium"))net=2;
        else if(!strcmp(u->network,"both"))net=3;else return false;}
    unsigned char origin[32];if(!slot_origin(origin))return false;
    size_t bytes=32+8+u->count*8+games*9;unsigned char *body=malloc(bytes);SaveExport *sorted=games?malloc(games*sizeof(*sorted)):NULL;
    if(!body||(games&&!sorted)){free(body);free(sorted);return false;}
    memcpy(body,origin,32);body[32]=1;body[33]=u->account?1:0;body[34]=(unsigned char)(u->account?u->account_online:0);
    body[35]=(unsigned char)net;body[36]=(unsigned char)u->all_accounts;body[37]=(unsigned char)u->count;
    body[38]=(unsigned char)(games>>8);body[39]=(unsigned char)games;
    uint32_t profiles[ARCHIVE_PROFILES];for(size_t i=0;i<u->count;i++)profiles[i]=u->profiles[i].id;
    qsort(profiles,u->count,sizeof(*profiles),slot_u32_cmp);bool good=true;
    for(size_t i=0;i<u->count;i++){if(i&&profiles[i]==profiles[i-1])good=false;slot_encode_u64(body+40+i*8,profiles[i]);}
    if(games){if(u->game_count)memcpy(sorted,u->games,games*sizeof(*sorted));else sorted[0]=u->game;
        qsort(sorted,games,sizeof(*sorted),slot_game_cmp);unsigned char *p=body+40+u->count*8;
        for(size_t i=0;i<games;i++,p+=9){if(!sorted[i].title_id||(i&&slot_game_cmp(&sorted[i-1],&sorted[i])==0))good=false;
            slot_encode_u64(p,sorted[i].title_id);p[8]=sorted[i].usb?1:0;}}
    if(good)good=cloud_mii_hash(body,bytes,out);free(sorted);free(body);return good;
}
static bool slot_library(char out[160])
{
    out[0]=0;if(!lookup_cloud_root())return false;if(!*folder_id)return true;
    cJSON *doc=children(folder_id,true);if(!doc)return false;
    const char *want=console_upload.account?"Cuentas":"Saves";const cJSON *entry=NULL;unsigned found=0;
    cJSON_ArrayForEach(entry,cJSON_GetObjectItemCaseSensitive(doc,"files"))if(!strcmp(string(entry,"name"),want)){
        const char *id=string(entry,"id");if(cc_slot_id(id,159)){snprintf(out,160,"%s",id);++found;}}
    cJSON_Delete(doc);return found<=1;
}
static bool slot_parent_valid(const char *id)
{
    if(!cc_slot_id(id,159)||!*slot_library_id||(!console_upload.account&&!strcmp(id,slot_library_id))||
       (console_upload.account&&strcmp(id,slot_library_id)))return false;
    char url[400];snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?fields=id,parents,mimeType,trashed,isAppAuthorized,capabilities(canAddChildren)",id);
    if(!request_json(url,NULL))return false;cJSON *doc=cJSON_Parse(response.body);
    const cJSON *parents=cJSON_GetObjectItemCaseSensitive(doc,"parents"),*parent=cJSON_GetArrayItem(parents,0);
    bool good=!strcmp(string(doc,"id"),id)&&!strcmp(string(doc,"mimeType"),"application/vnd.google-apps.folder")&&
        cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(doc,"trashed"))&&cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(doc,"isAppAuthorized"))&&
        cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(doc,"capabilities"),"canAddChildren"))&&
        cJSON_IsArray(parents)&&cJSON_GetArraySize(parents)==1&&cJSON_IsString(parent)&&
        !strcmp(parent->valuestring,console_upload.account?folder_id:slot_library_id);
    cJSON_Delete(doc);return good;
}
#define SLOT_FIELDS "id,name,mimeType,trashed,parents,version,isAppAuthorized,appProperties,description"
static bool slot_revalidate(void)
{
    if(!slot_replacing||!cc_slot_scope_key(slot_scope))return !slot_replacing;
    char url[620];snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?fields=" SLOT_FIELDS,slot_target.id);
    if(!request_json(url,NULL))return false;cJSON *doc=cJSON_Parse(response.body);CloudSlotTarget got;
    bool good=cc_slot_target(doc,slot_scope,slot_kind(),&got)&&cc_slot_same(&got,&slot_target);cJSON_Delete(doc);
    return good&&slot_parent_valid(slot_target.parent);
}
static void slot_discover(void)
{
    slot_result_count=0;slot_result_more=false;slot_scope[0]=slot_library_id[0]=0;
    if(!slot_build_scope(slot_scope)){result=CURLE_OK;http=200;return;}
    if(!slot_library(slot_library_id)){if(ok())result=CURLE_WEIRD_SERVER_REPLY;return;}
    if(!*slot_library_id){result=CURLE_OK;http=200;return;}
    char token[1200]="",last[1200]="";
    for(unsigned page=0;page<12&&drive_running();page++){
        char url[2100];char *escaped=NULL;CURL *c=NULL;
        if(*token){c=curl_easy_init();if(c)escaped=curl_easy_escape(c,token,0);if(!escaped){if(c)curl_easy_cleanup(c);result=CURLE_OUT_OF_MEMORY;return;}}
        int n=snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files?q=trashed%%3Dfalse%%20and%%20appProperties%%20has%%20%%7Bkey%%3D%%27ccSlotScope%%27%%20and%%20value%%3D%%27%s%%27%%7D&fields=nextPageToken,incompleteSearch,files(" SLOT_FIELDS ")&pageSize=30%s%s",slot_scope,escaped?"&pageToken=":"",escaped?escaped:"");
        curl_free(escaped);if(c)curl_easy_cleanup(c);
        if(n<0||(size_t)n>=sizeof(url)||!request_json(url,NULL))return;
        cJSON *doc=cJSON_Parse(response.body);const cJSON *files=cJSON_GetObjectItemCaseSensitive(doc,"files"),*entry=NULL;
        if(!cJSON_IsArray(files)){cJSON_Delete(doc);result=CURLE_WEIRD_SERVER_REPLY;return;}
        char next[1200];const char *page_token=string(doc,"nextPageToken");
        if(strlen(page_token)>=sizeof(next)){cJSON_Delete(doc);result=CURLE_WEIRD_SERVER_REPLY;return;}
        snprintf(next,sizeof(next),"%s",page_token);if(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(doc,"incompleteSearch")))slot_result_more=true;
        cJSON_ArrayForEach(entry,files){CloudSlotTarget candidate;
            if(!cc_slot_target(entry,slot_scope,slot_kind(),&candidate))continue;
            bool duplicate=false;for(size_t j=0;j<slot_result_count;j++)duplicate|=!strcmp(slot_result[j].id,candidate.id);
            if(duplicate)continue;if(slot_result_count==CC_SLOT_LIMIT){slot_result_more=true;break;}
            /* Verify ancestry and capability only on exact compatible candidates. */
            if(slot_parent_valid(candidate.parent))slot_result[slot_result_count++]=candidate;else slot_result_more=true;
        }
        cJSON_Delete(doc);if(!drive_running()){result=CURLE_ABORTED_BY_CALLBACK;return;}
        if(slot_result_count==CC_SLOT_LIMIT){slot_result_more=true;break;}if(!*next)break;
        if(!strcmp(next,token)||!strcmp(next,last)){slot_result_more=true;break;}
        strcpy(last,token);strcpy(token,next);if(page==11)slot_result_more=true;
    }
    result=CURLE_OK;http=200;
}
static bool slot_revision_label(const char *parent,char label[160])
{
    if(!slot_replacing||strcmp(parent,slot_target.parent)||!slot_revalidate()){
        result=CURLE_BAD_FUNCTION_ARGUMENT;snprintf(prepare_error,sizeof(prepare_error),"%s",cc_text(CC_TX_SLOT_STALE));return false;}
    snprintf(label,160,"%.40s - v%llx",slot_target.label,(unsigned long long)OSGetTime());
    cJSON *doc=children(parent,false);if(!doc)return false;bool duplicate=taken(doc,label,"");cJSON_Delete(doc);
    if(duplicate){result=CURLE_REMOTE_FILE_EXISTS;return false;}return true;
}
static bool slot_publish_properties(cJSON *props,const char *id,const char *name)
{
    if(!slot_active||!*slot_scope)return true;
    const char *group=slot_replacing?slot_target.group:id,*label=slot_replacing?slot_target.label:name;
    if(!cc_slot_id(group,CC_SLOT_ID_MAX)||!cc_slot_label_valid(label))return false;
    return cJSON_AddStringToObject(props,"ccSlotScope",slot_scope)&&cJSON_AddStringToObject(props,"ccSlotGroup",group)&&
        cJSON_AddStringToObject(props,"ccSlotName",label)&&(!slot_replacing||cJSON_AddStringToObject(props,"ccSlotPrev",slot_target.id));
}
static bool slot_confirm_publication(const char *id,const char *name)
{
    if(!slot_active)return true;
    char url[620];snprintf(url,sizeof(url),"https://www.googleapis.com/drive/v3/files/%s?fields=" SLOT_FIELDS,id);
    if(!request_json(url,NULL))return false;cJSON *doc=cJSON_Parse(response.body);
    const cJSON *parents=cJSON_GetObjectItemCaseSensitive(doc,"parents"),*parent=cJSON_GetArrayItem(parents,0);
    bool good=!strcmp(string(doc,"id"),id)&&!strcmp(string(doc,"name"),name)&&cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(doc,"trashed"))&&
        cJSON_IsArray(parents)&&cJSON_GetArraySize(parents)==1&&cJSON_IsString(parent)&&!strcmp(parent->valuestring,slot_publish_parent);
    if(good&&*slot_scope){CloudSlotTarget got;good=cc_slot_target(doc,slot_scope,slot_kind(),&got)&&
        !strcmp(got.group,slot_replacing?slot_target.group:id)&&(!slot_replacing||
        (!strcmp(got.parent,slot_target.parent)&&!strcmp(string(cJSON_GetObjectItemCaseSensitive(doc,"appProperties"),"ccSlotPrev"),slot_target.id)));}
    cJSON_Delete(doc);if(!good)result=CURLE_WEIRD_SERVER_REPLY;return good;
}

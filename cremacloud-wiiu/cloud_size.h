#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "third_party/cJSON.h"

/* Metadata-only recursive measurement: each distinct file ID at most once,
   bounded requests/entries/depth/token state, no content or shortcut target
   fetches. The aggregate is exact only when all reachable pages and all
   nonfolder item's authoritative Drive 'size' metadata are available. */
enum {CC_SIZE_UNKNOWN,CC_SIZE_KNOWN,CC_SIZE_PARTIAL,CC_SIZE_PENDING};
enum {CC_SIZE_MAX_ITEMS=2048,CC_SIZE_HASH_CAP=4096,CC_SIZE_MAX_PAGES=48,
      CC_SIZE_TOKEN_CAP=2048,CC_SIZE_ID_CAP=160,CC_SIZE_MAX_DEPTH=16};
typedef struct {uint64_t bytes;unsigned pages,items;unsigned state;bool cancelled;} CloudSizeResult;
typedef enum {CC_SIZE_FETCH_OK,CC_SIZE_FETCH_FAILED,CC_SIZE_FETCH_CANCELLED} CloudSizeFetch;
typedef CloudSizeFetch (*CloudSizePage)(void *ctx,const char *parent,const char *token,cJSON **doc);
typedef bool (*CloudSizeStop)(void *ctx);

static inline bool cloud_size_parse(const char *text,uint64_t *bytes){
    uint64_t total=0;if(!text||!*text)return false;
    for(;*text;text++){if(*text<'0'||*text>'9')return false;unsigned d=(unsigned)(*text-'0');
        if(total>(UINT64_MAX-d)/10)return false;total=total*10+d;}
    *bytes=total;return true;
}
static inline bool cloud_size_item_bytes(const cJSON *item,uint64_t *bytes){
    const cJSON *field=cJSON_GetObjectItemCaseSensitive(item,"size");
    return cJSON_IsString(field)&&cloud_size_parse(field->valuestring,bytes);
}
static inline bool cloud_size_safe_id(const char *id){
    if(!id||!*id||strlen(id)>=CC_SIZE_ID_CAP)return false;
    return strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(id);
}
typedef struct {
    char id[CC_SIZE_ID_CAP];
    unsigned depth;
} CloudSizeNode;
typedef struct {
    uint16_t hash[CC_SIZE_HASH_CAP];
    CloudSizeNode nodes[CC_SIZE_MAX_ITEMS];
    uint16_t folders[CC_SIZE_MAX_ITEMS];
    char page_tokens[CC_SIZE_MAX_PAGES][CC_SIZE_TOKEN_CAP];
    unsigned used,write,read;
} CloudSizeWalk;
static inline int cloud_size_add_id(CloudSizeWalk *w,const char *id,unsigned depth){
    uint32_t hash=2166136261u;
    for(const unsigned char *p=(const unsigned char*)id;*p;p++)hash=(hash^*p)*16777619u;
    for(unsigned i=0;i<CC_SIZE_HASH_CAP;i++){
        unsigned slot=(hash+i)&(CC_SIZE_HASH_CAP-1),index=w->hash[slot];
        if(index){if(!strcmp(w->nodes[index-1].id,id))return -1;continue;}
        if(w->used>=CC_SIZE_MAX_ITEMS)return -2;
        unsigned used=w->used++;strcpy(w->nodes[used].id,id);w->nodes[used].depth=depth;w->hash[slot]=(uint16_t)(used+1);
        return (int)used;
    }
    return -2;
}
static inline CloudSizeResult cloud_size_walk(const char *root,CloudSizePage page,CloudSizeStop stop,void *ctx){
    CloudSizeResult result={0};
    if(!cloud_size_safe_id(root)||!page)return result;
    CloudSizeWalk *w=calloc(1,sizeof(*w));if(!w)return result;
    const int first=cloud_size_add_id(w,root,0);if(first<0){free(w);return result;}
    w->folders[w->write++]=(uint16_t)first;
    bool complete=true,seen_page=false,halt=false;
    while(w->read<w->write&&!halt){
        const CloudSizeNode *parent=&w->nodes[w->folders[w->read++]];
        char token[CC_SIZE_TOKEN_CAP]="";unsigned tokens=0;
        do{
            if(stop&&stop(ctx)){result.cancelled=true;complete=false;halt=true;break;}
            if(result.pages>=CC_SIZE_MAX_PAGES){complete=false;halt=true;break;}
            if(*token){
                bool repeated=false;
                for(unsigned i=0;i<tokens;i++)if(!strcmp(w->page_tokens[i],token)){repeated=true;break;}
                if(repeated||tokens>=CC_SIZE_MAX_PAGES){complete=false;halt=true;break;}
                strcpy(w->page_tokens[tokens++],token);
            }
            cJSON *doc=NULL;
            CloudSizeFetch fetched=page(ctx,parent->id,token,&doc);++result.pages;
            if(fetched!=CC_SIZE_FETCH_OK){
                cJSON_Delete(doc);complete=false;halt=true;
                if(fetched==CC_SIZE_FETCH_CANCELLED)result.cancelled=true;
                break;
            }
            const cJSON *entries=cJSON_GetObjectItemCaseSensitive(doc,"files");
            if(!cJSON_IsArray(entries)){cJSON_Delete(doc);complete=false;halt=true;break;}
            seen_page=true;
            if(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(doc,"incompleteSearch")))complete=false;
            const cJSON *entry;
            cJSON_ArrayForEach(entry,entries){
                const cJSON *id=cJSON_GetObjectItemCaseSensitive(entry,"id");
                const cJSON *mime=cJSON_GetObjectItemCaseSensitive(entry,"mimeType");
                if(!cJSON_IsString(id)||!cloud_size_safe_id(id->valuestring)||!cJSON_IsString(mime)||
                   !mime->valuestring||!*mime->valuestring){complete=false;continue;}
                /* A provider shouldn't return trashed rows for the filter. */
                if(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(entry,"trashed")))continue;
                int at=cloud_size_add_id(w,id->valuestring,parent->depth+1);
                if(at==-1)continue; /* exact ID dedup; repeated directories never recurse */
                if(at<0){complete=false;halt=true;break;}
                ++result.items;
                if(!strcmp(mime->valuestring,"application/vnd.google-apps.folder")){
                    if(parent->depth>=CC_SIZE_MAX_DEPTH){complete=false;continue;}
                    w->folders[w->write++]=(uint16_t)at;
                }else{
                    uint64_t bytes;
                    if(!cloud_size_item_bytes(entry,&bytes)||bytes>UINT64_MAX-result.bytes)complete=false;
                    else result.bytes+=bytes;
                }
            }
            const cJSON *next=cJSON_GetObjectItemCaseSensitive(doc,"nextPageToken");
            token[0]=0;
            if(next){
                if(!cJSON_IsString(next)||!next->valuestring||strlen(next->valuestring)>=sizeof(token)){
                    complete=false;halt=true;
                }else strcpy(token,next->valuestring);
            }
            cJSON_Delete(doc);
        }while(*token&&!halt);
    }
    if(!seen_page||result.cancelled)result.state=CC_SIZE_UNKNOWN;
    else if(complete)result.state=CC_SIZE_KNOWN;
    else result.state=result.bytes?CC_SIZE_PARTIAL:CC_SIZE_UNKNOWN;
    free(w);return result;
}

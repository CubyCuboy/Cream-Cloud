"""Exercise actual refresh/request/receipt routines with an in-process fake curl.

No network, credentials, Drive identifiers or real user files are used.
"""
from pathlib import Path
import os, shutil, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
drive=(root/'drive.c').read_text('utf8')
def cut(a,b):
    i=drive.index(a)
    return drive[i:drive.index(b,i+len(a))]

prefix=r"""
#include "cloud_delete.h"
#include "cloud_zone.h"
#include "cloud_trash_policy.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#ifdef _WIN32
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif
enum {RENAME=1,TRASH,CURLE_OK=0,CURLE_FAILED_INIT=2,CURLE_WEIRD_SERVER_REPLY=8,
      CURLE_WRITE_ERROR=23,CURLE_OUT_OF_MEMORY=27,CURLE_ABORTED_BY_CALLBACK=42,
      CURLE_BAD_FUNCTION_ARGUMENT=43,CURLE_LOGIN_DENIED=67,CURLE_REMOTE_FILE_EXISTS=73};
static int action=TRASH,result=CURLE_OK;
static long http;
static char selected_id[160]="fixture-file",selected_parent[160]="fixture-parent",new_name[32]="fixture";
static char client[180]="fixture+id",secret[180]="fixture&secret",
            refresh_token[2200]="fixture token",access_token[2200]="";
static long token_expires=0;
static long OSGetSystemTime(void){return 500;}
static long OSSecondsToTicks(long n){return n;}
static bool trash_confirmed,trash_already,trash_expected_folder,trash_patching,cancel;
static CloudTrashError trash_preflight_error;
static CloudTrashDiagnostic trash_diagnostic;
#define atomic_load(x) (*(x))
#define atomic_store(x,y) (*(x)=(y))
static struct {char body[65536],location[2048];size_t size;bool truncated,date_valid;int64_t utc_date;const char *auth_reason;} response;
typedef long long curl_off_t;
typedef struct curl_slist {char data[2400];struct curl_slist *next;} curl_slist;
typedef size_t (*write_cb)(char *,size_t,size_t,void *);
typedef int (*progress_cb)(void *,curl_off_t,curl_off_t,curl_off_t,curl_off_t);
typedef struct {
    char url[1200];
    const char *post,*method;
    long postsize;
    struct curl_slist *headers;
    write_cb body,header;
    bool get,json_errors,auto_decode,ca;
} CURL;
struct curl_blob {void *data;size_t len;unsigned flags;};
static unsigned char drive_ca_begin[1],drive_ca_end[1];
enum {CURL_BLOB_NOCOPY=0,CURLOPT_URL=1,CURLOPT_CAINFO_BLOB,CURLOPT_NOSIGNAL,
    CURLOPT_WRITEFUNCTION,CURLOPT_HEADERFUNCTION,CURLOPT_CONNECTTIMEOUT,CURLOPT_LOW_SPEED_LIMIT,
    CURLOPT_LOW_SPEED_TIME,CURLOPT_NOPROGRESS,CURLOPT_XFERINFOFUNCTION,CURLOPT_ACCEPT_ENCODING,
    CURLOPT_FAILONERROR,CURLOPT_POSTFIELDS,CURLOPT_POSTFIELDSIZE,CURLOPT_HTTPGET,CURLOPT_CUSTOMREQUEST,CURLOPT_HTTPHEADER};
static bool fake_init_fails,fake_method_fails,interim;
static CURL *curl_easy_init(void){
    if(fake_init_fails)return NULL;
    CURL *c=calloc(1,sizeof(*c));assert(c);c->postsize=-1;return c;
}
static void curl_easy_cleanup(CURL *c){free(c);}
static int curl_easy_setopt(CURL *c,int option,...){
    va_list args;va_start(args,option);
    switch(option){
    case CURLOPT_URL: snprintf(c->url,sizeof(c->url),"%s",va_arg(args,const char *));break;
    case CURLOPT_CAINFO_BLOB: c->ca=va_arg(args,struct curl_blob *)!=NULL;break;
    case CURLOPT_WRITEFUNCTION:c->body=va_arg(args,write_cb);break;
    case CURLOPT_HEADERFUNCTION:c->header=va_arg(args,write_cb);break;
    case CURLOPT_XFERINFOFUNCTION:(void)va_arg(args,progress_cb);break;
    case CURLOPT_ACCEPT_ENCODING:c->auto_decode=!strcmp(va_arg(args,const char *),"");break;
    case CURLOPT_FAILONERROR:c->json_errors=va_arg(args,long)==0;break;
    case CURLOPT_POSTFIELDS:c->post=va_arg(args,const char *);break;
    case CURLOPT_POSTFIELDSIZE:c->postsize=va_arg(args,long);break;
    case CURLOPT_HTTPGET:c->get=va_arg(args,long)==1;break;
    case CURLOPT_CUSTOMREQUEST:if(fake_method_fails){va_end(args);return CURLE_BAD_FUNCTION_ARGUMENT;}c->method=va_arg(args,const char *);break;
    case CURLOPT_HTTPHEADER:c->headers=va_arg(args,struct curl_slist *);break;
    default:(void)va_arg(args,long);break;
    }
    va_end(args);return CURLE_OK;
}
static struct curl_slist *curl_slist_append(struct curl_slist *list,const char *text){
    struct curl_slist *n=calloc(1,sizeof(*n));assert(n);snprintf(n->data,sizeof(n->data),"%s",text);
    if(!list)return n;
    struct curl_slist *last=list;while(last->next)last=last->next;last->next=n;return list;
}
static void curl_slist_free_all(struct curl_slist *list){
    while(list){struct curl_slist *next=list->next;free(list);list=next;}
}
static bool header_is(const CURL *c,const char *text){
    for(const struct curl_slist *p=c->headers;p;p=p->next)if(!strcmp(p->data,text))return true;
    return false;
}
static char *curl_easy_escape(CURL *c,const char *text,int len){
    (void)c;(void)len;char *out=calloc(strlen(text)*3+1,1);assert(out);
    size_t n=0;for(const unsigned char *p=(const unsigned char *)text;*p;p++){
        if((*p>='A'&&*p<='Z')||(*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='-')out[n++]=(char)*p;
        else{snprintf(out+n,4,"%%%02X",*p);n+=3;}
    }
    return out;
}
static void curl_free(void *p){free(p);}
static int progress(void *unused,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d){
    (void)unused;(void)a;(void)b;(void)c;(void)d;return 0;
}
static bool safe_id(const char *id){return *id&&strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==strlen(id);}
static cJSON *children(const char*a,bool b){(void)a;(void)b;return cJSON_CreateArray();}
static bool taken(cJSON*a,const char*b,const char*c){(void)a;(void)b;(void)c;return false;}
static unsigned tokens,gets,patches,verifies;
static long token_code,get_code,patch_code,verify_code;
static const char *token_body,*get_body,*patch_body,*verify_body,*challenge;
static bool truncate_error;
static void reset(void){
    tokens=gets=patches=verifies=0;http=0;result=CURLE_OK;token_expires=100;
    strcpy(refresh_token,"fixture token");*access_token=0;
    trash_confirmed=trash_already=trash_expected_folder=trash_patching=cancel=fake_init_fails=truncate_error=false;
    trash_preflight_error=CLOUD_TRASH_ERROR_NONE;trash_diagnostic=(CloudTrashDiagnostic){0};fake_method_fails=interim=false;
    token_code=get_code=patch_code=verify_code=200;
    token_body="{\"access_token\":\"fixture-access\",\"expires_in\":3600,\"scope\":\"https://www.googleapis.com/auth/drive.file\"}";
    get_body="{\"id\":\"fixture-file\",\"parents\":[\"fixture-parent\"],\"mimeType\":\"application/vnd.google-apps.folder\",\"trashed\":false,\"isAppAuthorized\":true,\"ownedByMe\":true,\"capabilities\":{\"canTrash\":true}}";
    trash_expected_folder=true;
    patch_body="{\"id\":\"fixture-file\",\"trashed\":true}";
    verify_body="{\"id\":\"fixture-file\",\"trashed\":false}";
    challenge=NULL;
}
static void perform(CURL *c){
    assert(c->ca&&c->header&&c->body&&c->auto_decode&&c->json_errors);
    const char *reply="";
    if(!strcmp(c->url,"https://oauth2.googleapis.com/token")){
        ++tokens;assert(!c->get&&!c->method&&c->post&&c->postsize==(long)strlen(c->post));
        assert(header_is(c,"Content-Type: application/x-www-form-urlencoded")&&header_is(c,"Accept: application/json"));
        assert(!strcmp(c->post,"client_id=fixture%2Bid&client_secret=fixture%26secret&refresh_token=fixture%20token&grant_type=refresh_token"));
        http=token_code;reply=token_body;
    }else{
        assert(strstr(c->url,"https://www.googleapis.com/drive/v3/files/fixture-file?"));
        assert(strstr(c->url,"supportsAllDrives=true"));
        assert(header_is(c,"Authorization: Bearer fixture-access")&&header_is(c,"Accept: application/json"));
        if(c->get&&strstr(c->url,"capabilities%28canTrash%29")){
            ++gets;assert(!c->post&&!c->method);http=get_code;reply=get_body;
        }else if(c->get){
            ++verifies;assert(patches==1&&verifies==1&&!c->post&&!c->method&&strstr(c->url,"fields=id%2Ctrashed"));
            http=verify_code;reply=verify_body;
        }else {
            ++patches;assert(gets==1&&patches==1&&c->method&&!strcmp(c->method,"PATCH"));
            assert(header_is(c,"Content-Type: application/json")&&c->post&&
                   c->postsize==(long)strlen(c->post)&&!strcmp(c->post,"{\"trashed\":true}"));
            assert(strstr(c->url,"fields=id%2Ctrashed"));http=patch_code;reply=patch_body;
        }
    }
    result=CURLE_OK;
    if(interim){char first[]="HTTP/1.1 407 Proxy Authentication Required\r\n";
       char challenge[]="WWW-Authenticate: Bearer error=\"invalid_token\"\r\n",body[]="{\"error\":\"invalid_token\"}";
       assert(c->header(first,1,strlen(first),NULL)==strlen(first));
       assert(c->header(challenge,1,strlen(challenge),NULL)==strlen(challenge));
       assert(c->body(body,1,strlen(body),NULL)==strlen(body));}
    char line[70];snprintf(line,sizeof(line),"HTTP/1.1 %ld fixture\r\n",http);
    assert(c->header(line,1,strlen(line),NULL)==strlen(line));
    if(challenge&&http>=400){
        char h[200];snprintf(h,sizeof(h),"WWW-Authenticate: %s\r\n",challenge);
        assert(c->header(h,1,strlen(h),NULL)==strlen(h));
    }
    if(truncate_error&&http>=400){
        char *big=malloc(sizeof(response.body));assert(big);memset(big,'X',sizeof(response.body));
        assert(!c->body(big,1,sizeof(response.body),NULL));free(big);result=CURLE_WRITE_ERROR;return;
    }
    size_t n=strlen(reply),half=n/2;
    if(half)assert(c->body((char *)reply,1,half,NULL)==half);
    if(n-half)assert(c->body((char *)reply+half,1,n-half,NULL)==n-half);
}
"""

parts=[
    cut('static bool field(', 'static int progress('),
    cut('static CURL *connection(', 'static void perform('),
    cut('static struct curl_slist *authorization(', 'static bool request_json('),
    cut('static void trash_capture(', 'static bool upload_session('),
    cut('static bool refresh_access_token(', '/* Scan only the app'),
]

main=r"""
static void run_trash(void){if(trash_prepare_session())mutate_file();}
int main(void){
    reset();run_trash();assert(tokens==1&&gets==1&&patches==1&&!verifies&&trash_confirmed);
    reset();token_code=403;token_body="{\"error\":\"admin_policy_enforced\",\"error_description\":\"fixture secret\"}";
    run_trash();assert(tokens==1&&!gets&&!patches&&!verifies&&!trash_confirmed);
    assert(trash_diagnostic.stage==CLOUD_TRASH_STAGE_SESSION&&trash_diagnostic.http==403&&
           !strcmp(trash_diagnostic.reason,"admin_policy_enforced"));
    reset();*refresh_token=0;
    strcpy(response.body,"{\"error\":\"invalid_grant\"}");response.size=strlen(response.body);
    run_trash();assert(!tokens&&!gets&&!patches&&trash_diagnostic.http==401&&
           trash_diagnostic.reply==CLOUD_TRASH_REPLY_EMPTY&&!*trash_diagnostic.reason);
    reset();token_body="{\"access_token\":\"fixture-access\",\"scope\":\"https://www.googleapis.com/auth/drive.readonly\"}";
    run_trash();assert(tokens==1&&!gets&&!patches&&!*access_token&&trash_preflight_error==CLOUD_TRASH_ERROR_APP);
    reset();get_code=403;get_body="{\"error\":{\"status\":\"PERMISSION_DENIED\",\"message\":\"untrusted ID\"}}";
    run_trash();assert(tokens==1&&gets==1&&!patches&&!verifies&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_METADATA&&
                       !strcmp(trash_diagnostic.reason,"PERMISSION_DENIED"));
    reset();patch_code=403;patch_body="<html>untrusted data</html>";
    run_trash();assert(tokens==1&&gets==1&&patches==1&&!verifies&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_PATCH&&
                       trash_diagnostic.reply==CLOUD_TRASH_REPLY_NON_JSON&&!*trash_diagnostic.reason);
    reset();patch_code=403;patch_body="";challenge="Bearer realm=\"private\", error=\"insufficient_scope\"";
    run_trash();assert(patches==1&&!verifies&&!trash_confirmed&&trash_diagnostic.http==403&&
                       !strcmp(trash_diagnostic.reason,"insufficient_scope"));
    reset();patch_code=403;truncate_error=true;run_trash();
    assert(patches==1&&!verifies&&trash_diagnostic.reply==CLOUD_TRASH_REPLY_TRUNCATED&&!*trash_diagnostic.reason);
    reset();patch_code=403;interim=true;patch_body="{\"error\":{\"code\":403,\"message\":\"Request had insufficient authentication scopes. private-token\"}}";
    run_trash();assert(patches==1&&!verifies&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_PATCH&&trash_diagnostic.message==CLOUD_TRASH_MSG_SCOPE&&!*trash_diagnostic.reason);
    assert(!*trash_diagnostic.status&&!strcmp(cloud_trash_message_reason(trash_diagnostic.message),"ACCESS_TOKEN_SCOPE_INSUFFICIENT"));
    reset();patch_code=403;patch_body="{\"error\":{\"status\":\"PERMISSION_DENIED\",\"details\":[{\"errorInfo\":{\"reason\":\"ORG_RESTRICTION_VIOLATION\",\"metadata\":{\"private\":\"token\"}}}],\"message\":\"organization policy private file id\"}}";
    run_trash();assert(patches==1&&!verifies&&!strcmp(trash_diagnostic.status,"PERMISSION_DENIED")&&!strcmp(trash_diagnostic.reason,"ORG_RESTRICTION_VIOLATION")&&trash_diagnostic.message==CLOUD_TRASH_MSG_POLICY);
    reset();patch_code=403;patch_body="{\"error\":{\"message\":\"untrusted account/email private-token\",\"status\":\"private-token\",\"reason\":\"private-token\"}}";
    run_trash();assert(trash_diagnostic.reply==CLOUD_TRASH_REPLY_JSON_UNKNOWN&&trash_diagnostic.message==CLOUD_TRASH_MSG_OTHER&&!*trash_diagnostic.status&&!*trash_diagnostic.reason);
    reset();fake_method_fails=true;run_trash();assert(gets==1&&!patches&&!verifies&&trash_diagnostic.http==0&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_PATCH&&!trash_confirmed);
    reset();patch_body="{}";verify_body="{\"id\":\"fixture-file\",\"trashed\":true}";
    run_trash();assert(patches==1&&verifies==1&&trash_confirmed&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_RECEIPT);
    reset();patch_body="{}";verify_code=403;verify_body="";run_trash();
    assert(patches==1&&verifies==1&&!trash_confirmed&&trash_diagnostic.stage==CLOUD_TRASH_STAGE_RECEIPT&&
           trash_preflight_error==CLOUD_TRASH_ERROR_UNCONFIRMED);
    puts("Actual curl request options, auth form, fragmented error bodies/headers, single PATCH and safe GET reconciliation passed.");
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(prefix+''.join(parts)+main,encoding='utf8')
    cjson=str(root/'third_party/cJSON.c')
    cmd=(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c',cjson] if shutil.which('cl')
         else ['cc','-std=c11','-I'+str(root),'check.c',cjson,'-o','check'])
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)

#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/* The public diagnostic format is intentionally not a copy of runtime.log.
   Only known numeric metrics survive; credentials, IPs, paths, arbitrary
   exception text and third-party messages have no representable field. */
enum { CC_DBG_CAP=192, CC_DBG_LINE=264, CC_DBG_PAGE=4, CC_DBG_ROWS=4 };
enum { DBG_SESSION=0, DBG_ACTIVITY, DBG_VIDEO, DBG_ERROR };
typedef struct { long long epoch; unsigned kind; char detail[CC_DBG_LINE]; } CcDbgEvent;
typedef struct { long long started; unsigned total; bool clean; CcDbgEvent events[CC_DBG_CAP]; } CcDbgSession;
typedef struct { unsigned count,total; bool unclean,has_next; long long started; CcDbgEvent rows[CC_DBG_ROWS],next; } CcDbgWindow;
static inline bool cc_dbg_time(time_t t,struct tm *out){
    if(t<=0)return false;
#ifdef _WIN32
    return gmtime_s(out,&t)==0;
#else
    return gmtime_r(&t,out)!=NULL;
#endif
}
/* Convert using the same wall clock as the console HUD, independent of the
 * C library's configured timezone. The persisted epoch and UTC exporter
 * remain unchanged. Older records use the console's current local offset. */
static inline bool cc_dbg_console_time(long long epoch,long long now,const struct tm *wall,struct tm *out){
    if(epoch<=0||now<=0||!wall||wall->tm_year<70||wall->tm_year>300||wall->tm_mon<0||wall->tm_mon>11||
       wall->tm_hour<0||wall->tm_hour>23||wall->tm_min<0||wall->tm_min>59||wall->tm_sec<0||wall->tm_sec>59)return false;
    static const unsigned month_days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    const unsigned year=(unsigned)wall->tm_year+1900;
    const bool leap=year%4==0&&(year%100!=0||year%400==0);
    unsigned days=month_days[wall->tm_mon]+(wall->tm_mon==1&&leap);
    if(wall->tm_mday<1||(unsigned)wall->tm_mday>days)return false;
    long long naive=0;
    for(unsigned y=1970;y<year;y++)naive+=365+(y%4==0&&(y%100!=0||y%400==0));
    for(int m=0;m<wall->tm_mon;m++)naive+=month_days[m]+(m==1&&leap);
    naive+=wall->tm_mday-1;
    naive=naive*86400+wall->tm_hour*3600+wall->tm_min*60+wall->tm_sec;
    /* Clock samples may straddle a second boundary. Modern console UTC
       offsets are minute-aligned; round only when the mismatch is tiny. */
    long long offset=naive-now;
    if(offset< -86401||offset>86401||epoch>INT64_MAX-86401)return false;
    long long rounded=(offset>=0?(offset+30)/60:(offset-30)/60)*60;
    if(offset-rounded>=-1&&offset-rounded<=1)offset=rounded;
    long long corrected=epoch+offset;
    time_t t=(time_t)corrected;
    return corrected>0&&(long long)t==corrected&&cc_dbg_time(t,out);
}
static inline bool cc_dbg_key(const char *s,size_t n){
    static const char *const keys[]={"epoch","stale-scratch","event","result","tick","interval","present","max-render-us","slow","audio-buffer","jobs","backend","fallbacks","dropped-log","target-hz","decoded","unique-presented","skipped","decode-us","convert-us","upload-us","scene-redraws","seek","rate","late","pts-backwards","decoder-late","queue-late","hw-reordered","time","code","dual-core-pictures","presenter-queue-full-ms",
        "scope","input","us","presented","moves","retained","max-gap-us","paint-us","swap-us",
        "demux-us","audio-decode-us","ring-backpressure-polls","overflow-samples","trim-samples","stage-peak-samples",
        "frames","tv-swap-us","pad-swap-us","composite-us"};
    for(unsigned i=0;i<sizeof(keys)/sizeof(*keys);i++)if(strlen(keys[i])==n&&!memcmp(s,keys[i],n))return true;return false;
}
static inline bool cc_dbg_parse(const char *line,CcDbgEvent *e){
    memset(e,0,sizeof(*e));
    if(!strncmp(line,"time=",5)){
        char *end=NULL;e->epoch=strtoll(line+5,&end,10);
        if(end==line+5 || *end!=' ' || e->epoch<0)return false;line=end+1;
    }
    size_t len=strcspn(line,"\r\n");if(!len||len>=sizeof(e->detail))return false;
    struct P{const char *s;unsigned kind;};static const struct P p[]={{"session-start",DBG_SESSION},{"session-end",DBG_SESSION},{"event=",DBG_ACTIVITY},{"video-state",DBG_VIDEO},{"video-metrics",DBG_VIDEO},{"video-work",DBG_VIDEO},{"video-drops",DBG_VIDEO},{"video-timing",DBG_VIDEO},{"tick=",DBG_ACTIVITY},{"crash",DBG_ERROR},{"video-pipeline",DBG_VIDEO},{"video-audio",DBG_VIDEO},{"video-output",DBG_VIDEO},{"scroll",DBG_ACTIVITY}};
    unsigned i=0;for(;i<sizeof(p)/sizeof(*p);i++){size_t n=strlen(p[i].s);if(!strncmp(line,p[i].s,n)&&(p[i].s[n-1]=='='||n==len||line[n]==' '))break;}
    if(i==sizeof(p)/sizeof(*p))return false;
    e->kind=p[i].kind;
    const char *q=line+(strchr(p[i].s,'=')?0:strlen(p[i].s)),*limit=line+len;
    if(i==3){unsigned from,to,backend;int used=0;
        if(sscanf(q," %u -> %u backend=%u%n",&from,&to,&backend,&used)!=3||!used||from>64||to>64||backend>64)return false;
        if(to>=5)e->kind=DBG_ERROR;q+=used;}
    while(q<limit){while(q<limit&&*q==' ')++q;if(q==limit)break;
        const char *key=q;while(q<limit&&((*q>='a'&&*q<='z')||*q=='-'))++q;
        if(q==limit||*q!='='||!cc_dbg_key(key,(size_t)(q-key)))return false;
        ++q;if(q<limit&&*q=='-')++q;const char *digits=q;
        while(q<limit&&*q>='0'&&*q<='9')++q;
        if(q==digits||q-digits>19||(q<limit&&*q!=' '))return false;
    }
    if(i==0 && !e->epoch){const char *p=strstr(line,"epoch=");if(p)e->epoch=strtoll(p+6,NULL,10);}
    if(i==2){unsigned id;int r;if(sscanf(line,"event=%u result=%d",&id,&r)!=2)return false;
        if(r<0||id==6||id==8||(id==5&&r==8)||(id==2&&r==3))e->kind=DBG_ERROR;}
    memcpy(e->detail,line,len);e->detail[len]=0;return true;
}
static inline void cc_dbg_add(CcDbgSession *s,const CcDbgEvent *e){
    if(!strncmp(e->detail,"session-start",13)){s->total=0;s->started=e->epoch;s->clean=false;}
    s->events[(s->total++)%CC_DBG_CAP]=*e;
    s->clean=!strcmp(e->detail,"session-end");
}
static inline unsigned cc_dbg_n(const CcDbgSession *s){return s->total<CC_DBG_CAP?s->total:CC_DBG_CAP;}
static inline bool cc_dbg_match(const CcDbgEvent *e,unsigned filter,long long day){
    return (!filter || (filter==1?e->kind==DBG_ERROR:filter==2?e->kind==DBG_VIDEO:e->kind==DBG_ACTIVITY))&&(!day||(e->epoch>=day&&e->epoch<day+86400));
}
static inline void cc_dbg_window_order(const CcDbgSession *s,unsigned filter,long long day,unsigned skip,bool oldest,CcDbgWindow *w){
    memset(w,0,sizeof(*w));w->started=s->started;w->unclean=s->total&&!s->clean;
    unsigned n=cc_dbg_n(s);
    for(unsigned i=0;i<n;++i){
        const unsigned ordinal=oldest?s->total-n+i:s->total-1-i;
        const CcDbgEvent *e=&s->events[ordinal%CC_DBG_CAP];
        if(!cc_dbg_match(e,filter,day))continue;
        if(w->total++>=skip){
            if(w->count<CC_DBG_ROWS)w->rows[w->count++]=*e;
            else if(!w->has_next){w->next=*e;w->has_next=true;}
        }
    }
}
/* Legacy inspection callers continue to see newest first. */
static inline void cc_dbg_window(const CcDbgSession *s,unsigned filter,long long day,unsigned skip,CcDbgWindow *w){
    cc_dbg_window_order(s,filter,day,skip,false,w);
}

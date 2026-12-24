/* Only this worker performs diagnostic file I/O. The UI reads a few fixed
   length records, never tails a live file. Old raw logs are fail-closed. */
static CcDbgSession debug_sessions[2],debug_frozen;
static atomic_flag dbg_lock=ATOMIC_FLAG_INIT;
static atomic_uint dbg_revision;static atomic_bool dbg_verbose,dbg_write_pref;
static atomic_int dbg_request,dbg_done;
static char dbg_root[512],dbg_pref[512],dbg_out[600],dbg_name[100];
static unsigned dbg_serial;
static void dbg_enter(void){while(atomic_flag_test_and_set_explicit(&dbg_lock,memory_order_acquire)){}}
static void dbg_leave(void){atomic_flag_clear_explicit(&dbg_lock,memory_order_release);}
static void dbg_observe(unsigned which,const char *line){
    CcDbgEvent e;if(!cc_dbg_parse(line,&e))return;
    dbg_enter();cc_dbg_add(&debug_sessions[which],&e);dbg_leave();
    atomic_fetch_add(&dbg_revision,1);
}
unsigned cc_debug_generation(void){return atomic_load(&dbg_revision);}
bool cc_debug_verbose(void){return atomic_load(&dbg_verbose);}
void cc_debug_set_verbose(bool enabled){atomic_store(&dbg_verbose,enabled);atomic_store(&dbg_write_pref,true);atomic_fetch_add(&dbg_revision,1);}
bool cc_debug_view(CcDebugView *v){
    if(atomic_flag_test_and_set_explicit(&dbg_lock,memory_order_acquire))return false;
    const CcDbgSession *s=v->preview?&debug_frozen:&debug_sessions[v->previous?1:0];
    const unsigned rev=cc_debug_generation();
    const unsigned filter=v->preview?0:v->filter;
    const bool live=!v->previous&&!v->preview;
    /* Follow always points to the latest record, in either chosen ordering.
       When the user reads older events, hold the first visible event across
       a live append. No file reads or changes to the recorder are involved. */
    if(live && v->follow)v->offset=v->oldest?CC_DBG_CAP:0;
    else if(live && v->generation!=rev && v->window.count &&
        v->rendered_offset==v->offset && v->rendered_filter==filter &&
        !v->rendered_previous&&!v->rendered_preview&&v->rendered_oldest==v->oldest){
        const CcDbgEvent *anchor=&v->window.rows[0];unsigned n=cc_dbg_n(s),matched=0;
        for(unsigned i=0;i<n;++i){
            unsigned ordinal=v->oldest?s->total-n+i:s->total-1-i;
            const CcDbgEvent *e=&s->events[ordinal%CC_DBG_CAP];
            if(!cc_dbg_match(e,filter,0))continue;
            if(e->epoch==anchor->epoch&&e->kind==anchor->kind&&!strcmp(e->detail,anchor->detail)){
                v->offset=matched;break;
            }
            ++matched;
        }
    }
    cc_dbg_window_order(s,filter,0,v->offset,v->oldest,&v->window);
    const unsigned max=cc_debug_max_offset(v->window.total);
    if(v->offset>max){
        v->offset=max;cc_dbg_window_order(s,filter,0,v->offset,v->oldest,&v->window);
    }
    v->rendered_offset=v->offset;v->rendered_filter=filter;
    v->rendered_previous=v->previous;v->rendered_oldest=v->oldest;v->rendered_preview=v->preview;
    cc_debug_reveal_focus(v);v->generation=rev;dbg_leave();return true;
}
bool cc_debug_freeze(CcDebugView *v){
    if(!running||atomic_load(&dbg_request)||atomic_load(&dbg_done))return false;
    if(atomic_flag_test_and_set_explicit(&dbg_lock,memory_order_acquire))return false;
    const CcDbgSession *s=&debug_sessions[v->previous?1:0];
    debug_frozen.total=0;debug_frozen.started=s->started;
    for(unsigned i=cc_dbg_n(s);i>0;--i){const CcDbgEvent *e=&s->events[(s->total-i)%CC_DBG_CAP];
        if(cc_dbg_match(e,v->filter,0))debug_frozen.events[debug_frozen.total++]=*e;}
    debug_frozen.clean=s->clean;
    bool ok=debug_frozen.total&&debug_frozen.started>0;
    dbg_leave();if(ok){v->follow_before_preview=v->follow;v->preview=true;v->follow=false;v->focus=DBG_UI_ROW;v->offset=0;cc_debug_view(v);}return ok;
}
bool cc_debug_export(int type){
    if(!running||!debug_frozen.total||!dbg_root[0]||type<1||type>3||atomic_load(&dbg_done))return false;
    int expect=0;return atomic_compare_exchange_strong(&dbg_request,&expect,type);
}
int cc_debug_result(char *path,size_t pc,char *name,size_t nc){
    int result=atomic_load_explicit(&dbg_done,memory_order_acquire);if(!result)return 0;
    if(result>0){snprintf(path,pc,"%s",dbg_out);snprintf(name,nc,"%s",dbg_name);}
    atomic_store(&dbg_done,0);return result;
}
static bool dbg_mkdir(const char *p){
#ifdef _WIN32
    return _mkdir(p)==0||errno==EEXIST;
#else
    return mkdir(p,0777)==0||errno==EEXIST;
#endif
}
static bool dbg_export_file(void){
    time_t t=(time_t)debug_frozen.started;struct tm parsed;struct tm *tm=cc_dbg_time(t,&parsed)?&parsed:NULL;char date[16],clock[16],dir[560];
    if(!tm||!strftime(date,sizeof(date),"%Y-%m-%d",tm)||!strftime(clock,sizeof(clock),"%H%M%S",tm))return false;
    if(!dbg_mkdir(dbg_root)||snprintf(dir,sizeof(dir),"%s/%s",dbg_root,date)>=(int)sizeof(dir)||!dbg_mkdir(dir))return false;
    struct stat st;unsigned i=0;
    for(;i<1024;++i){snprintf(dbg_name,sizeof(dbg_name),"CCDebug-%s-%s-%u.txt",date,clock,++dbg_serial);
        if(snprintf(dbg_out,sizeof(dbg_out),"%s/%s",dir,dbg_name)>=(int)sizeof(dbg_out))return false;
        if(stat(dbg_out,&st)!=0&&errno==ENOENT)break;}
    if(i==1024)return false;
    char tmp[610];snprintf(tmp,sizeof(tmp),"%s.part",dbg_out);
    FILE *f=fopen(tmp,"wb");if(!f)return false;
    bool ok=fprintf(f,"CreamCloud-Debug/1\nsession_utc=%lld\nrecords=%u\n",debug_frozen.started,debug_frozen.total)>0;
    for(unsigned i=0;ok&&i<debug_frozen.total;++i){const CcDbgEvent *e=&debug_frozen.events[i];char stamp[32]="unknown";
        t=(time_t)e->epoch;tm=cc_dbg_time(t,&parsed)?&parsed:NULL;if(tm)strftime(stamp,sizeof(stamp),"%Y-%m-%dT%H:%M:%SZ",tm);
        const char *tag=!strncmp(e->detail,"crash",5)?"CRASH":e->kind==DBG_ERROR?"ERROR":e->kind==DBG_SESSION?"SESSION":e->kind==DBG_VIDEO?"VIDEO":"EVENT";
        ok=fprintf(f,"%s [%s] %s\n",stamp,tag,e->detail)>0;}
    if(fclose(f)!=0)ok=false;
    if(ok)ok=rename(tmp,dbg_out)==0;if(!ok)remove(tmp);return ok;
}
static void dbg_jobs(void){
    if(atomic_exchange(&dbg_write_pref,false)&&dbg_pref[0]){FILE *f=fopen(dbg_pref,"wb");if(f){fputc(cc_debug_verbose()?'1':'0',f);fclose(f);}}
    int op=atomic_load(&dbg_request);if(op>0){
        bool ok=dbg_export_file();atomic_store_explicit(&dbg_done,ok?op:-1,memory_order_release);atomic_store(&dbg_request,0);}
}
static bool dbg_load_prior(FILE *f){
    if(!f)return false;char b[256];size_t consumed=0;
    while(consumed<LOG_BYTES && fgets(b,sizeof(b),f)){size_t n=strlen(b);consumed+=n;
        if(!strchr(b,'\n')&&!feof(f)){int c;while(consumed<LOG_BYTES &&(c=fgetc(f))!=EOF&&c!='\n')++consumed;continue;}
        dbg_observe(1,b);}
    fclose(f);return true;
}
static FILE *dbg_session_file(unsigned *bytes){
    *bytes=0;struct stat st;
    char fallback[530];snprintf(fallback,sizeof(fallback),"%s.roll",log_path);
    if(stat(log_path,&st)!=0 && errno==ENOENT && stat(fallback,&st)==0)rename(fallback,log_path);
    bool previous=stat(log_path,&st)==0&&st.st_size>0;
    if(previous){
        /* FAT rename may not replace an existing file. If rotation fails,
           leave the current file intact; do not append two sessions together. */
        if(remove(old_path)!=0&&errno!=ENOENT)return NULL;
        if(rename(log_path,old_path)!=0)return NULL;
    }
    dbg_load_prior(fopen(old_path,"rb"));
    return fopen(log_path,"wb");
}
static FILE *dbg_compact(FILE *f,unsigned *bytes){
    fclose(f);char tmp[530],bak[530];snprintf(tmp,sizeof(tmp),"%s.part",log_path);snprintf(bak,sizeof(bak),"%s.roll",log_path);
    FILE *out=fopen(tmp,"wb");if(!out)return NULL;
    const CcDbgSession *s=&debug_sessions[0];bool ok=fprintf(out,"session-start epoch=%lld stale-scratch=0\n",s->started)>0;
    for(unsigned i=cc_dbg_n(s);ok&&i>0;--i){const CcDbgEvent *e=&s->events[(s->total-i)%CC_DBG_CAP];
        if(strncmp(e->detail,"session-start",13))ok=fprintf(out,"time=%lld %s\n",e->epoch,e->detail)>0;}
    long n=ftell(out);if(fclose(out)!=0||n<0)ok=false;
    if(!ok){remove(tmp);return NULL;}remove(bak);
    if(rename(log_path,bak)){remove(tmp);return NULL;}
    if(rename(tmp,log_path)){rename(bak,log_path);remove(tmp);return NULL;}
    remove(bak);*bytes=(unsigned)n;return fopen(log_path,"ab");
}


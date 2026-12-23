#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "cream_paths.h"

/* Isolated staged settings. Nothing in this model opens a socket or alters user data. */
enum { UI_SETUP_SETTINGS_TILE=12, SETUP_PAGES=5, SETUP_WELCOME=5 };
typedef struct { unsigned lang,theme,dark,drawer,solid,private_ips,live,hover,reduce,button_style,quiet_notifications; } SetupOptions;
typedef struct {
    SetupOptions prefs; unsigned step,focus,error; bool active,first,contact,auth_attempt;
    uint64_t welcome_at; unsigned welcome_frame;
} SetupWizard;
enum { SETUP_FRESH,SETUP_RESUME,SETUP_EXISTING };
static inline bool setup_valid(SetupOptions o){
    return o.lang<3 && o.theme<7 && o.dark<2 && o.drawer<2 && o.solid<3 && o.private_ips<2 && o.live<2 && o.hover<3 && o.reduce<2 && o.button_style<3 && o.quiet_notifications<2;
}
static inline int setup_path(char *out,size_t cap,const char *m,const char *name){
    int n=m&&*m?snprintf(out,cap,"%s" CREAM_CONFIG_DIR "/%s",m,name):-1;return n>0 && (size_t)n<cap;
}
static inline bool setup_exists(const char *m,const char *name){
    char p[512]; if(!setup_path(p,sizeof p,m,name))return false; FILE *f=fopen(p,"rb");if(!f)return false;fclose(f);return true;
}
static inline bool setup_load_file(const char *m,const char *name,SetupWizard *w){
    char p[512],line[170],extra; SetupOptions o={0};unsigned step=0;
    if(!setup_path(p,sizeof p,m,name))return false;FILE *f=fopen(p,"rb");if(!f)return false;
    bool ok=false;
    if(fgets(line,sizeof line,f)){
        if(!strncmp(line,"CCSETUP2 ",9))
            ok=sscanf(line,"CCSETUP2 %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&extra)==12;
        else
            ok=sscanf(line,"CCSETUP1 %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&extra)==10;
        ok=ok && step<SETUP_PAGES && setup_valid(o);
    }
    fclose(f); if(ok){w->step=step;w->prefs=o;}return ok;
}
static inline bool setup_done(const char *m){
    char p[512],l[24]; if(!setup_path(p,sizeof p,m,"setup.done"))return false;
    FILE *f=fopen(p,"rb");if(!f)return false;bool ok=fgets(l,sizeof l,f)&&!strcmp(l,"CCSETUP-DONE-1\n");fclose(f);return ok;
}
static inline unsigned setup_probe(const char *m,SetupWizard *w){
    if(setup_done(m))return SETUP_EXISTING;
    if(setup_load_file(m,"setup.draft",w)||setup_load_file(m,"setup.previous",w))return SETUP_RESUME;
    if(setup_exists(m,"setup.draft")||setup_exists(m,"setup.previous"))return SETUP_FRESH;
    /* Called BEFORE creation or rotation of runtime.log. Empty directories, the presence of
       the WUHB, and stock assets are not proof someone already used the app. */
    static const char *const proof[]={"runtime.log","runtime-previous.log","language.cfg","theme.cfg","controles.cfg","levels.cfg","music.cfg","lan-reglas.txt","drive-session"};
    for(unsigned i=0;i<sizeof(proof)/sizeof(*proof);++i)if(setup_exists(m,proof[i]))return SETUP_EXISTING;
    return SETUP_FRESH;
}
static inline bool setup_store(const char *m,const SetupWizard *w,bool done){
    char p[512],tmp[512],prev[512];if(!setup_path(p,sizeof p,m,done?"setup.done":"setup.draft")||
       !setup_path(tmp,sizeof tmp,m,"setup.tmp")||!setup_path(prev,sizeof prev,m,"setup.previous"))return false;
    if(done && setup_done(m))return true;
    FILE *f=fopen(tmp,"wb");if(!f)return false; SetupOptions o=w->prefs;
    bool ok=done?fputs("CCSETUP-DONE-1\n",f)>=0:fprintf(f,"CCSETUP2 %u %u %u %u %u %u %u %u %u %u %u %u\n",w->step,o.lang,o.theme,o.dark,o.drawer,o.solid,o.private_ips,o.live,o.hover,o.reduce,o.button_style,o.quiet_notifications)>0;
    if(fclose(f))ok=false;if(!ok){remove(tmp);return false;}
    if(rename(tmp,p)){if(done){remove(p);if(rename(tmp,p)){remove(tmp);return false;}}
        else{remove(prev);bool old=rename(p,prev)==0;if(rename(tmp,p)){if(old)rename(prev,p);remove(tmp);return false;}}}
    if(done){if(setup_path(p,sizeof p,m,"setup.draft"))remove(p);remove(prev);}return true;
}
static inline unsigned setup_rows(unsigned page){static const unsigned rows[]={3,10,6,1,0};return page<5?rows[page]:0;}
/* Focus after options: Next, Back (unless first page), then Exit (reopened only). */
static inline unsigned setup_items(const SetupWizard *w){return setup_rows(w->step)+1+(w->step>0)+(!w->first);}
static inline unsigned setup_footer_move(const SetupWizard *w,unsigned current,int dx){
    unsigned n=setup_rows(w->step),end=setup_items(w);
    if(current<n || current>=end || end-n<2 || !dx)return current;
    /* Visual order is Previous, Exit, Continue; the primary is index n. */
    unsigned pos=current==n?end-n-1:current-n-1;
    if(dx<0){if(pos)pos--;}else if(pos+1<end-n)pos++;
    return pos+1==end-n?n:n+1+pos;
}

static inline bool setup_edit(SetupWizard *w,unsigned row,int direction){
    SetupOptions *p=&w->prefs;if(row>=setup_rows(w->step))return false;
    if(w->step==0){static const unsigned languages[]={0,2,1};p->lang=languages[row];}
    else if(w->step==1){if(row<7)p->theme=row;else if(row==7)p->dark^=1;else if(row==8)p->solid=(p->solid+(direction<0?2u:1u))%3u;else p->drawer^=1;}
    else if(w->step==2){if(!row)p->private_ips^=1;else if(row==1)p->live^=1;else if(row==2)p->hover=(p->hover+(direction<0?2:1))%3;else if(row==3)p->reduce^=1;else if(row==4)p->button_style=(p->button_style+(direction<0?2:1))%3;else p->quiet_notifications^=1;}
    else return false;
    return true;
}

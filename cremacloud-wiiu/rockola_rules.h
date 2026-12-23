#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

/* Small, non-destructive Rockola preferences. IDs are relative SD paths (not
 * opened by this codec) or a reserved identity for the bundled track. */
enum { ROCKOLA_RULE_LIMIT=512, ROCKOLA_ID_MAX=680 };
#define ROCKOLA_BUILTIN_ID "@builtin"
typedef struct {char id[ROCKOLA_ID_MAX];unsigned flags;} RockolaRule;
typedef struct {RockolaRule rows[ROCKOLA_RULE_LIMIT];size_t count;} RockolaRules;

static bool rockola_id_valid(const char *id)
{
    if(!id)return false;
    if(!strcmp(id,ROCKOLA_BUILTIN_ID))return true;
    if(!strncmp(id,"@system:",8)){
        size_t n=strlen(id+8);return n>0 && n<=70 && strspn(id+8,"abcdefghijklmnopqrstuvwxyz0123456789-")==n;
    }
    size_t n=strlen(id);
    if(n<2 || n>=ROCKOLA_ID_MAX || id[0]!='/' || id[n-1]=='/' || strpbrk(id,"\\:\r\n"))return false;
    const char *component=id+1;
    while(*component) {
        const char *end=strchr(component,'/');
        size_t len=end?(size_t)(end-component):strlen(component);
        if(!len || component[0]=='.')return false;
        if(!end)return true;
        component=end+1;
    }
    return false;
}
static size_t rockola_rule_index(const RockolaRules *rules,const char *id)
{
    for(size_t i=0;i<rules->count;++i)
        if(!strcmp(rules->rows[i].id,id))return i;
    return rules->count;
}
static unsigned rockola_rule_flags(const RockolaRules *rules,const char *id)
{
    const size_t i=rockola_rule_index(rules,id);
    return i<rules->count?rules->rows[i].flags:0;
}
static bool rockola_rule_paths(const char *path,char part[500],char previous[500])
{
    int a=snprintf(part,500,"%s.part",path), b=snprintf(previous,500,"%s.previous",path);
    return a>0 && a<500 && b>0 && b<500;
}
static bool rockola_rules_read(RockolaRules *rules,const char *path)
{
    FILE *f=fopen(path,"rb");
    rules->count=0;
    if(!f)return false;
    char line[ROCKOLA_ID_MAX+5];
    bool ok=fgets(line,sizeof(line),f) && !strcmp(line,"cream-rockola-v1\n");
    unsigned count=0;
    if(ok && fgets(line,sizeof(line),f)) {
        size_t n=strlen(line);
        ok=n>=2 && n<=4 && line[n-1]=='\n';
        for(size_t i=0;ok && i+1<n;++i) {
            if(line[i]<'0' || line[i]>'9')ok=false;
            else count=count*10+(unsigned)(line[i]-'0');
        }
        ok=ok && count<=ROCKOLA_RULE_LIMIT;
    } else ok=false;
    for(unsigned i=0;ok && i<count;++i) {
        if(!fgets(line,sizeof(line),f)){ok=false;break;}
        const size_t n=strlen(line);
        if(n<4 || line[n-1]!='\n' || line[0]<'1' || line[0]>'3' || line[1]!='\t') {ok=false;break;}
        line[n-1]=0;
        const char *id=line+2;
        if(!rockola_id_valid(id) || rockola_rule_index(rules,id)!=rules->count) {ok=false;break;}
        RockolaRule *row=&rules->rows[rules->count++];
        snprintf(row->id,sizeof(row->id),"%s",id);row->flags=(unsigned)(line[0]-'0');
    }
    ok=ok && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if(!ok)rules->count=0;
    return ok;
}
static void rockola_rules_load(RockolaRules *rules,const char *path)
{
    char part[500],previous[500];
    if(!rockola_rule_paths(path,part,previous)) {rules->count=0;return;}
    if(!rockola_rules_read(rules,path))rockola_rules_read(rules,previous);
}
static bool rockola_rules_write(const RockolaRules *rules,const char *path)
{
    char part[500],previous[500];
    if(!rockola_rule_paths(path,part,previous))return false;
    FILE *f=fopen(part,"wb");if(!f)return false;
    unsigned count=0;
    for(size_t i=0;i<rules->count;++i)if(rules->rows[i].flags)++count;
    bool ok=fprintf(f,"cream-rockola-v1\n%u\n",count)>0;
    for(size_t i=0;ok && i<rules->count;++i) {
        const RockolaRule *row=&rules->rows[i];
        if(row->flags)ok=fprintf(f,"%u\t%s\n",row->flags,row->id)>0;
    }
    if(fflush(f) || ferror(f))ok=false;
    if(fclose(f))ok=false;
    if(ok && !rename(part,path))return true;
    if(ok) {
        /* FAT may reject renaming over an existing file. Retain the previous
         * good version if publishing fails or power is lost. */
        FILE *old=fopen(path,"rb");
        if(old) {
            fclose(old);
            if((!remove(previous) || errno==ENOENT) && !rename(path,previous)) {
                if(!rename(part,path))return true;
                rename(previous,path);
            }
        }
    }
    remove(part);
    return false;
}
static bool rockola_rules_toggle(RockolaRules *rules,const char *path,const char *id,unsigned flag)
{
    if(!rockola_id_valid(id) || (flag!=1 && flag!=2))return false;
    size_t i=rockola_rule_index(rules,id);
    const bool added=i==rules->count;
    if(added) {
        if(i>=ROCKOLA_RULE_LIMIT)return false;
        snprintf(rules->rows[i].id,sizeof(rules->rows[i].id),"%s",id);
        rules->rows[i].flags=0;
        ++rules->count;
    }
    const unsigned old=rules->rows[i].flags;
    rules->rows[i].flags^=flag;
    if(!rockola_rules_write(rules,path)) {
        rules->rows[i].flags=old;
        if(added)--rules->count;
        return false;
    }
    if(!rules->rows[i].flags)rules->rows[i]=rules->rows[--rules->count];
    return true;
}

#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "saves.h"
enum { LOCAL_COPY_ACCOUNTS=12 };
typedef struct {
    uint32_t id;
    char name[64];
    bool ready;
    uint64_t bytes,root_entry,root_modified,root_created,last_modified;
} LocalCopyAccount;
typedef struct {
    SaveExport game;
    LocalCopyAccount source,target;
} LocalCopyPlan;
typedef enum { LOCAL_COPY_CLOSED,LOCAL_COPY_SCAN,LOCAL_COPY_SOURCE,LOCAL_COPY_TARGET,
               LOCAL_COPY_REVIEW,LOCAL_COPY_RUNNING,LOCAL_COPY_RESULT } LocalCopyPhase;
typedef struct {
    SaveExport game;
    LocalCopyAccount accounts[LOCAL_COPY_ACCOUNTS];
    size_t count,focus,source,target;
    LocalCopyPhase phase;
    bool success,cancel_requested;
    unsigned stage,progress,error;
    char result[180],backup[150];
} LocalCopyView;
static inline bool local_copy_same_account(const LocalCopyAccount *a,const LocalCopyAccount *b){
    return a->ready&&b->ready&&a->id&&a->id==b->id&&a->bytes==b->bytes&&
        a->root_entry==b->root_entry&&a->root_created==b->root_created&&a->root_modified==b->root_modified&&
        a->last_modified==b->last_modified;
}
static inline bool local_copy_valid_plan(const LocalCopyPlan *p){
    return p&&(uint32_t)(p->game.title_id>>32)==0x00050000&&p->source.ready&&p->target.ready&&
        p->source.id&&p->target.id&&p->source.id!=p->target.id;
}
static inline bool local_copy_eligible(const LocalCopyView *v,size_t i){
    return i<v->count&&v->accounts[i].ready&&v->accounts[i].id&&
        (v->phase==LOCAL_COPY_SOURCE||(v->phase==LOCAL_COPY_TARGET&&v->source<v->count&&
                                      v->accounts[i].id!=v->accounts[v->source].id));
}
static inline size_t local_copy_ready_count(const LocalCopyView *v){
    size_t n=0;
    for(size_t i=0;i<v->count;i++)if(v->accounts[i].ready&&v->accounts[i].id)n++;
    return n;
}
static inline bool local_copy_make_plan(const LocalCopyView *v,LocalCopyPlan *p){
    if(v->phase!=LOCAL_COPY_REVIEW||v->source>=v->count||v->target>=v->count)return false;
    p->game=v->game;p->source=v->accounts[v->source];p->target=v->accounts[v->target];
    return local_copy_valid_plan(p);
}

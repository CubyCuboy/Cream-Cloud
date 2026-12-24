#pragma once
#include "lan.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
/* A preview contains identities and names, never a payload. 8 send batches
   x 3 lanes x LAN_MAX_SERVERS plus incoming slots and one legacy upload. */
enum {DROP_PEERS=LAN_MAX_SERVERS*3,DROP_OPS=LAN_MAX_SERVERS*3*8+9,
      DROP_QUEUE,DROP_SEND,DROP_OFFER,DROP_RECEIVE,DROP_RECEIVE_LEGACY,DROP_PERMISSION,DROP_SEND_NO_CHECKPOINT};
enum {DROP_NO=-8050,DROP_YES=-8051,DROP_PREV=-8052,DROP_NEXT=-8053};
enum {DROP_VISIBLE=2};
typedef enum {DP_NORMAL,DP_WAITING,DP_PACKING,DP_PAUSING,DP_PAUSED,DP_RECONNECT} DropPhase;
typedef struct {uint64_t key,elapsed_ms;unsigned peer,kind;int percent;DropPhase phase;char name[160];} DropOperation;
typedef struct PeerDropPlan {LanServer peers[DROP_PEERS];size_t peers_n,count,first;bool yes,sim,changed,stop_host,ambiguous;
    unsigned demo_id;DropOperation ops[DROP_OPS];} PeerDropPlan;
static inline size_t drop_peer_index(const PeerDropPlan *p,const char *host){
    for(size_t i=0;i<p->peers_n;++i)if(!strcmp(p->peers[i].host,host))return i;
    return p->peers_n;
}
/* Sample identities are documentation-range addresses, never real LAN peers.
   The mask describes precisely the devices reviewed in the confirmation. */
static inline unsigned drop_demo_mask(const PeerDropPlan *p){
    static const char *hosts[]={"192.0.2.1","192.0.2.2","192.0.2.3"};
    unsigned mask=0;
    for(size_t i=0;i<p->peers_n;++i)
        for(unsigned j=0;j<3;++j)if(!strcmp(p->peers[i].host,hosts[j]))mask|=1u<<j;
    return mask;
}
static inline DropOperation *drop_append(PeerDropPlan *p,unsigned peer,unsigned kind,uint64_t key,const char *name){
    if(p->count>=DROP_OPS||peer>=p->peers_n)return NULL;
    DropOperation *op=&p->ops[p->count++];*op=(DropOperation){.peer=peer,.kind=kind,.key=key,.percent=-1};
    size_t n=0;if(name)while(n+1<sizeof(op->name)&&name[n]){op->name[n]=name[n];++n;}op->name[n]=0;return op;
}
static inline void drop_metrics(DropOperation *op,int percent,uint64_t elapsed_ms,DropPhase phase){
    if(!op)return;op->percent=percent<0?-1:percent>100?100:percent;op->elapsed_ms=elapsed_ms;op->phase=phase;
}
static inline bool drop_has(const PeerDropPlan *p,unsigned peer,unsigned kind,uint64_t key){
    for(size_t i=0;i<p->count;++i)if(p->ops[i].key==key&&p->ops[i].peer==peer&&p->ops[i].kind==kind)return true;
    return false;
}
static inline bool drop_equal(const PeerDropPlan *a,const PeerDropPlan *b){
    if(a->ambiguous!=b->ambiguous||a->count!=b->count)return false;
    for(size_t i=0;i<a->count;++i)if(!drop_has(b,a->ops[i].peer,a->ops[i].kind,a->ops[i].key))return false;
    return true;
}

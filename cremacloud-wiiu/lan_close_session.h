#ifndef CREAM_LAN_CLOSE_SESSION_H
#define CREAM_LAN_CLOSE_SESSION_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* In-memory close tombstones survive server stop/start for this app session.
 * The host generates a fresh challenge at retirement, never on heartbeat.
 * All accesses are serialized by the caller; no path is allowed to silently
 * consume the challenge on a retry or probe. Not an authentication protocol:
 * this is scoped to the existing LAN transport's address and device identity. */
typedef struct {
    uint32_t address;
    char name[80],type[24],challenge[64];
} LanClosedSession;
typedef struct {
    LanClosedSession rows[256];
    unsigned sequence;
} LanClosedSessions;

static LanClosedSession *lan_closed_find(LanClosedSessions *state,uint32_t address)
{
    if(!address)return NULL;
    for(unsigned i=0;i<256;++i)if(state->rows[i].address==address)return &state->rows[i];
    return NULL;
}
static bool lan_closed_remember(LanClosedSessions *state,uint32_t address,const char *name,const char *type,uint64_t now)
{
    if(!address)return false;
    LanClosedSession *row=lan_closed_find(state,address);
    if(row)return true; /* idempotent duplicate close never rotates the nonce */
    for(unsigned i=0;i<256;++i)if(!state->rows[i].address){
        row=&state->rows[i];break;
    }
    if(!row)return false;
    row->address=address;
    snprintf(row->name,sizeof(row->name),"%s",name);
    snprintf(row->type,sizeof(row->type),"%s",type);
    snprintf(row->challenge,sizeof(row->challenge),"wiiu-%llx-%u",(unsigned long long)now,++state->sequence);
    return true;
}
static bool lan_closed_reopen(LanClosedSessions *state,uint32_t address,const char *name,const char *type,const char *challenge)
{
    LanClosedSession *row=lan_closed_find(state,address);
    if(!row || !row->name[0] || !row->type[0] || !challenge || !challenge[0] ||
       strcmp(row->name,name)||strcmp(row->type,type)||strcmp(row->challenge,challenge))return false;
    memset(row,0,sizeof(*row));return true;
}
#endif

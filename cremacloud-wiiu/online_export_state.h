#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "cream_paths.h"

enum { ONLINE_PREPARE=1,ONLINE_COPY,ONLINE_VERIFY,ONLINE_PUBLISH,ONLINE_OK,ONLINE_FAILED,ONLINE_CANCELED };
typedef struct {
    bool valid,active_account;
    char name[64]; /* Exact relative output below ONLINE_DESTINATION_DIR. */
} OnlineExportReceipt;
#define ONLINE_DESTINATION_DIR "SD:" CREAM_CONFIG_DIR "/Online/"

static inline bool online_terminal(unsigned phase)
{
    return phase==ONLINE_OK || phase==ONLINE_FAILED || phase==ONLINE_CANCELED;
}
static inline bool online_cancel_allowed(unsigned phase,bool requested)
{
    return !requested && phase>=ONLINE_PREPARE && phase<ONLINE_PUBLISH;
}
/* Prepare the display path from the same generated identifier as the staged
 * directory. It becomes a receipt only after the validated rename succeeds. */
static inline bool online_receipt_prepare(OnlineExportReceipt *out,unsigned long long id,bool dumpling)
{
    memset(out,0,sizeof(*out));
    const int n=snprintf(out->name,sizeof(out->name),"Online-%llx%s",id,dumpling?"":"/Active-account.zip");
    if(n<=0 || n>=(int)sizeof(out->name))return false;
    out->active_account=!dumpling;
    return true;
}
static inline unsigned online_result_phase(bool ok,bool canceled)
{
    return ok?ONLINE_OK:canceled?ONLINE_CANCELED:ONLINE_FAILED;
}
typedef enum { ONLINE_ACTION_NONE,ONLINE_ACTION_CANCEL,ONLINE_ACTION_DISMISS } OnlineExportAction;
static inline OnlineExportAction online_export_action(unsigned phase,bool busy,bool done,bool pending_cancel,
                                                       bool tap_action,bool confirm,bool back)
{
    if(busy){
        /* A only acknowledges a finished result; it must not cancel a copy. */
        return !done && online_cancel_allowed(phase,pending_cancel) && (tap_action||back)
            ?ONLINE_ACTION_CANCEL:ONLINE_ACTION_NONE;
    }
    return online_terminal(phase)&&(tap_action||confirm||back)?ONLINE_ACTION_DISMISS:ONLINE_ACTION_NONE;
}

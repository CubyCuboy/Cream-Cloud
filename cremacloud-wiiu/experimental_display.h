#pragma once
#include <stdbool.h>
#include <stdio.h>

typedef enum {
    CC_ASYM_MIRROR=0, CC_ASYM_TV_STATUS=1, CC_ASYM_PAD_STATUS=2, CC_ASYM_MODE_COUNT
} CcAsymMode;
typedef struct {
    bool enabled;
    CcAsymMode mode;
} CcExperimentalPrefs;
enum { CC_ASYM_STATUS_TABS=2 };

static inline CcExperimentalPrefs cc_experimental_defaults(void)
{
    return (CcExperimentalPrefs){false,CC_ASYM_MIRROR};
}
static inline CcExperimentalPrefs cc_experimental_read(FILE *file)
{
    unsigned version=0,enabled=0,mode=0;
    char trailing;
    if(!file||fscanf(file,"%u %u %u %c",&version,&enabled,&mode,&trailing)!=3||
       version!=1||enabled>1||mode>=CC_ASYM_MODE_COUNT)
        return cc_experimental_defaults();
    return (CcExperimentalPrefs){enabled!=0,enabled?(CcAsymMode)mode:CC_ASYM_MIRROR};
}
static inline bool cc_experimental_write(FILE *file,CcExperimentalPrefs p)
{
    if(!file||p.mode>=CC_ASYM_MODE_COUNT)return false;
    return fprintf(file,"1 %u %u\n",p.enabled?1u:0u,p.enabled?(unsigned)p.mode:0u)>0;
}
static inline void cc_experimental_toggle(CcExperimentalPrefs *p)
{
    p->enabled=!p->enabled;
    if(!p->enabled)p->mode=CC_ASYM_MIRROR;
}
static inline bool cc_asym_cycle(CcExperimentalPrefs *p)
{
    if(!p->enabled)return false;
    p->mode=(CcAsymMode)((p->mode+1)%CC_ASYM_MODE_COUNT);
    return true;
}
static inline CcAsymMode cc_asym_route(CcExperimentalPrefs p,bool dual_outputs,bool blocked,bool supported_scope)
{
    return p.enabled&&dual_outputs&&!blocked&&supported_scope&&p.mode<CC_ASYM_MODE_COUNT?p.mode:CC_ASYM_MIRROR;
}
static inline unsigned cc_asym_tab(unsigned current,int direction)
{
    if(current>=CC_ASYM_STATUS_TABS)current=0;
    if(direction<0)return (current+CC_ASYM_STATUS_TABS-1)%CC_ASYM_STATUS_TABS;
    if(direction>0)return (current+1)%CC_ASYM_STATUS_TABS;
    return current;
}

#pragma once
typedef struct { unsigned group; const char *name,*author,*license,*url; } CcCredit;
static const CcCredit cc_credits[]={
#include "credits_catalog.inc"
};
#define CC_CREDITS_COUNT (sizeof(cc_credits)/sizeof(cc_credits[0]))

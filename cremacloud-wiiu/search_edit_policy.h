#pragma once
#include <stdbool.h>
#include <string.h>

/* Empty search is a reset, not a search submission. Cancelling a nonempty
 * edit still keeps the last committed query. Whitespace alone is empty. */
typedef enum { CC_SEARCH_KEEP, CC_SEARCH_CLEAR, CC_SEARCH_APPLY } CcSearchEdit;
static inline bool cc_search_blank(const char *s){
    if(!s)return true;
    while(*s==' '||*s=='\t'||*s=='\r'||*s=='\n')++s;
    return !*s;
}
static inline CcSearchEdit cc_search_resolve(const char *committed,const char *draft,bool submit){
    if(cc_search_blank(draft))return cc_search_blank(committed)?CC_SEARCH_KEEP:CC_SEARCH_CLEAR;
    return submit?CC_SEARCH_APPLY:CC_SEARCH_KEEP;
}

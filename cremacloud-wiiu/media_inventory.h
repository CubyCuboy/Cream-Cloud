#ifndef CREAM_MEDIA_INVENTORY_H
#define CREAM_MEDIA_INVENTORY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "media.h"
/* One worker inventory, no additional SD I/O from paint/hit testing. The
 * candidate budget is bounded; unresolved larger collections show ... rather
 * than a misleading double-count for paired captures. */
enum { MEDIA_COUNTER_CANDIDATES=512 };
typedef struct {
    char stem[600];
    int64_t date;
    MediaScreen screen;
} MediaCounterCapture;
typedef struct {
    size_t totals[3][MEDIA_FILTER_COUNT];
    bool uncertain_captures;
} MediaCounterTotals;
typedef struct {
    MediaCounterTotals counts;
    size_t candidate_count;
    MediaCounterCapture candidate[MEDIA_COUNTER_CANDIDATES];
} MediaCounterScan;
static void media_counter_reset(MediaCounterScan *scan)
{
    memset(&scan->counts,0,sizeof(scan->counts));
    scan->candidate_count=0;
}
static void media_counter_add(MediaCounterScan *scan,bool received,unsigned type,
                              const MediaItem *item,size_t prefix)
{
    if(type==MEDIA_ANY || type>=MEDIA_FILTER_COUNT)return;
    const MediaSource src=received?MEDIA_SOURCE_RECEIVED:MEDIA_SOURCE_CAPTURES;
    ++scan->counts.totals[MEDIA_SOURCE_ALL][MEDIA_ANY];
    ++scan->counts.totals[MEDIA_SOURCE_ALL][type];
    ++scan->counts.totals[src][MEDIA_ANY];
    ++scan->counts.totals[src][type];
    if(received || type!=MEDIA_PHOTOS || item->screen==MEDIA_SCREEN_NONE || !prefix ||
       prefix>=sizeof(scan->candidate[0].stem) || item->date<=0)return;
    if(scan->candidate_count>=MEDIA_COUNTER_CANDIDATES){scan->counts.uncertain_captures=true;return;}
    MediaCounterCapture *c=&scan->candidate[scan->candidate_count++];
    memcpy(c->stem,item->path,prefix);c->stem[prefix]=0;
    c->screen=item->screen;c->date=item->date;
}
static bool media_counter_pair(const MediaCounterCapture *tv,const MediaCounterCapture *drc)
{
    if(tv->screen!=MEDIA_SCREEN_TV || drc->screen!=MEDIA_SCREEN_DRC ||
       strcmp(tv->stem,drc->stem))return false;
    const uint64_t a=(uint64_t)tv->date,b=(uint64_t)drc->date;
    return (a>b?a-b:b-a)<=2;
}
static void media_counter_finish(MediaCounterScan *scan)
{
    if(scan->counts.uncertain_captures)return;
    const size_t n=scan->candidate_count;
    for(size_t i=0;i<n;++i){
        const MediaCounterCapture *tv=&scan->candidate[i];
        if(tv->screen!=MEDIA_SCREEN_TV)continue;
        size_t match=0,matches=0;
        for(size_t j=0;j<n;++j)if(media_counter_pair(tv,&scan->candidate[j])){
            ++matches;match=j;if(matches>1)break;
        }
        if(matches!=1)continue;
        size_t reverse=0;
        for(size_t j=0;j<n;++j)if(media_counter_pair(&scan->candidate[j],&scan->candidate[match])){
            ++reverse;if(reverse>1)break;
        }
        if(reverse==1){
            --scan->counts.totals[MEDIA_SOURCE_ALL][MEDIA_ANY];
            --scan->counts.totals[MEDIA_SOURCE_ALL][MEDIA_PHOTOS];
            --scan->counts.totals[MEDIA_SOURCE_CAPTURES][MEDIA_ANY];
            --scan->counts.totals[MEDIA_SOURCE_CAPTURES][MEDIA_PHOTOS];
        }
    }
}
static bool media_counter_get(const MediaCounterTotals *totals,MediaSource source,unsigned filter,size_t *count)
{
    if((unsigned)source>MEDIA_SOURCE_CAPTURES || filter>=MEDIA_FILTER_COUNT || !count)return false;
    if(totals->uncertain_captures && source!=MEDIA_SOURCE_RECEIVED &&
       (filter==MEDIA_ANY || filter==MEDIA_PHOTOS))return false;
    *count=totals->totals[source][filter];return true;
}
#endif

#pragma once
#include <stdbool.h>

/* The requested Cloud workspace is one scene while Drive resolves its actual
 * page, list and account data. These IDs are independent of backend pages. */
enum { CLOUD_WORKSPACE_SCENE=57, CLOUD_ENTRANCE_TRANSITION=12, CLOUD_ENTRANCE_MS=220 };
enum { CLOUD_SKELETON_LIMIT=24 };

static inline bool cloud_workspace_scene(bool workspace,bool blocked,bool detail,bool listing)
{
    return workspace&&!blocked&&(!detail||listing);
}
static inline bool cloud_workspace_wait(bool workspace,bool linked,bool current_page,bool listing)
{
    return workspace&&linked&&(!current_page||listing);
}
/* Freeze the rendered destination during its entrance, accumulating the
 * latest real model updates. A cancel or the terminal frame flushes them. */
static inline bool cloud_entrance_repaint(bool active,bool safe,unsigned elapsed,bool redraw,bool *pending)
{
    if(active&&safe&&elapsed<CLOUD_ENTRANCE_MS){
        *pending|=redraw;
        return false;
    }
    const bool repaint=redraw||*pending;
    *pending=false;
    return repaint;
}
static inline unsigned cloud_entrance_old_alpha(unsigned elapsed)
{
    if(elapsed>=CLOUD_ENTRANCE_MS)return 0;
    const unsigned rest=CLOUD_ENTRANCE_MS-elapsed,d=CLOUD_ENTRANCE_MS;
    /* Integer smoothstep, all screen pixels use exactly the same alpha. */
    return 255u*rest*rest*(3u*d-2u*rest)/(d*d*d);
}

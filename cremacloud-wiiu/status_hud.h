#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "appearance_theme.h"

static inline bool status_clock_text(unsigned mode,unsigned hour,unsigned minute,
                                    bool valid,char time[8],char meridiem[3])
{
    time[0]=meridiem[0]=0;
    if(!valid || hour>=24 || minute>=60 || mode>=CLOCK_HIDDEN)return false;
    if(mode==CLOCK_12H) {
        const unsigned display=hour%12?hour%12:12;
        snprintf(time,8,"%u:%02u",display,minute);
        snprintf(meridiem,3,"%s",hour<12?"AM":"PM");
    } else snprintf(time,8,"%02u:%02u",hour,minute);
    return true;
}

/* Keep battery information categorical. An unknown/out-of-range sample
 * is never displayed as empty, full or an invented percentage. */
static inline int status_battery_segments(unsigned level,unsigned max,bool valid)
{
    if(!valid || !max || level>max)return -1;
    return (int)(((uint64_t)level*4u+max-1u)/max);
}

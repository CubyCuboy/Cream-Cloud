#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
/* Independent preference: the absence of this file preserves 1.4 rendering. */
static inline bool cc_performance_read(FILE *f){
    char line[64],extra;
    if(!f||!fgets(line,sizeof line,f))return false;
    return (!strcmp(line,"CC-PERFORMANCE-1 1\n")||!strcmp(line,"CC-PERFORMANCE-1 1"))&&fread(&extra,1,1,f)==0&&!ferror(f);
}
static inline bool cc_performance_write(FILE *f,bool on){
    return f&&fprintf(f,"CC-PERFORMANCE-1 %u\n",on?1u:0u)>0;
}
static inline unsigned cc_ambient_interval(bool performance,unsigned standard){
    return performance?standard*2u:standard;
}
/* Changes to the simulated probe are separate from animation frames. */
static inline unsigned cc_preview_probe_phase(unsigned elapsed,unsigned ack,unsigned end){
    return elapsed>=end?3u:elapsed>=ack?2u:1u;
}
static inline bool cc_preview_periodic(unsigned scenario,unsigned level,bool links,bool pinned){
    return scenario>=2u&&(!level||!links||pinned);
}

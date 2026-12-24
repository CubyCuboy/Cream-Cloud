#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { uint32_t held;uint64_t next; } NavRepeat;
static inline uint32_t nav_repeat(NavRepeat *r,uint32_t held,uint32_t edge,uint64_t now,bool enabled){
    if(!enabled||!held||(held&(held-1))){*r=(NavRepeat){0};return 0;}
    if(r->held!=held){r->held=held;r->next=now+280;return 0;}
    if(edge&held){r->next=now+280;return 0;}
    if(now<r->next)return 0;
    r->next=now+92;return held;
}

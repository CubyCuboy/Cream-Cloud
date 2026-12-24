#pragma once
#include <stdbool.h>
/* Resolve one dedicated LAN action. X (Wiimote 1) is always Probe all; R
   (Wiimote 2) is always Find. A direct touch/IR/keyboard focus activation
   owns the action instead of leaking a simultaneous physical shortcut. */
static inline int lan_screen_command(int hit,bool probe,bool find,bool host,bool hosting){
    if(hit!=UI_NONE)return hit;
    if(probe)return UI_TEST_ALL;
    if(find)return UI_SEARCH;
    if(host)return hosting?UI_STOP:UI_HOST;
    return UI_NONE;
}

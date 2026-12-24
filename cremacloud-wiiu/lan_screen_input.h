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


/* Focus order follows the actual top row (host/find/manual IP), IP toggle,
 * topology and footer. Hidden/unavailable actions are never focused. */
static inline bool lan_focus_available(unsigned action,unsigned peers,bool any_link,bool selected_link,bool private_ip)
{
    return action==4||action==1||action==5||(!private_ip&&action==6)||
        (peers&&action==0)||(any_link&&action==2)||(selected_link&&action==3);
}
static inline unsigned lan_focus_step(unsigned current,int horizontal,int vertical,
    unsigned peers,bool any_link,bool selected_link,bool private_ip)
{
    static const unsigned order[]={4,1,5,6,0,2,3};
    if(!lan_focus_available(current,peers,any_link,selected_link,private_ip))current=4;
    if(vertical){
        if(current==0)return vertical<0?4:any_link?2:4;
        if(current==2||current==3)return peers?0:4;
        return peers?0:current;
    }
    if(!horizontal)return current;
    unsigned index=0;while(index<7&&order[index]!=current)++index;
    for(unsigned step=1;step<=7;++step){
        const unsigned candidate=order[(index+(horizontal<0?7-step:step))%7];
        if(lan_focus_available(candidate,peers,any_link,selected_link,private_ip))return candidate;
    }
    return current;
}
static inline int lan_focus_command(unsigned focus,bool hosting)
{
    const int actions[]={UI_NONE,UI_SEARCH,UI_TEST_ALL,UI_DROP_LINK,hosting?UI_STOP:UI_HOST,UI_LAN_IP,UI_LAN_SHOW_IP};
    return focus<7?actions[focus]:UI_NONE;
}

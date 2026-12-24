#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include "cream_paths.h"

/* Opt-in controller disconnect is performed just once after the application
 * actually closes its own LCD. Never shut down the console or GamePad, and
 * require GamePad or another controller to remain available for explicit
 * disconnect. WPADDisconnect does not promise electrical power-off. */
static inline bool rest_controller_auto_allowed(bool enabled,bool lcd_off,bool gamepad_live,bool obstructed)
{return enabled&&lcd_off&&gamepad_live&&!obstructed;}
static inline bool rest_controller_single_allowed(unsigned mask,unsigned channel,bool gamepad_live,bool screen_live)
{return screen_live&&channel<4&&(mask&(1u<<channel))&&
    (gamepad_live||(mask&~(1u<<channel))!=0);}
static inline bool rest_disconnect_preference(const char *mount)
{
    if(!mount||!*mount)return false;
    char path[440];int n=snprintf(path,sizeof path,"%s" CREAM_CONFIG_DIR "/rest-controllers.cfg",mount);
    if(n<=0||(size_t)n>=sizeof path)return false;
    FILE *f=fopen(path,"r");if(!f){char backup[450];snprintf(backup,sizeof backup,"%s.bak",path);f=fopen(backup,"r");}
    if(!f)return false;
    unsigned enabled=0;char extra;
    bool ok=fscanf(f,"%u %c",&enabled,&extra)==1&&enabled==1;
    fclose(f);return ok;
}
static inline bool rest_save_disconnect_preference(const char *mount,bool enabled)
{
    if(!mount||!*mount)return false;
    char path[440],tmp[450],bak[450];int n=snprintf(path,sizeof path,"%s" CREAM_CONFIG_DIR "/rest-controllers.cfg",mount);
    if(n<=0||(size_t)n>=sizeof path)return false;
    snprintf(tmp,sizeof tmp,"%s.tmp",path);snprintf(bak,sizeof bak,"%s.bak",path);
    FILE *f=fopen(tmp,"w");if(!f)return false;
    bool ok= fprintf(f,"%u\n",enabled?1u:0u)>0;
    if(fclose(f)!=0||!ok)return false;
    if(rename(tmp,path)==0)return true;
    f=fopen(path,"r");if(!f)return false;fclose(f);
    remove(bak);
    if(rename(path,bak)!=0)return false;
    if(rename(tmp,path)==0){remove(bak);return true;}
    (void)rename(bak,path);return false;
}

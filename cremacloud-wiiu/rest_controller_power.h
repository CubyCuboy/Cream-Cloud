#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include "cream_paths.h"
#include "controller_hotplug.h"

/* Opt-in controller disconnect is performed just once after the application
 * actually closes its own LCD. Never shut down the console or GamePad, and
 * require GamePad or another controller to remain available for explicit
 * disconnect. WPADDisconnect does not promise electrical power-off. */
static inline bool rest_controller_auto_allowed(bool enabled,bool lcd_off,bool gamepad_live,bool obstructed)
{return enabled&&lcd_off&&gamepad_live&&!obstructed;}
static inline bool rest_controller_single_allowed(unsigned mask,unsigned channel,bool gamepad_live,bool screen_live)
{return screen_live&&channel<4&&(mask&(1u<<channel))&&
    (gamepad_live||(mask&~(1u<<channel))!=0);}
enum { REST_POWER_ALL=5,REST_POWER_KEEP=6,REST_POWER_LCD=7,REST_POWER_PREFERRED=8,
       REST_KEEP_GAMEPAD=0,REST_KEEP_UNSELECTED=5 };
/* The settings LCD action requires an explicit Rest consent. A newly opened
 * prompt defaults to No. Back wins over accept; a directional edge only moves
 * focus, so mixed events cannot approve a mode change accidentally. */
typedef enum { REST_LCD_WAIT, REST_LCD_DECLINE, REST_LCD_ENTER } RestLcdConsent;
static inline RestLcdConsent rest_lcd_consent(bool *yes,bool left,bool right,
        bool accept,bool back,bool touch_yes,bool touch_no){
    if(back||touch_no)return REST_LCD_DECLINE;
    if(touch_yes)return REST_LCD_ENTER;
    if(left||right){if(left!=right)*yes=right;return REST_LCD_WAIT;}
    if(accept)return *yes?REST_LCD_ENTER:REST_LCD_DECLINE;
    return REST_LCD_WAIT;
}
/* Rest entrance is a separate opt-in from the manual LCD prompt.
 * GamePad cannot be electrically switched off here. An external selection
 * must still be the same connected input episode, never a reused slot. */
static inline bool rest_entry_keeper_valid(unsigned keeper,uint32_t generation,unsigned mask,
        bool gamepad,const CcPadEpisode pads[4],const uint64_t seen[4],uint64_t now){
    if(keeper==REST_KEEP_GAMEPAD)return gamepad;
    if(keeper>4||!(mask&(1u<<(keeper-1))))return false;
    return cc_pad_recent(&pads[keeper-1],generation,seen[keeper-1],now);
}
static inline bool rest_remaining_input(unsigned mask,unsigned drop,bool gamepad,
        const CcPadEpisode pads[4],const uint64_t seen[4],uint64_t now){
    if(gamepad)return true;
    for(unsigned i=0;i<4;++i)if((mask&~drop&(1u<<i))&&
        cc_pad_recent(&pads[i],pads[i].generation,seen[i],now))return true;
    return false;
}
static inline unsigned rest_entry_plan(bool enabled,unsigned keeper,uint32_t generation,unsigned mask,
        bool gamepad,const CcPadEpisode pads[4],const uint64_t seen[4],uint64_t now,bool obstructed){
    if(!enabled||obstructed||(mask&~15u)||
        !rest_entry_keeper_valid(keeper,generation,mask,gamepad,pads,seen,now))return 0;
    return keeper==REST_KEEP_GAMEPAD?mask:mask&~(1u<<(keeper-1));
}

/* A plan is bounded to the displayed compatible mask and retains a recoverable
 * controller. Keeping an external never claims the GamePad itself is powered
 * off: WPADDisconnect only detaches selected external channels. */
static inline bool rest_controller_plan(unsigned action,unsigned mask,int keep,bool gamepad,bool screen_live,unsigned *drop){
    if(!drop||!screen_live||(mask&~15u))return false;
    *drop=0;
    if(action>=1&&action<=4){
        if(!rest_controller_single_allowed(mask,action-1,gamepad,screen_live))return false;
        *drop=1u<<(action-1);return true;
    }
    if(action==REST_POWER_ALL){
        if(!gamepad||!mask)return false;*drop=mask;return true;
    }
    if(action==REST_POWER_KEEP){
        if(keep<0||keep>=4||!(mask&(1u<<(unsigned)keep)))return false;
        *drop=mask&~(1u<<(unsigned)keep);return *drop!=0;
    }
    return action==REST_POWER_LCD&&gamepad;
}
static inline uint32_t rest_controller_signature(unsigned mask,unsigned nunchuk,const unsigned kinds[4]){
    uint32_t s=(mask&15u)|((nunchuk&15u)<<4);
    for(unsigned i=0;i<4;++i)s|=(kinds[i]&7u)<<(8+3*i);
    return s;
}
static inline bool rest_read_power_bool(const char *mount,const char *filename)
{
    if(!mount||!*mount)return false;
    char path[440];int n=snprintf(path,sizeof path,"%s" CREAM_CONFIG_DIR "/%s",mount,filename);
    if(n<=0||(size_t)n>=sizeof path)return false;
    FILE *f=fopen(path,"r");if(!f){char backup[450];snprintf(backup,sizeof backup,"%s.bak",path);f=fopen(backup,"r");}
    if(!f)return false;
    unsigned enabled=0;char extra;
    bool ok=fscanf(f,"%u %c",&enabled,&extra)==1&&enabled==1;
    fclose(f);return ok;
}
static inline bool rest_write_power_value(const char *mount,const char *filename,unsigned value)
{
    if(!mount||!*mount)return false;
    char path[440],tmp[450],bak[450];int n=snprintf(path,sizeof path,"%s" CREAM_CONFIG_DIR "/%s",mount,filename);
    if(n<=0||(size_t)n>=sizeof path)return false;
    snprintf(tmp,sizeof tmp,"%s.tmp",path);snprintf(bak,sizeof bak,"%s.bak",path);
    FILE *f=fopen(tmp,"w");if(!f)return false;
    bool ok= fprintf(f,"%u\n",value)>0;
    if(fclose(f)!=0||!ok)return false;
    if(rename(tmp,path)==0)return true;
    f=fopen(path,"r");if(!f)return false;fclose(f);
    remove(bak);
    if(rename(path,bak)!=0)return false;
    if(rename(tmp,path)==0){remove(bak);return true;}
    (void)rename(bak,path);return false;
}

static inline bool rest_write_power_bool(const char *mount,const char *filename,bool enabled)
{return rest_write_power_value(mount,filename,enabled?1u:0u);}
static inline void rest_entry_preference(const char *mount,bool *enabled,unsigned *keeper){
    *enabled=false;*keeper=REST_KEEP_UNSELECTED;
    if(!mount||!*mount)return;
    char path[440];int n=snprintf(path,sizeof path,"%s" CREAM_CONFIG_DIR "/rest-entry.cfg",mount);
    if(n<=0||(size_t)n>=sizeof path)return;
    FILE *f=fopen(path,"r");if(!f){char bak[450];snprintf(bak,sizeof bak,"%s.bak",path);f=fopen(bak,"r");}
    if(!f)return;
    unsigned value=0;char extra;bool ok=fscanf(f,"%u %c",&value,&extra)==1&&value<=3;fclose(f);
    if(ok){*enabled=(value&2)!=0;if(value&1)*keeper=REST_KEEP_GAMEPAD;}
}
static inline bool rest_save_entry_preference(const char *mount,bool enabled,unsigned keeper){
    /* Physical external identity cannot be proved across a process restart.
       Keep the opt-in, but require re-selection instead of choosing a
       different controller or disconnecting all others on a reused slot. */
    return rest_write_power_value(mount,"rest-entry.cfg",(enabled?2u:0u)|(keeper==REST_KEEP_GAMEPAD?1u:0u));
}
static inline bool rest_disconnect_preference(const char *mount)
{return rest_read_power_bool(mount,"rest-controllers.cfg");}
static inline bool rest_save_disconnect_preference(const char *mount,bool enabled)
{return rest_write_power_bool(mount,"rest-controllers.cfg",enabled);}
static inline bool rest_sensor_preference(const char *mount)
{return rest_read_power_bool(mount,"sensor-bar.cfg");}
static inline bool rest_save_sensor_preference(const char *mount,bool enabled)
{return rest_write_power_bool(mount,"sensor-bar.cfg",enabled);}

/* WUT exposes a setter but no getter. Never issue OFF automatically: the
 * pre-existing emitter state is not observable. Opt-in sends ON once per
 * connected episode, including after a GamePad or Wii Remote reconnect. */
typedef struct {bool attempted;} RestSensorAuto;
enum { REST_SENSOR_DISABLED,REST_SENSOR_WAITING,REST_SENSOR_REQUESTED,REST_SENSOR_FAILED };
static inline bool rest_sensor_should_enable(RestSensorAuto *state,bool enabled,bool gamepad,bool remote)
{
    if(!enabled||!gamepad||!remote){state->attempted=false;return false;}
    if(state->attempted)return false;
    state->attempted=true;return true;
}

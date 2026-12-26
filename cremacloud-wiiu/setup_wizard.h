#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "cream_paths.h"
#include "input_preferences.h"
#include "wallpaper_options.h"
#include "appearance_theme.h"
#include "settings_spacing.h"
#include "cloud_zone.h"

/* Isolated staged settings. Nothing in this model opens a socket or alters user data. */
enum { UI_SETUP_SETTINGS_TILE=12, SETUP_LANGUAGE=0, SETUP_APPEARANCE, SETUP_PRIVACY, SETUP_CONTROLS, SETUP_DRIVE, SETUP_LAN, SETUP_NOTIFICATIONS, SETUP_REVIEW, SETUP_PAGES, SETUP_WELCOME=SETUP_PAGES };
typedef struct { unsigned lang,theme,dark,drawer,solid,private_ips,live,hover,reduce,button_style,quiet_notifications; InputPrefs input; bool input_staged; unsigned grid,clock,tv; bool display_staged; unsigned wallpaper, pattern; CloudZonePreference cloud_zone;unsigned wallpaper_intensity,pattern_intensity,music_theme; unsigned update_auto,notice_popups,notice_music; bool notices_staged; } SetupOptions;
typedef struct {
    SetupOptions prefs; unsigned step,focus,error; bool active,first,contact,auth_attempt;
    uint64_t welcome_at; unsigned welcome_frame; int control_scroll,appearance_scroll; bool scroll_grip;
    unsigned scroll_source;int tap_choice;
    /* Ephemeral results only: no peer identities or test state enter the SD draft. */
    unsigned lan_state,lan_count,lan_selected; int lan_ms; char lan_name[80];
} SetupWizard;
enum { SETUP_LAN_IDLE,SETUP_LAN_SCANNING,SETUP_LAN_FOUND,SETUP_LAN_EMPTY,SETUP_LAN_PINGING,SETUP_LAN_PING_OK,SETUP_LAN_PING_FAILED,SETUP_LAN_START_FAILED };
enum { SETUP_FRESH,SETUP_RESUME,SETUP_EXISTING };
static inline bool setup_valid(SetupOptions o){
    return o.lang<3 && o.theme<7 && o.dark<2 && o.drawer<2 && o.solid<MATERIAL_COUNT && o.private_ips<2 && o.live<2 && o.hover<3 && o.reduce<2 && o.button_style<3 && o.quiet_notifications<2 && (!o.input_staged || input_prefs_valid(o.input)) && o.grid<2 && o.clock<3 && o.tv<3 && o.wallpaper<WALLPAPER_COUNT && o.pattern<PANEL_PATTERN_COUNT && cloud_zone_valid(o.cloud_zone) && o.wallpaper_intensity<DECOR_INTENSITY_COUNT && o.pattern_intensity<DECOR_INTENSITY_COUNT && o.music_theme<=THEME_COUNT && o.update_auto<2 && o.notice_popups<2 && o.notice_music<2;
}
static inline int setup_path(char *out,size_t cap,const char *m,const char *name){
    int n=m&&*m?snprintf(out,cap,"%s" CREAM_CONFIG_DIR "/%s",m,name):-1;return n>0 && (size_t)n<cap;
}
static inline bool setup_exists(const char *m,const char *name){
    char p[512]; if(!setup_path(p,sizeof p,m,name))return false; FILE *f=fopen(p,"rb");if(!f)return false;fclose(f);return true;
}
static inline bool setup_load_file(const char *m,const char *name,SetupWizard *w){
    char p[512],line[384],extra; SetupOptions o={0};o.cloud_zone=cloud_zone_default();unsigned step=0;
    if(!setup_path(p,sizeof p,m,name))return false;FILE *f=fopen(p,"rb");if(!f)return false;
    bool ok=false;
    if(fgets(line,sizeof line,f)){
        const bool modern=!strncmp(line,"CCSETUP10 ",10);
        if(modern){
            unsigned touch=0,staged=0;
            ok=sscanf(line,"CCSETUP10 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&o.grid,&o.clock,&o.tv,&o.wallpaper,&o.pattern,&o.cloud_zone.zone,&o.cloud_zone.offset,&o.wallpaper_intensity,&o.pattern_intensity,&o.music_theme,&o.update_auto,&o.notice_popups,&o.notice_music,&staged,&extra)==34 && touch<2 && staged<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=o.display_staged=true;o.notices_staged=staged!=0;
        }else if(!strncmp(line,"CCSETUP9 ",9)){
            unsigned touch=0;
            ok=sscanf(line,"CCSETUP9 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&o.grid,&o.clock,&o.tv,&o.wallpaper,&o.pattern,&o.cloud_zone.zone,&o.cloud_zone.offset,&o.wallpaper_intensity,&o.pattern_intensity,&o.music_theme,&extra)==30 && touch<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=o.display_staged=true;
        }else if(!strncmp(line,"CCSETUP8 ",9)){
            unsigned touch=0;
            ok=sscanf(line,"CCSETUP8 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&o.grid,&o.clock,&o.tv,&o.wallpaper,&o.pattern,&o.cloud_zone.zone,&o.cloud_zone.offset,&o.wallpaper_intensity,&o.pattern_intensity,&extra)==29 && touch<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=o.display_staged=true;
        }else if(!strncmp(line,"CCSETUP7 ",9)){
            unsigned touch=0;
            ok=sscanf(line,"CCSETUP7 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&o.grid,&o.clock,&o.tv,&o.wallpaper,&o.pattern,&o.cloud_zone.zone,&o.cloud_zone.offset,&extra)==27 && touch<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=o.display_staged=true;
        }else if(!strncmp(line,"CCSETUP6 ",9)){
            unsigned touch=0;
            ok=sscanf(line,"CCSETUP6 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&o.grid,&o.clock,&o.tv,&o.wallpaper,&o.pattern,&extra)==25 && touch<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=o.display_staged=true;
        }else if(!strncmp(line,"CCSETUP5 ",9)){
            unsigned touch=0;
            ok=sscanf(line,"CCSETUP5 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&o.grid,&o.clock,&o.tv,&o.wallpaper,&extra)==24 && touch<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=o.display_staged=true;
        }else if(!strncmp(line,"CCSETUP4 ",9)){
            unsigned touch=0;
            ok=sscanf(line,"CCSETUP4 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&o.grid,&o.clock,&o.tv,&extra)==23 && touch<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=o.display_staged=true;
        }else if(!strncmp(line,"CCSETUP3 ",9)){
            unsigned touch=0;
            ok=sscanf(line,"CCSETUP3 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&touch,&o.input.pointer_size,&o.input.pointer_trail,&o.input.pointer_light,&o.input.touch_trail,&o.input.touch_click,&o.input.touch_hold,&o.input.touch_vibration,&extra)==20 && touch<2;
            o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;o.input.touch_enabled=touch!=0;o.input_staged=true;
        }else if(!strncmp(line,"CCSETUP2 ",9))
            ok=sscanf(line,"CCSETUP2 %u %u %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&o.button_style,&o.quiet_notifications,&extra)==12;
        else
            ok=sscanf(line,"CCSETUP1 %u %u %u %u %u %u %u %u %u %u %c",&step,&o.lang,&o.theme,&o.dark,&o.drawer,&o.solid,&o.private_ips,&o.live,&o.hover,&o.reduce,&extra)==10;
        if(!o.input_staged){
            /* Old five-page drafts: reopen the newly split controls before Drive/review. */
            if(step>=2 && step<5)step=SETUP_PRIVACY;else if(step>=5)ok=false;
            o.input=input_defaults();o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;
            o.input_staged=true;
        }
        /* v1.4 review was index 5. Resume there rather than interpreting it
           as the newly inserted LAN page. Older drafts never staged notices. */
        if(!modern){if(step==5)step=SETUP_REVIEW;else if(step>5)ok=false;}
        ok=ok && step<SETUP_PAGES && setup_valid(o);
    }
    fclose(f); if(ok){w->step=step;w->prefs=o;}return ok;
}
static inline bool setup_done(const char *m){
    char p[512],l[24]; if(!setup_path(p,sizeof p,m,"setup.done"))return false;
    FILE *f=fopen(p,"rb");if(!f)return false;bool ok=fgets(l,sizeof l,f)&&!strcmp(l,"CCSETUP-DONE-1\n");fclose(f);return ok;
}
static inline unsigned setup_probe(const char *m,SetupWizard *w){
    if(setup_done(m))return SETUP_EXISTING;
    if(setup_load_file(m,"setup.draft",w)||setup_load_file(m,"setup.previous",w))return SETUP_RESUME;
    if(setup_exists(m,"setup.draft")||setup_exists(m,"setup.previous"))return SETUP_FRESH;
    /* Called BEFORE creation or rotation of runtime.log. Empty directories, the presence of
       the WUHB, and stock assets are not proof someone already used the app. */
    static const char *const proof[]={"runtime.log","runtime-previous.log","language.cfg","theme.cfg","controles.cfg","levels.cfg","music.cfg","lan-reglas.txt","drive-session"};
    for(unsigned i=0;i<sizeof(proof)/sizeof(*proof);++i)if(setup_exists(m,proof[i]))return SETUP_EXISTING;
    return SETUP_FRESH;
}
static inline bool setup_store(const char *m,const SetupWizard *w,bool done){
    char p[512],tmp[512],prev[512];if(!setup_path(p,sizeof p,m,done?"setup.done":"setup.draft")||
       !setup_path(tmp,sizeof tmp,m,"setup.tmp")||!setup_path(prev,sizeof prev,m,"setup.previous"))return false;
    if(done && setup_done(m))return true;
    FILE *f=fopen(tmp,"wb");if(!f)return false; SetupOptions o=w->prefs;
    if(!o.input_staged){o.input=input_defaults();o.input.style=(ControllerStyle)o.button_style;o.input.hover=o.hover;}
    bool ok=done?fputs("CCSETUP-DONE-1\n",f)>=0:fprintf(f,"CCSETUP10 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u\n",w->step,o.lang,o.theme,o.dark,o.drawer,o.solid,o.private_ips,o.live,o.hover,o.reduce,o.button_style,o.quiet_notifications,(unsigned)o.input.touch_enabled,o.input.pointer_size,o.input.pointer_trail,o.input.pointer_light,o.input.touch_trail,o.input.touch_click,o.input.touch_hold,o.input.touch_vibration,o.grid,o.clock,o.tv,o.wallpaper,o.pattern,o.cloud_zone.zone,o.cloud_zone.offset,o.wallpaper_intensity,o.pattern_intensity,o.music_theme,o.update_auto,o.notice_popups,o.notice_music,(unsigned)o.notices_staged)>0;
    if(fclose(f))ok=false;if(!ok){remove(tmp);return false;}
    if(rename(tmp,p)){if(done){remove(p);if(rename(tmp,p)){remove(tmp);return false;}}
        else{remove(prev);bool old=rename(p,prev)==0;if(rename(tmp,p)){if(old)rename(prev,p);remove(tmp);return false;}}}
    if(done){if(setup_path(p,sizeof p,m,"setup.draft"))remove(p);remove(prev);}return true;
}
/* Visual document order, shared by settings and the staged wizard. */
static const unsigned control_document_order[]={CONTROL_WIIU,CONTROL_XBOX,CONTROL_PS4,CONTROL_TOUCH_OPTION,CONTROL_REDUCE_MOTION,CONTROL_TOUCH_TRAIL,CONTROL_TOUCH_CLICK,CONTROL_TOUCH_HOLD,CONTROL_TOUCH_VIBRATION,CONTROL_POINTER_SIZE,CONTROL_POINTER_TRAIL,CONTROL_POINTER_LIGHT,CONTROL_HOVER};
enum { SETTINGS_SECTION_H=36, CONTROL_DOC_H=280,
       CONTROL_STYLE_HEADING=SETTINGS_PAD,CONTROL_STYLE_TOP=CONTROL_STYLE_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,CONTROL_STYLE_H=69,
       CONTROL_ACCESS_HEADING=CONTROL_STYLE_TOP+CONTROL_STYLE_H+SETTINGS_PAD,CONTROL_ACCESS_TOP=CONTROL_ACCESS_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,
       CONTROL_OPTION_H=58,CONTROL_ROW_STEP=CONTROL_OPTION_H+14,
       CONTROL_STYLUS_HEADING=CONTROL_ACCESS_TOP+CONTROL_ROW_STEP+CONTROL_OPTION_H+SETTINGS_PAD,CONTROL_STYLUS_TOP=CONTROL_STYLUS_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,
       CONTROL_REMOTE_HEADING=CONTROL_STYLUS_TOP+CONTROL_ROW_STEP+CONTROL_OPTION_H+SETTINGS_PAD,CONTROL_REMOTE_TOP=CONTROL_REMOTE_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,
       CONTROL_DOC_END=CONTROL_REMOTE_TOP+CONTROL_ROW_STEP+CONTROL_OPTION_H+SETTINGS_PAD,CONTROL_DOC_RANGE=CONTROL_DOC_END-CONTROL_DOC_H };
static const int control_document_headings[]={CONTROL_STYLE_HEADING,CONTROL_ACCESS_HEADING,CONTROL_STYLUS_HEADING,CONTROL_REMOTE_HEADING};
/* Four deliberate groups: button style, accessibility, stylus, Wii Remote.
   The accessibility switches are full width and have a separate explanation. */
static inline int control_document_top(unsigned option){
    if(option<CONTROL_STYLE_COUNT)return CONTROL_STYLE_TOP;
    switch(option){
    case CONTROL_TOUCH_OPTION:return CONTROL_ACCESS_TOP;
    case CONTROL_REDUCE_MOTION:return CONTROL_ACCESS_TOP+CONTROL_ROW_STEP;
    case CONTROL_TOUCH_TRAIL:case CONTROL_TOUCH_CLICK:return CONTROL_STYLUS_TOP;
    case CONTROL_TOUCH_HOLD:case CONTROL_TOUCH_VIBRATION:return CONTROL_STYLUS_TOP+CONTROL_ROW_STEP;
    case CONTROL_POINTER_SIZE:case CONTROL_POINTER_TRAIL:return CONTROL_REMOTE_TOP;
    default:return CONTROL_REMOTE_TOP+CONTROL_ROW_STEP;
    }
}
static inline int control_document_height(unsigned option){return option<CONTROL_STYLE_COUNT?CONTROL_STYLE_H:CONTROL_OPTION_H;}
static inline void setup_reveal_control(SetupWizard *w){
    if(w->step!=SETUP_CONTROLS || w->focus>=CONTROL_OPTION_COUNT)return;
    unsigned option=control_document_order[w->focus];
    int top=control_document_top(option),bottom=top+control_document_height(option);
    if(top<w->control_scroll+5)w->control_scroll=top-5;
    if(bottom>w->control_scroll+CONTROL_DOC_H-5)w->control_scroll=bottom-CONTROL_DOC_H+5;
    if(w->control_scroll<0)w->control_scroll=0;
    if(w->control_scroll>CONTROL_DOC_RANGE)w->control_scroll=CONTROL_DOC_RANGE;
}
enum { SETUP_APPEARANCE_H=280, SETUP_WALLPAPER_FIRST=13, SETUP_PATTERN_FIRST=SETUP_WALLPAPER_FIRST+WALLPAPER_COUNT,SETUP_WALLPAPER_INTENSITY=SETUP_PATTERN_FIRST+PANEL_PATTERN_COUNT,SETUP_PATTERN_INTENSITY,SETUP_APPEARANCE_ROWS,
       SETUP_COLOR_HEADING=SETTINGS_PAD,SETUP_COLOR_TOP=SETUP_COLOR_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,SETUP_COLOR_H=65,SETUP_COLOR_STEP=SETUP_COLOR_H+SETTINGS_ROW_GAP,
       SETUP_MATERIAL_HEADING=SETUP_COLOR_TOP+2*SETUP_COLOR_STEP+SETUP_COLOR_H+SETTINGS_PAD,SETUP_MATERIAL_TOP=SETUP_MATERIAL_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,SETUP_MATERIAL_H=64,
       SETUP_PACKAGE_NOTE_TOP=SETUP_MATERIAL_TOP+SETUP_MATERIAL_H+SETTINGS_PAD,SETUP_PACKAGE_NOTE_H=56,
       SETUP_DISPLAY_HEADING=SETUP_PACKAGE_NOTE_TOP+SETUP_PACKAGE_NOTE_H+SETTINGS_PAD,SETUP_NAV_TOP=SETUP_DISPLAY_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,SETUP_NAV_H=60,
       SETUP_DISPLAY_TOP=SETUP_NAV_TOP+SETUP_NAV_H+SETTINGS_ROW_GAP,SETUP_DISPLAY_H=74,
       SETUP_WALLPAPER_HEADING=SETUP_DISPLAY_TOP+SETUP_DISPLAY_H+SETTINGS_PAD, SETUP_WALLPAPER_LEVEL_TOP=SETUP_WALLPAPER_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,SETUP_DECOR_LEVEL_H=56,SETUP_WALLPAPER_TOP=SETUP_WALLPAPER_LEVEL_TOP+SETUP_DECOR_LEVEL_H+SETTINGS_ROW_GAP,
       SETUP_WALLPAPER_H=138,SETUP_WALLPAPER_STEP=SETUP_WALLPAPER_H+SETTINGS_ROW_GAP,
       SETUP_PATTERN_HEADING=SETUP_WALLPAPER_TOP+((WALLPAPER_COUNT+2)/3-1)*SETUP_WALLPAPER_STEP+SETUP_WALLPAPER_H+SETTINGS_PAD,
       SETUP_PATTERN_LEVEL_TOP=SETUP_PATTERN_HEADING+SETTINGS_SECTION_H+SETTINGS_PAD,SETUP_PATTERN_TOP=SETUP_PATTERN_LEVEL_TOP+SETUP_DECOR_LEVEL_H+SETTINGS_ROW_GAP,
       SETUP_APPEARANCE_END=SETUP_PATTERN_TOP+((PANEL_PATTERN_COUNT+2)/3-1)*SETUP_WALLPAPER_STEP+SETUP_WALLPAPER_H+SETTINGS_PAD,
       SETUP_APPEARANCE_RANGE=SETUP_APPEARANCE_END-SETUP_APPEARANCE_H };
static const int setup_appearance_headings[]={SETUP_COLOR_HEADING,SETUP_MATERIAL_HEADING,SETUP_DISPLAY_HEADING,SETUP_WALLPAPER_HEADING,SETUP_PATTERN_HEADING};
static inline int setup_appearance_top(unsigned row){if(row==SETUP_WALLPAPER_INTENSITY)return SETUP_WALLPAPER_LEVEL_TOP;if(row==SETUP_PATTERN_INTENSITY)return SETUP_PATTERN_LEVEL_TOP;return row<7?SETUP_COLOR_TOP+(int)(row/3)*SETUP_COLOR_STEP:row<9?SETUP_MATERIAL_TOP:row==9?SETUP_NAV_TOP:row<SETUP_WALLPAPER_FIRST?SETUP_DISPLAY_TOP:row<SETUP_PATTERN_FIRST?SETUP_WALLPAPER_TOP+(int)((row-SETUP_WALLPAPER_FIRST)/3)*SETUP_WALLPAPER_STEP:SETUP_PATTERN_TOP+(int)((row-SETUP_PATTERN_FIRST)/3)*SETUP_WALLPAPER_STEP;}
static inline int setup_appearance_height(unsigned row){if(row==SETUP_WALLPAPER_INTENSITY||row==SETUP_PATTERN_INTENSITY)return SETUP_DECOR_LEVEL_H;return row<7?SETUP_COLOR_H:row<9?SETUP_MATERIAL_H:row==9?SETUP_NAV_H:row<SETUP_WALLPAPER_FIRST?SETUP_DISPLAY_H:SETUP_WALLPAPER_H;}
static inline bool setup_appearance_enabled(const SetupWizard *w,unsigned row){
    if(row>=SETUP_APPEARANCE_ROWS)return true; /* footer */
    unsigned material=w->prefs.solid;
    if(row==7&&appearance_music(material))return false;
    if(appearance_wallpaper_locked(material)&&(row==SETUP_WALLPAPER_INTENSITY||(row>=SETUP_WALLPAPER_FIRST&&row<SETUP_PATTERN_FIRST)))return false;
    if(appearance_patterns_locked(material)&&(row==SETUP_PATTERN_INTENSITY||(row>=SETUP_PATTERN_FIRST&&row<SETUP_WALLPAPER_INTENSITY)))return false;
    return true;
}
static inline bool setup_appearance_focusable(const SetupWizard *w,unsigned row){
    return setup_appearance_enabled(w,row)||(row>=SETUP_WALLPAPER_FIRST&&row<SETUP_APPEARANCE_ROWS);
}
static inline int setup_decor_delta(unsigned material,bool pattern){return appearance_package_decor_delta(material,pattern,SETUP_DECOR_LEVEL_H);}
static inline int setup_appearance_top_material(unsigned row,unsigned material){
    int top=setup_appearance_top(row);
    if(row==SETUP_PATTERN_INTENSITY||(row>=SETUP_WALLPAPER_FIRST&&row<SETUP_WALLPAPER_INTENSITY))top+=setup_decor_delta(material,false);
    if(row>=SETUP_PATTERN_FIRST&&row<SETUP_WALLPAPER_INTENSITY)top+=setup_decor_delta(material,true);
    return top;
}
static inline int setup_appearance_height_material(unsigned row,unsigned material){
    int h=setup_appearance_height(row);
    if(row==SETUP_WALLPAPER_INTENSITY||row==SETUP_PATTERN_INTENSITY)h+=setup_decor_delta(material,row==SETUP_PATTERN_INTENSITY);
    return h;
}
static inline int setup_pattern_heading_for_material(unsigned material){return SETUP_PATTERN_HEADING+setup_decor_delta(material,false);}
static inline int setup_locked_pattern_top(unsigned material){return setup_pattern_heading_for_material(material)+SETTINGS_SECTION_H+SETTINGS_PAD;}
static inline int setup_document_end(unsigned material){return SETUP_APPEARANCE_END+setup_decor_delta(material,false)+setup_decor_delta(material,true);}
static inline void setup_reveal_appearance(SetupWizard *w){
    if(w->step!=SETUP_APPEARANCE || w->focus>=SETUP_APPEARANCE_ROWS)return;
    unsigned row=w->focus;int top=111+setup_appearance_top_material(row,w->prefs.solid);
    int h=setup_appearance_height_material(row,w->prefs.solid);
    if(top<111+w->appearance_scroll)w->appearance_scroll=top-111;
    if(top+h>391+w->appearance_scroll)w->appearance_scroll=top+h-391;
    if(w->appearance_scroll<0)w->appearance_scroll=0;
    const int range=setup_document_end(w->prefs.solid)-SETUP_APPEARANCE_H;
    if(w->appearance_scroll>range)w->appearance_scroll=range;
}
/* Grabbing the scroll rail never leaves a hidden option as the active
   controller target. Select the first completely visible option if needed. */
static inline bool setup_option_visible(const SetupWizard *w,unsigned row){
    if(w->step==SETUP_CONTROLS && row<CONTROL_OPTION_COUNT){
        unsigned option=control_document_order[row];
        int top=control_document_top(option),bottom=top+control_document_height(option);
        return top>=w->control_scroll+5 && bottom<=w->control_scroll+CONTROL_DOC_H-5;
    }
    if(w->step==SETUP_APPEARANCE && row<SETUP_APPEARANCE_ROWS && setup_appearance_focusable(w,row)){
        int top=111+setup_appearance_top_material(row,w->prefs.solid);
        int h=setup_appearance_height_material(row,w->prefs.solid);
        return top>=111+w->appearance_scroll && top+h<=391+w->appearance_scroll;
    }
    return false;
}
static inline void setup_focus_visible(SetupWizard *w){
    if(setup_option_visible(w,w->focus))return;
    unsigned n=w->step==SETUP_CONTROLS?CONTROL_OPTION_COUNT:w->step==SETUP_APPEARANCE?SETUP_APPEARANCE_ROWS:0;
    for(unsigned i=0;i<n;i++)if(setup_option_visible(w,i)){w->focus=i;return;}
    if(w->step==SETUP_APPEARANCE&&n)w->focus=n;
}
static inline unsigned setup_rows(unsigned page){static const unsigned rows[]={3,SETUP_APPEARANCE_ROWS,3,CONTROL_OPTION_COUNT,4,3,3,SETUP_REVIEW};return page<SETUP_PAGES?rows[page]:0;}
/* Focus after options: Next, Back (unless first page), then Exit (reopened only). */
/* Directional traversal follows visible rows, although the two new
 * choices are appended to persisted IDs for compatibility. */
static inline unsigned setup_appearance_at(unsigned pos){
    if(pos<SETUP_WALLPAPER_FIRST)return pos;
    if(pos==SETUP_WALLPAPER_FIRST)return SETUP_WALLPAPER_INTENSITY;
    if(pos<=SETUP_PATTERN_FIRST)return pos-1;
    if(pos==SETUP_PATTERN_FIRST+1)return SETUP_PATTERN_INTENSITY;
    if(pos<SETUP_APPEARANCE_ROWS)return pos-2;
    return pos;
}
static inline unsigned setup_appearance_move(unsigned row,unsigned count,int dir){
    unsigned at=0;for(;at<count;at++)if(setup_appearance_at(at)==row)break;
    if(at>=count)at=0;
    return setup_appearance_at((at+count+(dir<0?count-1:1))%count);
}
static inline unsigned setup_available_appearance_move(const SetupWizard *w,unsigned row,unsigned count,int dir){
    for(unsigned i=0;i<count;i++){row=setup_appearance_move(row,count,dir);if(setup_appearance_focusable(w,row))return row;}
    return SETUP_APPEARANCE_ROWS;
}
static inline unsigned setup_items(const SetupWizard *w){return setup_rows(w->step)+1+(w->step>0)+(!w->first);}
static inline unsigned setup_footer_move(const SetupWizard *w,unsigned current,int dx){
    unsigned n=setup_rows(w->step),end=setup_items(w);
    if(current<n || current>=end || end-n<2 || !dx)return current;
    /* Visual order is Previous, Exit, Continue; the primary is index n. */
    unsigned pos=current==n?end-n-1:current-n-1;
    if(dx<0){if(pos)pos--;}else if(pos+1<end-n)pos++;
    return pos+1==end-n?n:n+1+pos;
}

static inline bool setup_edit(SetupWizard *w,unsigned row,int direction){
    SetupOptions *p=&w->prefs;if(row>=setup_rows(w->step))return false;
    if(w->step==0){static const unsigned languages[]={0,2,1};p->lang=languages[row];}
    else if(w->step==1){if(!setup_appearance_enabled(w,row))return false;
        if(row<7){if(appearance_music(p->solid))p->music_theme=row+1;else p->theme=row;}else if(row==7)p->dark^=1;else if(row==8)p->solid=(p->solid+(direction<0?MATERIAL_COUNT-1u:1u))%MATERIAL_COUNT;else if(row==9)p->drawer^=1;
        else if(row==SETUP_WALLPAPER_INTENSITY)p->wallpaper_intensity=decor_next(p->wallpaper_intensity);
        else if(row==SETUP_PATTERN_INTENSITY)p->pattern_intensity=decor_next(p->pattern_intensity);
        else if(row>=SETUP_PATTERN_FIRST)p->pattern=row-SETUP_PATTERN_FIRST;
        else if(row>=SETUP_WALLPAPER_FIRST)p->wallpaper=row-SETUP_WALLPAPER_FIRST;
        else {p->display_staged=true;if(row==10)p->tv=(p->tv+(direction<0?2u:1u))%3u;else if(row==11)p->grid^=1;else p->clock=(p->clock+(direction<0?2u:1u))%3u;}}
    else if(w->step==SETUP_PRIVACY){if(!row)p->private_ips^=1;else if(row==1)p->live^=1;else p->quiet_notifications^=1;}
    else if(w->step==SETUP_CONTROLS){
        unsigned option=control_document_order[row];
        if(!p->input_staged){p->input=input_defaults();p->input.style=(ControllerStyle)p->button_style;p->input.hover=p->hover;p->input_staged=true;}
        if(option==CONTROL_REDUCE_MOTION)p->reduce^=1;
        else if(!input_choose(&p->input,option))return false;
        p->button_style=p->input.style;p->hover=p->input.hover;
    }
    else if(w->step==SETUP_DRIVE && row>=1){p->cloud_zone=cloud_zone_edit(p->cloud_zone,row-1);}
    else if(w->step==SETUP_NOTIFICATIONS){
        if(row==0)p->notice_popups^=1;else if(row==1)p->notice_music^=1;else p->update_auto^=1;
        p->notices_staged=true;
    }
    else return false;
    return true;
}

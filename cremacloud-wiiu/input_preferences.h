#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef enum { CONTROL_WIIU, CONTROL_XBOX, CONTROL_PS4, CONTROL_STYLE_COUNT } ControllerStyle;
typedef enum {
    PAD_NONE, PAD_A, PAD_B, PAD_X, PAD_Y, PAD_L, PAD_R, PAD_ZL, PAD_ZR,
    PAD_L3, PAD_R3, PAD_PLUS, PAD_MINUS, PAD_LEFT, PAD_RIGHT, PAD_UP, PAD_DOWN, PAD_HOME, PAD_STYLUS
} PadButton;
enum { CONTROL_TOUCH_OPTION=CONTROL_STYLE_COUNT,
       CONTROL_POINTER_SIZE,CONTROL_POINTER_TRAIL,CONTROL_POINTER_LIGHT,
       CONTROL_TOUCH_TRAIL,CONTROL_TOUCH_CLICK,CONTROL_TOUCH_HOLD,
       CONTROL_TOUCH_VIBRATION,CONTROL_REDUCE_MOTION,CONTROL_HOVER,CONTROL_OPTION_COUNT };
enum { CONTROL_POWER_SETTINGS=CONTROL_OPTION_COUNT,CONTROL_SENSOR_BAR,CONTROL_PERFORMANCE,CONTROL_SETTINGS_COUNT };
typedef struct {
    ControllerStyle style;
    bool touch_enabled;
    unsigned pointer_size,pointer_trail,pointer_light,touch_trail,touch_click,touch_hold,touch_vibration,hover;
} InputPrefs;
#define INPUT_PREFS_DEFAULT {CONTROL_WIIU,true,1,2,2,2,2,2,1,1}
enum { INPUT_EFFECT_LEVELS=4, INPUT_POINTER_SIZES=3 };

static inline InputPrefs input_defaults(void)
{
    return (InputPrefs)INPUT_PREFS_DEFAULT;
}

static inline bool input_prefs_valid(InputPrefs p)
{
    return (unsigned)p.style<CONTROL_STYLE_COUNT &&
        p.pointer_size<INPUT_POINTER_SIZES && p.pointer_trail<INPUT_EFFECT_LEVELS &&
        p.pointer_light<INPUT_EFFECT_LEVELS && p.touch_trail<INPUT_EFFECT_LEVELS &&
        p.touch_click<INPUT_EFFECT_LEVELS && p.touch_hold<INPUT_EFFECT_LEVELS &&
        p.touch_vibration<INPUT_EFFECT_LEVELS && p.hover<3;
}

static inline bool input_line_end(const char *end)
{
    return !*end || !strcmp(end,"\n") || !strcmp(end,"\r\n");
}

static inline InputPrefs input_read(FILE *file)
{
    InputPrefs defaults=input_defaults();
    char text[96];
    if(!file || !fgets(text,sizeof(text),file))return defaults;
    const char version[]="CC-INPUT-1 ";
    if(!strncmp(text,version,sizeof(version)-1)) {
        const char *fields=text+sizeof(version)-1;
        if(fields[0]<'0' || fields[0]>='0'+CONTROL_STYLE_COUNT || fields[1]!=' ' ||
           (fields[2]!='0' && fields[2]!='1') || !input_line_end(fields+3))return defaults;
        defaults.style=(ControllerStyle)(fields[0]-'0');defaults.touch_enabled=fields[2]=='1';
        return defaults;
    }
    unsigned style,touch;
    int consumed=0;
    InputPrefs candidate=defaults;
    const bool modern=!strncmp(text,"CC-INPUT-3 ",11);
    if((!modern && strncmp(text,"CC-INPUT-2 ",11)) ||
       sscanf(text+11,"%u %u %u %u %u %u %u %u %u%n",&style,&touch,&candidate.pointer_size,
           &candidate.pointer_trail,&candidate.pointer_light,&candidate.touch_trail,&candidate.touch_click,
           &candidate.touch_hold,&candidate.touch_vibration,&consumed)!=9 ||
       !consumed || touch>1 || style>=CONTROL_STYLE_COUNT)
        return defaults;
    const char *tail=text+11+consumed;
    if(modern){int n=0;if(*tail!=' ' || sscanf(tail," %u%n",&candidate.hover,&n)!=1 || !n)return defaults;tail+=n;}
    if(!input_line_end(tail))return defaults;
    candidate.style=(ControllerStyle)style;candidate.touch_enabled=touch!=0;
    return input_prefs_valid(candidate)?candidate:defaults;
}

static inline bool input_write(FILE *file,InputPrefs prefs)
{
    return file && input_prefs_valid(prefs) &&
        fprintf(file,"CC-INPUT-3 %u %u %u %u %u %u %u %u %u %u\n",(unsigned)prefs.style,
            (unsigned)prefs.touch_enabled,prefs.pointer_size,prefs.pointer_trail,prefs.pointer_light,
            prefs.touch_trail,prefs.touch_click,prefs.touch_hold,prefs.touch_vibration,prefs.hover)>0;
}

static inline bool input_choose(InputPrefs *prefs,unsigned option)
{
    if(option<CONTROL_STYLE_COUNT)prefs->style=(ControllerStyle)option;
    else if(option==CONTROL_TOUCH_OPTION)prefs->touch_enabled=!prefs->touch_enabled;
    else if(option==CONTROL_POINTER_SIZE)prefs->pointer_size=(prefs->pointer_size+1)%INPUT_POINTER_SIZES;
    else if(option==CONTROL_POINTER_TRAIL)prefs->pointer_trail=(prefs->pointer_trail+1)%INPUT_EFFECT_LEVELS;
    else if(option==CONTROL_POINTER_LIGHT)prefs->pointer_light=(prefs->pointer_light+1)%INPUT_EFFECT_LEVELS;
    else if(option==CONTROL_TOUCH_TRAIL)prefs->touch_trail=(prefs->touch_trail+1)%INPUT_EFFECT_LEVELS;
    else if(option==CONTROL_TOUCH_CLICK)prefs->touch_click=(prefs->touch_click+1)%INPUT_EFFECT_LEVELS;
    else if(option==CONTROL_TOUCH_HOLD)prefs->touch_hold=(prefs->touch_hold+1)%INPUT_EFFECT_LEVELS;
    else if(option==CONTROL_TOUCH_VIBRATION)prefs->touch_vibration=(prefs->touch_vibration+1)%INPUT_EFFECT_LEVELS;
    else if(option==CONTROL_HOVER)prefs->hover=(prefs->hover+1)%3;
    else return false;
    return true;
}

static inline unsigned input_effect_alpha(unsigned level,unsigned alpha)
{
    static const unsigned strengths[]={0,55,80,100};
    return level<INPUT_EFFECT_LEVELS?alpha*strengths[level]/100:0;
}
static inline unsigned input_pointer_scale(unsigned size)
{
    static const unsigned scales[]={78,100,126};
    return size<INPUT_POINTER_SIZES?scales[size]:100;
}
static inline unsigned input_vibration_strength(unsigned level,unsigned global)
{
    if(global>100)global=100;
    return input_effect_alpha(level,global);
}

/* The physical plain Wii Remote has no shoulders, clicks or stylus button. */
static inline bool input_remote_has_button(PadButton button)
{
    return (button>=PAD_A && button<=PAD_Y) || button==PAD_PLUS || button==PAD_MINUS ||
        (button>=PAD_LEFT && button<=PAD_DOWN) || button==PAD_HOME;
}
/* A chord cannot be advertised as one remaining button after hiding an
 * unavailable physical key; independent slash alternatives can be filtered. */
static inline size_t input_remote_shortcut(PadButton buttons[2],size_t count,char join)
{
    if(count>2)count=2;
    if(join=='+')for(size_t i=0;i<count;++i)
        if(!input_remote_has_button(buttons[i]))return 0;
    size_t n=0;
    for(size_t i=0;i<count;++i)if(input_remote_has_button(buttons[i]))buttons[n++]=buttons[i];
    return n;
}

typedef enum { CONTROL_TEXT, CONTROL_CROSS, CONTROL_CIRCLE, CONTROL_SQUARE, CONTROL_TRIANGLE,
    CONTROL_MENU, CONTROL_VIEW, CONTROL_SHARE, CONTROL_GUIDE } ControlSymbol;
static inline ControlSymbol input_symbol(ControllerStyle style,PadButton button)
{
    if(style==CONTROL_PS4) {
        if(button>=PAD_A && button<=PAD_Y)return (ControlSymbol)(CONTROL_CROSS+button-PAD_A);
        if(button==PAD_PLUS)return CONTROL_MENU;
        if(button==PAD_MINUS)return CONTROL_SHARE;
    } else if(style==CONTROL_XBOX) {
        if(button==PAD_HOME)return CONTROL_GUIDE;
        if(button==PAD_PLUS)return CONTROL_MENU;
        if(button==PAD_MINUS)return CONTROL_VIEW;
    }
    return CONTROL_TEXT;
}
static inline const char *input_legend(ControllerStyle style,PadButton button)
{
    static const char *const legends[][PAD_R3+1]={
        {"","A","B","X","Y","L","R","ZL","ZR","L3","R3"},
        {"","A","B","X","Y","LB","RB","LT","RT","LS","RS"},
        {"","A","B","X","Y","L1","R1","L2","R2","L3","R3"}
    };
    if((unsigned)style>=CONTROL_STYLE_COUNT)style=CONTROL_WIIU;
    return (unsigned)button<=PAD_R3?legends[style][button]:"";
}
/* Icon geometry identifies the button; color is supplementary. Choose a
 * high-contrast light or dark accent for common dark/light hint surfaces. */
static inline uint32_t input_face_tone(ControllerStyle style,PadButton button,uint32_t surface,uint32_t fallback)
{
    if(style==CONTROL_WIIU || button<PAD_A || button>PAD_Y)return fallback;
    const unsigned luma=299*(surface>>24)+587*((surface>>16)&255u)+114*((surface>>8)&255u);
    if(luma>=80000 && luma<210000)return fallback;
    static const uint32_t xbox_dark[]={0x145832FF,0x8F2A32FF,0x164D96FF,0x765108FF};
    static const uint32_t xbox_light[]={0x9ADDA4FF,0xFF9F9FFF,0x9BC6FFFF,0xFFE294FF};
    static const uint32_t ps_dark[]={0x345C98FF,0x992D39FF,0x6B347DFF,0x226450FF};
    static const uint32_t ps_light[]={0x9BC6FFFF,0xFF9FA9FF,0xF2ACE3FF,0x9DDDC1FF};
    const uint32_t *tone=style==CONTROL_PS4?(luma<80000?ps_light:ps_dark):
        (luma<80000?xbox_light:xbox_dark);
    return tone[button-PAD_A];
}

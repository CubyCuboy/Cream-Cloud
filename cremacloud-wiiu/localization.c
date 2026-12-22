#include "localization.h"
#include "cream_paths.h"
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#ifdef __WIIU__
#include <coreinit/userconfig.h>
#endif

/* Supported Wii U system codes: English 1 and Spanish 5. Unsupported
 * languages use English. Read-only access to the console's own setting. */
static bool console_english=true,console_supported;
static atomic_int mode=CC_LANG_SYSTEM;
static char path[440];
typedef struct {const char *es,*en;} Translation;
static const Translation catalog[CC_TX_COUNT]={
    [CC_TX_EMPTY]={"",""},
#define CC_ITEM(id, number, es, en) [id]={es,en},
#include "localization_catalog.inc"
#undef CC_ITEM
};
static const CcTextId source_order[]={
#define CC_ITEM(id, number, es, en) id,
#include "localization_catalog.inc"
#undef CC_ITEM
};
static bool detect_system(void)
{
    console_supported=false;
#ifdef __WIIU__
    uint32_t value=UINT32_MAX;
    UCSysConfig setting={.name="cafe.language",.dataType=UC_DATATYPE_UNSIGNED_INT,
        .error=UC_ERROR_ERROR,.dataSize=sizeof(value),.data=&value};
    UCHandle handle=UCOpen();
    if(handle<0)return true;
    const UCError result=UCReadSysConfig(handle,1,&setting);
    UCClose(handle);
    if(result==UC_ERROR_OK && setting.error==UC_ERROR_OK){
        console_supported=(value==1 || value==5);
        if(value==5)return false;
    }
#endif
    return true;
}
void cc_language_init(const char *mount)
{
    console_english=detect_system();
    atomic_store(&mode,CC_LANG_SYSTEM);path[0]=0;
    if(!mount||!*mount)return;
    int n=snprintf(path,sizeof(path),"%s" CREAM_CONFIG_DIR "/language.cfg",mount);
    if(n<0 || n>=(int)sizeof(path)){path[0]=0;return;}
    FILE *f=fopen(path,"rb");
    if(!f){char previous[456];n=snprintf(previous,sizeof(previous),"%s.previous",path);
        if(n>=0 && n<(int)sizeof(previous))f=fopen(previous,"rb");}
    if(f){int value=-1;char extra=0;
        if(fscanf(f,"%d %c",&value,&extra)==1 && value>=0 && value<=2)atomic_store(&mode,value);
        fclose(f);
    }
}
CcLanguageMode cc_language_mode(void){return (CcLanguageMode)atomic_load(&mode);}
bool cc_language_english(void){const CcLanguageMode selected=cc_language_mode();return selected==CC_LANG_ENGLISH || (selected==CC_LANG_SYSTEM && console_english);}
bool cc_language_set(CcLanguageMode next)
{
    if(next<CC_LANG_SYSTEM || next>CC_LANG_SPANISH)return false;
    atomic_store(&mode,next);
    if(!path[0])return false;
    char temp[456];int n=snprintf(temp,sizeof(temp),"%s.part",path);
    if(n<0||n>=(int)sizeof(temp))return false;
    FILE *f=fopen(temp,"wb");if(!f)return false;
    bool ok=fprintf(f,"%d\n",(int)next)>0;
    if(fclose(f))ok=false;
    if(ok && rename(temp,path)!=0) {
        char previous[456];
        n=snprintf(previous,sizeof(previous),"%s.previous",path);
        if(n<0 || n>=(int)sizeof(previous))ok=false;
        else {
            remove(previous);
            bool old=rename(path,previous)==0;
            ok=rename(temp,path)==0;
            if(!ok && old)rename(previous,path);
            else if(ok && old)remove(previous);
        }
    }
    if(!ok)remove(temp);
    return ok;
}
bool cc_language_cycle(void){return cc_language_set((CcLanguageMode)((cc_language_mode()+1)%3));}
const char *cc_language_caption(void)
{
    if(cc_language_mode()==CC_LANG_SYSTEM)return console_english?cc_source(CC_TX_SYSTEM_ENGLISH_1224):cc_source(CC_TX_SISTEMA_ESPANOL_1225);
    return cc_language_mode()==CC_LANG_ENGLISH?cc_source(CC_TX_ENGLISH_1226):cc_source(CC_TX_ESPANOL_1227);
}
const char *cc_source(CcTextId id)
{
    return (unsigned)id<CC_TX_COUNT && catalog[id].es?catalog[id].es:"";
}
bool cc_system_language_supported(void){return console_supported;}
CcLanguageMode cc_system_language(void){return console_english?CC_LANG_ENGLISH:CC_LANG_SPANISH;}
const char *cc_text_in(CcTextId id,CcLanguageMode locale)
{
    if((unsigned)id>=CC_TX_COUNT || !catalog[id].es)return "";
    if(locale==CC_LANG_SYSTEM)locale=cc_system_language();
    return locale==CC_LANG_ENGLISH && catalog[id].en?catalog[id].en:catalog[id].es;
}
const char *cc_text(CcTextId id){return cc_text_in(id,cc_language_mode());}
const char *cc_tr(const char *spanish)
{
    if(!spanish || !cc_language_english())return spanish;
    size_t lo=0,hi=sizeof(source_order)/sizeof(source_order[0]);
    while(lo<hi){size_t middle=lo+(hi-lo)/2;const CcTextId id=source_order[middle];
        int c=strcmp(spanish,catalog[id].es);
        if(c==0)return catalog[id].en?catalog[id].en:spanish;
        if(c<0)hi=middle;else lo=middle+1;
    }
    return spanish;
}

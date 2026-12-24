#pragma once
#include "localization.h"
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#define CC_HELP_URL "https://ko-fi.com/cuby_cuboy_dev"
enum { CC_HELP_CATEGORIES=9, CC_HELP_ARTICLES=15, CC_HELP_STEPS=4, CC_HELP_ROWS=4, CC_HELP_QUERY=64 };
typedef struct {
    unsigned category,page,focus,article,step_page; /* article is one-based; zero is the catalogue */
    bool keyboard;
    char query[CC_HELP_QUERY],draft[CC_HELP_QUERY];
} CcHelpState;
static const CcTextId cc_help_categories[]={CC_TX_HELP_ALL,CC_TX_CLOUD_0713,CC_TX_SAVED_GAMES_0481,
    CC_TX_LAN_CONNECTION_0298,CC_TX_STORAGE_0157,CC_TX_SETTINGS_0154,CC_TX_GALLERY_0471,CC_TX_HELP_ONLINE_CAT,CC_TX_HELP_ERROR_CAT};
typedef struct {unsigned category;CcTextId title;CcTextId steps[CC_HELP_STEPS];const char *keywords;} CcHelpArticle;
#define CC_HELP_GUIDE(i,c,tags) {c,CC_TX_HELP_A##i##_TITLE,{CC_TX_HELP_A##i##_STEP0,CC_TX_HELP_A##i##_STEP1,CC_TX_HELP_A##i##_STEP2,CC_TX_HELP_A##i##_STEP3},tags}
static const CcHelpArticle cc_help_articles[]={
 CC_HELP_GUIDE(0,1,"google drive oauth qr token vincular cuenta link authorize setup"),
 CC_HELP_GUIDE(1,1,"cloud nube drive delete remove 403 papelera trash permisos permission owner"),
 CC_HELP_GUIDE(2,2,"backup respaldar copia sd zip partida save perfil profile usb"),
 CC_HELP_GUIDE(3,2,"send enviar transfer subir upload lan nube cloud slot ranura"),
 CC_HELP_GUIDE(4,2,"restore restaurar recuperar partida save usb mapeo destination destino"),
 CC_HELP_GUIDE(5,2,"account cuenta mii favorito favorite profile perfil mods online"),
 CC_HELP_GUIDE(6,3,"lan conexion conectar network discover buscar ip server servidor ping"),
 CC_HELP_GUIDE(7,3,"actividad activity history historial registros transferencia operations receipt"),
 CC_HELP_GUIDE(8,4,"storage espacio cache almacenamiento sd files archivos nand memoria"),
 CC_HELP_GUIDE(9,5,"control controller input wiimote nunchuk stylus puntero pointer dpad movimiento"),
 CC_HELP_GUIDE(10,6,"gallery galeria audio media mp3 wav video imagen foto carousel carrusel"),
 CC_HELP_GUIDE(11,5,"appearance apariencia theme tema palette retro aero grafito musica wallpaper fondos"),
 CC_HELP_GUIDE(12,8,"update actualizar actualizacion version fix instalador installer recovery rollback"),
 CC_HELP_GUIDE(13,8,"error debug report incidencia crash restauracion soporte problema"),
 CC_HELP_GUIDE(14,7,"privacy privacidad online dumpling otp seeprom cuenta files files keys datos"),
};
#undef CC_HELP_GUIDE
/* The native keyboard is ASCII. Fold Spanish diacritics and case for matching
 * bilingual records without allocating or depending on the console locale. */
static unsigned char cc_help_char(const unsigned char **p) {
    unsigned char c=*(*p)++;
    if(c>='A'&&c<='Z')return (unsigned char)(c+32);
    if(c==0xc3&&**p){
        unsigned char d=*(*p)++;
        switch(d){case 0x81:case 0xa1:case 0x80:case 0xa0:return 'a';
            case 0x89:case 0xa9:case 0x88:case 0xa8:return 'e';
            case 0x8d:case 0xad:case 0x8c:case 0xac:return 'i';
            case 0x93:case 0xb3:case 0x92:case 0xb2:return 'o';
            case 0x9a:case 0xba:case 0x9c:case 0xbc:return 'u';
            case 0x91:case 0xb1:return 'n';default:return ' ';}
    }
    if(c>127){while((**p&0xc0)==0x80)++*p;return ' ';}
    return c;
}
static void cc_help_fold(const char *s,char *out,size_t cap){
    const unsigned char *p=(const unsigned char*)s;size_t n=0;
    if(!cap)return;
    while(*p&&n+1<cap){unsigned char c=cc_help_char(&p);out[n++]=(c>='a'&&c<='z')||(c>='0'&&c<='9')?(char)c:' ';}
    out[n]=0;
}
static bool cc_help_has_word(const char *text,const char *word){
    char folded[512];cc_help_fold(text,folded,sizeof folded);return strstr(folded,word)!=NULL;
}
static bool cc_help_word(unsigned a,const char *word){
    const CcHelpArticle *entry=&cc_help_articles[a];
    if(cc_help_has_word(entry->keywords,word))return true;
    const CcLanguageMode locale[]={CC_LANG_SPANISH,CC_LANG_ENGLISH};
    for(unsigned l=0;l<2;l++){
        if(cc_help_has_word(cc_text_in(entry->title,locale[l]),word)||
           cc_help_has_word(cc_text_in(cc_help_categories[entry->category],locale[l]),word))return true;
        for(unsigned s=0;s<CC_HELP_STEPS;s++)if(cc_help_has_word(cc_text_in(entry->steps[s],locale[l]),word))return true;
    }
    return false;
}
static unsigned cc_help_results(const CcHelpState *state,unsigned out[CC_HELP_ARTICLES]){
    char normalized[CC_HELP_QUERY];cc_help_fold(state->query,normalized,sizeof normalized);unsigned count=0;
    for(unsigned i=0;i<CC_HELP_ARTICLES;i++){
        if(state->category&&state->category!=cc_help_articles[i].category)continue;
        bool matches=true;
        for(char *p=normalized;*p&&matches;){
            while(*p==' ')p++;
            if(!*p)break;
            char *start=p;while(*p&&*p!=' ')p++;
            char end=*p;*p=0;matches=cc_help_word(i,start);*p=end;
        }
        if(matches)out[count++]=i;
    }
    return count;
}
static unsigned cc_help_pages(unsigned n){return n?(n+CC_HELP_ROWS-1)/CC_HELP_ROWS:1;}
static unsigned cc_help_page_rows(unsigned count,unsigned page){
    const unsigned first=page*CC_HELP_ROWS;
    return first>=count?0:count-first>CC_HELP_ROWS?CC_HELP_ROWS:count-first;
}
static void cc_help_clamp(CcHelpState *s,unsigned n){
    if(s->page>=cc_help_pages(n))s->page=cc_help_pages(n)-1;
    unsigned last=1+cc_help_page_rows(n,s->page);if(s->focus>last)s->focus=last;
}
static void cc_help_category(CcHelpState *s,int direction){
    s->category=(s->category+CC_HELP_CATEGORIES+(direction<0?-1:1))%CC_HELP_CATEGORIES;
    s->page=0;s->focus=1;
}
static void cc_help_query_begin(CcHelpState *s){memcpy(s->draft,s->query,sizeof s->draft);s->keyboard=true;}
static void cc_help_query_end(CcHelpState *s,bool submit){
    if(submit){memcpy(s->query,s->draft,sizeof s->query);s->category=0;s->page=0;s->focus=0;}
    s->keyboard=false;
}
static bool cc_help_turn(CcHelpState *s,unsigned n,int dir){
    unsigned *p=s->article?&s->step_page:&s->page;
    const unsigned total=s->article?CC_HELP_STEPS/2:cc_help_pages(n);
    const unsigned old=*p;
    if(dir<0&&*p>0)--*p;else if(dir>0&&*p+1<total)++*p;
    if(!s->article)cc_help_clamp(s,n);
    return old!=*p;
}

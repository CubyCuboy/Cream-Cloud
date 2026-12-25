#pragma once
#include "localization.h"
#include "search_edit_policy.h"
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#define CC_HELP_URL "https://ko-fi.com/cuby_cuboy_dev"
enum { CC_HELP_CATEGORIES=9, CC_HELP_ARTICLES=20, CC_HELP_MAX_STEPS=10, CC_HELP_ROWS=4, CC_HELP_QUERY=64 };
typedef struct {
    unsigned category,page,focus,article,step_page; /* article is one-based; zero is the catalogue */
    bool keyboard;
    char query[CC_HELP_QUERY],draft[CC_HELP_QUERY];
} CcHelpState;
static const CcTextId cc_help_categories[]={CC_TX_HELP_ALL,CC_TX_CLOUD_0713,CC_TX_SAVED_GAMES_0481,
    CC_TX_LAN_CONNECTION_0298,CC_TX_STORAGE_0157,CC_TX_SETTINGS_0154,CC_TX_GALLERY_0471,CC_TX_HELP_ONLINE_CAT,CC_TX_HELP_ERROR_CAT};
typedef struct {unsigned category,step_count;CcTextId title;CcTextId steps[CC_HELP_MAX_STEPS];const char *keywords;} CcHelpArticle;
static const CcHelpArticle cc_help_articles[]={
 {1,7,CC_TX_HELP_A0_TITLE,{CC_TX_HELP_A0_STEP0,CC_TX_HELP_A0_STEP1,CC_TX_HELP_A0_STEP2,CC_TX_HELP_A0_STEP3,CC_TX_HELP_A0_STEP4,CC_TX_HELP_A0_STEP5,CC_TX_HELP_A0_STEP6},"google drive oauth qr token vincular cuenta link authorize setup"},
 {1,8,CC_TX_HELP_A1_TITLE,{CC_TX_HELP_A1_STEP0,CC_TX_HELP_A1_STEP1,CC_TX_HELP_A1_STEP2,CC_TX_HELP_A1_STEP3,CC_TX_HELP_A1_STEP4,CC_TX_HELP_A1_STEP5,CC_TX_HELP_A1_STEP6,CC_TX_HELP_A1_STEP7},"cloud nube drive delete remove 403 papelera trash permisos permission owner"},
 {2,7,CC_TX_HELP_A2_TITLE,{CC_TX_HELP_A2_STEP0,CC_TX_HELP_A2_STEP1,CC_TX_HELP_A2_STEP2,CC_TX_HELP_A2_STEP3,CC_TX_HELP_A2_STEP4,CC_TX_HELP_A2_STEP5,CC_TX_HELP_A2_STEP6},"backup respaldar copia sd zip partida save perfil profile usb"},
 {2,7,CC_TX_HELP_A3_TITLE,{CC_TX_HELP_A3_STEP0,CC_TX_HELP_A3_STEP1,CC_TX_HELP_A3_STEP2,CC_TX_HELP_A3_STEP3,CC_TX_HELP_A3_STEP4,CC_TX_HELP_A3_STEP5,CC_TX_HELP_A3_STEP6},"send enviar transfer subir upload lan nube cloud slot ranura"},
 {2,7,CC_TX_HELP_A4_TITLE,{CC_TX_HELP_A4_STEP0,CC_TX_HELP_A4_STEP1,CC_TX_HELP_A4_STEP2,CC_TX_HELP_A4_STEP3,CC_TX_HELP_A4_STEP4,CC_TX_HELP_A4_STEP5,CC_TX_HELP_A4_STEP6},"restore restaurar recuperar partida save usb mapeo destination destino"},
 {2,7,CC_TX_HELP_A5_TITLE,{CC_TX_HELP_A5_STEP0,CC_TX_HELP_A5_STEP1,CC_TX_HELP_A5_STEP2,CC_TX_HELP_A5_STEP3,CC_TX_HELP_A5_STEP4,CC_TX_HELP_A5_STEP5,CC_TX_HELP_A5_STEP6},"account cuenta mii favorito favorite profile perfil mods online"},
 {3,7,CC_TX_HELP_A6_TITLE,{CC_TX_HELP_A6_STEP0,CC_TX_HELP_A6_STEP1,CC_TX_HELP_A6_STEP2,CC_TX_HELP_A6_STEP3,CC_TX_HELP_A6_STEP4,CC_TX_HELP_A6_STEP5,CC_TX_HELP_A6_STEP6},"lan conexion conectar network discover buscar ip server servidor ping"},
 {3,7,CC_TX_HELP_A7_TITLE,{CC_TX_HELP_A7_STEP0,CC_TX_HELP_A7_STEP1,CC_TX_HELP_A7_STEP2,CC_TX_HELP_A7_STEP3,CC_TX_HELP_A7_STEP4,CC_TX_HELP_A7_STEP5,CC_TX_HELP_A7_STEP6},"actividad activity history historial registros transferencia operations receipt"},
 {4,7,CC_TX_HELP_A8_TITLE,{CC_TX_HELP_A8_STEP0,CC_TX_HELP_A8_STEP1,CC_TX_HELP_A8_STEP2,CC_TX_HELP_A8_STEP3,CC_TX_HELP_A8_STEP4,CC_TX_HELP_A8_STEP5,CC_TX_HELP_A8_STEP6},"storage espacio cache almacenamiento sd files archivos nand memoria"},
 {5,7,CC_TX_HELP_A9_TITLE,{CC_TX_HELP_A9_STEP0,CC_TX_HELP_A9_STEP1,CC_TX_HELP_A9_STEP2,CC_TX_HELP_A9_STEP3,CC_TX_HELP_A9_STEP4,CC_TX_HELP_A9_STEP5,CC_TX_HELP_A9_STEP6},"control controller input wiimote nunchuk stylus puntero pointer dpad movimiento"},
 {6,7,CC_TX_HELP_A10_TITLE,{CC_TX_HELP_A10_STEP0,CC_TX_HELP_A10_STEP1,CC_TX_HELP_A10_STEP2,CC_TX_HELP_A10_STEP3,CC_TX_HELP_A10_STEP4,CC_TX_HELP_A10_STEP5,CC_TX_HELP_A10_STEP6},"gallery galeria audio media mp3 wav video imagen foto carousel carrusel"},
 {5,7,CC_TX_HELP_A11_TITLE,{CC_TX_HELP_A11_STEP0,CC_TX_HELP_A11_STEP1,CC_TX_HELP_A11_STEP2,CC_TX_HELP_A11_STEP3,CC_TX_HELP_A11_STEP4,CC_TX_HELP_A11_STEP5,CC_TX_HELP_A11_STEP6},"appearance apariencia theme tema palette retro aero grafito musica wallpaper fondos"},
 {8,7,CC_TX_HELP_A12_TITLE,{CC_TX_HELP_A12_STEP0,CC_TX_HELP_A12_STEP1,CC_TX_HELP_A12_STEP2,CC_TX_HELP_A12_STEP3,CC_TX_HELP_A12_STEP4,CC_TX_HELP_A12_STEP5,CC_TX_HELP_A12_STEP6},"update actualizar actualizacion version fix instalador installer recovery rollback"},
 {8,7,CC_TX_HELP_A13_TITLE,{CC_TX_HELP_A13_STEP0,CC_TX_HELP_A13_STEP1,CC_TX_HELP_A13_STEP2,CC_TX_HELP_A13_STEP3,CC_TX_HELP_A13_STEP4,CC_TX_HELP_A13_STEP5,CC_TX_HELP_A13_STEP6},"error debug report incidencia crash restauracion soporte problema"},
 {7,7,CC_TX_HELP_A14_TITLE,{CC_TX_HELP_A14_STEP0,CC_TX_HELP_A14_STEP1,CC_TX_HELP_A14_STEP2,CC_TX_HELP_A14_STEP3,CC_TX_HELP_A14_STEP4,CC_TX_HELP_A14_STEP5,CC_TX_HELP_A14_STEP6},"privacy privacidad online dumpling otp seeprom cuenta files files keys datos"},
 {1,8,CC_TX_HELP_A15_TITLE,{CC_TX_HELP_A15_STEP0,CC_TX_HELP_A15_STEP1,CC_TX_HELP_A15_STEP2,CC_TX_HELP_A15_STEP3,CC_TX_HELP_A15_STEP4,CC_TX_HELP_A15_STEP5,CC_TX_HELP_A15_STEP6,CC_TX_HELP_A15_STEP7},"google cloud console proyecto API biblioteca Drive OAuth consentimiento audience branding test users publico acceso datos scope"},
 {1,10,CC_TX_HELP_A16_TITLE,{CC_TX_HELP_A16_STEP0,CC_TX_HELP_A16_STEP1,CC_TX_HELP_A16_STEP2,CC_TX_HELP_A16_STEP3,CC_TX_HELP_A16_STEP4,CC_TX_HELP_A16_STEP5,CC_TX_HELP_A16_STEP6,CC_TX_HELP_A16_STEP7,CC_TX_HELP_A16_STEP8,CC_TX_HELP_A16_STEP9},"google json OAuth instalar SD ruta credenciales download descargar client_id client_secret TV dispositivos entrada limitada"},
 {1,9,CC_TX_HELP_A17_TITLE,{CC_TX_HELP_A17_STEP0,CC_TX_HELP_A17_STEP1,CC_TX_HELP_A17_STEP2,CC_TX_HELP_A17_STEP3,CC_TX_HELP_A17_STEP4,CC_TX_HELP_A17_STEP5,CC_TX_HELP_A17_STEP6,CC_TX_HELP_A17_STEP7,CC_TX_HELP_A17_STEP8},"error oauth invalid_client unauthorized_client invalid_grant access_denied org_internal 403 401 expired token API habilitar"},
 {7,7,CC_TX_HELP_A18_TITLE,{CC_TX_HELP_A18_STEP0,CC_TX_HELP_A18_STEP1,CC_TX_HELP_A18_STEP2,CC_TX_HELP_A18_STEP3,CC_TX_HELP_A18_STEP4,CC_TX_HELP_A18_STEP5,CC_TX_HELP_A18_STEP6},"privacidad seguridad credencial json token revocar revoke unlink desenlazar desvincular secreto secret"},
 {2,7,CC_TX_HELP_A19_TITLE,{CC_TX_HELP_A19_STEP0,CC_TX_HELP_A19_STEP1,CC_TX_HELP_A19_STEP2,CC_TX_HELP_A19_STEP3,CC_TX_HELP_A19_STEP4,CC_TX_HELP_A19_STEP5,CC_TX_HELP_A19_STEP6},"backup restaurar recuperar recovery historial version cuenta perfil entre cuentas copia local usb sd"},
};
/* Start with the complete first-time Drive walkthrough, then other topics. IDs remain stable. */
static const unsigned cc_help_order[CC_HELP_ARTICLES]={15,16,0,17,18,1,2,3,4,19,5,6,7,8,9,10,11,12,13,14};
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
        for(unsigned s=0;s<entry->step_count;s++)if(cc_help_has_word(cc_text_in(entry->steps[s],locale[l]),word))return true;
    }
    return false;
}
static unsigned cc_help_results(const CcHelpState *state,unsigned out[CC_HELP_ARTICLES]){
    /* Bilingual contents are immutable. Reuse the last query for touch/IR
     * hit testing, avoiding repeated full text scans while a pointer hovers. */
    static struct {bool ready;unsigned category,count;char query[CC_HELP_QUERY];unsigned ids[CC_HELP_ARTICLES];} cache;
    if(cache.ready&&cache.category==state->category&&!strcmp(cache.query,state->query)){
        memcpy(out,cache.ids,cache.count*sizeof(*out));return cache.count;
    }
    char normalized[CC_HELP_QUERY];cc_help_fold(state->query,normalized,sizeof normalized);unsigned count=0;
    for(unsigned order=0;order<CC_HELP_ARTICLES;order++){
        const unsigned i=cc_help_order[order];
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
    cache.ready=true;cache.category=state->category;cache.count=count;memcpy(cache.query,state->query,sizeof cache.query);
    memcpy(cache.ids,out,count*sizeof(*out));return count;
}
static unsigned cc_help_pages(unsigned n){return n?(n+CC_HELP_ROWS-1)/CC_HELP_ROWS:1;}
static unsigned cc_help_step_count(unsigned article){return article&&article<=CC_HELP_ARTICLES?cc_help_articles[article-1].step_count:0;}
static unsigned cc_help_step_pages(unsigned article){const unsigned n=cc_help_step_count(article);return n?(n+1)/2:1;}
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
static bool cc_help_query_clear(CcHelpState *s){
    if(cc_search_blank(s->query))return false;
    s->query[0]=s->draft[0]=0;s->category=s->page=s->focus=0;
    return true;
}
static CcSearchEdit cc_help_query_end(CcHelpState *s,bool submit){
    const CcSearchEdit edit=cc_search_resolve(s->query,s->draft,submit);
    if(edit==CC_SEARCH_CLEAR)cc_help_query_clear(s);
    else if(edit==CC_SEARCH_APPLY){
        memcpy(s->query,s->draft,sizeof s->query);s->category=s->page=s->focus=0;
    }else memcpy(s->draft,s->query,sizeof s->draft);
    s->keyboard=false;
    return edit;
}
static bool cc_help_turn(CcHelpState *s,unsigned n,int dir){
    unsigned *p=s->article?&s->step_page:&s->page;
    const unsigned total=s->article?cc_help_step_pages(s->article):cc_help_pages(n);
    const unsigned old=*p;
    if(dir<0&&*p>0)--*p;else if(dir>0&&*p+1<total)++*p;
    if(!s->article)cc_help_clamp(s,n);
    return old!=*p;
}

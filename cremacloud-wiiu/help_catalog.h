#pragma once
#include "localization.h"
#include "search_edit_policy.h"
#include "search_suggestions.h"
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#define CC_HELP_URL "https://ko-fi.com/cuby_cuboy_dev"
enum { CC_HELP_CATEGORIES=9, CC_HELP_ARTICLES=20, CC_HELP_MAX_STEPS=10, CC_HELP_ROWS=4, CC_HELP_QUERY=64 };
typedef struct {
    unsigned category,page,focus,article,step_page; /* article is one-based; zero is the catalogue */
    bool keyboard,title_only,qr;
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
enum { CC_HELP_RELATED=1, CC_HELP_PARTIAL, CC_HELP_CLOSE, CC_HELP_EXACT };
typedef struct {
    unsigned article,matched,total,exact,occurrences,title_hits,quality;
    bool title_phrase,english;
} CcHelpMatch;
typedef struct {char tokens[CC_HELP_QUERY/2+1][CC_HELP_QUERY];unsigned count;} CcHelpTerms;
typedef struct {uint64_t exact,found;unsigned occurrences;} CcHelpWords;
static CcHelpTerms cc_help_terms(const char *text){
    CcHelpTerms q={0};char folded[CC_HELP_QUERY];cc_help_fold(text,folded,sizeof folded);
    for(char *p=folded;*p;){
        while(*p==' ')++p;if(!*p)break;
        char *word=p;while(*p&&*p!=' ')++p;char end=*p;*p=0;
        bool exists=false;for(unsigned i=0;i<q.count;i++)if(!strcmp(q.tokens[i],word)){exists=true;break;}
        if(!exists&&q.count<sizeof(q.tokens)/sizeof(q.tokens[0]))strcpy(q.tokens[q.count++],word);
        *p=end;
    }
    return q;
}
static unsigned cc_help_bits(uint64_t bits){unsigned n=0;while(bits){bits&=bits-1;++n;}return n;}
static bool cc_help_number(const char *s){for(;*s;s++)if(*s<'0'||*s>'9')return false;return true;}
/* Count each real matched word occurrence once per field; duplicate query
 * terms don't inflate it. Whole words are exact; prefixes of three or
 * more letters are nearby. Never present manually curated tags as mentions. */
static CcHelpWords cc_help_words(const char *text,const CcHelpTerms *q){
    CcHelpWords r={0};char folded[512];cc_help_fold(text,folded,sizeof folded);
    for(char *p=folded;*p;){
        while(*p==' ')++p;if(!*p)break;
        char *word=p;while(*p&&*p!=' ')++p;char end=*p;*p=0;
        bool hit=false;
        for(unsigned i=0;i<q->count;i++){
            const char *t=q->tokens[i];const size_t len=strlen(t);const uint64_t bit=UINT64_C(1)<<i;
            if(!strcmp(word,t)){r.exact|=bit;r.found|=bit;hit=true;}
            else if(len>=3&&!cc_help_number(t)&&!strncmp(word,t,len)){r.found|=bit;hit=true;}
        }
        if(hit)++r.occurrences;*p=end;
    }
    return r;
}
static bool cc_help_title_phrase(const char *title,const CcHelpTerms *q){
    char folded[512];cc_help_fold(title,folded,sizeof folded);const char *p=folded;
    for(unsigned i=0;i<q->count;i++){
        while(*p==' ')++p;const size_t n=strlen(q->tokens[i]);
        if(strncmp(p,q->tokens[i],n)||(p[n]&&p[n]!=' '))return false;p+=n;
    }
    while(*p==' ')++p;return !*p;
}
static CcHelpMatch cc_help_in_language(unsigned a,const CcHelpTerms *q,bool title_only,bool english){
    const CcHelpArticle *entry=&cc_help_articles[a];const CcLanguageMode l=english?CC_LANG_ENGLISH:CC_LANG_SPANISH;
    const char *title=cc_text_in(entry->title,l);CcHelpWords full=cc_help_words(title,q);
    const unsigned title_hits=full.occurrences;
    if(!title_only)for(unsigned i=0;i<entry->step_count;i++){
        const CcHelpWords step=cc_help_words(cc_text_in(entry->steps[i],l),q);
        full.exact|=step.exact;full.found|=step.found;full.occurrences+=step.occurrences;
    }
    const unsigned matched=cc_help_bits(full.found),exact=cc_help_bits(full.exact);
    return (CcHelpMatch){a,matched,q->count,exact,full.occurrences,title_hits,
        !matched?0:exact==q->count?CC_HELP_EXACT:matched==q->count?CC_HELP_CLOSE:CC_HELP_PARTIAL,
        cc_help_title_phrase(title,q),english};
}
static bool cc_help_better(const CcHelpMatch *a,const CcHelpMatch *b){
    if(a->title_phrase!=b->title_phrase)return a->title_phrase;
    if(a->quality!=b->quality)return a->quality>b->quality;
    if(a->matched!=b->matched)return a->matched>b->matched;
    if(a->exact!=b->exact)return a->exact>b->exact;
    if(a->title_hits!=b->title_hits)return a->title_hits>b->title_hits;
    return a->occurrences>b->occurrences;
}
static CcHelpMatch cc_help_match(unsigned a,const CcHelpTerms *q,bool title_only,bool preferred_english){
    CcHelpMatch best=cc_help_in_language(a,q,title_only,preferred_english),other=cc_help_in_language(a,q,title_only,!preferred_english);
    /* Count one actual localized document, not duplicate translated words.
     * If the other language matches more closely, identify that language. */
    if(cc_help_better(&other,&best))best=other;
    if(!best.quality&&!title_only){
        const CcHelpWords tag=cc_help_words(cc_help_articles[a].keywords,q);
        if(tag.found){best.matched=cc_help_bits(tag.found);best.exact=cc_help_bits(tag.exact);best.quality=CC_HELP_RELATED;}
    }
    return best;
}
typedef struct {bool ready,title_only,english;unsigned category,count;char query[CC_HELP_QUERY];CcHelpMatch rows[CC_HELP_ARTICLES];} CcHelpResultCache;
static const CcHelpResultCache *cc_help_lookup(const CcHelpState *state){
    /* Search only when text, category, scope or language changes, never on
     * every pointer hit or animation frame. Stable sort preserves guide order
     * for equal relevance and unfiltered catalogues. */
    static CcHelpResultCache cache;const bool english=cc_language_english();
    if(cache.ready&&cache.category==state->category&&cache.title_only==state->title_only&&cache.english==english&&!strcmp(cache.query,state->query))return &cache;
    const CcHelpTerms q=cc_help_terms(state->query);unsigned count=0;
    for(unsigned order=0;order<CC_HELP_ARTICLES;order++){
        const unsigned a=cc_help_order[order];if(state->category&&state->category!=cc_help_articles[a].category)continue;
        CcHelpMatch m=q.count?cc_help_match(a,&q,state->title_only,english):(CcHelpMatch){.article=a,.english=english};
        if(q.count&&!m.quality)continue;
        unsigned pos=count++;
        while(pos>0&&cc_help_better(&m,&cache.rows[pos-1])){cache.rows[pos]=cache.rows[pos-1];--pos;}
        cache.rows[pos]=m;
    }
    cache.ready=true;cache.category=state->category;cache.title_only=state->title_only;cache.english=english;
    cache.count=count;memcpy(cache.query,state->query,sizeof cache.query);return &cache;
}
/* This catalogue is immutable. Only regenerate the three selectable
 * completions on a draft, language or title-scope change. Search submission
 * already clears the category, so completion uses the same all-guide scope. */
static bool cc_help_suggestions(const CcHelpState *s,CcSearchSuggestions *out)
{
    static struct {bool ready,title_only,english;char draft[CC_HELP_QUERY];CcSearchSuggestions items;} cache;
    const bool english=cc_language_english();
    if(!cache.ready||cache.title_only!=s->title_only||cache.english!=english||strcmp(cache.draft,s->draft)){
        cache.ready=true;cache.title_only=s->title_only;cache.english=english;
        strcpy(cache.draft,s->draft);cache.items=(CcSearchSuggestions){0};
        char folded[CC_HELP_QUERY];
        if(cc_suggest_fold(s->draft,folded,sizeof folded)){
            for(unsigned lang=0;lang<2;++lang){
                const CcLanguageMode l=(english^(lang!=0))?CC_LANG_ENGLISH:CC_LANG_SPANISH;
                for(unsigned i=0;i<CC_HELP_ARTICLES;++i){
                    const CcHelpArticle *a=&cc_help_articles[cc_help_order[i]];
                    const char *title=cc_text_in(a->title,l);
                    const unsigned score=cc_suggest_match(s->draft,title);
                    if(score)cc_suggest_offer(&cache.items,title,2000+score+(lang?0:20),CC_HELP_QUERY);
                    if(!s->title_only){
                        if(!lang)cc_suggest_completions(&cache.items,s->draft,a->keywords,1300,CC_HELP_QUERY);
                        for(unsigned step=0;step<a->step_count;++step)
                            cc_suggest_completions(&cache.items,s->draft,cc_text_in(a->steps[step],l),900+(lang?0:20),CC_HELP_QUERY);
                    }
                }
            }
        }
    }
    return cc_suggest_publish(out,&cache.items);
}
static unsigned cc_help_results(const CcHelpState *state,unsigned out[CC_HELP_ARTICLES]){
    const CcHelpResultCache *r=cc_help_lookup(state);
    for(unsigned i=0;i<r->count;i++)out[i]=r->rows[i].article;return r->count;
}
/* Scene keys reserve all guide pages, not just two steps; focus changes
 * inside a catalogue row must not animate the whole document. */
static size_t cc_help_scene_focus(const CcHelpState *s,int page){
    if(page==163||page==165)return s->article*(CC_HELP_MAX_STEPS+1)+s->step_page;
    if(page==162)return (((s->title_only?CC_HELP_CATEGORIES:0)+s->category)*(CC_HELP_ARTICLES+1)+s->page)*8+s->focus;
    return 0;
}
static bool cc_help_scene_changed(int page,int previous,size_t focus,size_t old_focus){
    const bool now=page==162||page==163||page==165,was=previous==162||previous==163||previous==165;
    return (now||page==67)&&(was||previous==67)&&(now||was)&&
        (page!=previous||(page==162?focus/8!=old_focus/8:page==163&&focus!=old_focus));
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
    unsigned last=2+cc_help_page_rows(n,s->page);if(s->focus>last)s->focus=last;
}
static void cc_help_category(CcHelpState *s,int direction){
    s->category=(s->category+CC_HELP_CATEGORIES+(direction<0?-1:1))%CC_HELP_CATEGORIES;
    s->page=0;s->focus=2;
}
static void cc_help_query_begin(CcHelpState *s){memcpy(s->draft,s->query,sizeof s->draft);s->keyboard=true;}
static bool cc_help_query_clear(CcHelpState *s){
    if(cc_search_blank(s->query))return false;
    s->query[0]=s->draft[0]=0;s->category=s->page=s->focus=0;s->title_only=false;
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

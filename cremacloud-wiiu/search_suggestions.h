#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { CC_SUGGEST_COUNT=3, CC_SEARCH_TITLE_CAP=256 };
typedef struct {
    unsigned count,score[CC_SUGGEST_COUNT];
    char text[CC_SUGGEST_COUNT][CC_SEARCH_TITLE_CAP];
} CcSearchSuggestions;

/* Keyboard ASCII and real localized names share the same case/diacritic
 * folding. Preserve the original spelling in the selectable suggestion. */
static inline unsigned char cc_suggest_char(const char **p)
{
    unsigned char c=(unsigned char)*(*p)++;
    if(c>='A'&&c<='Z')return c+32;
    if(c==0xc3&&((unsigned char)**p&0xc0)==0x80){
        switch((unsigned char)*(*p)++|0x20){
            case 0xa0:case 0xa1:case 0xa2:case 0xa3:case 0xa4:return 'a';
            case 0xa8:case 0xa9:case 0xaa:case 0xab:return 'e';
            case 0xac:case 0xad:case 0xae:case 0xaf:return 'i';
            case 0xb1:return 'n';
            case 0xb2:case 0xb3:case 0xb4:case 0xb5:case 0xb6:return 'o';
            case 0xb9:case 0xba:case 0xbb:case 0xbc:return 'u';
            default:return ' ';
        }
    }
    if(c>=128){while(((unsigned char)**p&0xc0)==0x80)++*p;return ' ';}
    return (c>='a'&&c<='z')||(c>='0'&&c<='9')?c:' ';
}
static inline size_t cc_suggest_fold(const char *s,char *out,size_t cap)
{
    size_t n=0;
    if(!cap)return 0;
    while(*s&&n+1<cap){
        unsigned char c=cc_suggest_char(&s);
        if(c==' '&&(!n||out[n-1]==' '))continue;
        out[n++]=(char)c;
    }
    if(n&&out[n-1]==' ')--n;
    out[n]=0;return n;
}
static inline unsigned cc_suggest_match(const char *query,const char *candidate)
{
    char q[CC_SEARCH_TITLE_CAP],t[512];
    const size_t n=cc_suggest_fold(query,q,sizeof q),m=cc_suggest_fold(candidate,t,sizeof t);
    if(!n||!m)return 0;
    if(!strcmp(q,t))return 900;
    if(!strncmp(q,t,n))return 800;
    const char *part=t;bool inside=false;
    while((part=strstr(part,q))){
        if(part==t||part[-1]==' ')return 700;
        if(n>=3)inside=true;
        ++part;
    }
    if(inside)return 500;
    /* All typed words must match; a short prefix only matches a word
     * boundary, so one letter doesn't match every occurrence inside words. */
    for(char *word=q;*word;){
        size_t len=strcspn(word," ");bool found=false;
        for(const char *w=t;*w;){
            size_t wn=strcspn(w," ");
            if(wn>=len&&!memcmp(w,word,len)){found=true;break;}
            w+=wn;if(*w)++w;
        }
        if(!found)return 0;
        word+=len;if(*word)++word;
    }
    return 400;
}
static inline void cc_suggest_offer(CcSearchSuggestions *list,const char *text,unsigned score,size_t limit)
{
    const size_t len=strlen(text);
    if(!score||!len||len>=limit||len>=CC_SEARCH_TITLE_CAP)return;
    char key[CC_SEARCH_TITLE_CAP];if(!cc_suggest_fold(text,key,sizeof key))return;
    /* MLC/USB duplicates, case and accent variants become one selectable
     * label. For an equal score keep source order (preferred language first). */
    for(unsigned i=0;i<list->count;++i){
        char other[CC_SEARCH_TITLE_CAP];cc_suggest_fold(list->text[i],other,sizeof other);
        if(strcmp(key,other))continue;
        if(score<=list->score[i])return;
        for(unsigned j=i+1;j<list->count;++j){
            list->score[j-1]=list->score[j];memcpy(list->text[j-1],list->text[j],sizeof list->text[j]);
        }
        --list->count;break;
    }
    unsigned at=0;
    while(at<list->count&&list->score[at]>=score)++at;
    if(at>=CC_SUGGEST_COUNT)return;
    if(list->count<CC_SUGGEST_COUNT)++list->count;
    for(unsigned j=list->count-1;j>at;--j){
        list->score[j]=list->score[j-1];memcpy(list->text[j],list->text[j-1],sizeof list->text[j]);
    }
    list->score[at]=score;memset(list->text[at],0,sizeof list->text[at]);memcpy(list->text[at],text,len);
}
static inline bool cc_suggest_publish(CcSearchSuggestions *out,const CcSearchSuggestions *next)
{
    bool changed=out->count!=next->count;
    for(unsigned i=0;!changed&&i<next->count;++i)changed=strcmp(out->text[i],next->text[i])!=0;
    if(changed)*out=*next;
    return changed;
}
static inline bool cc_suggest_select(const CcSearchSuggestions *list,unsigned item,char *query,size_t cap)
{
    if(item>=list->count||strlen(list->text[item])>=cap)return false;
    strcpy(query,list->text[item]);return true;
}
/* The catalogue's displayed name has an artificial storage suffix. Never
 * search by that suffix or suggest its synthetic fallback hexadecimal ID. */
static inline bool cc_suggest_game_name(const char *name,char out[CC_SEARCH_TITLE_CAP])
{
    size_t n=strlen(name);
    const char *suffixes[]={" \xc2\xb7 USB"," \xc2\xb7 Consola"};
    for(unsigned i=0;i<2;++i){
        size_t size=strlen(suffixes[i]);
        if(n>=size&&!strcmp(name+n-size,suffixes[i])){n-=size;break;}
    }
    if(!n||n>=CC_SEARCH_TITLE_CAP)return false;
    if(n==16){
        bool id=true;
        for(size_t i=0;i<n;++i){unsigned char c=(unsigned char)name[i]|32;id&=(name[i]>='0'&&name[i]<='9')||(c>='a'&&c<='f');}
        if(id)return false;
    }
    memcpy(out,name,n);out[n]=0;return true;
}
/* Complete the final word from a real tutorial keyword/content field.
 * Use the original UTF-8 occurrence, retain previous typed words. */
static inline void cc_suggest_completions(CcSearchSuggestions *list,const char *query,const char *field,unsigned priority,size_t limit)
{
    if(!cc_suggest_match(query,field))return;
    const char *last=query,*p=query,*start=NULL;
    bool active=false;
    while(*p){
        const char *before=p;const unsigned char c=cc_suggest_char(&p);
        if(c!=' '){if(!active)last=before;active=true;}
        else active=false;
    }
    if(!active)return;
    char part[CC_SEARCH_TITLE_CAP];const size_t n=cc_suggest_fold(last,part,sizeof part);
    if(!n)return;
    for(p=field;*p;){
        const char *before=p;const unsigned char c=cc_suggest_char(&p);
        if(c!=' '){if(!start)start=before;if(*p)continue;before=p;}
        if(start){
            const size_t raw=(size_t)(before-start),prefix=(size_t)(last-query);
            if(raw&&prefix+raw<limit&&prefix+raw<CC_SEARCH_TITLE_CAP){
                char value[CC_SEARCH_TITLE_CAP],folded[CC_SEARCH_TITLE_CAP];
                memcpy(value,start,raw);value[raw]=0;
                const size_t full=cc_suggest_fold(value,folded,sizeof folded);
                if(full>n&&!strncmp(folded,part,n)){
                    memmove(value+prefix,value,raw+1);memcpy(value,query,prefix);
                    cc_suggest_offer(list,value,priority+(unsigned)(200-(full>199?199:full)),limit);
                }
            }
            start=NULL;
        }
    }
}

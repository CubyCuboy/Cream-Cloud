#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Cloud timestamps are UTC on disk/wire; these civil helpers never alter the
   console's clock, process TZ environment, or credentials. */
enum {
    CC_ZONE_CONSOLE=0, CC_ZONE_UTC, CC_ZONE_SANTIAGO,
    CC_ZONE_COYHAIQUE, CC_ZONE_PUNTA_ARENAS, CC_ZONE_BUENOS_AIRES,
    CC_ZONE_MEXICO, CC_ZONE_NEW_YORK, CC_ZONE_LOS_ANGELES,
    CC_ZONE_MADRID, CC_ZONE_LONDON, CC_ZONE_TOKYO, CC_ZONE_SYDNEY,
    CC_ZONE_FIXED, CC_ZONE_COUNT
};
enum { CC_ZONE_OFF_MIN=0, CC_ZONE_OFF_ZERO=48, CC_ZONE_OFF_MAX=104 };
typedef struct {unsigned zone,offset;} CloudZonePreference;
typedef struct {uint64_t utc;int16_t minutes;} CloudZoneTransition;
typedef struct {const CloudZoneTransition *values;unsigned count;} CloudZoneRules;
typedef struct {int year,month,day,hour,minute,second;} CloudCivil;
static inline bool cloud_zone_valid(CloudZonePreference p){return p.zone<CC_ZONE_COUNT&&p.offset<=CC_ZONE_OFF_MAX;}
static inline CloudZonePreference cloud_zone_default(void){return (CloudZonePreference){CC_ZONE_CONSOLE,CC_ZONE_OFF_ZERO};}
static inline CloudZonePreference cloud_zone_edit(CloudZonePreference p,unsigned choice){
    if(!cloud_zone_valid(p))p=cloud_zone_default();
    if(!choice)p.zone=(p.zone+1)%CC_ZONE_COUNT;
    else {if(p.zone!=CC_ZONE_FIXED){p.zone=CC_ZONE_FIXED;p.offset=CC_ZONE_OFF_ZERO;}
        if(choice==1&&p.offset>CC_ZONE_OFF_MIN)--p.offset;
        if(choice==2&&p.offset<CC_ZONE_OFF_MAX)++p.offset;}
    return p;
}
static inline bool cloud_leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
static inline int cloud_month_days(int y,int m){
    static const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return m>=1&&m<=12?(int)days[m-1]+(m==2&&cloud_leap(y)):0;
}
static inline int64_t cloud_days_before_year(int y){
    int64_t z=(int64_t)y-1;
    return (int64_t)(y-1970)*365+(z/4-z/100+z/400)-(1969/4-1969/100+1969/400);
}
static inline bool cloud_civil_epoch(CloudCivil c,int64_t *out){
    if(c.year<1970||c.year>9999||c.day<1||c.day>cloud_month_days(c.year,c.month)||
       c.hour<0||c.hour>23||c.minute<0||c.minute>59||c.second<0||c.second>59)return false;
    int64_t day=cloud_days_before_year(c.year);
    for(int m=1;m<c.month;m++)day+=cloud_month_days(c.year,m);
    *out=(day+c.day-1)*86400+c.hour*3600+c.minute*60+c.second;
    return true;
}
static inline bool cloud_epoch_civil(int64_t t,CloudCivil *out){
    if(t<0||t>=cloud_days_before_year(10000)*86400)return false;
    int64_t days=t/86400,rest=t%86400;
    int y=1970+(int)(days/365);if(y>9999)y=9999;
    while(cloud_days_before_year(y)>days)--y;
    while(y<9999&&cloud_days_before_year(y+1)<=days)++y;
    days-=cloud_days_before_year(y);int m=1;
    while(m<12&&days>=cloud_month_days(y,m)){days-=cloud_month_days(y,m);++m;}
    *out=(CloudCivil){y,m,(int)days+1,(int)(rest/3600),(int)(rest/60%60),(int)(rest%60)};
    return true;
}
static inline int cloud_digits(const char *s,unsigned n){
    int value=0;for(unsigned i=0;i<n;i++){if(s[i]<'0'||s[i]>'9')return -1;value=value*10+s[i]-'0';}return value;
}
static inline bool cloud_iso_epoch(const char *s,int64_t *out){
    if(!s||strlen(s)<19||s[4]!='-'||s[7]!='-'||(s[10]!='T'&&s[10]!=' ')||s[13]!=':'||s[16]!=':')return false;
    CloudCivil c={cloud_digits(s,4),cloud_digits(s+5,2),cloud_digits(s+8,2),
        cloud_digits(s+11,2),cloud_digits(s+14,2),cloud_digits(s+17,2)};
    int64_t value;if(!cloud_civil_epoch(c,&value))return false;
    const char *suffix=s+19;
    if(*suffix=='.'){++suffix;if(*suffix<'0'||*suffix>'9')return false;
        while(*suffix>='0'&&*suffix<='9')++suffix;}
    int minutes=0;
    if(!*suffix&&s[10]==' '){/* Canonical UTC already normalized in DriveView. */}
    else if(!strcmp(suffix,"Z")){}
    else if((*suffix=='+'||*suffix=='-')&&(strlen(suffix)==6||strlen(suffix)==5)){
        size_t len=strlen(suffix);if(len==6&&suffix[3]!=':')return false;
        int h=cloud_digits(suffix+1,2),m=cloud_digits(suffix+(len==6?4:3),2);
        if(h<0||h>14||m<0||m>59||(h==14&&m))return false;
        minutes=(h*60+m)*(*suffix=='-'?-1:1);
    }else return false;
    value-=(int64_t)minutes*60;CloudCivil check;
    if(!cloud_epoch_civil(value,&check))return false;*out=value;return true;
}
static inline bool cloud_utc_text(int64_t utc,char out[21],bool wire){
    CloudCivil c;if(!cloud_epoch_civil(utc,&c)){out[0]=0;return false;}
    snprintf(out,21,"%04d-%02d-%02d%c%02d:%02d:%02d%s",c.year,c.month,c.day,wire?'T':' ',c.hour,c.minute,c.second,wire?"Z":"");
    return true;
}
static inline bool cloud_normalize_utc(const char *input,char out[21]){
    int64_t utc;out[0]=0;return input&&strlen(input)>19&&cloud_iso_epoch(input,&utc)&&cloud_utc_text(utc,out,false);
}

/* Google HTTPS Date is read as UTC without relying on libc's local time. */
static inline bool cloud_http_date(const char *s,size_t n,int64_t *utc){
    if(!s||n<29||s[3]!=','||s[4]!=' '||s[7]!=' '||s[11]!=' '||s[16]!=' '||
       s[19]!=':'||s[22]!=':'||s[25]!=' '||memcmp(s+26,"GMT",3))return false;
    static const char *const months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    int month=0;for(int i=0;i<12;i++)if(!memcmp(s+8,months[i],3)){month=i+1;break;}
    if(!month)return false;
    CloudCivil c={cloud_digits(s+12,4),month,cloud_digits(s+5,2),cloud_digits(s+17,2),cloud_digits(s+20,2),cloud_digits(s+23,2)};
    if(c.year<2010||c.year>2100)return false;
    for(size_t i=29;i<n;i++)if(s[i]!='\r'&&s[i]!='\n'&&s[i]!=' '&&s[i]!='\t')return false;
    return cloud_civil_epoch(c,utc);
}
/* Match the console's actual wall clock to a same-response UTC Date. Only
   quarter-hour offsets within a bounded clock error are considered known.
   This gives its present offset, not an IANA rule or historical DST. */
static inline bool cloud_console_offset(int64_t server,CloudCivil wall,int *minutes){
    int64_t local;if(!cloud_civil_epoch(wall,&local))return false;
    int64_t delta=local-server,rounded=(delta>=0?(delta+450)/900:(delta-450)/900)*900;
    if(rounded<-12*3600||rounded>14*3600||delta-rounded<-120||delta-rounded>120)return false;
    *minutes=(int)(rounded/60);return true;
}

#include "cloud_zone_transitions.inc"
static inline bool cloud_region_offset(unsigned region,int64_t utc,int *minutes){
    if(region<CC_ZONE_SANTIAGO||region>CC_ZONE_SYDNEY||utc<0||(uint64_t)utc>=CC_ZONE_TABLE_END)return false;
    const CloudZoneRules *r=&cc_zone_rules[region-CC_ZONE_SANTIAGO];
    if(!r->count||(uint64_t)utc<r->values[0].utc)return false;
    unsigned lo=0,hi=r->count;
    while(hi-lo>1){unsigned mid=lo+(hi-lo)/2;if(r->values[mid].utc<=(uint64_t)utc)lo=mid;else hi=mid;}
    *minutes=r->values[lo].minutes;return true;
}
static inline void cloud_offset_text(int minutes,char out[10]){
    unsigned magnitude=(unsigned)(minutes<0?-minutes:minutes);
    snprintf(out,10,"%c%02u:%02u",minutes<0?'-':'+',magnitude/60,magnitude%60);
}
static inline bool cloud_zone_offset(CloudZonePreference p,int64_t utc,bool console_known,int console_minutes,int *minutes){
    if(!cloud_zone_valid(p))p=cloud_zone_default();
    switch(p.zone){
    case CC_ZONE_CONSOLE:if(!console_known)return false;*minutes=console_minutes;return true;
    case CC_ZONE_UTC:*minutes=0;return true;
    case CC_ZONE_FIXED:*minutes=((int)p.offset-CC_ZONE_OFF_ZERO)*15;return true;
    default:return cloud_region_offset(p.zone,utc,minutes);}
}
typedef struct {CloudCivil console,selected;bool console_valid,selected_valid,difference_valid;
    int difference_minutes;} CloudZoneComparison;
static inline CloudZoneComparison cloud_zone_compare(CloudZonePreference p,CloudCivil wall,bool verified,int64_t utc){
    CloudZoneComparison c={0};int64_t wall_epoch;
    c.console=wall;c.console_valid=cloud_civil_epoch(wall,&wall_epoch);
    if(p.zone==CC_ZONE_CONSOLE){c.selected=wall;c.selected_valid=c.console_valid;c.difference_valid=c.console_valid;return c;}
    if(!verified)return c;
    int console=0,selected=0;bool console_known=c.console_valid&&cloud_console_offset(utc,wall,&console);
    c.selected_valid=cloud_zone_offset(p,utc,console_known,console,&selected)&&cloud_epoch_civil(utc+(int64_t)selected*60,&c.selected);
    c.difference_valid=console_known&&c.selected_valid;if(c.difference_valid)c.difference_minutes=selected-console;
    return c;
}

/* Explicit offset in full details avoids ambiguous DST repeats. UTC fallback
   is always labeled Z; short rows preserve the Z rather than guessing locally. */
static inline bool cloud_local_stamp(const char *canonical,CloudZonePreference p,bool console_known,int console_minutes,
    bool short_form,char out[32]){
    int64_t utc;out[0]=0;if(!cloud_iso_epoch(canonical,&utc))return false;
    int offset=0;bool known=cloud_zone_offset(p,utc,console_known,console_minutes,&offset);
    CloudCivil c;if(!known||!cloud_epoch_civil(utc+(int64_t)offset*60,&c)){
        known=false;offset=0;if(!cloud_epoch_civil(utc,&c))return false;
    }
    char suffix[10];cloud_offset_text(offset,suffix);
    if(short_form)snprintf(out,32,"%02d/%02d %02d:%02d%s",c.day,c.month,c.hour,c.minute,known&&p.zone!=CC_ZONE_UTC?"":" Z");
    else snprintf(out,32,"%04d-%02d-%02d %02d:%02d %s",c.year,c.month,c.day,c.hour,c.minute,known&&p.zone!=CC_ZONE_UTC?suffix:"Z");
    return true;
}

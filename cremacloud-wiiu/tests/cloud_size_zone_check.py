"""Real native metadata walker and timestamp/region parsers; no network."""
from pathlib import Path
import os, shutil, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
code=r"""
#include "cloud_size.h"
#include "cloud_zone.h"
#include <stdio.h>
#include <assert.h>

typedef struct {int mode,requests;bool cancel;} Fixture;
static bool stop(void *p){return ((Fixture*)p)->cancel;}
static CloudSizeFetch fetch(void *ctx,const char *id,const char *token,cJSON **doc){
    Fixture *f=ctx;f->requests++;*doc=NULL;
    if(f->mode==8)return CC_SIZE_FETCH_FAILED;
    if(f->mode==9)return CC_SIZE_FETCH_CANCELLED;
    if(f->mode==6){
        /* The exact limit is a lower bound, never an invented complete sum. */
        const char *next=token[0]?token:"page";
        char text[180];snprintf(text,sizeof(text),"{\"files\":[{\"id\":\"leaf%d\",\"mimeType\":\"x\",\"size\":\"1\"}],\"nextPageToken\":\"%s%d\"}",f->requests,next[0]=='p'?"p":"q",f->requests);
        *doc=cJSON_Parse(text);return CC_SIZE_FETCH_OK;
    }
    if(f->mode==7){
        char text[180];snprintf(text,sizeof(text),"{\"files\":[{\"id\":\"level%d\",\"mimeType\":\"application/vnd.google-apps.folder\"}]}",f->requests);
        *doc=cJSON_Parse(text);return CC_SIZE_FETCH_OK;
    }
    if(!strcmp(id,"root")){
        if(!*token)*doc=cJSON_Parse(
            "{\"files\":[{\"id\":\"a\",\"mimeType\":\"x\",\"size\":\"100\"},"
            "{\"id\":\"sub\",\"mimeType\":\"application/vnd.google-apps.folder\",\"size\":\"999999\"}],\"nextPageToken\":\"next\"}");
        else if(f->mode==2)*doc=cJSON_Parse("{\"files\":[],\"nextPageToken\":\"next\"}");
        else if(f->mode==3)return CC_SIZE_FETCH_FAILED;
        else *doc=cJSON_Parse("{\"files\":[{\"id\":\"a\",\"mimeType\":\"x\",\"size\":\"100\"},"
                              "{\"id\":\"zero\",\"mimeType\":\"x\",\"size\":\"0\"}]}");
    }else if(!strcmp(id,"sub")){
        assert(!*token);
        if(f->mode==1)*doc=cJSON_Parse("{\"files\":[{\"id\":\"b\",\"mimeType\":\"x\",\"size\":\"55\"},"
            "{\"id\":\"missing\",\"mimeType\":\"x\",\"appProperties\":{\"sizeBytes\":\"123456\"}}]}");
        else if(f->mode==4)*doc=cJSON_Parse("{\"files\":[{\"id\":\"huge\",\"mimeType\":\"x\",\"size\":\"18446744073709551615\"}]}");
        else if(f->mode==5)*doc=cJSON_Parse("{\"files\":[{\"id\":\"b\",\"mimeType\":\"x\",\"size\":\"55\"}],\"incompleteSearch\":true}");
        else *doc=cJSON_Parse("{\"files\":[{\"id\":\"b\",\"mimeType\":\"x\",\"size\":\"55\"},"
            "{\"id\":\"a\",\"mimeType\":\"x\",\"size\":\"100\"},{\"id\":\"root\",\"mimeType\":\"application/vnd.google-apps.folder\"}]}");
    }else if(!strcmp(id,"empty"))*doc=cJSON_Parse("{\"files\":[]}");
    else assert(!"unexpected query or shortcut download");
    return *doc?CC_SIZE_FETCH_OK:CC_SIZE_FETCH_FAILED;
}
static CloudSizeResult measure(int mode,const char *root){Fixture f={.mode=mode};return cloud_size_walk(root,fetch,stop,&f);}
static int64_t epoch(const char *stamp){int64_t t;assert(cloud_iso_epoch(stamp,&t));return t;}
static void region(unsigned z,const char *date,int expected){int offset=0;assert(cloud_region_offset(z,epoch(date),&offset)&&offset==expected);}
int main(void){
    CloudSizeResult s=measure(0,"root");assert(s.state==CC_SIZE_KNOWN&&s.bytes==155&&s.pages==3&&s.items==4);
    s=measure(0,"empty");assert(s.state==CC_SIZE_KNOWN&&s.bytes==0&&s.pages==1);
    s=measure(1,"root");assert(s.state==CC_SIZE_PARTIAL&&s.bytes==155);
    s=measure(2,"root");assert(s.state==CC_SIZE_PARTIAL&&s.bytes==100&&s.pages==2);
    s=measure(3,"root");assert(s.state==CC_SIZE_PARTIAL&&s.bytes==100&&s.pages==2);
    s=measure(4,"root");assert(s.state==CC_SIZE_PARTIAL&&s.bytes==100);
    s=measure(5,"root");assert(s.state==CC_SIZE_PARTIAL&&s.bytes==155);
    s=measure(6,"root");assert(s.state==CC_SIZE_PARTIAL&&s.pages==CC_SIZE_MAX_PAGES&&s.bytes==CC_SIZE_MAX_PAGES);
    s=measure(7,"root");assert(s.state==CC_SIZE_UNKNOWN&&s.pages==CC_SIZE_MAX_DEPTH+1);
    s=measure(8,"root");assert(s.state==CC_SIZE_UNKNOWN&&!s.cancelled&&s.pages==1);
    s=measure(9,"root");assert(s.state==CC_SIZE_UNKNOWN&&s.cancelled);
    s=measure(0,"../invalid");assert(s.state==CC_SIZE_UNKNOWN&&!s.pages);
    char utc[21],stamp[32];
    assert(cloud_normalize_utc("2026-02-28T23:45:01.999-03:00",utc)&&!strcmp(utc,"2026-03-01 02:45:01"));
    assert(!cloud_normalize_utc("2026-02-29T00:00:00Z",utc));
    assert(!cloud_normalize_utc("2026-02-28 00:00:00",utc)); /* no fabricated UTC from a naive legacy value */
    assert(!cloud_normalize_utc("2026-04-31T12:00:00Z",utc));
    assert(cloud_normalize_utc("2024-02-29T12:00:00+05:30",utc)&&!strcmp(utc,"2024-02-29 06:30:00"));
    assert(!cloud_normalize_utc("2026-04-01T00:00:00+14:30",utc));
    region(CC_ZONE_SANTIAGO,"2026-01-15T12:00:00Z",-180);
    region(CC_ZONE_SANTIAGO,"2026-07-15T12:00:00Z",-240);
    region(CC_ZONE_COYHAIQUE,"2026-07-15T12:00:00Z",-180);
    region(CC_ZONE_PUNTA_ARENAS,"2026-07-15T12:00:00Z",-180);
    region(CC_ZONE_NEW_YORK,"2026-03-08T06:59:59Z",-300);
    region(CC_ZONE_NEW_YORK,"2026-03-08T07:00:00Z",-240);
    region(CC_ZONE_MADRID,"2026-01-15T12:00:00Z",60);
    region(CC_ZONE_MADRID,"2026-07-15T12:00:00Z",120);
    region(CC_ZONE_TOKYO,"2026-07-15T12:00:00Z",540);
    int offset=0;assert(!cloud_region_offset(CC_ZONE_SANTIAGO,epoch("2051-01-01T00:00:00Z"),&offset));
    assert(cloud_local_stamp("2026-07-15 01:15:00",(CloudZonePreference){CC_ZONE_SANTIAGO,48},false,0,false,stamp)&&
           !strcmp(stamp,"2026-07-14 21:15 -04:00"));
    assert(cloud_local_stamp("2026-07-15 01:15:00",cloud_zone_default(),false,0,true,stamp)&&!strcmp(stamp,"15/07 01:15 Z"));
    assert(cloud_local_stamp("2026-07-15 01:15:00",cloud_zone_default(),true,-180,false,stamp)&&!strcmp(stamp,"2026-07-14 22:15 -03:00"));
    assert(cloud_local_stamp("2051-01-01 08:15:00",(CloudZonePreference){CC_ZONE_SANTIAGO,48},false,0,false,stamp)&&!strcmp(stamp,"2051-01-01 08:15 Z"));
    int64_t now;assert(cloud_iso_epoch("2026-07-15T01:15:00Z",&now));
    CloudZoneComparison comp=cloud_zone_compare((CloudZonePreference){CC_ZONE_SANTIAGO,48},(CloudCivil){2026,7,14,22,15,0},true,now);
    assert(comp.selected_valid&&comp.difference_valid&&comp.selected.hour==21&&comp.difference_minutes==-60);
    comp=cloud_zone_compare(cloud_zone_default(),(CloudCivil){2026,7,14,22,15,0},false,0);
    assert(comp.selected_valid&&comp.difference_valid&&comp.selected.hour==22&&comp.difference_minutes==0);
    comp=cloud_zone_compare((CloudZonePreference){CC_ZONE_FIXED,48},(CloudCivil){2026,7,14,22,15,0},false,0);
    assert(comp.console_valid&&!comp.selected_valid&&!comp.difference_valid);
    CloudZonePreference p=cloud_zone_edit(cloud_zone_default(),1);
    assert(p.zone==CC_ZONE_FIXED&&p.offset==CC_ZONE_OFF_ZERO-1);
    for(int i=0;i<140;i++)p=cloud_zone_edit(p,2);
    assert(p.offset==CC_ZONE_OFF_MAX);
    assert(cloud_local_stamp("2026-07-15 14:15:00",p,false,0,false,stamp)&&!strcmp(stamp,"2026-07-16 04:15 +14:00"));
    for(int i=0;i<140;i++)p=cloud_zone_edit(p,1);assert(p.offset==CC_ZONE_OFF_MIN);
    int64_t server=0;
    const char *date="Thu, 24 Dec 2026 14:25:00 GMT\r\n";
    assert(cloud_http_date(date,strlen(date),&server)&&server==epoch("2026-12-24T14:25:00Z"));
    assert(cloud_console_offset(server,(CloudCivil){2026,12,24,11,25,01},&offset)&&offset==-180);
    assert(!cloud_console_offset(server,(CloudCivil){2026,12,24,11,30,0},&offset));
    assert(!cloud_http_date("Thu, 24 Dec 2026 14:25:00 PST",29,&server));
    puts("Cloud recursive size: exact, partial, unknown, limits/cycles, no app estimates; IANA zones, DST, UTC offset normalization and explicit fallback passed.");
}
"""
worker=(root/'drive_cloud_size.inc').read_text('utf8')
drive=(root/'drive.c').read_text('utf8')
assert 'CURLOPT_HTTPGET,1L' in worker and 'CURLOPT_POSTFIELDS' not in worker and 'alt=media' not in worker
assert 'CC_SIZE_MAX_PAGES' in (root/'cloud_size.h').read_text('utf8')
assert 'size_job.generation==size_generation' in worker and 'memset(size_cache,0' in worker
assert 'drive_size_invalidate();memset(mii_cache,0' in drive and 'if(drive_size_publish(now))return true;' in drive
assert 'drive_verified_utc(&now)' in drive and 'cloud_http_date(data+pos,n-pos,&response.utc_date)' in drive and 'drive_clock_observe(response.utc_date)' in drive
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(code,encoding='utf8')
    cjson=str(root/'third_party/cJSON.c')
    cmd=(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c',cjson] if shutil.which('cl')
         else ['cc','-std=c11','-I'+str(root),'check.c',cjson,'-o','check'])
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)

"""Autocomplete uses resident save names, the existing scope/filter and a bounded cache."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'saves.c').read_text('utf8')
u=(root/'ui.c').read_text('utf8')
m=(root/'main.c').read_text('utf8')
def cut(src,a,b):
    i=src.index(a);return src[i:src.index(b,i+len(a))]
def block(src,begin):
    i=src.index(begin);start=src.index('{',i);depth=0
    for j in range(start,len(src)):
        if src[j]=='{':depth+=1
        elif src[j]=='}':
            depth-=1
            if not depth:return src[i:j+1]
    raise AssertionError(begin)
save=block(s,'bool saves_search_suggestions(')
assert 'saves_search_suggestions(view->query,&view->search_suggestions)' in u
assert 'if(ui_search_suggestions_tick(&view))dirty=true;' in m
assert '++suggest_names_revision' in block(s,'bool saves_poll_icons(')
assert '++suggest_revision' in block(s,'void saves_set_filter(')
assert '++suggest_revision' in block(s,'void saves_close(')
assert 'work<256' in save
for forbidden in ['read_title_name(', 'title_name(', 'ACPGet', 'fopen(', 'start_title_job(', 'saves_game(', 'saves_set_filter(']:
    assert forbidden not in save
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "search_suggestions.h"
enum {SAVE_LOCATION_ALL,SAVE_LOCATION_MLC,SAVE_LOCATION_USB,SAVE_LOCATION_COUNT};
enum {SAVE_DATE_ALL,SAVE_DATE_THIS_YEAR,SAVE_DATE_OLDER,SAVE_DATE_UNKNOWN,SAVE_DATE_COUNT};
enum {ACP_DEVICE_TYPE_MLC,ACP_DEVICE_TYPE_USB};
typedef struct {uint64_t id;int device;char name[256],full_name[256];} SaveTitle;
typedef struct {bool favorite;} GamePreference;
static SaveTitle titles[600];
static GamePreference prefs[600];
static const GamePreference *game_preference(uint64_t id,bool create){(void)create;return &prefs[id];}
static size_t title_count;
static unsigned suggest_revision,suggest_names_revision,filter_location,filter_date;
static uint16_t filter_account,account_matches[600],modified_year[600][13];
static bool account_scan_cached,date_scan_cached,loading_catalog,opened=true,favorites_only;
typedef struct {unsigned tm_year;} OSCalendarTime;
static uint64_t OSGetTime(void){return 0;}
static void OSTicksToCalendarTime(uint64_t t,OSCalendarTime *out){(void)t;out->tm_year=2026;}
static char filter[CC_SEARCH_TITLE_CAP],filter_words[CC_SEARCH_TITLE_CAP];
static const char *terms[CC_SEARCH_TITLE_CAP/2];
static size_t term_count,match_count,filter_cursor;
static bool saved_query_checked;
#ifdef _MSC_VER
#define strtok_r strtok_s
#endif
"""+cut(s,'static bool save_location_matches(','/* At most 256')+save+"\n"+cut(s,'static void search_text(', 'static int compare_matches(')+"\n"+block(s,'void saves_set_filter(')+r"""
static void add(unsigned i,const char *name,const char *full,int device,bool favorite){
    titles[i].id=i;titles[i].device=device;
    snprintf(titles[i].name,sizeof titles[i].name,"%s",name);
    snprintf(titles[i].full_name,sizeof titles[i].full_name,"%s",full);
    prefs[i].favorite=favorite;if(i>=title_count)title_count=i+1;
}
static void ready(const char *q,CcSearchSuggestions *out){for(unsigned i=0;i<5;++i)saves_search_suggestions(q,out);}
static bool contains(const CcSearchSuggestions *list,const char *value){
    for(unsigned i=0;i<list->count;++i)if(!strcmp(list->text[i],value))return true;return false;
}
typedef struct {int x,y,w,h;} Rect;
static Rect painted;
static int font_height=18,labels;static bool elided,focused;
enum {accent=1,border,beige,cream,ink,ICON_SEARCH};
static void card(Rect r,unsigned edge,unsigned face){(void)edge;(void)face;painted=r;labels=0;elided=focused=false;}
static void focus_line(Rect r){assert(r.x==painted.x&&r.y==painted.y&&r.w==painted.w&&r.h==painted.h);focused=true;}
static void action_icon(int x,int y,int scale,int icon,unsigned color){
    (void)scale;(void)icon;(void)color;assert(x>=painted.x&&y>=painted.y);
}
static int cloud_font_height(int size){(void)size;return font_height;}
static int cloud_measure(const char *text,int size){
    (void)size;int pixels=0;for(;*text;++text)if(((unsigned char)*text&0xc0)!=0x80)pixels+=10;return pixels;
}
static void cloud_top_label(int x,int y,int width,int size,unsigned color,const char *text){
    (void)size;(void)color;assert(x>=painted.x&&x+width<=painted.x+painted.w&&y>=painted.y&&y+font_height<=painted.y+painted.h);
    assert(cloud_measure(text,1)<=width);++labels;if(strstr(text,"..."))elided=true;
}
"""+block(u,"static size_t cloud_line(char line[192],const char *text,int width,int size)\n{")+"\n"+block(u,"static void draw_search_suggestion(")+r"""
static void check_chips(void){
    for(int width=256;width<=782;width+=263){
        font_height=18;
        draw_search_suggestion((Rect){36,165,width,44},"Zelda",true);assert(focused&&labels==1&&!elided);
        draw_search_suggestion((Rect){36,165,width,44},
           "The Legend of Zelda: Breath of the Wild — edición especial extremadamente larga con muchos caracteres para comprobar el límite del texto",false);
        assert(labels==2&&!focused);
        if(width==256)assert(elided);
        font_height=24;
        draw_search_suggestion((Rect){36,165,width,44},
           "The Legend of Zelda: Breath of the Wild — edición especial extremadamente larga con muchos caracteres para comprobar el límite del texto",true);
        assert(labels==1&&elided&&focused);
    }
}
int main(void){
    check_chips();
    CcSearchSuggestions result={0};
    const char *long_title="The Legend of Zelda: Breath of the Wild – edición de prueba";
    add(0,"Zelda · Consola",long_title,ACP_DEVICE_TYPE_MLC,true);
    add(1,"Zelda · USB",long_title,ACP_DEVICE_TYPE_USB,false);
    add(2,"Pokémon · Consola","Pokémon",ACP_DEVICE_TYPE_MLC,true);
    add(3,"000500001012abcd · USB","000500001012abcd · USB",ACP_DEVICE_TYPE_USB,true);
    add(4,"Mario Kart 8 · Consola","Mario Kart 8",ACP_DEVICE_TYPE_MLC,false);
    add(5,"Mario Party · USB","Mario Party",ACP_DEVICE_TYPE_USB,true);
    /* A hit near the end proves suggestions aren't restricted to the
       current paginated results or to the first scan slice. */
    add(599,"Super Mario 3D World · USB","Super Mario 3D World",ACP_DEVICE_TYPE_USB,false);
    assert(!saves_search_suggestions("mario",&result)&&!result.count);
    assert(!saves_search_suggestions("mario",&result)&&!result.count);
    assert(saves_search_suggestions("mario",&result)&&result.count==3);
    assert(contains(&result,"Mario Kart 8")&&contains(&result,"Mario Party")&&contains(&result,"Super Mario 3D World"));
    assert(!saves_search_suggestions("mario",&result));
    ready("zel",&result);assert(result.count==1&&contains(&result,"Zelda"));
    ready("breath",&result);assert(result.count==1&&contains(&result,long_title));
    char query[CC_SEARCH_TITLE_CAP];assert(cc_suggest_select(&result,0,query,sizeof query)&&strlen(query)>40);
    saves_set_filter(query);assert(title_score(long_title)>=0&&!strcmp(filter,"the legend of zelda breath of the wild edicion de prueba"));
    ready("POKEMON",&result);assert(result.count==1&&contains(&result,"Pokémon"));
    ready("000500",&result);assert(!result.count);
    ready("unknown not a game",&result);assert(!result.count);
    ready("mario",&result);assert(result.count==3);
    /* Same actual revision and normalized draft: no refresh on idle frames.
       A genuine metadata revision eventually replaces the complete set. */
    add(599,"Mario Deluxe · USB","Mario Deluxe",ACP_DEVICE_TYPE_USB,false);
    assert(!saves_search_suggestions("MARIO",&result)&&contains(&result,"Super Mario 3D World"));
    ++suggest_names_revision;assert(!saves_search_suggestions("mario",&result)&&contains(&result,"Super Mario 3D World"));
    ready("mario",&result);assert(contains(&result,"Mario Deluxe")&&!contains(&result,"Super Mario 3D World"));
    favorites_only=true;++suggest_revision;ready("mario",&result);assert(result.count==1&&contains(&result,"Mario Party"));
    favorites_only=false;filter_location=SAVE_LOCATION_USB;++suggest_revision;
    ready("mario",&result);assert(result.count==2&&!contains(&result,"Mario Kart 8"));
    filter_location=SAVE_LOCATION_ALL;filter_account=1;++suggest_revision;
    ready("mario",&result);assert(!result.count);
    account_scan_cached=true;account_matches[4]=1;++suggest_revision;
    ready("mario",&result);assert(result.count==1&&contains(&result,"Mario Kart 8"));
    filter_account=0;filter_date=SAVE_DATE_THIS_YEAR;++suggest_revision;
    ready("mario",&result);assert(!result.count);
    date_scan_cached=true;modified_year[5][0]=2026;modified_year[4][0]=2025;++suggest_revision;
    ready("mario",&result);assert(result.count==1&&contains(&result,"Mario Party"));
    loading_catalog=true;assert(saves_search_suggestions("mario",&result)&&!result.count);
    loading_catalog=false;filter_date=0;++suggest_revision;ready("mario",&result);assert(result.count==3);
    assert(saves_search_suggestions("",&result)&&!result.count);
    assert(!cc_suggest_select(&result,0,query,sizeof query));
    puts("Native title autocomplete: bounded resident scan, real scope, UTF-8 full title commit, metadata cache, no synthetic IDs, reset.");
}
"""
with tempfile.TemporaryDirectory() as td:
    d=Path(td);(d/'check.c').write_text(code,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)

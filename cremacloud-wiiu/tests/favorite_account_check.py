"""Favorite a synthetic local profile; it only preselects the available exact ID."""
from pathlib import Path
import shutil, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
saves=(root/'saves.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
ui=(root/'ui.c').read_text(encoding='utf8')
persist=saves[saves.index('uint32_t saves_favorite_account(void)'):saves.index('static bool image_cache_entry(')]
start=saves.index('static bool cache_commit(')
commit=saves[start:saves.index('\n}\n',start)+3]
scope=main[main.index('if(t->scope_favorite_pending){'):main.index('bool step_prev=hit==UI_SCOPE_PREV')]
assert 't->scope_favorite_pending=false;dirty=true;' in scope
assert 'TRANSFER_CONFIRM' in main and 'if((accept||hit==UI_ONE||hit==UI_ALL) && choose_save_scope(t))' in main
assert 'ids[selected]==saves_favorite_account()?' in ui
assert 'profile&&profile->has_icon?profile->pixels:NULL,ICON_MII' in ui
assert 'if(view->account_selected<total && contains(proto_account_favorite,x,y))' in ui

src=r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "favorite_account.h"
static bool opened=true,loading=false;
static uint32_t favorite_account;
static char favorite_account_path[256]="favorite.txt";
static struct {uint32_t id;uint8_t slot;} accounts[12]={{0x80000001,1},{0x80000003,2}};
static uint32_t profile_ids[]={0,0x80000007,0x80000003};
static size_t count=3;
static bool saves_loading(void){return loading;}
static size_t saves_profile_count(void){return loading?0:count;}
'''+commit+persist+r'''
typedef struct {unsigned scope_choice;bool scope_favorite_pending;} FakeTransfer;
static struct {size_t profile_selected;} view;
static void apply(FakeTransfer *t){
    bool dirty=false;size_t n=saves_profile_count();
    '''+scope+r'''
}
int main(void){
   uint32_t id=17;size_t n=99;
   assert(favorite_account_parse("80000003\n",&id)&&id==0x80000003);
   assert(!favorite_account_parse("80000003xx\n",&id));
   assert(!favorite_account_parse("8000\n",&id));
   assert(!favorite_account_parse("GGGGGGGG\n",&id));
   assert(!favorite_account_index(0,profile_ids,count,&n)&&n==99);
   assert(!saves_toggle_favorite_account(0));
   assert(!saves_toggle_favorite_account(0x80000007)); /* not a local account */
   assert(saves_toggle_favorite_account(0x80000003));
   assert(saves_favorite_account()==0x80000003);
   FILE *f=fopen(favorite_account_path,"rb");assert(f);
   char text[16]={0};assert(fread(text,1,sizeof(text),f)==9);fclose(f);
   assert(strcmp(text,"80000003\n")==0);
   assert(saves_favorite_profile(&n)&&n==2);
   FakeTransfer a={0,true};
   apply(&a);
   assert(view.profile_selected==2 && a.scope_choice==1 && !a.scope_favorite_pending);
   view.profile_selected=1; a.scope_choice=2; apply(&a);
   assert(view.profile_selected==1&&a.scope_choice==2); /* Never override manual choice */
   count=2;n=99;assert(!saves_favorite_profile(&n)&&n==99);
   FakeTransfer absent={0,true};apply(&absent);
   assert(absent.scope_choice==0&&!absent.scope_favorite_pending);
   count=3;accounts[1].slot=0;assert(!saves_favorite_profile(&n));
   accounts[1].slot=2;
   loading=true;assert(!saves_toggle_favorite_account(0x80000001));
   loading=false;assert(saves_toggle_favorite_account(0x80000001));
   assert(saves_favorite_account()==0x80000001);
   assert(saves_toggle_favorite_account(0x80000001)&&saves_favorite_account()==0);
   f=fopen(favorite_account_path,"rb");assert(f);memset(text,0,sizeof(text));
   assert(fread(text,1,sizeof(text),f)==9);fclose(f);
   assert(strcmp(text,"00000000\n")==0);
   return 0;
}
'''
with tempfile.TemporaryDirectory() as path:
    path=Path(path);(path/'favorite.c').write_text(src,encoding='utf8')
    shutil.copy(root/'favorite_account.h',path)
    if shutil.which('cl'):
        cmd=['cl','/nologo','/std:c11','/utf-8','favorite.c'];exe=path/'favorite.exe'
    else:
        cmd=['cc','-std=c11','favorite.c','-o','favorite'];exe=path/'favorite'
    subprocess.run(cmd,cwd=path,check=True)
    subprocess.run([str(exe)],cwd=path,check=True)
print("Favorite profile: local ID, persisted single choice, explicit confirmation, missing account fallback PASS")

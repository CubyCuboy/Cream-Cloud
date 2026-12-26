"""Real bounded cache traversal in a disposable tree and focus/viewport tests.
The native sweep is compiled into the fixture; never resolve a real SD path.
"""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
header=(root/'ui.h').read_text(encoding='utf8')
def line(s, key): return next(x for x in s.splitlines() if x.startswith(key))
def segment(s,a,b): x=s.index(a); return s[x:s.index(b,x)]
source=r'''
#include <assert.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "cache_sweep.h"
#include "settings_spacing.h"
typedef struct {unsigned settings_top;size_t settings_selected;} UiView;
typedef struct{int x,y,w,h;} Rect;
static bool compact_drawer=false;
enum { UI_NONE=-1 };
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
'''
source+='\n'.join((line(header,'enum { UI_INPUT_SETTINGS_PAGE'),line(header,'enum { UI_LANGUAGE_PAGE'),line(header,'enum { UI_SUPPORT_PAGE'), 'enum {UI_DEBUG_SETTINGS_TILE=11,UI_SETUP_SETTINGS_TILE=12};',line(header,'enum { UI_UPDATE_PAGE'),line(header,'enum { UI_DIAGNOSTICS_PAGE'),line(header,'enum { UI_EXPERIMENTAL_PAGE'),
                    line(ui,'static const Rect settings_help'),line(ui,'static Rect settings_document_row'),segment(ui,'enum { SETTINGS_DOC_TOP=','int ui_update_primary('),
                    segment(ui,'static const unsigned proto_settings_order','static Rect controller_tile')))
source+=r'''
static void run(CcCacheSweep *s,int group){
    while(!s->done){size_t before=s->visited;cc_cache_sweep_step(s,"cache",group,cc_cache_kind,3);assert(s->visited-before<=3);}
    assert(s->ok);
}
int main(void){
    UiView v={0};assert(settings_top(&v)==0);
    ui_settings_scroll(&v,1);assert(v.settings_top==SETTINGS_ROW_H && v.settings_selected==2);
    v.settings_selected=UI_UPDATE_SETTINGS_TILE;ui_settings_reveal(&v);
    assert(settings_tile_visible(settings_slot(UI_UPDATE_SETTINGS_TILE),v.settings_top));
    unsigned before=settings_top(&v);ui_settings_scroll(&v,-1);
    assert(v.settings_top==(before>SETTINGS_ROW_H?before-SETTINGS_ROW_H:0));
    assert(settings_tile_visible(settings_slot(v.settings_selected),v.settings_top));
    v.settings_selected=UI_LANGUAGE_SETTINGS_TILE;ui_settings_reveal(&v);
    assert(v.settings_top>0&&settings_tile_visible(settings_slot(v.settings_selected),v.settings_top));
    assert(settings_slot(UI_INPUT_SETTINGS_TILE)/4==settings_slot(2)/4);
    assert(settings_slot(UI_UPDATE_SETTINGS_TILE)/4==settings_slot(3)/4);
    assert(settings_slot(UI_LANGUAGE_SETTINGS_TILE)/4==settings_slot(5)/4);
    CcCacheSweep s={0};run(&s,CC_CACHE_INVENTORY);
    assert(s.files[0]==2 && s.bytes[0]==11 && s.files[1]==1 && s.bytes[1]==7 && s.files[2]==2 && s.bytes[2]==9);
    assert(!s.removed && s.visited>90);s=(CcCacheSweep){0};run(&s,1);assert(s.removed==1 && s.freed==7);
    s=(CcCacheSweep){0};run(&s,3);assert(s.removed==2 && s.freed==11);
    s=(CcCacheSweep){0};run(&s,2);assert(s.removed==2 && s.freed==9);
    s=(CcCacheSweep){0};run(&s,CC_CACHE_INVENTORY);assert(!s.files[0]&&!s.files[1]&&!s.files[2]);
    s=(CcCacheSweep){0};cc_cache_sweep_step(&s,NULL,3,cc_cache_kind,5);assert(!s.ok && s.done);
    return 0;
}
'''
from host_dirent import windows_shim
assert 'view.cache_page=3;view.settings_selected=0;' in main
assert 'view.cache_page==3 && index==1 && view.cache.ready && view.cache_expected' in main
assert 'if(contains(cache_cancel,x,y))return 0;' in ui and 'if(contains(cache_confirm,x,y))return 1;' in ui
assert 'UI_SETTINGS_SCROLL_UP' in main and 'ui_settings_scroll(&view,sw.dy)' in main
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);p=d/'cache';p.mkdir()
    gen={'game-0123456789abcdef-3.bin':5,'game-ABCDEF0123456789-1.bin':6,'mii-80000028.bin':7,'search-v2-7.bin':8,'catalog-v2.bin':1}
    for name,n in gen.items():(p/name).write_bytes(b'a'*n)
    personal=['game-photos.bin','mii-personal.bin','search-v2-8.bin','game-0123456789abcdef-003.bin',
              'juegos.txt','SD.png','my-song.mp3','storage.txt','account.dat']
    personal+=[f'unknown-{i}.bin' for i in range(100)]
    for name in personal:(p/name).write_bytes(b'keep')
    nested=p/'game-0123456789abcdef-5.bin';nested.mkdir();(nested/'save.dat').write_bytes(b'save')
    (d/'fixture.c').write_text(source,encoding='utf8')
    if shutil.which('cl'):
        (d/'dirent.h').write_text(windows_shim,encoding='utf8')
        cmd=['cl','/nologo','/std:c11','/utf-8','/I.',f'/I{root}','fixture.c']
    else: cmd=['cc','-std=c11','-I',str(root),'fixture.c','-o','fixture']
    subprocess.run(cmd,cwd=d,check=True)
    exe=d/('fixture.exe' if os.name=='nt' else 'fixture')
    subprocess.run([str(exe)],cwd=d,check=True)
    assert all(not (p/n).exists() for n in gen)
    assert all((p/n).read_bytes()==b'keep' for n in personal)
    assert (nested/'save.dat').read_bytes()==b'save'
print('Settings: keyboard/touch scroll, semantic focus, safe default and measured scoped cache cleanup verified.')

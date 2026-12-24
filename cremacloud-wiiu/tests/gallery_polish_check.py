"""Native gallery counters, shape-respecting art, and viewer layout smoke tests."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
media=(root/'media.c').read_text(encoding='utf8')

assert 'scan_sources(MEDIA_SOURCE_ALL);\n        media_counter_finish(&scan_inventory);' in media
assert 'media_counter_add(&scan_inventory,received,type,&item,prefix);' in media
assert 'inventory=scan_inventory.counts;inventory_ready=true;' in media
assert 'media_menu_count(source,filter,&n)' in ui
assert 'gallery_filter_button(proto_media_filter(MEDIA_FILTER_COUNT+1),cc_text(CC_TX_SCREENSHOTS_0262),ICON_CAMERA' in ui
assert 'contains(proto_media_filter(MEDIA_FILTER_COUNT+1),x,y)' in ui
assert 'gallery_pair_tag((Rect)' in ui
assert 'file_browser_size(size,sizeof(size),item->bytes)' in ui
assert 'gallery_picture(inner,pix,w,h)' in ui
assert 'r.x=compact_drawer?48:168' in ui
assert 'draw_font_mode(body_font,tx,r.y,x+width-tx,r.h,ink,title,false,true)' in ui
assert 'gallery_trash_button(viewer_delete)' in ui
assert 'view.delete_dialog = 1' in main

code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef struct{int x,y,w,h;} Rect;
#include "gallery_ui_helpers.h"
#include "media_inventory.h"
#include "album_raster.h"
static MediaCounterScan scan;
static void add(const char *stem,bool received,unsigned type,MediaScreen screen,int64_t time){
    MediaItem item={0};item.date=time;item.screen=screen;
    snprintf(item.path,sizeof(item.path),"%s",stem);
    media_counter_add(&scan,received,type,&item,strlen(stem));
}
static void is_count(MediaSource src,unsigned type,size_t expected){
    size_t count=999;assert(media_counter_get(&scan.counts,src,type,&count)&&count==expected);
}
int main(void){
    for(unsigned compact=0;compact<2;++compact){
        int prev=compact?48:168;
        for(unsigned i=0;i<6;++i){
            Rect f=gallery_filter_rect(compact,i);
            assert(f.x==prev&&f.w>=82&&f.y==128&&f.h==29);
            prev=f.x+f.w+5;
        }
        assert(prev==844);
    }
    assert(gallery_album_raster_rect((Rect){100,100,ALBUM_FULL,ALBUM_FULL},226,113).y==156);
    assert(gallery_album_raster_rect((Rect){100,100,ALBUM_NORMAL,ALBUM_NORMAL},77,154).x==138);
    media_counter_reset(&scan);
    add("/capt/123",false,MEDIA_PHOTOS,MEDIA_SCREEN_TV,100);
    add("/capt/123",false,MEDIA_PHOTOS,MEDIA_SCREEN_DRC,102);
    add("/capt/456",false,MEDIA_PHOTOS,MEDIA_SCREEN_TV,20);
    add("/capt/456",false,MEDIA_PHOTOS,MEDIA_SCREEN_DRC,29); /* different timestamp */
    add("/capt/789",false,MEDIA_PHOTOS,MEDIA_SCREEN_TV,100);
    add("/capt/789",false,MEDIA_PHOTOS,MEDIA_SCREEN_TV,100); /* ambiguous */
    add("/capt/789",false,MEDIA_PHOTOS,MEDIA_SCREEN_DRC,100);
    add("/received/a",true,MEDIA_PHOTOS,MEDIA_SCREEN_NONE,123);
    add("/received/b",true,MEDIA_AUDIO,MEDIA_SCREEN_NONE,123);
    add("/received/c",true,MEDIA_VIDEOS,MEDIA_SCREEN_NONE,123);
    media_counter_finish(&scan);
    is_count(MEDIA_SOURCE_ALL,MEDIA_ANY,9);
    is_count(MEDIA_SOURCE_ALL,MEDIA_PHOTOS,7);
    is_count(MEDIA_SOURCE_ALL,MEDIA_AUDIO,1);
    is_count(MEDIA_SOURCE_ALL,MEDIA_VIDEOS,1);
    is_count(MEDIA_SOURCE_CAPTURES,MEDIA_ANY,6);
    is_count(MEDIA_SOURCE_RECEIVED,MEDIA_ANY,3);
    is_count(MEDIA_SOURCE_RECEIVED,MEDIA_PHOTOS,1);
    is_count(MEDIA_SOURCE_CAPTURES,MEDIA_AUDIO,0);
    media_counter_reset(&scan);
    for(unsigned i=0;i<MEDIA_COUNTER_CANDIDATES+1;++i)add("/capt/1",false,MEDIA_PHOTOS,MEDIA_SCREEN_TV,1);
    add("/received/1",true,MEDIA_AUDIO,MEDIA_SCREEN_NONE,1);
    media_counter_finish(&scan);
    size_t count;assert(!media_counter_get(&scan.counts,MEDIA_SOURCE_ALL,MEDIA_PHOTOS,&count));
    is_count(MEDIA_SOURCE_RECEIVED,MEDIA_ANY,1);
    is_count(MEDIA_SOURCE_ALL,MEDIA_AUDIO,1);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(code,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
print("Gallery filter geometry, exact paired media counters, bounded uncertainty, art and one-shot replay routing passed.")

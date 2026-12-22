"""Exercise exact file identity and protected bulk-delete selection, no real SD."""
from pathlib import Path
import os,subprocess,shutil,tempfile
root=Path(__file__).resolve().parents[1]
main=(root/"main.c").read_text(encoding="utf8")
ui=(root/"ui.c").read_text(encoding="utf8")
logic=main[main.index("typedef struct { char path[600];uint64_t bytes;int64_t date;size_t index; } MediaHoldToken;"):main.index("static void start_multi(size_t index)")]
src=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "media.h"
enum { TRANSFER_NONE, SOUND_MARK, GALLERY_DRC };
static struct {
    bool gallery,resting,media_detail,media_info,media_multi,gallery_filter_nav,workspace_nav,
        queue_open,settings_open,offer_open,delete_dialog;
    struct { int page; } transfer;
    char media_delete[600];int gallery_pair_mode;
} view;
static MediaItem items[4];
static bool marked[4];
static size_t selected;
static const MediaItem *media_item(size_t i){return i<4?&items[i]:NULL;}
static size_t media_count(void){return 4;}
static size_t media_selected(void){return selected;}
static void media_select(size_t i){selected=i;}
static bool media_marked(size_t i){return i<4&&marked[i];}
static bool media_toggle(size_t i){marked[i]=!marked[i];return marked[i];}
static size_t media_mark_count(void){size_t t=0;for(size_t i=0;i<4;++i)t+=marked[i];return t;}
static void audio_play(int cue){assert(cue==SOUND_MARK);}
static bool media_screen_file(size_t i,bool drc,MediaItem *item) {
    if(i>=4)return false;
    *item=items[i];
    if(drc&&item->drc_path[0]){strcpy(item->path,item->drc_path);item->bytes=item->drc_bytes;item->date=item->drc_date;}
    return true;
}
""" + logic + r"""
int main(void){
    view.gallery=true;
    for(size_t i=0;i<4;++i){snprintf(items[i].path,sizeof(items[i].path),"/clip%u.mp4",(unsigned)i);items[i].bytes=100;items[i].date=42;}
    MediaHoldToken token;
    assert(gallery_can_hold()&&gallery_hold_token(&token,1));
    assert(!gallery_hold_valid(&token,0));
    items[1].date++;assert(!gallery_start_multi(&token));items[1].date--;
    assert(gallery_start_multi(&token)&&view.media_multi&&marked[1]&&selected==1);
    assert(!gallery_can_hold());assert(!gallery_start_multi(&token));
    uint64_t before=gallery_delete_selection_signature();assert(before);
    marked[2]=true;assert(before!=gallery_delete_selection_signature());before=gallery_delete_selection_signature();
    items[2].bytes++;assert(before!=gallery_delete_selection_signature());
    marked[1]=marked[2]=false;
    assert(gallery_delete_selection_signature()==0);
    view.media_multi=false;view.media_detail=true;selected=0;
    strcpy(items[0].drc_path,"/clip_DRC.png");items[0].drc_bytes=55;items[0].drc_date=40;
    before=gallery_delete_selection_signature();view.gallery_pair_mode=GALLERY_DRC;
    assert(before!=gallery_delete_selection_signature());
    return 0;
}
"""
for marker in ("gallery_start_multi(&gallery_a)","gallery_start_multi(&touch_gallery)","gallery_start_multi(&ir_gallery)","gallery_delete_signature!=gallery_delete_selection_signature()","selection_ready && erase","view.delete_dialog = 1","selection_ready && (hit == UI_MEDIA_CLOUD","selection_ready && (hit == UI_MEDIA_SEND"):
    assert marker in main,marker
assert "gallery_mark_badge(box,marked,view->media_multi)" in ui
assert "gallery_mark_badge(r,marked,view->media_multi)" in ui
assert "gallery_trash_button(gallery_trash)" in ui
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);shutil.copyfile(root/"media.h",p/"media.h");(p/"check.c").write_text(src,encoding="utf8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
print("Gallery long press identity, selection toggle and exact bulk deletion confirmation passed.")

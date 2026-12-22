"""Check actual capture pairing and explicit individual-screen actions."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
media=(root/"media.c").read_text(encoding="utf-8")
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
def span(s,a,b):
    p=s.index(a);return s[p:s.index(b,p)]
assert 'capture_pair_layout(area,tw,th,dw,dh,true,panes)' in ui
assert 'gallery_capture_pane(panes[0],tv,tw,th,false,full,icons)' in ui
assert 'gallery_capture_pane(panes[1],drc,dw,dh,true,full,icons)' in ui
assert 'draw_photo_output(pad_renderer,view,start)' in ui and 'draw_photo_output(renderer,view,start)' in ui
assert 'mode==GALLERY_DUAL && (!ui_gallery_dual_outputs() || capture)?GALLERY_TOGETHER' in ui
assert 'media_delete_selection(view.media_detail && view.gallery_pair_mode==GALLERY_DRC)' in main
assert 'if(send_queue_uses_file(path))continue;' in media
code=r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif
#include "media.h"
enum { MEDIA_LIMIT=512 };
""" + span(media,"static MediaScreen capture_suffix(","static void scan(") + r"""
static MediaItem item(const char *path,int64_t date,bool capture) {
    MediaItem m={0};
    snprintf(m.path,sizeof(m.path),"%s",path);
    snprintf(m.name,sizeof(m.name),"%s",strrchr(path,'/')+1);
    m.date=date;m.capture=capture;m.bytes=123;
    size_t prefix=0;m.screen=capture_suffix(path,&prefix);return m;
}
static MediaItem entries[16];
static size_t count;
const MediaItem *media_item(size_t index){return index<count?&entries[index]:NULL;}
""" + span(media,"bool media_screen_file(","void media_select(") + r"""
int main(void) {
    entries[0]=item("/sd/captures/2026_04_01-160000_TV.png",100,true);
    entries[1]=item("/sd/captures/2026_04_01-160000_DRC.jpg",102,true);
    entries[2]=item("/sd/other/2026_04_01-160000_DRC.jpg",100,true);
    entries[3]=item("/sd/captures/2026_04_01-160000_DRC.bmp",367,true);
    entries[4]=item("/sd/captures/2026_04_01-170000_TV.png",100,true);
    entries[5]=item("/sd/captures/2026_04_01-170000_DRC-EDIT.jpg",100,true);
    entries[6]=item("/sd/captures/2026_04_01-180000TV.png",400,true);
    entries[7]=item("/sd/captures/2026_04_01-180000drc.jpg",400,true);
    entries[8]=item("/sd/captures/dogTV.png",100,true);
    entries[9]=item("/sd/captures/2026_04_01-160000_DRC.png",100,false);
    count=group_captures(entries,10);
    assert(count==8);
    assert(strstr(entries[0].drc_path,"_DRC.jpg"));
    assert(strstr(entries[1].path,"/other/") && !entries[1].drc_path[0]);
    assert(strstr(entries[2].path,"DRC.bmp") && !entries[2].drc_path[0]);
    assert(!entries[3].drc_path[0] && entries[4].screen==MEDIA_SCREEN_NONE);
    assert(strstr(entries[5].drc_path,"180000drc.jpg"));
    assert(entries[6].screen==MEDIA_SCREEN_NONE && !entries[7].drc_path[0]);
    MediaItem out;
    assert(media_screen_file(0,true,&out) && out.screen==MEDIA_SCREEN_DRC && strstr(out.path,"_DRC.jpg"));
    assert(media_screen_file(0,false,&out) && out.screen==MEDIA_SCREEN_TV && strstr(out.path,"_TV.png"));
    assert(entries[0].drc_path[0] && !media_screen_file(100,true,&out));
    MediaItem ambiguous[]={item("/s/1_TV.png",1,true),item("/s/1_TV.jpg",1,true),item("/s/1_DRC.png",1,true)};
    assert(group_captures(ambiguous,3)==3 && !ambiguous[0].drc_path[0]);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/"check.c").write_text(code,encoding="utf-8")
    name="check.exe" if os.name=="nt" else "check"
    args=["cl","/nologo","/std:c11","/utf-8",f"/I{root}","check.c"] if shutil.which("cl") else ["cc","-std=c11",f"-I{root}","check.c","-o",name]
    subprocess.run(args,cwd=p,check=True)
    subprocess.run([str(p/name)],cwd=p,check=True)
print("TV/DRC exact pairing, rejection of ambiguous/unrelated files, and separate action paths passed.")

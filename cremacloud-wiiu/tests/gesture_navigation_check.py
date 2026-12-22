"""Bounded directional swipe logic for gallery and Guardados."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
main=(root/"main.c").read_text(encoding="utf8")
ui=(root/"ui.c").read_text(encoding="utf8")
assert "view.saved || view.issues_open || view.gallery || view.queue_open" in main
assert "issue_open_actions((size_t)row,touch_issue_serial)" in main
assert "media_swipe && !playback_control" in main
assert "view.game_selected=swipe_advance" in main
assert "if (!view.resting && view.gallery && view.transfer.page == TRANSFER_NONE" in main
assert "(!view.target || media_foreground)" in main
assert "if (is_video || media_preview(&w,&h) || (pair && media_drc_preview(&w,&h)))" in main
assert "ready && contains(gallery_max_button,x,y)" in ui
assert "viewer_zoom" not in ui and "return UI_GALLERY_ZOOM;" not in ui
assert "(hit==UI_GALLERY_PAIR || (buttons&VPAD_BUTTON_DOWN))" in main
assert "rest_player_button(rest_music_mute,PAD_A,NULL,silent)" in ui
assert "rest_player_button(rest_music_loop,PAD_ZR,NULL,loop)" in ui
assert "media_page_move?9:saved_grid_move?8" in ui
code=r"""
#include <assert.h>
#include "gesture_swipe.h"
int main(void) {
    assert(!swipe_move(10,15).dx&&!swipe_move(10,15).dy);
    assert(!swipe_move(70,65).dx&&!swipe_move(70,65).dy);
    assert(swipe_move(-40,0).steps==1 && swipe_move(0,40).dy==-1);
    assert(swipe_move(-39,0).steps==0);
    assert(swipe_move(-120,5).dx==1 && swipe_move(120,5).dx==-1);
    assert(swipe_move(0,-210).dy==1 && swipe_move(0,-210).steps==2);
    assert(swipe_move(-320,10).steps==3);
    for(size_t n=0;n<190;n++)for(size_t pos=0;pos<n+2;pos++)for(size_t step=1;step<40;step++){
        const size_t f=swipe_advance(pos,n,1,step),b=swipe_advance(pos,n,-1,step);
        assert(n?(f<n && b<n):(!f&&!b));
        if(pos<n){assert(f>=pos && b<=pos);}
    }
    assert(swipe_advance(11,12,1,6)==11);
    assert(swipe_advance(0,12,-1,6)==0);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    (tmp/"check.c").write_text(code,encoding="utf8")
    shutil.copyfile(root/"gesture_swipe.h",tmp/"gesture_swipe.h")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/exe)],cwd=tmp,check=True)
print("Swipes, edge clamping, fullscreen audio, and Rest access passed.")

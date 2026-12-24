"""Now Playing only reacts to committed track revisions; real overlay geometry."""
from pathlib import Path
import shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
source=r"""
#include "now_playing_state.h"
#include <assert.h>
int main(void){
    NowPlayingState s={0}; bool open=false;
    assert(!np_observe(&s,&open,1,true,true,100)); assert(!np_visible(&s,100));
    assert(np_observe(&s,&open,2,true,true,1000));
    assert(np_visible(&s,1000) && np_toast_x(&s,1000,false)==854);
    assert(np_toast_x(&s,1180,false)==518 && np_toast_x(&s,1100,true)==518);
    np_open(&s,1200,false);open=true;
    assert(!np_visible(&s,1200));NpBox a=np_modal_box(&s,1200,false),b=np_modal_box(&s,1380,false);
    assert(a.w==320&&a.x==518&&b.x==NP_LEFT&&b.y==NP_TOP&&b.w==NP_RIGHT-NP_LEFT);
    assert(np_contains(np_control(0),310,205)&&!np_contains(np_control(1),310,205));
    assert(np_percent(-1,NP_SLIDER_X,NP_SLIDER_W)==0&&np_percent(1000,NP_SLIDER_X,NP_SLIDER_W)==100);
    assert(np_observe(&s,&open,3,true,true,1500)&&open&&!np_visible(&s,1500));
    assert(np_observe(&s,&open,4,true,false,1600)&&!open&&!np_visible(&s,1600));
    assert(!np_observe(&s,&open,4,true,true,1700)&&!np_visible(&s,1700));
    assert(np_observe(&s,&open,5,true,true,2000));assert(np_visible(&s,5399));
    assert(np_observe(&s,&open,5,true,true,5400)&&!np_visible(&s,5400));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/"np.c").write_text(source)
    cl=shutil.which("cl")
    if cl:
        exe=p/"np.exe";subprocess.run([cl,"/nologo","/std:c11",f"/I{root}",str(p/"np.c"),f"/Fe{exe}"],cwd=p,check=True)
    else:
        cc=shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        assert cc
        exe=p/"np.exe";subprocess.run([cc,"-std=c11","-I",str(root),str(p/"np.c"),"-o",str(exe)],cwd=p,check=True)
    subprocess.run([str(exe)],check=True)
ui=(root/"now_playing_ui.inc").read_text(encoding="utf-8-sig")
main=(root/"main.c").read_text(encoding="utf-8")
assert "SDL_UpdateTexture" in ui and "np_tile_generation" in ui
assert "audio_music_timeline" in ui and "audio_music_seek" in main
assert "audio_music_revision()" in main and "np_observe" in main
print("Now Playing revision, expiry, blocked state, geometry, and seek/volume contracts pass")

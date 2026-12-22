"""Host tests for the shared Wii U touch overlay and hard input gate."""
from pathlib import Path
import os, shutil, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
fixture=r"""
#include "touch_fx.h"
#include <assert.h>
int main(void)
{
    TouchFx fx={0};
    assert(!touch_fx_poll(&fx,false,true,20,20,100));
    assert(touch_fx_warning(&fx,2099));
    assert(!touch_fx_poll(&fx,false,true,70,50,750));
    assert(!touch_fx_warning(&fx,2100)); /* holding down never refreshes the notice */
    assert(!touch_fx_poll(&fx,true,true,70,50,2300)); /* no click when enabled mid-press */
    assert(!touch_fx_poll(&fx,true,false,70,50,2310));
    assert(touch_fx_poll(&fx,true,true,33,41,2400));
    assert(fx.has_press && !fx.dragged && fx.count==1);
    assert(touch_fx_visual(&fx,2410,false));
    assert(touch_fx_poll(&fx,true,true,35,43,2750)); /* a hold, not a drag */
    assert(!fx.dragged && fx.count==1);
    assert(touch_fx_poll(&fx,true,true,53,55,2780));
    assert(fx.dragged && fx.count==2);
    for(int i=1;i<=24;++i)assert(touch_fx_poll(&fx,true,true,53+9*i,55,2780+13*i));
    assert(fx.count==TOUCH_TRAIL_LIMIT);
    assert(!touch_fx_poll(&fx,true,false,270,55,3100));
    assert(touch_fx_visual(&fx,3110,false));
    assert(!touch_fx_visual(&fx,3110,true));
    assert(!touch_fx_visual(&fx,3400,false));
    assert(touch_fx_poll(&fx,true,true,60,42,3401));
    assert(!touch_fx_poll(&fx,false,true,60,42,3410));
    assert(!fx.has_press && fx.count==0 && !touch_fx_warning(&fx,3410));
    assert(!touch_fx_poll(&fx,false,false,60,42,3420));
    assert(!touch_fx_poll(&fx,false,true,60,42,3430));
    assert(touch_fx_warning(&fx,5429)&&!touch_fx_warning(&fx,5430));
    touch_fx_suspend(&fx);
    assert(!touch_fx_poll(&fx,true,true,5,5,5500));
    assert(!touch_fx_poll(&fx,true,false,5,5,5520));
    assert(touch_fx_poll(&fx,true,true,5,5,5540));
    assert(touch_fx_animating(&fx,6000));
    assert(!touch_fx_animating(&fx,6500));
    assert(!touch_fx_poll(&fx,true,false,5,5,6600));
    assert(fx.release_pulse && fx.released_at==6600);
    assert(touch_fx_visual(&fx,6779,false) && !touch_fx_visual(&fx,6780,false));
    assert(!touch_fx_visual(&fx,6650,true));
    assert(touch_fx_poll(&fx,true,true,5,5,6800) && !fx.release_pulse);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/"check.c").write_text(fixture,encoding="utf-8")
    shutil.copyfile(root/"touch_fx.h",p/"touch_fx.h")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
assert "touched=touch_active;" in main
assert "if(!touch_enabled || (raw_touch && !touch_active))" in main
assert "if(contains(rest_hold_button,x,y))return view->resting?UI_REST_RESUME:UI_REST_HOLD;" in ui
assert ui.count("rest_cup_draw(out,rest_hold_button,cup_progress,view->resting)")==1
assert "draw_touch_fx(out,&view->touch_fx,ms);" in ui
assert "SDL_CreateTextureFromSurface(out,surface)" in ui
print("Touch gating, unchanged warning deadline while held, blocked re-enable, hold, drag and shared HUD passed.")

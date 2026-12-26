"""Exercise the native shared Repeat and Vibrate supersampled glyph geometry."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
def part(start,end):
    i=ui.index(start)
    return ui[i:ui.index(end,i)]
source=r"""
#include <stdbool.h>
#include <math.h>
#include <assert.h>
enum { ICON_REPEAT, ICON_VIBRATE, ICON_MII, ICON_CONTROLLER, ICON_SPEAKER, ICON_SPEAKER_OFF };
"""+part("static bool icon_circle(","static bool action_glyph(")+r"""
static bool glyph(int icon,float x,float y) {
    switch(icon) {
"""+part("    case ICON_REPEAT:","    case ICON_SUN:")+part("    case ICON_CONTROLLER:","    case ICON_GAMEPAD:")+part("    case ICON_MII:","    case ICON_WIIU_CONSOLE:")+part("    case ICON_SPEAKER:","    case ICON_INFO:")+r"""
    default:return false;
    }
}
int main(void) {
    // Two facing tips, distinct rails and rounded end turns.
    assert(glyph(ICON_REPEAT,.79f,.28f));
    assert(glyph(ICON_REPEAT,.21f,.72f));
    assert(glyph(ICON_REPEAT,.50f,.28f));
    assert(glyph(ICON_REPEAT,.50f,.72f));
    assert(glyph(ICON_REPEAT,.10f,.50f));
    assert(glyph(ICON_REPEAT,.90f,.50f));
    assert(!glyph(ICON_REPEAT,.50f,.50f));
    // Each group has three thin, separated curved strokes. Validate a
    // centerline intersection finer than the 4x icon supersample.
    for(int side=0;side<2;++side){
        unsigned runs=0,width=0;bool old=false;
        for(int k=0;k<=1000;++k){
            float x=k/1000.f,y=side?.420f:.560f;
            bool hit=(side?x>.5f:x<.5f)&&vibration_lines(x,y);
            if(hit){++width;if(!old)++runs;}
            old=hit;
        }
        assert(runs==3&&width<110&&width>85);
    }
    // The approved tilted controller never intersects the lines (even
    // partially), and all marks have safe blank padding around the icon.
    for(int y=0;y<=400;++y)for(int x=0;x<=400;++x){
        float u=x/400.f,v=y/400.f,dx=(u-.5f)/.72f,dy=(v-.5f)/.72f;
        bool body=controller_glyph(.50f+.978148f*dx-.207912f*dy,.50f+.207912f*dx+.978148f*dy);
        bool lines=vibration_lines(u,v);
        assert(!body||!lines);
        assert(glyph(ICON_VIBRATE,u,v)==(body||lines));
        if(u<.015f||u>.985f||v<.015f||v>.985f)assert(!lines&&!body);
    }
    assert(glyph(ICON_SPEAKER,.49f,.5f)&&glyph(ICON_SPEAKER_OFF,.49f,.5f));
    assert(!glyph(ICON_SPEAKER,.71f,.44f)&&glyph(ICON_SPEAKER_OFF,.71f,.44f));
    assert(glyph(ICON_VIBRATE,.50f,.5f)&&!glyph(ICON_VIBRATE,.50f,.1f));
    // Compare all interior samples of both real glyphs after the forward
    // rotation. This also checks the two button holes and D-pad cutout.
    for(int b=4;b<21;++b)for(int a=3;a<21;++a){
        float u=(a+.5f)/24,v=(b+.5f)/24;
        float x=.5f+.72f*(.978148f*(u-.5f)+.207912f*(v-.5f));
        float y=.5f+.72f*(-.207912f*(u-.5f)+.978148f*(v-.5f));
        if(x>.22f&&x<.78f)assert(glyph(ICON_CONTROLLER,u,v)==glyph(ICON_VIBRATE,x,y));
    }
    /* Portrait not gallery placeholder: fringe, two eyes, open cheeks, smile */
    assert(glyph(ICON_MII,.35f,.29f) && glyph(ICON_MII,.628f,.513f));
    assert(glyph(ICON_MII,.372f,.513f) && !glyph(ICON_MII,.47f,.57f));
    assert(glyph(ICON_MII,.50f,.71f) && !glyph(ICON_MII,.88f,.97f));
    unsigned repeat=0,vibrate=0;
    for(int y=0;y<24;++y)for(int x=0;x<24;++x) {
        float u=(x+.5f)/24,v=(y+.5f)/24;
        repeat+=glyph(ICON_REPEAT,u,v);
        vibrate+=glyph(ICON_VIBRATE,u,v);
    }
    assert(repeat>70 && repeat<260 && vibrate>70 && vibrate<260);
    return 0;
}
"""
assert "action_icon(x-12,y-12,3,ICON_REPEAT,tone);" in ui
assert "ICON_GAMEPAD,ICON_MII,ICON_SEARCH,ICON_COPY,ICON_PHOTO" in ui
assert "player_repeat_glyph(cx,cy,tone);" in ui
assert "player_repeat_glyph(cx,cy,tone);" in ui
assert "cx=pane_x(pane_wide,r.x+19)" in ui and "repeating?accent:ink" in ui
assert "action_icon(r.x+13,r.y+12,3,ICON_VIBRATE,tone);" in ui
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/"check.c").write_text(source,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-lm","-o",exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
print("Music glyphs: facing arrow tips, separated curved rails, vibrating controller and 24px shared rendering passed.")

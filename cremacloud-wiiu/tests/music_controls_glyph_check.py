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
enum { ICON_REPEAT, ICON_VIBRATE, ICON_MII };
"""+part("static bool icon_circle(","static bool action_glyph(")+r"""
static bool glyph(int icon,float x,float y) {
    switch(icon) {
"""+part("    case ICON_REPEAT:","    case ICON_SUN:")+part("    case ICON_MII:","    case ICON_WIIU_CONSOLE:")+r"""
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
    assert(glyph(ICON_VIBRATE,.50f,.34f));
    assert(glyph(ICON_VIBRATE,.055f,.41f));
    assert(glyph(ICON_VIBRATE,.945f,.41f));
    assert(!glyph(ICON_VIBRATE,.50f,.5f));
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

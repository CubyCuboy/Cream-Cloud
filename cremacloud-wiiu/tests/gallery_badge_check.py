# Verify labels, badge geometry, full-fidelity viewer details and Activity.
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os, subprocess, shutil, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
logic=ui[ui.index("static void gallery_resolution_label("):ui.index("static void gallery_badge(size_t")]
paint=ui[ui.index("static void gallery_badge(size_t"):ui.index("static void gallery_mark_badge(")]
code=r'''
#include <stdbool.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
typedef struct {int x,y,w,h;} Rect;
static void *body_font=(void*)1;
static int TTF_SizeUTF8(void *font,const char *s,int *w,int *h) {
    (void)font;(void)h;*w=(int)strlen(s)*9;return 0;
}
'''+logic+r'''
static Rect active;static unsigned draws;static int cream,ink;
static void media_metadata(size_t index,unsigned *d,unsigned *w,unsigned *h){(void)index;*d=4000;*w=1920;*h=1080;}
static void pill(Rect r,int radius,int color){(void)radius;(void)color;active=r;}
static bool draw_font(void *font,int x,int y,int w,int h,int color,const char *text,bool fit){
    (void)font;(void)color;(void)text;assert(fit && x==active.x+5 && x+w==active.x+active.w-5);
    assert(y==active.y && h==active.h);/* center in the whole 20px badge, not a 7px-high label baseline */
    ++draws;return true;
}
static void label(int x,int y,int w,int size,int color,const char *t){(void)x;(void)y;(void)w;(void)size;(void)color;(void)t;assert(0);}
'''+paint+r'''
int main(void) {
    gallery_badge(0,(Rect){100,120,180,90});assert(draws==2);
    unsigned cases[][2]={{1280,720},{720,1280},{1920,1080},{1080,1920},{2560,1440},{3840,2160},{4096,2160},{7680,4320},{854,480},{1280,540},{1024,720},{100,1000},{0,0}};
    const char *names[]={"HD","HD","Full HD","Full HD","QHD","4K UHD","4K DCI","8K UHD","854x480","1280x540","1024x720","100x1000",""};
    for (int i=0;i<13;i++){
        char buf[32]; gallery_resolution_label(buf,cases[i][0],cases[i][1]);assert(strcmp(buf,names[i])==0);
        if(!buf[0])continue;
        Rect r={167,164,220,114},b=gallery_badge_rect(r,buf,true);
        assert(b.w==strlen(buf)*9+10);
        assert(b.x>=r.x+30&&b.x+b.w==r.x+r.w-7);
        assert(b.y==r.y+6&&b.y+b.h<r.y+32);
        Rect duration=gallery_badge_rect(r,"1:02",false);
        assert(duration.x==r.x+7&&duration.y==r.y+54);
        assert(duration.y+duration.h<=r.y+77);
    }
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/"test.c";src.write_text(code)
    exe=Path(d)/("test.exe" if os.name=="nt" else "test")
    if shutil.which("cl"):
        subprocess.run(["cl","/nologo","/TC","/std:c11",str(src),"/Fe:"+str(exe)],cwd=d,check=True)
    else:
        subprocess.run(["cc","-std=c11",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
viewer=ui[ui.index("static void draw_gallery_viewer("):ui.index("static void launcher_card(")]
assert 'media_metadata(selected,&duration,&source_w,&source_h)' in viewer
assert '"%ux%u' in viewer
assert f"cc_text({tx('Horizontal')}):source_w<source_h?cc_text({tx('Vertical')}):cc_text({tx('Cuadrado')})" in viewer
assert 'video_frame_dimensions(&source_w' not in viewer
activity=ui[ui.index("static void draw_activity("):ui.index("static unsigned rest_mask_pixels(")]
assert "history_incidents" not in ui
assert "history_tab_count" in activity and "lan_peer_recent" in activity
assert "Avisos" not in activity # notifications stay in the notch
assert 'UI_RECEIVED_INCIDENTS' in ui # legacy receipts/notice dispatch remains
print("Resolution tiers, compact badge geometry, original detail, and Activity without Avisos shortcut passed.")

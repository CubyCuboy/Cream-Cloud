"""Exercise scroll target, clamping and animation retargeting with the actual render helper."""
from pathlib import Path
import shutil, tempfile, subprocess, os
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf-8')
a=ui.index('typedef struct {\n    int from,to,height,count,key;')
b=ui.index('static bool gallery_scroll_visible',a)
helpers=ui[a:b]
assert 'draw_gallery_scroll(renderer,view,start)' in ui
assert 'draw_gallery_scroll(pad_renderer,view,start)' in ui
assert 'gallery_scroll_running(view,now)' in ui
assert 'case ICON_SUN:' in ui and 'case ICON_MOON:' in ui
assert 'audio_music_spectrum(levels)' in ui[ui.index('static unsigned draw_rest_wave'):ui.index('static unsigned draw_settings_music_meter')]
stub=r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef unsigned long long OSTime;
typedef struct {int x,y,w,h;} Rect;
typedef struct{int list;} UiView;
enum { WIDTH=854,HEIGHT=480 };
static void audio_scroll_step(bool horizontal,int direction){(void)horizontal;(void)direction;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return v->list;}
static int sc_context(const UiView *v){return v->list;}
static OSTime clock=1000;
static OSTime OSGetSystemTime(void){return clock;}
static OSTime OSTicksToMilliseconds(OSTime t){return t;}
static unsigned notch_options;
enum { NOTCH_REDUCE_MOTION=1, MEDIA_GRID_PAGE=6 };
static uint32_t border=1,accent=2;
static void *renderer=(void*)1,*capture=0;
static void pill(Rect r,int rad,uint32_t color){assert(r.h>0&&r.w>0);(void)rad;(void)color;}
'''
test=r'''
int main(void) {
    gallery_scroll_rail(841,164,234,60,0,1);
    assert(gallery_scroll.to==164 && gallery_scroll.height==23);
    gallery_scroll_rail(841,164,234,60,59,1);
    assert(gallery_scroll.to==375 && gallery_scroll_interpolated(clock)==164);
    clock+=105;int mid=gallery_scroll_interpolated(clock);
    assert(mid>164 && mid<375);
    gallery_scroll_rail(841,164,234,60,0,1);
    assert(gallery_scroll_interpolated(clock)==mid);
    clock+=210;assert(gallery_scroll_interpolated(clock)==164);
    gallery_scroll_rail(841,164,234,60,59,1);
    notch_options=NOTCH_REDUCE_MOTION;
    assert(gallery_scroll_interpolated(clock)==375);
    gallery_scroll_rail(841,164,234,1000,999,2);
    assert(gallery_scroll.height==18 && gallery_scroll.to==380);
    gallery_scroll_rail(841,164,234,6,5,2);
    assert(!gallery_scroll.count && !gallery_scroll.started);
    /* Continuous pointer progress, not the focused row, owns the rail during a fling. */
    for(int i=0;i<2;++i){
        UiView v={i?SC_RECEIVED:SC_GALLERY};
        sc_open(v.list,(Rect){167,164,673,234},120,3,2,0,60,0);sc_close();
        assert(ui_scroll_begin(&v,1,200,260,3000));
        assert(ui_scroll_drag(1,200,200,3030));
        assert(sc_pan.p==60 && sc_pan.limit==2160);
        gallery_scroll_rail(841,164,234,60,59,1);
        assert(gallery_scroll.to==169 && gallery_scroll.started==0);
        assert(ui_scroll_release(1,3050,true));sc_reset();
    }
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp);(tmp/'check.c').write_text(stub+helpers+test,encoding='utf-8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/exe)],cwd=tmp,check=True)
print('Gallery: animated scroll target, retarget from current position, reduced motion and reset passed.')

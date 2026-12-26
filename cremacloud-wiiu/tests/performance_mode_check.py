"""Execute the real switch dirty-rectangle path with a host raster/texture stub."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text()
setup=(root/'setup_ui.inc').read_text()
def cut(s,a,b):
    i=s.index(a);return s[i:s.index(b,i+len(a))]
cache=cut(ui,'#define CC_NATIVE_SWITCH_PATCH','#include "setup_ui.inc"')
paint=cut(setup,'static void setting_switch_keyed(','static void shared_control_tile(')
repaint=cut(ui,'static bool switch_patch_repaint(','void ui_animate(const UiView *view)')
c=r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "appearance_theme.h"
#include "switch_motion.h"
#include "performance_mode.h"
typedef struct {int x,y,w,h;} Rect;
typedef Rect SDL_Rect;
typedef uint64_t OSTime;
enum {WIDTH=854,HEIGHT=480,CC_MUSIC_STYLE=MATERIAL_MUSICA};
static uint32_t canvas[WIDTH*HEIGHT],texture_pixels[WIDTH*HEIGHT],expected[WIDTH*HEIGHT];
static bool renderer=true, capture, sc_partial_rows, have_frame=true, needs_buffers,sc_frame_only;
static bool transition_start,gpu_notch_started,gpu_dock_tab_started,gpu_dock_exit_started,gpu_lan_close_exit_started;
static bool scrolling,foreground=true,switch_reduced;
static unsigned solid_style,uploads,uploaded_pixels,epoch,casts;
static uint32_t switch_visible;
static CcSwitchMotion switch_motion[CC_SWITCH_COUNT];
static OSTime now;
#define OSGetSystemTime() now
#define OSTicksToMilliseconds(t) (t)
#define ProcUIInForeground() foreground
typedef struct {bool queue_open,alerts_modal,offer_open,now_playing,alerts_motion_since;struct {struct {unsigned kind;} target;} concentration;} UiView;
static bool sc_moving(void){return scrolling;}
static Rect clipping={0,0,WIDTH,HEIGHT};
static bool sc_point(int x,int y){return x>=clipping.x&&x<clipping.x+clipping.w&&y>=clipping.y&&y<clipping.y+clipping.h;}
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned q){return (uint32_t)(((uint64_t)a*(255-q)+(uint64_t)b*q)/255);}
static void fill(Rect r,int radius,uint32_t color){
    for(int y=r.y;y<r.y+r.h;y++)for(int x=r.x;x<r.x+r.w;x++)if(sc_point(x,y)){
        /* A transparent corner approximates the actual AA raster's need
           to restore underlay before a retarget. */
        bool corner=radius&&((x==r.x||x==r.x+r.w-1)&&(y==r.y||y==r.y+r.h-1));
        canvas[y*WIDTH+x]=corner?icon_mix(canvas[y*WIDTH+x],color,123):color;
    }
}
#define pill fill
#define retro_fill fill
static void surface_shadow_profile(Rect r,int radius,bool firm,bool dark,unsigned style){
  ++casts;fill(r,radius,0x121212ff);
}
static bool upload_scene_part(const SDL_Rect *r,const uint32_t *src){
    assert(r&&src==canvas+r->y*WIDTH+r->x);++uploads;uploaded_pixels+=r->w*r->h;
    for(int y=0;y<r->h;++y)memcpy(texture_pixels+(r->y+y)*WIDTH+r->x,src+y*WIDTH,r->w*4);
    return true;
}
static void music_scene_changed(void){++epoch;}
'''+cache+paint+repaint+r'''
static void base(void){for(unsigned i=0;i<WIDTH*HEIGHT;i++)canvas[i]=0x998877ffu-(i%16u)*256u;}
static void initialize(Rect r,const Palette*p,unsigned key){
    base();switch_motion[key]=(CcSwitchMotion){0};now=1000;setting_switch_keyed(r,p,false,true,key);
    base();now=2000;setting_switch_keyed(r,p,true,true,key);
    memcpy(texture_pixels,canvas,sizeof canvas);
}
int main(void){
  FILE *f=tmpfile();assert(!cc_performance_read(NULL));assert(f&&cc_performance_write(f,true));rewind(f);assert(cc_performance_read(f));fclose(f);
  f=tmpfile();assert(cc_performance_write(f,false));rewind(f);assert(!cc_performance_read(f));fclose(f);
  f=tmpfile();fputs("CC-PERFORMANCE-1 1\nextra",f);rewind(f);assert(!cc_performance_read(f));fclose(f);
  assert(cc_ambient_interval(false,33)==33&&cc_ambient_interval(true,33)==66);
  assert(cc_preview_probe_phase(699,700,2000)==1&&cc_preview_probe_phase(700,700,2000)==2&&cc_preview_probe_phase(2000,700,2000)==3);
  assert(!cc_preview_periodic(4,2,true,false)&&cc_preview_periodic(4,2,true,true)&&cc_preview_periodic(2,0,true,false)&&!cc_preview_periodic(1,2,false,false));
  UiView v={0};Rect r={50,60,52,28};unsigned key=CC_SWITCH_PERFORMANCE;
  for(solid_style=0;solid_style<MATERIAL_COUNT;solid_style++){
    const Palette *p=appearance_material_palette(0,false,solid_style);
    initialize(r,p,key);unsigned cast_before=casts;uploads=uploaded_pixels=0;
    CcSwitchMotion prior=switch_motion[key];
    now=2112;assert(switch_patch_repaint(&v,now)&&uploads==1&&casts==cast_before);
    assert(uploaded_pixels==(unsigned)(solid_style==CC_MUSIC_STYLE?WIDTH*28:r.w*r.h));
    memcpy(expected,canvas,sizeof canvas);
    assert(!memcmp(canvas,texture_pixels,sizeof canvas));
    base();switch_motion[key]=prior;setting_switch_keyed(r,p,true,true,key);
    assert(!memcmp(expected,canvas,sizeof canvas));
    /* A covered track must never redraw on top of another object's pixels. */
    canvas[r.y*WIDTH+r.x]^=1;now=2128;assert(!switch_patch_repaint(&v,now));
    uploads=0;v.queue_open=true;assert(!switch_patch_repaint(&v,now)&&!uploads);v.queue_open=false;
    /* If the UI stalls for several seconds, the terminal sample still fires. */
    base();setting_switch_keyed(r,p,true,true,key);now=5000;
    assert(cc_switch_due(&switch_motion[key],now));
    assert(switch_patch_repaint(&v,now)&&!cc_switch_due(&switch_motion[key],now));
    switch_visible=0;clipping=(Rect){r.x,r.y+4,r.w,r.h-4};base();
    setting_switch_keyed(r,p,true,true,key);assert(!switch_patch[key].valid);
    clipping=(Rect){0,0,WIDTH,HEIGHT};
  }
  printf("Switch patch: solid/retro/graphite/Serigraphy exact host equivalence; Music row band; 1456 vs 409920 pixels; safe fallback and terminal frame.\n");
}
'''
assert 'renderer?16:40' in ui
assert '2+PROBE_HOLD_MS+PROBE_TAIL_MS' in ui
assert 'preview_phase_painted=phase' in ui
assert 'cc_performance_read(f)' in ui
assert 'CONTROL_PERFORMANCE' in ui
assert 'cc_ambient_interval(performance_mode,33)' in (root/'music_visualizer_ui.inc').read_text()
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(c)
    compiler=os.environ.get('CC',shutil.which('cc') or 'gcc')
    subprocess.run([compiler,'-std=c11','-I',str(root),str(p/'check.c'),'-o',str(p/'check')],check=True)
    subprocess.run([str(p/'check')],check=True)

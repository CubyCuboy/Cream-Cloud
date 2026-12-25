"""Game cover identity, bounded disk and GPU scene retention; synthetic SD only."""
from pathlib import Path
import os, shutil, subprocess, tempfile
from host_dirent import windows_shim
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8');saves=(root/'saves.c').read_text(encoding='utf8')
def func(s,name):
    i=s.index(name);j=s.index('\n}',i);return s[i:j+3]
def cut(s,a,b):i=s.index(a);return s[i:s.index(b,i)]
source=r'''
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "cover_residency.h"
#include "concentration.h"
#define CC_COVER_DISK_MAX 3
#include "cover_disk_policy.h"
enum {WIDTH=64,HEIGHT=64,SAVE_ICON=96,SAVE_GRID_COVER=58};
typedef struct {int x,y,w,h;} SDL_Rect;
typedef SDL_Rect Rect;
#include "material_clip.h"
static CcContentClip content_clip;
typedef struct {uint32_t pixels[WIDTH*HEIGHT];} SDL_Texture;
static SDL_Texture textures[4],*texture=&textures[0],*pad_texture=&textures[1],*previous_texture=&textures[2];
static uint32_t canvas[WIDTH*HEIGHT];static unsigned uploads,fulls;static int fail_once;static SDL_Texture *fail_output_once;
static int SDL_UpdateTexture(SDL_Texture *t,const SDL_Rect *r,const uint32_t *src,int pitch){
    assert(pitch==WIDTH*4);++uploads;
    if(t==fail_output_once){fail_output_once=NULL;return -1;}
    if(!r){++fulls;memcpy(t->pixels,src,sizeof(canvas));return 0;}
    if(fail_once){fail_once=0;return -1;}
    for(int y=0;y<r->h;++y)memcpy(t->pixels+WIDTH*(r->y+y)+r->x,src+WIDTH*y,r->w*4);
    return 0;
}
typedef struct {CcFocusModal concentration;} UiView;
static bool capture,sc_frame_only,have_frame;
static unsigned focus_blur_owner;
static void ui_modal_cached_blur(unsigned owner){focus_blur_owner=owner;}
static SDL_Rect sc_clip;
static struct {uint32_t pixels[SAVE_ICON*SAVE_ICON],grid[SAVE_GRID_COVER*SAVE_GRID_COVER];bool opaque;} icon_job;
'''
# Non-Music cover retention uses the unchanged native upload primitive;
# Music's tag conversion/persistent mask is exercised by its own real renderer fixture.
source+=func((root/'music_visualizer_ui.inc').read_text('utf8'),'static bool music_raw_upload(')
source+='\n#define music_scene_upload_part music_raw_upload\n'
source+=cut(ui,'static struct {SDL_Texture *tv,*pad;','static void update_scene(void)')
source+=func(ui,'static bool discard_closed_focus_frame(')
assert ui.count('if(discard_closed_focus_frame(view))redraw=true;')==2
source+=func(saves,'static void prepare_cover_rasters(')+func(ui,'static bool resident_cover_blit(')
source+=r'''
static void test_pixels(void){
    for(unsigned i=0;i<SAVE_ICON*SAVE_ICON;++i)icon_job.pixels[i]=(i<<8)|255u;
    prepare_cover_rasters();assert(icon_job.opaque);
    for(unsigned k=0;k<sizeof(canvas)/sizeof(*canvas);++k)canvas[k]=42;
    sc_clip=(SDL_Rect){9,6,34,38};
    assert(resident_cover_blit(-4,2,SAVE_GRID_COVER,icon_job.grid,true));
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x){
        unsigned c=42;
        if(x>=9 && x<43 && y>=6 && y<44)c=icon_job.pixels[((y-2)*SAVE_ICON/SAVE_GRID_COVER)*SAVE_ICON+(x+4)*SAVE_ICON/SAVE_GRID_COVER];
        assert(canvas[y*WIDTH+x]==c);
    }
    /* The direct resident-cover memcpy must respect both the existing
       rectangular scroll viewport and the new stepped material interior. */
    for(unsigned k=0;k<sizeof(canvas)/sizeof(*canvas);++k)canvas[k]=42;
    const Rect box={10,7,32,35};
    const CcContentMask mask=cc_content_mask(box,6,2,1,true);
    const unsigned scope=cc_content_begin(&content_clip,mask);
    assert(resident_cover_blit(-4,2,SAVE_GRID_COVER,icon_job.grid,true));
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x){
        int lo=x,hi=x+1;unsigned c=42;
        if(x>=9 && x<43 && y>=6 && y<44&&cc_content_span(&content_clip,y,&lo,&hi))
            c=icon_job.pixels[((y-2)*SAVE_ICON/SAVE_GRID_COVER)*SAVE_ICON+(x+4)*SAVE_ICON/SAVE_GRID_COVER];
        assert(canvas[y*WIDTH+x]==c);
    }
    cc_content_end(&content_clip,scope);
    icon_job.pixels[0]=0x12345622;prepare_cover_rasters();assert(!icon_job.opaque && !icon_job.grid[0]);
    sc_clip=(SDL_Rect){0,0,WIDTH,HEIGHT};canvas[0]=72;
    assert(resident_cover_blit(0,0,58,icon_job.grid,false) && canvas[0]==72);
    capture=true;assert(!resident_cover_blit(0,0,58,icon_job.grid,false));capture=false;
}
static void equal_outputs(void){
    assert(!memcmp(texture->pixels,canvas,sizeof(canvas)));assert(!memcmp(pad_texture->pixels,canvas,sizeof(canvas)));
}
static void gpu_test(void){
    update_scene_saved(true);equal_outputs();assert(fulls==2);
    unsigned v=uploads;update_scene_saved(true);assert(uploads==v); /* no repeated uploads */
    canvas[WIDTH*8+13]^=0xff;update_scene_saved(true);equal_outputs();assert(fulls==2 && uploads==v+2);
    texture=&textures[2];pad_texture=&textures[3];previous_texture=&textures[0];
    update_scene_saved(true);equal_outputs();assert(fulls==4);v=uploads;
    texture=&textures[0];pad_texture=&textures[1];previous_texture=&textures[2];
    update_scene_saved(true);assert(uploads==v);
    canvas[WIDTH*18+7]^=17;fail_once=1;update_scene_saved(true);equal_outputs();assert(fulls==6);
    update_scene_saved(false);assert(fulls==8);update_scene_saved(true);assert(fulls==10);
    shelf_reset(true);
}
/* Exercise the actual scene upload and dirty-band comparison with independent
 * TV/DRC pixels. Nothing changes the underlying shelf (especially not scroll)
 * between entering Concentration and restoring it on the close event. */
static void focus_return_test(void){
    static uint32_t blur[WIDTH*HEIGHT],sharp[WIDTH*HEIGHT];
    for(unsigned i=0;i<WIDTH*HEIGHT;++i){sharp[i]=(i<<8)|255u;blur[i]=0x454545ff;}
    for(unsigned mode=0;mode<4;++mode){
        const bool reduced=mode>=2,quick=mode%2;
        memcpy(canvas,sharp,sizeof(canvas));
        /* Keep an independent scene in the back pair, just like a page slide. */
        texture=&textures[2];pad_texture=&textures[3];previous_texture=&textures[0];
        update_scene_saved(true);
        texture=&textures[0];pad_texture=&textures[1];previous_texture=&textures[2];
        update_scene_saved(true);equal_outputs();
        CcFocusModal m={.target={.kind=CC_FOCUS_GAME,.count=3},.opened=100,.visual_started=100};
        const uint64_t close_at=quick?115:700;
        assert(upload_scene_part(NULL,blur));
        assert(!memcmp(texture->pixels,blur,sizeof(blur))&&!memcmp(pad_texture->pixels,blur,sizeof(blur)));
        unsigned n=uploads;
        texture=&textures[2];pad_texture=&textures[3];previous_texture=&textures[0];
        update_scene_saved(true);equal_outputs();assert(uploads==n); /* other pair still valid */
        texture=&textures[0];pad_texture=&textures[1];previous_texture=&textures[2];
        UiView view={.concentration=m};
        focus_blur_owner=1;have_frame=sc_frame_only=true;
        assert(!discard_closed_focus_frame(&view)&&have_frame&&sc_frame_only);
        cc_focus_close(&m,close_at,-1,reduced);
        assert(cc_focus_closed(&m,close_at,reduced)==reduced);
        assert(cc_focus_closed(&m,close_at+CC_FOCUS_CLOSE_MS,reduced));
        view.concentration=(CcFocusModal){0}; /* same on target loss */
        assert(discard_closed_focus_frame(&view)&&!have_frame&&!sc_frame_only);
        assert(!discard_closed_focus_frame(&view)); /* no repeated invalidation */
        focus_blur_owner=2;assert(!discard_closed_focus_frame(&view)); /* Now Playing is independent */
        focus_blur_owner=0;
        /* Only late overlays normally repaint. In half the cases even the CPU
           canvas is identical to the mirror for every pixel on screen. */
        if(quick)canvas[WIDTH*2+1]^=1u;
        update_scene_saved(true);equal_outputs();
        assert(uploads==n+2);n=uploads;
        update_scene_saved(true);assert(uploads==n); /* full restore only once */
        shelf_reset(true);
    }
    /* A modal upload may change TV successfully and fail on DRC. A failed
       write is not proof that both textures still contain the old scene. */
    memcpy(canvas,sharp,sizeof(canvas));update_scene_saved(true);
    fail_output_once=pad_texture;assert(!upload_scene_part(NULL,blur));
    assert(!memcmp(texture->pixels,blur,sizeof(blur))&&!memcmp(pad_texture->pixels,sharp,sizeof(sharp)));
    update_scene_saved(true);equal_outputs();shelf_reset(true);
}
/* Two separated dirty bands: do not lock each renderer for each cover on
 * a retained scroll frame, but don't upload their clean gap on ordinary frames.
 * End the drag and replay identical changes to catch a leaked scroll flag. */
static void retained_upload_test(void){
    update_scene_saved(true);equal_outputs();
    for(unsigned mode=0;mode<3;++mode){
        sc_frame_only=(mode==1);
        unsigned u=uploads,f=fulls;
        canvas[8*WIDTH+2]^=17; canvas[20*WIDTH+7]^=39;
        update_scene_saved(true);equal_outputs();
        assert(uploads-u==(sc_frame_only?2u:4u) && fulls==f);
        u=uploads;update_scene_saved(true);assert(uploads==u);
    }
    /* A large gap should never turn into one expensive nearly full upload. */
    sc_frame_only=true;unsigned u=uploads,f=fulls;
    canvas[WIDTH+1]^=17;canvas[(HEIGHT-2)*WIDTH+1]^=39;
    update_scene_saved(true);equal_outputs();assert(uploads-u==4 && fulls==f);
    sc_frame_only=false;shelf_reset(true);
}
static void hot_library(void){
    CcCoverKey keys[CC_COVER_SLOTS]={0};uint64_t stamp=0;unsigned cold=0;bool hit;
    for(unsigned pass=0;pass<4;++pass)for(unsigned u=1;u<=56;++u){
        uint64_t title=pass%2?57-u:u;
        size_t i=cc_cover_use(keys,CC_COVER_SLOTS,title,3,&stamp,0,0,&hit);assert(i<CC_COVER_SLOTS);
        if(!hit)++cold;
    }
    assert(cold==56);
    size_t p=cc_cover_use(keys,CC_COVER_SLOTS,56,1,&stamp,0,0,&hit);assert(!hit);
    assert(p!=cc_cover_find(keys,CC_COVER_SLOTS,56,3)); /* internal/USB do not alias */
    for(unsigned u=100;u<1024;++u)cc_cover_use(keys,CC_COVER_SLOTS,u,3,&stamp,56,1,&hit);
    assert(cc_cover_find(keys,CC_COVER_SLOTS,56,1)==p); /* in-flight request cannot be evicted */
}
static void img(const char *dir,const char *name,uint32_t magic){
    char p[256];snprintf(p,sizeof(p),"%s/%s",dir,name);
    FILE *f=fopen(p,"wb");assert(f && fwrite(&magic,4,1,f)==1 && !fclose(f));
}
static bool exists(const char *dir,const char *name){char p[256];snprintf(p,sizeof(p),"%s/%s",dir,name);struct stat s;return stat(p,&s)==0;}
static void disk_test(void){
    CcDiskCovers d={0};const char *g[]={"game-0000000000000001-3.bin","game-0000000000000002-3.bin","game-0000000000000003-3.bin","game-0000000000000004-3.bin"};
    for(unsigned i=0;i<3;++i){assert(cc_disk_admit(&d,"cache",g[i],4));img("cache",g[i],0x43434931);}
    cc_disk_hit(&d,g[0]);assert(cc_disk_admit(&d,"cache",g[3],4));img("cache",g[3],0x43434931);
    assert(exists("cache",g[0])&& !exists("cache",g[1]) && exists("cache",g[2]) && exists("cache",g[3]));
    img("cache",g[2],123);assert(!cc_disk_admit(&d,"cache",g[2],4)); /* not an owned image */
    assert(!cc_disk_admit(&d,"cache","../save.dat",4));assert(exists("cache","save.dat"));
    for(unsigned i=0;i<4;++i)img("older",g[i],0x43434931);
    CcDiskCovers legacy={0};assert(!cc_disk_admit(&legacy,"older","game-0000000000000005-3.bin",4));
    for(unsigned i=0;i<4;++i)assert(exists("older",g[i]));
}
int main(void){test_pixels();gpu_test();focus_return_test();retained_upload_test();hot_library();disk_test();return 0;}
'''
assert 'cc_cover_find(cover_keys,CACHE_SIZE,icon_job.id,(unsigned)icon_job.device)' in saves
assert 'read_title_name(' not in func(saves,'static void request_icon(')
assert 'invalidate_game_covers();' in func(saves,'bool saves_cache_slice(')
assert 'saves_warm_edges(' in ui and 'if(icon_job.active || saves_filter_busy()' in saves
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);(d/'cache').mkdir();(d/'older').mkdir();(d/'cache/save.dat').write_bytes(b'keep')
    (d/'cover.c').write_text(source,encoding='utf8')
    if shutil.which('cl'):
        (d/'dirent.h').write_text(windows_shim,encoding='utf8')
        cmd=['cl','/nologo','/std:c11','/utf-8','/I.',f'/I{root}','cover.c']
    else:cmd=['cc','-std=c11','-I',str(root),'cover.c','-o','cover']
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/('cover.exe' if os.name=='nt' else 'cover'))],cwd=d,check=True)
    assert (d/'cache/save.dat').read_bytes()==b'keep'
print('Concentration: clean GPU shelf on normal/fast exit, with/without motion, no scroll. Cover LRU: 56-game round trips, protected in-flight entries, MLC/USB identities, disk limits, cropped grid rasters and GPU scene pair reuse and scoped scroll uploads passed.')

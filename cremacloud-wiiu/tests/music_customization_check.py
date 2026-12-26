"""Exercise the native Music customization entry points and draft persistence;
locked thumbnails are real blurred pixels, clipped exactly in both buffers."""
from pathlib import Path
import os, shutil, subprocess, tempfile
r=Path(__file__).resolve().parents[1]
ui=(r/'ui.c').read_text('utf8')
setup=(r/'setup_ui.inc').read_text('utf8')
def cut(src,a,b):
 i=src.index(a);return src[i:src.index(b,i)]
prefs=cut(ui,'static CcMusicPrefs music_prefs,music_draft;','static InputPrefs read_input_preferences(')
paths=cut(ui,'static bool preference_paths(','static AppearancePrefs read_appearance(')
write=cut(ui,'static bool commit_preferences(','static void experimental_read(')
# Preserve the actual shared transaction helper and appearance writer, not the
# unrelated experimental and appearance profile handlers between them.
write+=cut(ui,'static bool write_appearance(','/* Fixed local slots;')
paths=paths[:paths.index('static AppearancePrefs') if 'static AppearancePrefs' in paths else len(paths)]
apply=cut(ui,'static void apply_theme(unsigned index)','static bool preference_paths(')
blur=cut(setup,'static void shared_lock_frost(Rect sample)','static void shared_lock_mark(')
blit=cut(ui,'static void wallpaper_blit(Rect r,const uint32_t *src)','static void draw_app_wallpaper(')
header=(r/'ui.h').read_text('utf8')
input_enum=next(x for x in header.splitlines() if x.startswith('enum { UI_MC_UP='))
code=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "appearance_theme.h"
#include "music_customization.h"
typedef struct{int x,y,w,h;}Rect;
#include "music_customization_layout.h"
#include "workspace_width.h"
#include "material_clip.h"
#define CREAM_CONFIG_DIR "/config"
enum {UI_MUSIC_CUSTOM_PAGE=22,UI_NONE=-4,UI_BACK=-8,SOUND_BACK,SOUND_ACCEPT,SOUND_ERROR,SOUND_KEY};
typedef struct{unsigned settings_page;size_t settings_selected;char settings_notice[256];bool settings_open,workspace_nav,music_exit_prompt;unsigned music_exit_focus,music_exit_target;}UiView;
static unsigned current_theme,preferred_theme,music_theme,solid_style,appearance_rev,notch_options,clock_mode,current_wallpaper,current_pattern,current_wallpaper_intensity,current_pattern_intensity,current_glass_transparency;
static bool dark_mode,preferred_dark,save_grid_mode,compact_drawer,neutral_package_scroll;
static void audio_play(int a){(void)a;}
const char *cc_text(CcTextId id){(void)id;return "result";}
static void apply_palette_colors(const Palette *p){(void)p;}
''' +input_enum+'\n'+apply+paths+write+prefs+r'''
enum {WIDTH=854,HEIGHT=480,WALL_THUMB_W=152,WALL_THUMB_H=80,CAPTURE_STRIDE=WIDTH*3};
static uint32_t canvas[WIDTH*HEIGHT];
static uint8_t pixels[CAPTURE_STRIDE*HEIGHT],*capture;
static Rect sc_clip;
static CcContentClip content_clip;
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned weight){
    unsigned out=255;
    for(int shift=8;shift<=24;shift+=8)out|=((((a>>shift)&255)*(255-weight)+((b>>shift)&255)*weight)/255)<<shift;
    return out;
}
'''+blit+blur+r'''
static void frost(void){
    const Rect sample={25,30,WALL_THUMB_W,WALL_THUMB_H};sc_clip=(Rect){40,45,107,48};
    for(unsigned pass=0;pass<2;pass++){
        for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++){
            uint32_t c=(x+y)&1?0xeff0ffff:0xa04020ff;canvas[y*WIDTH+x]=c;
            uint8_t *q=pixels+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;q[0]=(uint8_t)(c>>8);q[1]=(uint8_t)(c>>16);q[2]=(uint8_t)(c>>24);
        }
        capture=pass?pixels:NULL;
        unsigned clip=cc_content_begin(&content_clip,cc_content_mask(sc_clip,7,2,1,false));
        shared_lock_frost(sample);
        for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++){
            int lo=x,hi=x+1;const bool visible=mc_contains(sc_clip,x,y)&&cc_content_span(&content_clip,y,&lo,&hi);
            uint32_t prior=(x+y)&1?0xeff0ffff:0xa04020ff,actual;
            if(capture){const uint8_t *q=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;actual=(uint32_t)q[2]<<24|(uint32_t)q[1]<<16|(uint32_t)q[0]<<8|255;}
            else actual=canvas[y*WIDTH+x];
            if(!visible)assert(actual==prior);
            else {assert(actual!=prior);assert((actual>>24)<100);}
        }
        cc_content_end(&content_clip,clip);
    }
}
int main(int argc,char**argv){
 assert(argc==2);const char *mount=argv[1];UiView v={.settings_open=true};
 CcMusicPrefs p=cc_music_defaults();assert(p.bar_count==48&&p.microbars==10&&p.speed==CC_MUSIC_SPEED_MEDIUM&&!p.rainbow);
 p.bar_count=1000;p.bar_height=999;p.button_enabled=9;p.microbars=0;p.speed=9;
 FILE *f=tmpfile();assert(f&&cc_music_write(f,p));rewind(f);p=cc_music_read(f);fclose(f);
 assert(p.bar_count==CC_MUSIC_BAR_MAX&&p.bar_height==100&&p.button_enabled==1&&p.microbars==CC_MUSIC_MICRO_MIN&&p.speed==CC_MUSIC_SPEED_FAST);
 preferred_theme=2;preferred_dark=false;solid_style=MATERIAL_AERO;
 apply_theme(preferred_theme);music_custom_read(mount);assert(!ui_music_custom_open(&v));
 solid_style=MATERIAL_MUSICA;apply_theme(preferred_theme);assert(ui_music_custom_open(&v));
 assert(v.settings_page==UI_MUSIC_CUSTOM_PAGE&&v.settings_selected==MC_BAR_HEIGHT&&cc_music_prefs()->bar_height==74);
 assert(ui_music_custom_slider(&v,MC_SLIDER_KIND+MC_BAR_HEIGHT,20)&&cc_music_prefs()->bar_height==20);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_DOWN)&&v.settings_selected==MC_BAR_COUNT);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_RIGHT)&&cc_music_prefs()->bar_count==52);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_B)&&v.music_exit_prompt&&v.music_exit_focus==2);
 assert(v.settings_page==UI_MUSIC_CUSTOM_PAGE&&cc_music_prefs()->bar_height==20&&ui_music_custom_is_dirty(&v));
 assert(!ui_music_custom_slider(&v,MC_SLIDER_KIND+MC_BAR_HEIGHT,62));
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_A)&&!v.music_exit_prompt&&v.settings_page==UI_MUSIC_CUSTOM_PAGE);
 assert(cc_music_prefs()->bar_height==20&&cc_music_prefs()->bar_count==52);
 assert(ui_music_custom_input(&v,mount,UI_BACK,0)&&v.music_exit_prompt);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_LEFT)&&v.music_exit_focus==1);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_A)&&v.settings_page==1&&cc_music_prefs()->bar_height==74);
 assert(ui_music_custom_open(&v));
 assert(ui_music_custom_input(&v,mount,MC_TAB_HIT+MUSIC_CUSTOM_CONTAINERS,0));
 assert(ui_music_custom_input(&v,mount,MC_REACTIVE_COLOR,0)&&!cc_music_prefs()->reactive_color);
 assert(ui_music_custom_slider(&v,MC_SLIDER_KIND+MC_TRANSPARENCY,34)&&cc_music_prefs()->transparency==34);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_R)&&music_custom_tab==MUSIC_CUSTOM_INTERACTION);
 assert(ui_music_custom_input(&v,mount,MC_POINTER_ENABLED,0)&&!cc_music_prefs()->pointer_enabled);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_RIGHT)&&cc_music_prefs()->pointer_enabled);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_LEFT)&&!cc_music_prefs()->pointer_enabled);
 assert(ui_music_custom_slider(&v,MC_SLIDER_KIND+MC_POINTER_INTENSITY,92)&&cc_music_prefs()->pointer_intensity==92);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_R)&&music_custom_tab==MUSIC_CUSTOM_PALETTES);
 assert(ui_music_custom_input(&v,mount,MC_PALETTE_FIRST+6,0)&&music_draft_theme==6&&!cc_music_prefs()->rainbow);
 assert(ui_music_custom_input(&v,mount,MC_PALETTE_RAINBOW,0)&&cc_music_prefs()->rainbow);
 assert(ui_music_custom_input(&v,mount,MC_SAVE_HIT,0)&&v.settings_page==1);
 assert(preferred_theme==2&&!preferred_dark&&current_theme==6&&dark_mode&&music_theme==7);
 music_custom_read(mount);p=*cc_music_prefs();
 assert(p.rainbow&&p.transparency==34&&!p.pointer_enabled&&p.pointer_intensity==92&&!p.reactive_color);
 assert(ui_music_custom_open(&v)&&ui_music_custom_input(&v,mount,MC_RESET_HIT,0)&&cc_music_prefs()->transparency==67&&!cc_music_prefs()->rainbow);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_B)&&v.music_exit_prompt);
 assert(ui_music_custom_input(&v,mount,MC_EXIT_HIT+1,0)&&v.settings_page==1&&cc_music_prefs()->rainbow&&cc_music_prefs()->transparency==34);
 assert(current_theme==6&&music_theme==7);
 /* Reopen and no-op B: no modal, no write; toggling back is also clean. */
 assert(ui_music_custom_open(&v)&&ui_music_custom_input(&v,mount,UI_NONE,UI_MC_B)&&!v.music_exit_prompt&&v.settings_page==1);
 assert(ui_music_custom_open(&v));assert(ui_music_custom_slider(&v,MC_SLIDER_KIND+MC_BAR_HEIGHT,20));
 assert(ui_music_custom_slider(&v,MC_SLIDER_KIND+MC_BAR_HEIGHT,74));assert(!music_custom_dirty());
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_B)&&!v.music_exit_prompt&&v.settings_page==1);
 /* Rail invokes same consent and preserves requested destination only on leaving. */
 assert(ui_music_custom_open(&v));assert(ui_music_custom_slider(&v,MC_SLIDER_KIND+MC_BAR_HEIGHT,20));
 v.workspace_nav=true;assert(ui_music_custom_request_exit(&v,3)&&v.music_exit_prompt&&!v.workspace_nav&&v.music_exit_target==3);
 assert(ui_music_custom_input(&v,mount,MC_EXIT_HIT+2,0)&&!v.music_exit_prompt&&v.music_exit_target==0);
 assert(ui_music_custom_request_exit(&v,3)&&v.music_exit_prompt);
 assert(ui_music_custom_input(&v,NULL,MC_EXIT_HIT,0)&&v.settings_page==UI_MUSIC_CUSTOM_PAGE&&v.music_exit_prompt);
 assert(cc_music_prefs()->bar_height==20&&music_prefs.bar_height==74&&v.music_exit_target==3);
 assert(ui_music_custom_input(&v,mount,MC_EXIT_HIT,0)&&v.settings_page==1&&v.music_exit_target==3);
 music_custom_read(mount);assert(cc_music_prefs()->bar_height==20&&cc_music_prefs()->rainbow);
 /* Palette-only draft and physical B on prompt preserves editing. */
 assert(ui_music_custom_open(&v));assert(ui_music_custom_input(&v,mount,MC_TAB_HIT+MUSIC_CUSTOM_PALETTES,0));
 assert(ui_music_custom_input(&v,mount,MC_PALETTE_FIRST+3,0)&&music_custom_dirty());
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_B)&&v.music_exit_prompt);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_B)&&!v.music_exit_prompt&&music_draft_theme==3);
 assert(ui_music_custom_input(&v,mount,UI_NONE,UI_MC_B)&&v.music_exit_prompt);
 assert(ui_music_custom_input(&v,mount,MC_EXIT_HIT+1,0)&&current_theme==6&&cc_music_prefs()->rainbow);
 for(unsigned width=0;width<2;width++)for(unsigned i=0;i<3;i++){
    Rect b=pane_rect(width,mc_exit_button(i)),panel=pane_rect(width,mc_exit_panel());
    assert(b.x>=panel.x&&b.x+b.w<=panel.x+panel.w&&b.y>=panel.y&&b.y+b.h<=panel.y+panel.h);
    assert(mc_exit_hit(pane_unx(width,b.x+b.w/2),b.y+b.h/2)==(int)(MC_EXIT_HIT+i));
 }
 assert(mc_exit_hit(10,10)==-2);

 solid_style=MATERIAL_SOLID;apply_theme(preferred_theme);assert(current_theme==2&&!dark_mode);
 /* Focus and hit boxes stay exactly in the right panel, absolute pane widths;
    no preview contact can activate a control. */
 for(unsigned width=0;width<2;width++)for(unsigned tab=0;tab<MUSIC_CUSTOM_TABS;tab++){
    Rect panel=pane_rect(width,mc_controls_panel()),preview=pane_rect(width,mc_preview_view());
    assert(preview.x+preview.w<panel.x);
    for(unsigned id=mc_first(tab);id<mc_end(tab);id++){
        Rect logical=id>=MC_BUTTON_ENABLED&&id<MC_PALETTE_FIRST?(mc_switch(id)?mc_toggle(id):mc_slider_box(id)):mc_row(id);
        Rect box=pane_rect(width,logical);
        assert(box.x>=panel.x&&box.x+box.w<=panel.x+panel.w&&box.y>=panel.y&&box.y+box.h<=panel.y+panel.h);
        assert(mc_hit(tab,pane_unx(width,box.x+box.w/2),box.y+box.h/2)==(int)id);
        if(mc_slider(id)){
            assert(mc_set_percent(&p,id,0)||mc_percent(id,*mc_field(&p,id))==0);
            assert(mc_percent(id,*mc_field(&p,id))==0);
            assert(mc_set_percent(&p,id,100));assert(mc_percent(id,*mc_field(&p,id))==100);
        }
    }
    assert(mc_hit(tab,pane_unx(width,preview.x+preview.w/2),preview.y+preview.h/2)==-2);
 }
 frost();
 puts("Music customization: real input, draft baseline, three-way consent, save/discard/continue, failed write retention, rail destination, persisted palette, exact IR/touch/DPAD geometry and clipped previews passed.");
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='cream-music-custom-') as tmp:
 d=Path(tmp);(d/'config').mkdir();(d/'check.c').write_text(code,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cc=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',exe]
 subprocess.run(cc,cwd=d,check=True)
 subprocess.run([str(d/exe),str(d)],cwd=d,check=True)
 assert (d/'config/music_visual.cfg').read_text('ascii').startswith('CCMUSIC1 ')
 assert (d/'config/theme.cfg').exists()
assert 'music_visualizer_preview(viewport,p,music_custom_tab==MUSIC_CUSTOM_INTERACTION)' in (r/'music_customization_ui.inc').read_text('utf8')
assert 'kind>=UI_MUSIC_SLIDER_FIRST' in (r/'main.c').read_text('utf8')

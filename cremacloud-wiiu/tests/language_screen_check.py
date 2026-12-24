"""Exercise the native language screen's real hit map, rendering and persistence."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8');main=(root/'main.c').read_text(encoding='utf8');header=(root/'ui.h').read_text(encoding='utf8')
def cut(s,a,b): i=s.index(a);return s[i:s.index(b,i)]
def line(s,a):return next(x for x in s.splitlines() if x.startswith(a))
source=r'''
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include "localization.h"
#include "audio.h"
#include "credits_catalog.h"
typedef struct {int x,y,w,h;} Rect;
#include "music_customization.h"
#include "music_customization_layout.h"
#include "workspace_width.h"
#include "appearance_theme.h"
static bool pane_wide,dark_mode;static unsigned solid_style,current_theme;
typedef struct {size_t settings_selected,music_count;unsigned settings_page;char settings_notice[120];} UiView;
enum {UI_NONE=-4,UI_BACK=-8,UI_LANGUAGE_SETTINGS_TILE=9,
      ICON_GAMEPAD,ICON_LANGUAGE,ICON_CHECK,PAD_UP,PAD_DOWN};
static unsigned muted,accent,ink,border,beige,cream;
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static UiView view;static bool dirty;static int cue;
static char labels[48][160];static unsigned n, panels, dividers;
void audio_play(SoundCue v){cue=v;}
static void fit_label(int x,int y,int w,int size,uint32_t c,const char *t){
    assert(x>=0&&y>=0&&x+w<=854&&y<480&&size>0&&n<48);
    snprintf(labels[n++],sizeof(labels[0]),"%s",t);
}
static bool has(const char *s){for(unsigned i=0;i<n;++i)if(!strcmp(s,labels[i]))return true;return false;}
#define draw_proto_shell(...) ((void)0)
#define draw_notch(...) ((void)0)
#define pill(...) ((void)0)
#define retro_fill(...) ((void)0)
#define action_icon(...) ((void)0)
static void card(Rect r,uint32_t e,uint32_t f){(void)r;(void)e;(void)f;++panels;}
static void horizontal(int x,int y,int w,uint32_t tone){assert(w>0);(void)x;(void)y;(void)tone;++dividers;}
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned amount){return a;}
static unsigned bands;
static uint32_t material_header_band(Rect r,const Palette *p,uint32_t body,unsigned material){assert(r.w>100&&r.h>0);++bands;return appearance_section_fill(p,body);}
enum {SETTINGS_SECTION_H=36};
#define focus_line(...) ((void)0)
#define shortcut_id(...) ((void)0)
#define draw_direction_caption(...) ((void)0)
#define setup_outline(...) ((void)0)
#define material_content_begin(...) 0u
#define material_content_end(...) ((void)0)
static void setup_copy(Rect r,int size,uint32_t col,const char *val,bool center){(void)center;fit_label(r.x,r.y,r.w,size,col,val);}
'''
# Exercise the production controller-count function, not its spelling or whether
# the three-choice case happens to share a branch with another page.
source+=r'''
enum {UI_UPDATE_PAGE=15,UI_INPUT_SETTINGS_PAGE=14,
      CONNECTION_OPTIONS=6,CONTROL_OPTION_COUNT=8,CONTROL_SETTINGS_COUNT=CONTROL_OPTION_COUNT+2};
static const int proto_settings_order[]={0};
static size_t privacy_count(const UiView *v){(void)v;return 0;}
static size_t audio_picker_count(void){return 0;}
'''
source+=line(header,'enum { UI_NOTCH_PREVIEW_PAGE=')+'\n'
source+=line(header,'enum { UI_LANGUAGE_PAGE=')+'\n'
source+=line(header,'enum { UI_SUPPORT_PAGE=')+'\n'
source+=line(ui,'enum { SOUND_OPTION_COUNT=')+'\n'
source+=line(ui,'enum { EFFECT_SETTINGS_COUNT=')+'\n'
source+=cut(ui,'size_t ui_settings_count(', '\n}\n')+'\n}\n'
source+=line(ui,'static const Rect proto_settings_back')+'\n'+cut(ui,'static Rect language_choice(', 'static Rect touch_pref_card')
setup=(root/'setup_ui.inc').read_text('utf8')
source+=cut(ui,'static int material_radius(Rect r,unsigned material,bool control)\n{','static int rounded_opaque_inset(int radius,int edge)\n{')
source+=cut(setup,'static void settings_panel_row(', 'static void settings_panel_choice(')
source+=cut(setup,'static void settings_panel_heading(', 'static void shared_controls_headings(')
source+=cut(setup,'static void shared_language_tile(', '/* Common, translated settings cards.')
source+=cut(ui,'static void draw_language_settings(', 'static void draw_controller_settings(')
source+='static void choose(size_t index){if(0){\n'+cut(main,'                } else if (!view.settings_page && index==UI_LANGUAGE_SETTINGS_TILE)','                } else if (!view.settings_page) {')+'}}\n'
source+=r'''
int main(int argc,char **argv){
    assert(argc==2);
    view.settings_page=UI_EFFECTS_PAGE;assert(ui_settings_count(&view)==EFFECT_SETTINGS_COUNT);
    view.settings_page=UI_INPUT_SETTINGS_PAGE;assert(ui_settings_count(&view)==CONTROL_SETTINGS_COUNT);view.settings_page=0;
    cc_language_init(argv[1]);assert(cc_language_set(CC_LANG_SPANISH));
    choose(UI_LANGUAGE_SETTINGS_TILE);assert(view.settings_page==18 && view.settings_selected==1 && cue==SOUND_OPEN);
    assert(cc_language_mode()==CC_LANG_SPANISH); /* opening a tile must never cycle */
    n=0;draw_language_settings(&view);assert(has("Idioma") && has("Seleccionar aquí") && has("Select here") && has("English") && has("Español"));
    assert(ui_settings_count(&view)==3 && panels==1 && dividers==3 && bands==1);
    assert(has("Idioma de la experiencia"));
    panels=dividers=bands=n=0;pane_wide=true;draw_language_settings(&view);
    assert(panels==1 && dividers==3 && bands==1 && has("English") && has("Español"));
    pane_wide=false;
    for(unsigned i=0;i<ui_settings_count(&view);++i){
        Rect r=language_choice(i);
        assert(language_touch(r.x+1,r.y+1)==(int)i && language_touch(r.x+r.w-1,r.y+r.h-1)==(int)i);
        assert(language_touch(r.x,r.y+r.h)==UI_NONE);
        Rect wide=pane_rect(true,r);assert(language_touch(pane_unx(true,wide.x+wide.w/2),wide.y+wide.h/2)==(int)i);
    }
    assert(language_touch(proto_settings_back.x+15,proto_settings_back.y+15)==UI_BACK);
    choose(2);assert(cc_language_mode()==CC_LANG_ENGLISH && dirty && cue==SOUND_ACCEPT);
    n=0;draw_language_settings(&view);assert(has("Language") && has("Seleccionar aquí") && has("Select here"));
    cc_language_init(argv[1]);assert(cc_language_mode()==CC_LANG_ENGLISH);
    choose(1);n=0;draw_language_settings(&view);assert(has("Idioma") && has("Español") && has("English"));
    choose(0);assert(cc_language_mode()==CC_LANG_SYSTEM);cc_language_init(argv[1]);assert(cc_language_mode()==CC_LANG_SYSTEM);
    return 0;
}
'''
assert 'previous==UI_LANGUAGE_PAGE ? UI_LANGUAGE_SETTINGS_TILE' in main
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);mount=d/'sd';(mount/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True)
    (d/'language.c').write_text(source,encoding='utf8')
    if shutil.which('cl'):
        cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8',f'/I{root}','language.c',str(root/'localization.c')]
    else:cmd=['cc','-std=c11','-I',str(root),'language.c',str(root/'localization.c'),'-o','language']
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(d/('language.exe' if os.name=='nt' else 'language')),str(mount)],cwd=d,check=True)
print('Native language screen: one panel, three flat choices, both widths, endonyms and SD preference persistence passed.')

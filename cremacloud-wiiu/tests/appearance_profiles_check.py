"""Exercise the actual appearance profile store and input flow with an SD fixture."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf8")
main=(root/"main.c").read_text(encoding="utf8")
assert "ui_appearance_profiles_open(&view" in main and "dirty|=ui_appearance_profiles_input(&view" in main
assert "appearance_profiles_touch(view,x,y)" in ui
assert "case APPEARANCE_PROFILES:return app_profiles_card(solid_style);" in ui
# Compile the actual store/input functions, replacing only rendering and
# audio callbacks. Real filesystem writes use the app atomic helper.
def cut(a,b):return ui[ui.index(a):ui.index(b,ui.index(a))]
code=r'''
#define _POSIX_C_SOURCE 200809L
#include "appearance_profiles.h"
#include "cream_paths.h"
#include <assert.h>
#include <string.h>
#include <sys/stat.h>
static unsigned preferred_theme,solid_style,music_theme,current_wallpaper,current_pattern,current_wallpaper_intensity,current_pattern_intensity;
static bool preferred_dark,neutral_package_scroll;
#ifdef CC_APPEARANCE_HAS_LIQUID_GLASS
static unsigned current_glass_transparency;
#endif
static unsigned write_count,notch_options=53,clock_mode=2;
static bool save_grid_mode=true,compact_drawer=true;
static void apply_theme(unsigned theme){preferred_theme=theme;}
static bool write_appearance(const char *mount){++write_count;return mount!=NULL;}
enum { UI_APPEARANCE_PROFILES_PAGE=29,UI_AP_PROFILE_UP=1,UI_AP_PROFILE_DOWN=2,UI_AP_PROFILE_LEFT=4,UI_AP_PROFILE_RIGHT=8,UI_AP_PROFILE_A=16,UI_AP_PROFILE_B=32,UI_NONE=-1,UI_BACK=-8 };
enum{SOUND_ACCEPT,SOUND_KEY,SOUND_BACK,SOUND_MOVE,SOUND_OPEN};
static void audio_play(unsigned cue){(void)cue;}
const char *cc_text(CcTextId id){(void)id;return "notice";}
typedef struct{unsigned settings_page;size_t settings_selected;bool appearance_profile_confirm;unsigned appearance_profile_slot,appearance_profile_confirm_focus;char settings_notice[120];}UiView;
'''
code+=cut('static bool preference_paths(', 'static AppearancePrefs read_appearance(')
code+=cut('static bool commit_preferences(', 'static void experimental_read(')
code+=cut('static AppearanceProfileSlot appearance_profiles[', 'static CcMusicPrefs music_prefs,music_draft;')
code+=r'''
static bool same(AppearanceProfile a,AppearanceProfile b){return !memcmp(&a,&b,sizeof a);}
static bool parse(const char *s,AppearanceProfile *out){FILE *f=tmpfile();assert(f);fputs(s,f);rewind(f);bool ok=appearance_profile_read(f,out);fclose(f);return ok;}
int main(int argc,char**argv){
    assert(argc==2);const char *mount=argv[1];
    AppearanceProfile p={0};
    assert(parse("CCAP1 6 5 1 11 10 3 2 7 1 2\n",&p));
    assert(p.theme==6&&p.material==5&&p.pattern==10&&p.glass==2);
    assert(!parse("CCAP1 6 99 1 11 10 3 2 7 1 2\n",&p));
    assert(!parse("CCAP1 6 5 1 11 10 3 2 7 1\n",&p));
    assert(!parse("CCAP1 6 5 1 11 10 3 2 7 1 2 trailing\n",&p));
    assert(!parse("CCAP1 -1 5 1 11 10 3 2 7 1 2\n",&p));
    assert(!parse("CCAP1 4294967296 5 1 11 10 3 2 7 1 2\n",&p));
    assert(!parse("CCAP1 6 5 1 11 10 3 2 7 1 2\nmore",&p));
    assert(!parse("CCAP2 6 5 1 11 10 3 2 7 1 2\n",&p));
    assert(appearance_profile_move(1,0,1)==3&&appearance_profile_move(3,-1,0)==2);
    assert(appearance_profile_move(0,0,-1)==0&&appearance_profile_move(5,0,1)==5);
    UiView v={0};preferred_theme=3;solid_style=MATERIAL_GRAFITO;preferred_dark=true;
    current_wallpaper=WALLPAPER_FOLDED_PAPER;current_pattern=PANEL_PATTERN_FEATHERS;
    current_wallpaper_intensity=DECOR_STRONG;current_pattern_intensity=DECOR_SOFT;music_theme=6;neutral_package_scroll=true;
#ifdef CC_APPEARANCE_HAS_LIQUID_GLASS
    current_glass_transparency=2;
#endif
    AppearanceProfile original=capture_appearance_profile();
    ui_appearance_profiles_open(&v,mount);assert(v.settings_selected==1&&appearance_profiles[0].status==AP_PROFILE_EMPTY);
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_A,UI_NONE,mount));
    assert(appearance_profiles[0].status==AP_PROFILE_READY&&same(appearance_profiles[0].prefs,original));
    preferred_theme=1;solid_style=MATERIAL_AERO;preferred_dark=false;
    current_wallpaper=WALLPAPER_GRID;current_pattern=PANEL_PATTERN_DOTS;
    AppearanceProfile replacement=capture_appearance_profile();
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_A,UI_NONE,mount)&&v.appearance_profile_confirm&&v.appearance_profile_confirm_focus==0);
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_A,UI_NONE,mount)&&!v.appearance_profile_confirm);
    assert(same(load_appearance_profile(mount,0).prefs,original));
    /* A save from a stale empty selection is also denied. */
    assert(!save_appearance_profile(mount,0,false));
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_A,UI_NONE,mount)&&v.appearance_profile_confirm);
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_RIGHT,UI_NONE,mount)&&v.appearance_profile_confirm_focus==1);
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_A,UI_NONE,mount)&&!v.appearance_profile_confirm);
    assert(same(load_appearance_profile(mount,0).prefs,replacement));
    /* Touch uses the same explicit apply route, and re-opening reads disk. */
    preferred_theme=5;current_wallpaper=0;
    ui_appearance_profiles_open(&v,mount);
    assert(v.settings_selected==0);
    assert(ui_appearance_profiles_input(&v,0,0,mount));
    assert(same(capture_appearance_profile(),replacement)&&write_count==1);
    assert(notch_options==53&&clock_mode==2&&save_grid_mode&&compact_drawer);
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_B,UI_NONE,mount)&&v.settings_page==1&&v.settings_selected==APPEARANCE_PROFILES);
    /* Corrupt files remain occupied; never apply as an implicit default. */
    char path[320],part[320],previous[320];
    assert(appearance_profile_paths(mount,1,path,part,previous));
    FILE *f=fopen(path,"w");assert(f);fputs("corrupt\n",f);fclose(f);
    ui_appearance_profiles_open(&v,mount);assert(appearance_profiles[1].status==AP_PROFILE_INVALID);
    assert(ui_appearance_profiles_input(&v,0,2,mount)&&write_count==1);
    assert(ui_appearance_profiles_input(&v,0,3,mount)&&v.appearance_profile_confirm);
    assert(ui_appearance_profiles_input(&v,UI_AP_PROFILE_B,UI_NONE,mount)&&!v.appearance_profile_confirm);
    assert(load_appearance_profile(mount,1).status==AP_PROFILE_INVALID);
    puts("Appearance profiles: strict storage, real SD persistence, 3 slots, no overwrite without explicit confirmation, apply and unrelated state isolation passed.");
}
'''
with tempfile.TemporaryDirectory() as t:
    d=Path(t);(d/"check.c").write_text(code,encoding="utf8")
    mount=d/"sd";(mount/"wiiu/apps/Cream_Cloud/confi").mkdir(parents=True)
    subprocess.run(["cc","-std=c11","-I",str(root),str(d/"check.c"),"-o",str(d/"check")],check=True)
    subprocess.run([str(d/"check"),str(mount)],check=True)

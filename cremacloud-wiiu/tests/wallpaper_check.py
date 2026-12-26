"""Native wallpaper raster, all palette/material/mode combinations, migration,
and shared navigation. No user SD/GPU or external imagery is required."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
a=ui.index('    if(page!=1)return current;',ui.index('size_t ui_settings_move('))
b=ui.index('\n}\n',a)+3
move='static size_t move(unsigned page,size_t current,int dx,int dy){\n'+ui[a:b]
a=ui.index('bool ui_select_appearance_choice(')
b=ui.index('\n}\n',a)+3
select=ui[a:b]
a=ui.index('static void apply_theme(unsigned index)');b=ui.index('static bool preference_paths',a)
apply=ui[a:b]
a=ui.index('bool ui_select_theme(');b=ui.index('bool ui_select_appearance_choice(',a)
style=ui[a:b]
a=ui.index("static void wallpaper_blit(");b=ui.index("static void draw_app_wallpaper(",a)
blit=ui[a:b]
code=r'''
#include "wallpaper_render.h"
#include "setup_wizard.h"
#include <assert.h>
#include <string.h>
typedef struct {int x,y,w,h;} Rect;
#include "material_clip.h"
enum{WIDTH=854,HEIGHT=480,CAPTURE_STRIDE=WIDTH*3};
static uint32_t canvas[WIDTH*HEIGHT];static uint8_t *capture;static Rect sc_clip;static CcContentClip content_clip;
#include "appearance_document.h"
#include "experimental_display.h"
enum {UI_ASYM_CHOICE=1000};
static CcExperimentalPrefs experimental_prefs;
#include "setup_layout.h"
static unsigned current_wallpaper,current_pattern,current_theme,notch_options,appearance_rev,clock_mode,solid_style,current_wallpaper_intensity,current_pattern_intensity,current_glass_transparency;
static bool compact_drawer,dark_mode,preferred_dark,neutral_package_scroll;static unsigned preferred_theme,music_theme;static const Palette *active_palette;
static unsigned writes;
static bool experimental_write(const char *mount){(void)mount;return true;}
static bool asym_appearance_focusable(size_t id){
    return id==UI_ASYM_CHOICE?experimental_prefs.enabled:appearance_choice_focusable(solid_style,id);
}
static bool write_appearance(const char *mount){(void)mount;writes++;return true;}
static void apply_palette_colors(const Palette *p){active_palette=p;}
'''+apply+'\n'+style+'\n'+move+'\n'+select+'\n'+blit+r'''
static AppearancePrefs parse(const char *value){
    FILE *f=tmpfile();assert(f && fputs(value,f)>=0);rewind(f);
    AppearancePrefs p=appearance_read(f);fclose(f);return p;
}
static bool overlap(Rect a,Rect b){return a.x<b.x+b.w&&a.x+a.w>b.x&&a.y<b.y+b.h&&a.y+a.h>b.y;}
static uint32_t rgb[320*180], full[854*480], mini[152*80];
static void test_partial_preview(void){
    /* Direct wallpaper thumbnail memcpy formerly respected the rectangular
       scissor but ignored its parent material and escaped onto round rims.
       Exercise the real blit, with both scroll and nested material masks. */
    const Rect r={4,8,152,80};sc_clip=(Rect){16,17,100,48};
    for(unsigned i=0;i<152*80;i++)mini[i]=0x800000ffu+i*256u;
    for(unsigned stepped=0;stepped<2;stepped++){
        for(unsigned i=0;i<WIDTH*HEIGHT;i++)canvas[i]=0xfeedc0ff;
        const unsigned scope=cc_content_begin(&content_clip,cc_content_mask((Rect){16,17,100,48},16,3,1,stepped));
        wallpaper_blit(r,mini);
        for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++){
            int lo=x,hi=x+1;bool visible=x>=sc_clip.x&&x<sc_clip.x+sc_clip.w&&y>=sc_clip.y&&y<sc_clip.y+sc_clip.h&&cc_content_span(&content_clip,y,&lo,&hi);
            assert(canvas[y*WIDTH+x]==(visible?mini[(y-r.y)*r.w+x-r.x]:0xfeedc0ff));
        }
        cc_content_end(&content_clip,scope);
    }
}
int main(void){
    test_partial_preview();assert(WALLPAPER_COUNT>=9);
    for(unsigned t=0;t<THEME_COUNT;t++)for(unsigned m=0;m<MATERIAL_COUNT;m++)for(unsigned d=0;d<2;d++){
        const Palette *p=appearance_material_palette(t,d!=0,m);
        WallpaperColors colors;wallpaper_colors(&colors,p,d!=0);
        double fg[]={wallpaper_luminance(p->text),wallpaper_luminance(p->secondary),wallpaper_luminance(p->primary),wallpaper_luminance(p->success)};
        for(unsigned j=0;j<256;j++)assert(wallpaper_tone_safe(colors.tone[j],fg));
        for(unsigned level=0;level<DECOR_INTENSITY_COUNT;level++){
            wallpaper_colors_level(&colors,p,d!=0,level);
            for(unsigned j=0;j<256;j++){
                assert(wallpaper_tone_safe(colors.tone[j],fg));
                if(level==DECOR_OFF)assert(colors.tone[j]==p->base);
            }
        }
        uint64_t hashes[WALLPAPER_COUNT]={0};
        for(unsigned i=1;i<WALLPAPER_COUNT;i++){
            wallpaper_raster(rgb,320,180,i,p,d!=0);
            uint64_t h=UINT64_C(1469598103934665603);
            bool distinct=false;
            for(unsigned j=0;j<320*180;j++){
                assert((rgb[j]&255)==255);
                h=(h^rgb[j])*UINT64_C(1099511628211);
                if(rgb[j]!=rgb[0])distinct=true;
            }
            assert(distinct);hashes[i]=h;
            wallpaper_raster(mini,152,80,i,p,d!=0);
            bool mini_diff=false;for(unsigned q=1;q<152*80;q++)if(mini[q]!=mini[0])mini_diff=true;
            assert(mini_diff);
            for(unsigned j=1;j<i;j++)assert(hashes[j]!=h);
            AppearancePrefs v={.theme=t,.solid=m,.dark=d!=0,.notch=23,.save_grid=true,.clock=2,.drawer=true,.wallpaper=i};
            FILE *f=tmpfile();assert(f&&appearance_write(f,v));rewind(f);
            AppearancePrefs saved=appearance_read(f);fclose(f);
            assert(saved.wallpaper==i&&saved.theme==t&&saved.solid==m&&saved.dark==v.dark&&saved.notch==23&&saved.save_grid&&saved.clock==2&&saved.drawer);
        }
    }
    for(unsigned i=1;i<WALLPAPER_COUNT;i++){
        wallpaper_raster(full,854,480,i,appearance_material_palette(0,false,MATERIAL_AERO),false);
        assert(full[0]&255u);
    }
    assert(parse("5 2 17 1 1 2 1\n").wallpaper==WALLPAPER_ORIGINAL);
    assert(!parse("3 4 0 1 0 0 0 0 0 0 0\n").neutral_package_scroll);
    assert(!parse("3 4 0 1 0 0 0 0 0 0 0 1\n").neutral_package_scroll);
    assert(parse("3 4 0 1 0 0 0 0 0 0 0 1 1\n").neutral_package_scroll);
    assert(!parse("3 4 0 1 0 0 0 0 0 0 0 2 9\n").neutral_package_scroll);
    assert(parse("5 2 17 1 1 2 1 9999\n").wallpaper==WALLPAPER_ORIGINAL);
    assert(parse("5 2 17 1 1 2 1 -5\n").wallpaper==WALLPAPER_ORIGINAL);
    assert(parse("5 2 17 1 1 2 1 4\n").wallpaper==4);
    preferred_theme=current_theme=3;solid_style=MATERIAL_ENAMEL;preferred_dark=dark_mode=true;notch_options=17;compact_drawer=true;
    for(unsigned i=0;i<WALLPAPER_COUNT;i++){
        unsigned prior=appearance_rev;
        assert(ui_select_appearance_choice(NULL,APPEARANCE_WALLPAPER_FIRST+i));
        assert(current_wallpaper==i&&appearance_rev==prior+1&&current_theme==3&&solid_style==MATERIAL_ENAMEL&&dark_mode&&notch_options==17&&compact_drawer);
        size_t id=APPEARANCE_WALLPAPER_FIRST+i;
        size_t up=move(1,id,0,-1),down=move(1,id,0,1),left=move(1,id,-1,0),right=move(1,id,1,0);
        assert(up==(i<3?APPEARANCE_WALLPAPER_INTENSITY:id-3));
        assert(down<APPEARANCE_END&&left>=APPEARANCE_WALLPAPER_FIRST&&right<APPEARANCE_END);
        assert(move(1,APPEARANCE_DRAWER,0,1)==APPEARANCE_PACKAGE_SCROLL&&move(1,APPEARANCE_PACKAGE_SCROLL,0,1)==APPEARANCE_WALLPAPER_INTENSITY);
        assert(move(1,APPEARANCE_WALLPAPER_INTENSITY,0,1)==APPEARANCE_WALLPAPER_FIRST);
        if(i%3&&i>0)assert(left==id-1);
        if(i%3<2&&i+1<WALLPAPER_COUNT)assert(right==id+1);
        Rect r=app_wallpaper_card(i);int pos=app_reveal(0,r);Rect shown=app_display(r,pos);
        assert(shown.y>=APP_DOC_TOP&&shown.y+shown.h<=APP_DOC_TOP+APP_DOC_HEIGHT);
        for(unsigned j=i+1;j<WALLPAPER_COUNT;j++)assert(!overlap(r,app_wallpaper_card(j)));
        SetupWizard w={.step=SETUP_APPEARANCE,.focus=SETUP_WALLPAPER_FIRST+i};
        setup_reveal_appearance(&w);assert(setup_option_visible(&w,w.focus));
        r=setup_box(&w,w.focus);assert(r.y>=111&&r.y+r.h<=391&&r.x+r.w<810);
        assert(setup_edit(&w,w.focus,1)&&w.prefs.wallpaper==i);
        assert(setup_valid(w.prefs));w.prefs.wallpaper=WALLPAPER_COUNT;
        assert(!setup_valid(w.prefs));
    }
    assert(writes==WALLPAPER_COUNT&&!ui_select_appearance_choice(NULL,APPEARANCE_END));
    assert(!neutral_package_scroll&&ui_select_appearance_choice(NULL,APPEARANCE_PACKAGE_SCROLL)&&neutral_package_scroll);
    AppearancePrefs toggle={.music_theme=6,.neutral_package_scroll=true};FILE *toggle_file=tmpfile();
    assert(toggle_file&&appearance_write(toggle_file,toggle));rewind(toggle_file);
    AppearancePrefs round=appearance_read(toggle_file);assert(round.music_theme==6&&round.neutral_package_scroll);fclose(toggle_file);
    assert(ui_select_appearance_choice(NULL,APPEARANCE_PACKAGE_SCROLL)&&!neutral_package_scroll);
    for(unsigned i=0;i<PANEL_PATTERN_COUNT;++i){
        const unsigned id=APPEARANCE_PATTERN_FIRST+i;
        assert(ui_select_appearance_choice(NULL,id)&&current_pattern==i);
        assert(current_wallpaper==WALLPAPER_COUNT-1);
        assert(move(1,id,0,-1)<APPEARANCE_END && move(1,id,0,1)<APPEARANCE_END);
        if(i/3<(PANEL_PATTERN_COUNT-1)/3){
            size_t target=i+3<PANEL_PATTERN_COUNT?id+3:APPEARANCE_PATTERN_FIRST+PANEL_PATTERN_COUNT-1;
            assert(move(1,id,0,1)==target);
        }
        else assert(move(1,id,0,1)==APPEARANCE_PROFILES);
        Rect r=app_pattern_card(i);int pos=app_reveal(0,r);
        assert(app_display(r,pos).y>=APP_DOC_TOP && app_display(r,pos).y+r.h<=APP_DOC_TOP+APP_DOC_HEIGHT);
        SetupWizard w={.step=SETUP_APPEARANCE,.focus=SETUP_PATTERN_FIRST+i};
        setup_reveal_appearance(&w);assert(setup_option_visible(&w,w.focus));
        assert(setup_edit(&w,w.focus,1)&&w.prefs.pattern==i);
        assert(setup_valid(w.prefs));w.prefs.pattern=PANEL_PATTERN_COUNT;assert(!setup_valid(w.prefs));
    }
    for(unsigned material=0;material<MATERIAL_COUNT;material++){
        solid_style=material;experimental_prefs=cc_experimental_defaults();
        assert(move(1,APPEARANCE_PROFILES,0,1)==APPEARANCE_PROFILES);
        assert(!ui_select_appearance_choice(NULL,UI_ASYM_CHOICE));
        cc_experimental_toggle(&experimental_prefs);
        assert(move(1,APPEARANCE_PROFILES,0,1)==UI_ASYM_CHOICE);
        assert(move(1,UI_ASYM_CHOICE,0,-1)==APPEARANCE_PROFILES);
        assert(ui_select_appearance_choice(NULL,UI_ASYM_CHOICE)&&experimental_prefs.mode==CC_ASYM_TV_STATUS);
        cc_experimental_toggle(&experimental_prefs);
        assert(move(1,UI_ASYM_CHOICE,0,1)==APPEARANCE_PROFILES);
    }
    solid_style=MATERIAL_ENAMEL;
    assert(parse("2 1 3 0 0 0 0 1 4\n").pattern==4);
    assert(parse("2 1 3 0 0 0 0 1\n").pattern==PANEL_PATTERN_NONE);
    assert(parse("2 1 3 0 0 0 0 1 4\n").wallpaper_intensity==DECOR_NORMAL);
    for(unsigned w=0;w<DECOR_INTENSITY_COUNT;w++)for(unsigned p=0;p<DECOR_INTENSITY_COUNT;p++){
        AppearancePrefs v={.wallpaper=1,.pattern=4,.wallpaper_intensity=w,.pattern_intensity=p};
        FILE *f=tmpfile();assert(f&&appearance_write(f,v));rewind(f);
        AppearancePrefs saved=appearance_read(f);fclose(f);
        assert(saved.wallpaper==1&&saved.pattern==4&&saved.wallpaper_intensity==w&&saved.pattern_intensity==p);
    }
    const unsigned oldwall=current_wallpaper,oldpattern=current_pattern;
    assert(ui_select_appearance_choice(NULL,APPEARANCE_WALLPAPER_INTENSITY)&&current_wallpaper_intensity==DECOR_STRONG&&current_pattern_intensity==DECOR_NORMAL);
    assert(ui_select_appearance_choice(NULL,APPEARANCE_PATTERN_INTENSITY)&&current_pattern_intensity==DECOR_STRONG&&current_wallpaper_intensity==DECOR_STRONG);
    for(unsigned n=0;n<DECOR_INTENSITY_COUNT;n++)assert(ui_select_appearance_choice(NULL,APPEARANCE_PATTERN_INTENSITY));
    assert(current_pattern_intensity==DECOR_STRONG&&current_wallpaper==oldwall&&current_pattern==oldpattern);
    SetupWizard w={.step=SETUP_APPEARANCE,.focus=SETUP_WALLPAPER_INTENSITY};
    assert(setup_appearance_move(12,SETUP_APPEARANCE_ROWS,1)==SETUP_WALLPAPER_INTENSITY);
    assert(setup_appearance_move(SETUP_PATTERN_FIRST-1,SETUP_APPEARANCE_ROWS,1)==SETUP_PATTERN_INTENSITY);
    assert(setup_edit(&w,w.focus,1)&&w.prefs.wallpaper_intensity==DECOR_STRONG&&w.prefs.pattern_intensity==DECOR_NORMAL);
    assert(setup_edit(&w,SETUP_PATTERN_INTENSITY,1)&&w.prefs.pattern_intensity==DECOR_STRONG);
    assert(setup_valid(w.prefs));
    /* Real selection functions, not an emulation: preserve stored choices
       while Music uses independent accents and compulsory black/dark. */
    assert(ui_select_appearance_choice(NULL,APPEARANCE_LIGHT));
    assert(!dark_mode&&!preferred_dark);
    const unsigned rawtheme=preferred_theme,level=current_wallpaper_intensity,plevel=current_pattern_intensity;
    assert(ui_select_appearance_choice(NULL,APPEARANCE_MUSICA)&&solid_style==MATERIAL_MUSICA&&dark_mode&&!preferred_dark);
    assert(active_palette->base==0x000000ff&&active_palette->surface==active_palette->base&&current_theme==rawtheme);
    const unsigned count=writes;
    assert(!ui_select_appearance_choice(NULL,APPEARANCE_LIGHT));
    assert(!ui_select_appearance_choice(NULL,APPEARANCE_WALLPAPER_FIRST));
    assert(!ui_select_appearance_choice(NULL,APPEARANCE_WALLPAPER_INTENSITY));
    assert(!ui_select_appearance_choice(NULL,APPEARANCE_PATTERN_FIRST));
    assert(!ui_select_appearance_choice(NULL,APPEARANCE_PATTERN_INTENSITY)&&writes==count);
    assert(ui_select_appearance_choice(NULL,APPEARANCE_DARK)&&writes==count&&!preferred_dark);
    assert(ui_select_theme(NULL,6)&&current_theme==6&&preferred_theme==rawtheme&&music_theme==7);
    assert(appearance_effective_wallpaper(solid_style,current_wallpaper)==WALLPAPER_ORIGINAL);
    assert(appearance_effective_pattern(solid_style,current_pattern)==PANEL_PATTERN_NONE);
    assert(app_document_end(solid_style)==APP_DOC_END+2*(PACKAGE_DECOR_ACTIVE_H-APP_LEVEL_H));
    assert(ui_select_appearance_choice(NULL,APPEARANCE_SERIGRAFIA)&&!dark_mode&&current_theme==rawtheme);
    assert(!ui_select_appearance_choice(NULL,APPEARANCE_PATTERN_FIRST));
    assert(ui_select_appearance_choice(NULL,APPEARANCE_WALLPAPER_FIRST+oldwall));
    assert(ui_select_appearance_choice(NULL,APPEARANCE_ENAMEL)&&!dark_mode&&current_theme==rawtheme);
    assert(current_wallpaper==oldwall&&current_pattern==oldpattern&&current_wallpaper_intensity==level&&current_pattern_intensity==plevel);
    assert(ui_select_appearance_choice(NULL,APPEARANCE_MUSICA)&&dark_mode&&current_theme==6);
    assert(parse("3 2 17 0 1 2 1 4 3 2 1\n").music_theme==0);
    assert(parse("3 5 17 0 1 2 1 4 3 2 1 7\n").music_theme==7);
    puts("All wallpaper pigments safe for text, secondary/accent/success; all distinct palette/material/mode rasters, native dimensions, append-only preferences, real DPAD/selection and setup hit geometry passed.");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='cream-wallpaper-') as path:
    d=Path(path);f=d/'check.c';f.write_text(code,encoding='utf8')
    exe=d/('check.exe' if os.name=='nt' else 'check')
    if shutil.which('cl'):
        args=['cl','/nologo','/std:c11','/O2','/utf-8','/I'+str(root),str(f),'/Fe:'+str(exe)]
    else:
        args=['cc','-O2','-std=c11','-I'+str(root),str(f),'-lm','-o',str(exe)]
    subprocess.run(args,cwd=d,check=True)
    subprocess.run([str(exe)],cwd=d,check=True)
setup=(root/'setup_ui.inc').read_text(encoding='utf8')
assert 'shared_wallpaper_tile(drawn,wall_palette,solid_style' in ui and 'shared_wallpaper_tile(r,p,o->solid' in setup
assert 'draw_app_wallpaper(appearance_material_palette(current_theme,dark_mode,solid_style),solid_style,current_wallpaper,false);' in ui
assert 'draw_app_wallpaper(p,o->solid,o->wallpaper,true);' in setup
assert 'last_id!=id' in ui and 'last_style!=material' in ui and 'wallpaper_blit' in ui

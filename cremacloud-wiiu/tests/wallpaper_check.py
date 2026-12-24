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
code=r'''
#include "wallpaper_render.h"
#include "setup_wizard.h"
#include <assert.h>
#include <string.h>
typedef struct {int x,y,w,h;} Rect;
#include "appearance_document.h"
#include "setup_layout.h"
static unsigned current_wallpaper,current_pattern,current_theme,notch_options,appearance_rev,clock_mode,solid_style;
static bool compact_drawer,dark_mode;
static unsigned writes;
static bool write_appearance(const char *mount){(void)mount;writes++;return true;}
static bool ui_select_theme(const char *mount,size_t idx){current_theme=(unsigned)idx;return write_appearance(mount);}
static bool ui_select_style(const char *mount,unsigned idx){solid_style=idx;return write_appearance(mount);}
static void apply_theme(unsigned t){current_theme=t;}
'''+move+'\n'+select+r'''
static AppearancePrefs parse(const char *value){
    FILE *f=tmpfile();assert(f && fputs(value,f)>=0);rewind(f);
    AppearancePrefs p=appearance_read(f);fclose(f);return p;
}
static bool overlap(Rect a,Rect b){return a.x<b.x+b.w&&a.x+a.w>b.x&&a.y<b.y+b.h&&a.y+a.h>b.y;}
static uint32_t rgb[320*180], full[854*480], mini[152*80];
int main(void){
    assert(WALLPAPER_COUNT>=9);
    for(unsigned t=0;t<THEME_COUNT;t++)for(unsigned m=0;m<MATERIAL_COUNT;m++)for(unsigned d=0;d<2;d++){
        const Palette *p=appearance_material_palette(t,d!=0,m);
        WallpaperColors colors;wallpaper_colors(&colors,p,d!=0);
        double fg[]={wallpaper_luminance(p->text),wallpaper_luminance(p->secondary),wallpaper_luminance(p->primary),wallpaper_luminance(p->success)};
        for(unsigned j=0;j<256;j++)assert(wallpaper_tone_safe(colors.tone[j],fg));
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
    assert(parse("5 2 17 1 1 2 1 9999\n").wallpaper==WALLPAPER_ORIGINAL);
    assert(parse("5 2 17 1 1 2 1 -5\n").wallpaper==WALLPAPER_ORIGINAL);
    assert(parse("5 2 17 1 1 2 1 4\n").wallpaper==4);
    current_theme=3;solid_style=MATERIAL_ENAMEL;dark_mode=true;notch_options=17;compact_drawer=true;
    for(unsigned i=0;i<WALLPAPER_COUNT;i++){
        unsigned prior=appearance_rev;
        assert(ui_select_appearance_choice(NULL,APPEARANCE_WALLPAPER_FIRST+i));
        assert(current_wallpaper==i&&appearance_rev==prior+1&&current_theme==3&&solid_style==MATERIAL_ENAMEL&&dark_mode&&notch_options==17&&compact_drawer);
        size_t id=APPEARANCE_WALLPAPER_FIRST+i;
        size_t up=move(1,id,0,-1),down=move(1,id,0,1),left=move(1,id,-1,0),right=move(1,id,1,0);
        assert(up==(i<3?APPEARANCE_DRAWER:id-3));
        assert(down<APPEARANCE_END&&left>=APPEARANCE_WALLPAPER_FIRST&&right<APPEARANCE_END);
        assert(move(1,APPEARANCE_DRAWER,0,1)==APPEARANCE_WALLPAPER_FIRST);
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
    for(unsigned i=0;i<PANEL_PATTERN_COUNT;++i){
        const unsigned id=APPEARANCE_PATTERN_FIRST+i;
        assert(ui_select_appearance_choice(NULL,id)&&current_pattern==i);
        assert(current_wallpaper==WALLPAPER_COUNT-1);
        assert(move(1,id,0,-1)<APPEARANCE_END && move(1,id,0,1)<APPEARANCE_END);
        Rect r=app_pattern_card(i);int pos=app_reveal(0,r);
        assert(app_display(r,pos).y>=APP_DOC_TOP && app_display(r,pos).y+r.h<=APP_DOC_TOP+APP_DOC_HEIGHT);
        SetupWizard w={.step=SETUP_APPEARANCE,.focus=SETUP_PATTERN_FIRST+i};
        setup_reveal_appearance(&w);assert(setup_option_visible(&w,w.focus));
        assert(setup_edit(&w,w.focus,1)&&w.prefs.pattern==i);
        assert(setup_valid(w.prefs));w.prefs.pattern=PANEL_PATTERN_COUNT;assert(!setup_valid(w.prefs));
    }
    assert(parse("2 1 3 0 0 0 0 1 4\n").pattern==4);
    assert(parse("2 1 3 0 0 0 0 1\n").pattern==PANEL_PATTERN_NONE);
    puts("All wallpaper pigments safe for text, secondary/accent/success; 420 distinct palette/material/mode rasters, native dimensions, append-only preferences, real DPAD/selection and setup hit geometry passed.");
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
assert 'shared_wallpaper_tile(pane_rect(pane_wide,tile)' in ui and 'shared_wallpaper_tile(r,p,o->solid' in setup
assert 'draw_app_wallpaper(appearance_material_palette(current_theme,dark_mode,solid_style),solid_style,current_wallpaper,false);' in ui
assert 'draw_app_wallpaper(p,o->solid,o->wallpaper,true);' in setup
assert 'last_id!=id' in ui and 'last_style!=material' in ui and 'wallpaper_blit' in ui

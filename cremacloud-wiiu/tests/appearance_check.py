"""Verify the colors rendered by the Wii U and backward-compatible local preferences."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = r"""
#include "appearance_theme.h"
#include <assert.h>
#include <math.h>
#include <string.h>

static double light(uint32_t color)
{
    static const double weights[]={0.2126,0.7152,0.0722};
    double value=0;
    for(unsigned i=0;i<3;++i){
        const double x=((color>>(24-8*i))&255u)/255.0;
        value+=(x<=0.04045?x/12.92:pow((x+0.055)/1.055,2.4))*weights[i];
    }
    return value;
}
static double contrast(uint32_t a,uint32_t b)
{
    const double x=light(a),y=light(b);
    return x>y?(x+0.05)/(y+0.05):(y+0.05)/(x+0.05);
}
static AppearancePrefs parse(const char *text)
{
    FILE *file=tmpfile();
    assert(file && fputs(text,file)>=0);
    rewind(file);
    const AppearancePrefs prefs=appearance_read(file);
    fclose(file);
    return prefs;
}
int main(void)
{
    assert(THEME_COUNT==7);
    _Static_assert(MATERIAL_AERO==0&&MATERIAL_SOLID==1&&MATERIAL_ENAMEL==2&&MATERIAL_GRAFITO==3&&MATERIAL_SERIGRAFIA==4&&MATERIAL_MUSICA==5&&MATERIAL_LIQUID_GLASS==6,"stable IDs");
    for(unsigned theme=0;theme<THEME_COUNT;++theme){
        const Palette *day=appearance_palette(theme,false),*night=appearance_palette(theme,true);
        assert(day->name==night->name && light(day->base)>0.65 && light(night->base)<0.035);
        for(unsigned mode=0;mode<2;++mode) {
            const Palette *p=mode?night:day;
            const uint32_t tones[]={p->text,p->secondary,p->primary,p->success};
            const uint32_t fills[]={p->base,p->surface,p->panel};
            for(unsigned i=0;i<4;++i)
                for(unsigned j=0;j<3;++j)
                    assert(contrast(tones[i],fills[j])>=4.5);
            assert(contrast(p->surface,p->primary)>=4.5);
            assert(appearance_material_palette(theme,mode!=0,MATERIAL_AERO)==p);
            const Palette *solid=appearance_material_palette(theme,mode!=0,MATERIAL_SOLID);
            assert(solid->name==p->name && solid->text==p->text && solid->primary==p->primary);
            assert(solid->base!=p->base && solid->surface!=p->surface && solid->panel!=p->panel);
            const uint32_t sfills[]={solid->base,solid->surface,solid->panel};
            for(unsigned i=0;i<4;++i)for(unsigned j=0;j<3;++j)
                assert(contrast(tones[i],sfills[j])>=4.5);
            const Palette *retro=appearance_material_palette(theme,mode!=0,MATERIAL_ENAMEL);
            assert(retro->name==p->name && retro->text==p->text);
            /* A material affects actual large surfaces, not only outline pixels. */
            assert(retro->base!=p->base && retro->panel!=p->panel && retro->surface!=p->surface);
            assert(contrast(retro->surface,retro->base)>1.12);
            const uint32_t rtones[]={retro->text,retro->secondary,retro->primary,retro->success};
            const uint32_t rfills[]={retro->base,retro->surface,retro->panel};
            for(unsigned i=0;i<4;++i)for(unsigned j=0;j<3;++j)
                assert(contrast(rtones[i],rfills[j])>=4.5);
            const Palette *graphite=appearance_material_palette(theme,mode!=0,MATERIAL_GRAFITO);
            const uint32_t gtones[]={graphite->text,graphite->secondary,graphite->primary,graphite->success};
            const uint32_t gfills[]={graphite->base,graphite->surface,graphite->panel};
            assert(graphite->name==p->name&&graphite->base!=p->base&&graphite->surface!=retro->surface);
            for(unsigned i=0;i<4;i++)for(unsigned j=0;j<3;j++)assert(contrast(gtones[i],gfills[j])>=4.5);
            const Palette *print=appearance_material_palette(theme,mode!=0,MATERIAL_SERIGRAFIA);
            const uint32_t ptones[]={print->text,print->secondary,print->primary,print->success};
            const uint32_t pfills[]={print->base,print->surface,print->panel};
            assert(print->name==p->name&&print->primary!=p->primary&&print->surface!=graphite->surface);
            for(unsigned i=0;i<4;i++)for(unsigned j=0;j<3;j++)assert(contrast(ptones[i],pfills[j])>=4.5);
            const uint32_t rail=mode?appearance_mix_tone(print->base,0x000000ff,35):appearance_mix_tone(print->text,print->primary,14);
            const uint32_t rail_ink=mode?print->text:print->surface;
            assert(contrast(rail_ink,rail)>=4.5);
            const unsigned alpha=mode?62:94;
            assert(contrast(appearance_mix_tone(rail_ink,print->primary,alpha),appearance_mix_tone(rail,print->primary,alpha))>=4.5);
            const Palette *glass=appearance_material_palette(theme,mode!=0,MATERIAL_LIQUID_GLASS);
            const uint32_t glass_inks[]={glass->text,glass->secondary,glass->primary,glass->success};
            const uint32_t glass_fills[]={glass->base,glass->surface,glass->panel};
            assert(glass->base!=p->base&&glass->surface!=p->surface);
            for(unsigned i=0;i<4;i++)for(unsigned j=0;j<3;j++)for(unsigned level=0;level<GLASS_TRANSPARENCY_COUNT;level++){
                const GlassFaceTones face=appearance_glass_face(glass_fills[j],glass->base,mode,level);
                assert(contrast(glass_inks[i],face.top)>=4.5&&contrast(glass_inks[i],face.middle)>=4.5&&contrast(glass_inks[i],face.bottom)>=4.5);
            }
            assert(appearance_glass_face(glass->surface,glass->base,mode,GLASS_CLEAR).middle!=appearance_glass_face(glass->surface,glass->base,mode,GLASS_FROSTED).middle);
            assert(appearance_glass_face(glass->primary,glass->base,mode,GLASS_CLEAR).middle==glass->primary);
            const uint32_t quiet=appearance_skeleton(p,0),shimmer=appearance_skeleton(p,500);
            assert(quiet!=p->surface && shimmer!=quiet && quiet==appearance_skeleton(p,1000));
            assert(contrast(shimmer,p->surface)>contrast(quiet,p->surface));
            assert(mode?light(shimmer)>light(p->surface):light(shimmer)<light(p->surface));
        }
        for(unsigned solid=0;solid<MATERIAL_COUNT;++solid) {
            for(unsigned dark=0;dark<2;++dark){
                const Palette *style=appearance_material_palette(theme,dark!=0,solid);
                const uint32_t cast=appearance_shadow_cast(style->primary,dark!=0);
                unsigned rgb[]={style->primary>>24,style->primary>>16&255,style->primary>>8&255};
                unsigned shadow[]={cast>>24,cast>>16&255,cast>>8&255};
                for(unsigned a=0;a<3;++a)for(unsigned b=0;b<3;++b)
                    if(rgb[a]>rgb[b])assert(shadow[a]<=shadow[b]); /* 180 degree hue reflection */
                if(solid!=MATERIAL_MUSICA)assert(light(cast)<light(style->base));
                else{assert(style->base==0x000000ff&&style->surface==style->base&&style->panel==style->base);assert(appearance_effective_dark(solid,false));const uint32_t tones[]={style->text,style->secondary,style->primary,style->success};for(unsigned i=0;i<4;i++)assert(contrast(tones[i],style->base)>=4.5);}
                const uint32_t band=appearance_section_fill(style,style->surface);
                assert((solid==MATERIAL_MUSICA?band==style->surface:light(band)<light(style->surface)) && contrast(band,style->text)>=4.5);
                assert(contrast(band,style->primary)>=3.0);
                AppearancePrefs desired={.theme=theme,.notch=53,.solid=solid,.dark=dark!=0,.music_theme=theme+1,.glass_transparency=theme%GLASS_TRANSPARENCY_COUNT};
                FILE *file=tmpfile();
                assert(file && appearance_write(file,desired));
                rewind(file);
                AppearancePrefs saved=appearance_read(file);
                assert(saved.theme==theme && saved.solid==desired.solid && saved.dark==desired.dark && saved.notch==53&&saved.music_theme==theme+1&&saved.glass_transparency==desired.glass_transparency);
                fclose(file);
            }
        }
    }
    AppearancePrefs wide=parse("2 1 5 0 1 1 1\n");
    assert(wide.drawer && wide.clock==CLOCK_12H && wide.save_grid && wide.solid);
    FILE *out=tmpfile(); assert(out && appearance_write(out,wide)); rewind(out);
    assert(appearance_read(out).drawer); fclose(out);
    assert(!parse("2 1 5 0 1 1\n").drawer && !parse("2 1 5 0 1 1 9\n").drawer);
    AppearancePrefs enamel=parse("4 2 17 1 0 0 1\n");
    assert(enamel.theme==4 && enamel.solid==MATERIAL_ENAMEL && enamel.dark && enamel.drawer);
    assert(parse("4 99 17 1\n").solid==MATERIAL_AERO);
    AppearancePrefs legacy=parse("5 1 77\n");
    assert(legacy.theme==5 && legacy.solid && legacy.notch==77 && !legacy.dark);
    legacy=parse("3\n");
    assert(legacy.theme==3 && !legacy.solid && !legacy.notch && !legacy.dark);
    const AppearancePrefs invalid=parse("999 1 128 3\n");
    assert(!invalid.theme && invalid.solid && !invalid.notch && !invalid.dark);
    const AppearancePrefs malformed=parse("");
    assert(!malformed.theme && !malformed.solid && !malformed.notch && !malformed.dark);
    assert(legacy.glass_transparency==GLASS_BALANCED);
    assert(parse("2 6 0 1 0 0 0 0 0 0 0 0 0 9").glass_transparency==GLASS_BALANCED);
    assert(parse("2 6 0 1 0 0 0 0 0 0 0 0 0 2").glass_transparency==GLASS_FROSTED);
    assert(appearance_choice_enabled(MATERIAL_LIQUID_GLASS,APPEARANCE_GLASS_TRANSPARENCY));
    assert(!appearance_choice_enabled(MATERIAL_MUSICA,APPEARANCE_GLASS_TRANSPARENCY));
    puts("All Aero, Solid, Retro, Grafito, Serigrafía Music and Liquid Glass palettes meet 4.5:1 on text, complementary casts and darker section bands, all 98 appearance combinations round-trip, and legacy preferences load.");
    return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="cream-appearance-") as path:
    tmp = Path(path)
    test = tmp / "test.c"
    test.write_text(source, encoding="utf-8")
    exe = tmp / ("check.exe" if os.name == "nt" else "check")
    if os.name == "nt" and shutil.which("cl"):
        cmd=["cl", "/nologo", "/std:c11", "/W4", "/utf-8", "/I" + str(root), str(test), "/Fe:" + str(exe)]
    else:
        cmd=[os.environ.get("CC","cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(root), str(test), "-lm", "-o", str(exe)]
    subprocess.run(cmd, cwd=tmp, check=True)
    subprocess.run([str(exe)], cwd=tmp, check=True)
ui=(root / "ui.c").read_text(encoding="utf-8")
assert "appearance_choice_enabled(solid_style,APPEARANCE_LIGHT)" in ui
assert "if(contains(appearance_dark,x,y))return APPEARANCE_DARK;" in ui
assert "appearance_skeleton(palette,phase)" in ui and "appearance_skeleton(appearance_material_palette(current_theme,dark_mode,solid_style),ms)" in ui

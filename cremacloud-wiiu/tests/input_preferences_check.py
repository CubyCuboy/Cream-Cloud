"""Controller icons are visual-only. Verify all six stored profiles and their glyphs."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
source=r"""
#include "input_preferences.h"
#include "appearance_theme.h"
#include <assert.h>
#include <math.h>

static double lum(uint32_t color)
{
    static const double weights[]={.2126,.7152,.0722};
    double y=0;
    for(unsigned i=0;i<3;++i){
        const double x=((color>>(24-8*i))&255u)/255.0;
        y+=(x<=.04045?x/12.92:pow((x+.055)/1.055,2.4))*weights[i];
    }
    return y;
}
static double contrast(uint32_t a,uint32_t b)
{
    const double x=lum(a),y=lum(b);
    return x>y?(x+.05)/(y+.05):(y+.05)/(x+.05);
}
int main(void)
{
    InputPrefs p=input_read(NULL);
    assert(p.style==CONTROL_WIIU && p.touch_enabled);
    for(unsigned style=0;style<CONTROL_STYLE_COUNT;++style){
        assert(input_choose(&p,style) && p.touch_enabled);
        assert(input_choose(&p,CONTROL_TOUCH_OPTION) && !p.touch_enabled);
        assert(p.style==(ControllerStyle)style);
        for(unsigned touch=0;touch<2;++touch){
            FILE *file=tmpfile();
            assert(file && input_write(file,p));
            rewind(file);
            InputPrefs read=input_read(file);
            assert(read.style==(ControllerStyle)style && read.touch_enabled==(touch!=0));
            fclose(file);
            if(!touch)assert(input_choose(&p,CONTROL_TOUCH_OPTION));
        }
    }
    FILE *bad=tmpfile();
    assert(bad && fputs("CC-INPUT-1 8 0\n",bad)>=0);
    rewind(bad);
    p=input_read(bad);
    assert(p.style==CONTROL_WIIU && p.touch_enabled);
    fclose(bad);
    assert(!input_choose(&p,99) && p.touch_enabled);
    FILE *legacy=tmpfile();
    assert(legacy && fputs("CC-INPUT-1 2 0\n",legacy)>=0);rewind(legacy);
    p=input_read(legacy);fclose(legacy);
    assert(p.style==CONTROL_PS4 && !p.touch_enabled && p.pointer_size==1 && p.pointer_trail==2);
    assert(p.touch_vibration==1);
    InputPrefs base=p;
    for(unsigned i=CONTROL_POINTER_SIZE;i<=CONTROL_TOUCH_VIBRATION;++i)assert(input_choose(&p,i));
    assert(p.style==base.style && p.touch_enabled==base.touch_enabled);
    assert(p.pointer_size==2 && p.pointer_trail==3 && p.pointer_light==3 &&
           p.touch_hold==3 && p.touch_click==3 && p.touch_trail==3 && p.touch_vibration==2);
    FILE *v2=tmpfile();assert(v2 && input_write(v2,p));rewind(v2);
    InputPrefs restored=input_read(v2);fclose(v2);
    assert(restored.pointer_size==2 && restored.pointer_trail==3 && restored.touch_vibration==2);
    assert(input_choose(&restored,CONTROL_POINTER_SIZE) && restored.pointer_size==0);
    assert(input_choose(&restored,CONTROL_POINTER_TRAIL) && restored.pointer_trail==0);
    assert(!input_choose(&restored,CONTROL_REDUCE_MOTION));
    assert(restored.hover==1);
    assert(input_choose(&restored,CONTROL_HOVER) && restored.hover==2);
    assert(input_choose(&restored,CONTROL_HOVER) && restored.hover==0);
    FILE *v3=tmpfile();assert(v3&&input_write(v3,restored));rewind(v3);
    assert(input_read(v3).hover==0);fclose(v3);
    FILE *legacy2=tmpfile();assert(legacy2);fputs("CC-INPUT-2 1 1 1 2 2 2 2 2 1\n",legacy2);rewind(legacy2);
    restored=input_read(legacy2);fclose(legacy2);assert(restored.hover==1 && restored.style==CONTROL_XBOX);
    FILE *malformed=tmpfile();assert(malformed);
    assert(fputs("CC-INPUT-2 0 1 3 0 0 0 0 0 0\n",malformed)>=0);
    rewind(malformed);restored=input_read(malformed);fclose(malformed);
    assert(restored.pointer_size==1 && restored.pointer_trail==2);
    assert(input_effect_alpha(0,230)==0 && input_effect_alpha(3,230)==230);
    assert(input_pointer_scale(0)<100 && input_pointer_scale(2)>100);
    assert(input_vibration_strength(3,0)==0 && input_vibration_strength(2,50)==40);

    assert(input_symbol(CONTROL_WIIU,PAD_A)==CONTROL_TEXT);
    assert(input_symbol(CONTROL_XBOX,PAD_A)==CONTROL_TEXT);
    assert(input_symbol(CONTROL_XBOX,PAD_MINUS)==CONTROL_VIEW);
    assert(input_symbol(CONTROL_PS4,PAD_A)==CONTROL_CROSS && input_symbol(CONTROL_PS4,PAD_B)==CONTROL_CIRCLE);
    assert(input_symbol(CONTROL_PS4,PAD_X)==CONTROL_SQUARE && input_symbol(CONTROL_PS4,PAD_Y)==CONTROL_TRIANGLE);
    assert(!strcmp(input_legend(CONTROL_XBOX,PAD_ZR),"RT"));
    assert(!strcmp(input_legend(CONTROL_PS4,PAD_ZL),"L2"));
    assert(!strcmp(input_legend(CONTROL_WIIU,PAD_ZL),"ZL"));
    for(unsigned theme=0;theme<THEME_COUNT;++theme)
        for(unsigned mode=0;mode<2;++mode){
            const Palette *color=appearance_palette(theme,mode!=0);
            for(unsigned style=0;style<CONTROL_STYLE_COUNT;++style)
                for(unsigned face=PAD_A;face<=PAD_Y;++face){
                    const uint32_t on=input_face_tone((ControllerStyle)style,(PadButton)face,color->surface,color->text);
                    const uint32_t focus=input_face_tone((ControllerStyle)style,(PadButton)face,color->primary,color->surface);
                    assert(contrast(on,color->surface)>=4.5 && contrast(focus,color->primary)>=4.5);
                }
        }
    puts("Controller defaults and all six preference combinations round-trip; mapping and palette contrast pass.");
    return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="cream-control-prefs-") as path:
    tmp=Path(path)
    test=tmp/"test.c"
    test.write_text(source, encoding="utf-8")
    exe=tmp/("check.exe" if os.name=="nt" else "check")
    if os.name=="nt" and shutil.which("cl"):
        cmd=["cl","/nologo","/std:c11","/W4","/utf-8","/I"+str(root),str(test),"/Fe:"+str(exe)]
    else:
        cmd=[os.environ.get("CC","cc"),"-std=c11","-Wall","-Wextra","-Werror","-I",str(root),str(test),"-lm","-o",str(exe)]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(exe)],cwd=tmp,check=True)

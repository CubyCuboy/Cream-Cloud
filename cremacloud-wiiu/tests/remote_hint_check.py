"""Actual shortcut renderer: no hand/finger fallback for Wiimote actions."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1];u=(r/"ui.c").read_text(encoding="utf8")
def extract(a,b):return u[u.index(a):u.index(b,u.index(a))]
renderer=extract("static int draw_pad_hint_resolved(","static int draw_pad_hint(")
assert "pill(" not in renderer
assert "if(*description)adaptive_button_caption((Rect){x,y,width,22},ink,description,false);" in renderer
assert "if(visible_pad_button(key))" in u and "else draw_touch_chevron" in u
assert "draw_controller_pointer(renderer,view)" in u and "draw_pointer_os(screen,view" in u
source=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <stdlib.h>
#include "input_preferences.h"
typedef struct{uint32_t surface,outline,legend;}PadColors;
typedef struct{int x,y,w,h;}Rect;typedef int TTF_Font;static TTF_Font fake_font,*body_font=&fake_font;
static uint32_t ink=1,accent=2,cream=3;
static bool render_wiimote=true,render_nunchuk=false,render_nunchuk_c_alias=false;
static unsigned badges,arrows,labels;
static PadButton button;
static int tx,tw,ty;
static char caption[64];
static void label(int x,int y,int width,int size,uint32_t c,const char *text){
    ++labels;tx=x;ty=y;tw=width;snprintf(caption,sizeof(caption),"%s",text);
}
static int TTF_SizeUTF8(TTF_Font*f,const char *text,int*w,int*h){if(w)*w=(int)strlen(text)*9;if(h)*h=16;return 0;}
static bool draw_font_mode(TTF_Font*f,int x,int y,int w,int h,uint32_t c,const char*t,bool fit,bool full){
    assert(!fit&&full&&w>0&&h>0);label(x,y,w,2,c,t);return true;
}
static void draw_pad_button(int x,int y,PadButton b,PadColors c){++badges;button=b;}
static void horizontal(int x,int y,int width,uint32_t c){}
static void draw_touch_chevron(int x,int y,bool forward,uint32_t c){++arrows;}
static void reset(void){badges=arrows=labels=0;caption[0]=0;button=PAD_NONE;}
'''
source+=extract("static PadButton pad_button(","static void draw_pad_symbol(").split('#include "control_symbols.h"')[0]
# Keep only parser, badge width and color helper (before the high-DPI glyphs).
source+=extract("static bool visible_pad_button(", "static void draw_wiimote_dpad(")
source+=extract("static size_t shortcut_buttons(","static int draw_pad_hint(")
source+=r'''
int main(void){
    reset();
    assert(draw_pad_hint_resolved(22,50,150,"ZR  Ver detalles","ZR  More details",false)==0);
    assert(!badges&&!arrows&&labels==1&&tx==22&&ty==50&&tw==150&&!strcmp(caption,"More details"));
    reset();assert(draw_pad_hint_resolved(10,20,120,"A + ZL  Restaurar","A + ZL  Restore",true)==0);
    assert(!badges&&!arrows&&labels==1&&tx==10&&tw==120&&!strcmp(caption,"Restore"));
    reset();assert(draw_pad_hint_resolved(10,20,120,"A / ZL  Elegir","A / ZL  Choose",true)>0);
    assert(badges==1&&button==PAD_A&&!arrows&&labels==1&&!strcmp(caption,"Choose"));
    reset();assert(draw_pad_hint_resolved(5,5,80,"R","R",false)==0&&arrows==1&&!badges&&!labels);
    reset();assert(draw_pad_hint_resolved(5,5,80,"Stylus  Toque","Stylus  Tap",false)==0);
    assert(!badges&&!arrows&&labels==1&&tw==80&&!strcmp(caption,"Tap"));
    reset();adaptive_button_caption((Rect){10,40,64,24},ink,"Sin equipos para probar",true);
    assert(tx==10&&tw==64&&!strcmp(caption,"Sin equipos para probar"));
    reset();adaptive_button_caption((Rect){10,40,64,24},ink,"No connected devices to test",true);
    assert(tx==10&&tw==64&&!strcmp(caption,"No connected devices to test"));
    /* Real Nunchuk extension makes the mapped C/Z physical buttons available,
       while unsupported shoulder buttons still remain hidden. */
    render_nunchuk=true;reset();
    assert(draw_pad_hint_resolved(22,50,150,"ZR  Ver detalles","ZR  More details",false)>0);
    assert(badges==1&&button==PAD_ZR&&!arrows&&labels==1&&!strcmp(caption,"More details"));
    reset();assert(draw_pad_hint_resolved(10,20,142,"A + ZL  Abrir","A + ZL  Open",true)>0);
    assert(badges==2&&button==PAD_ZL&&!arrows&&labels==1&&!strcmp(caption,"Open"));
    reset();assert(draw_pad_hint_resolved(10,20,142,"ZR + R  Abrir","ZR + R  Open",true)==0);
    assert(!badges&&!arrows&&labels==1&&!strcmp(caption,"Open"));
    reset();assert(draw_pad_hint_resolved(10,20,142,"ZL / R  Abrir","ZL / R  Open",true)>0);
    assert(badges==1&&button==PAD_ZL&&!arrows&&labels==1&&!strcmp(caption,"Open"));
    /* C now owns the contextual 2 shortcut in workspace mode, not an
       unavailable ZR action. Keep the explicit minus glyph and caption. */
    render_nunchuk_c_alias=true;reset();
    assert(draw_pad_hint_resolved(22,50,150,"ZR  Ver detalles","ZR  More details",false)==0);
    assert(!badges&&labels==1&&!strcmp(caption,"More details"));
    reset();assert(draw_pad_hint_resolved(22,50,150,"-  Notch","-  Notch",false)>0);
    assert(badges==1&&button==PAD_MINUS&&labels==1);
    render_nunchuk=false;render_nunchuk_c_alias=false;
    render_wiimote=false;reset();
    assert(draw_pad_hint_resolved(22,50,150,"ZR  Ver detalles","ZR  More details",false)>0);
    assert(badges==1&&button==PAD_ZR&&!arrows&&labels==1&&tx>22&&tw<150);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/"check.c").write_text(source,encoding="utf8");exe="check.exe" if os.name=="nt" else "check"
 cc=["cl","/nologo","/std:c11","/utf-8","/I"+str(r),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I"+str(r),"check.c","-o",exe]
 subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Wiimote unmapped shortcuts use full captions, preserving physical badges, alternatives, and semantic arrows.")

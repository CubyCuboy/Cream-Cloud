"""Wii U Cloud details: verify old metadata and wrapping against real font advances."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import math
import os
import shutil
import subprocess
import tempfile
from PIL import ImageFont

root = Path(__file__).resolve().parents[1]
ui = (root / "ui.c").read_text(encoding="utf-8")
drive = (root / "drive.c").read_text(encoding="utf-8")

def cut(source, start, end):
    a = source.index(start)
    return source[a:source.index(end,a)]

def line(source, prefix):
    return next(s for s in source.splitlines() if s.startswith(prefix))

font_path = Path(os.environ.get("WINDIR","C:/Windows")) / "Fonts" / "segoeui.ttf"
font = ImageFont.truetype(str(font_path) if font_path.exists() else "DejaVuSans.ttf",16)
font_height = sum(font.getmetrics())
# Match ordinary Wii U 16 pt body metrics conservatively; round each advance upward.
advances = [math.ceil(font.getlength(chr(i))) for i in range(32,256)]
def assert_width(caption, width, key=0):
    measured = math.ceil(font.getlength(caption))
    assert measured+key+6 <= width, (caption, measured, key, width)
# Matching C pad widths with generous extra gaps.
for text,width,pad in [("Ver detalles",224,43),("Nombre",101,33),("Borrar",88,33),
                       ("Actualizar",116,33),("Abrir respaldo",164,33)]:
    assert_width(text,width,pad)
for heading in ["Tamaño leído","Origen","Subida","Edición","Actualización"]:
    assert math.ceil(font.getlength(heading))<=95
assert math.ceil(font.getlength("31/12 23:59"))<=124

stub = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cloud_zone.h"
#include "cloud_size.h"
typedef struct { int x,y,w,h; } Rect;
typedef struct { unsigned char dummy; } TTF_Font;
static TTF_Font f,*body_font=&f,*title_font=&f;
static uint32_t ink,muted,border,cream,accent;
static bool has_avatar;
static uint8_t mii[44*44*4];
enum {ICON_ACCOUNT_PACK=1};
static const uint8_t *drive_cloud_mii(size_t i,unsigned side){assert(side==44);return has_avatar?mii:NULL;}
static bool drive_cloud_account_pack(size_t i){return false;}
static void draw_cloud_mii_picture(const uint8_t *p,int x,int y,int side,uint32_t c){assert(x>=606&&x+side<=830&&y>=194&&y+side<=395);}
static void action_icon(int x,int y,int s,int i,uint32_t c){}
static unsigned measured_height,font_max_y;
static const unsigned advances[]={
""" + ",".join(str(i) for i in advances) + r"""
};
static int TTF_FontHeight(TTF_Font *font){return measured_height;}
static int TTF_SizeUTF8(TTF_Font *font,const char *str,int *width,int *height) {
    *width=0;
    for(size_t i=0;str[i];++i) {
        unsigned key=(unsigned char)str[i];
        if((key&0xe0)==0xc0 && str[i+1]) {
            key=(key&31)*64+((unsigned char)str[++i]&63);
        } else if((key&0xf0)==0xe0 && str[i+1] && str[i+2]) {
            const unsigned c=(unsigned char)str[i+1],d=(unsigned char)str[i+2];
            key=(key&15)*4096+(c&63)*64+(d&63);i+=2;
        }
        *width+=key>=32 && key<256?advances[key-32]:15;
    }
    return 0;
}
static unsigned values,heads;
static bool row_used[2][480];
static void label(int x,int target,int width,int size,uint32_t color,const char *text) {
    int actual=0;
    TTF_SizeUTF8(body_font,text,&actual,0);
    assert(actual<=width);
    const int top=target+(7*size-(int)measured_height)/2;
    const int bottom=top+measured_height;
    assert(bottom<=480 && top>=0);
    for(int y=top;y<bottom;++y) {
        const int column=x>=706?1:0;
        assert(!row_used[column][y]);
        row_used[column][y]=true;
    }
    if(x>=706)++values;
    if(x==606)++heads;
    if((unsigned)bottom>font_max_y)font_max_y=(unsigned)bottom;
}
static void horizontal(int x,int y,int width,uint32_t color){}
typedef struct {
    bool listed_size[1],drive_created[1];
    char files[1][160],sizes[1][25],uploaded_from[1][61],
         uploaded_utc[1][21],modified_utc[1][21],updated_utc[1][21];
} DriveView;
static bool drive_cloud_local_stamp(const char *utc,bool short_form,char out[32]){
    return cloud_local_stamp(utc,(CloudZonePreference){CC_ZONE_SANTIAGO,CC_ZONE_OFF_ZERO},false,0,short_form,out);
}
static const char *drive_cloud_size_caption(size_t row,bool full){(void)row;(void)full;return "Tamaño";}
static const char *drive_cloud_size_value(size_t row){(void)row;return "No disponible";}
"""
# The update reader also forward-declares these text helpers: take the cloud definitions only.
ui_funcs = cut(ui,"static int cloud_measure(const char *text,int size)\n{","static void cloud_action(") + cut(ui,"static void draw_cloud_overview(","static void cloud_panel(")
meta_funcs = cut(drive,"static bool cloud_parse_bytes(","static bool cloud_entry_bytes(")
decl = "\n".join(line(ui,prefix) for prefix in [
    "static const Rect cloud_inspect=", "static const Rect cloud_rename=",
    "static const Rect cloud_back=", "static const Rect cloud_refresh=",
])
checks=r"""
static bool overlap(Rect a,Rect b) {
    return a.x<b.x+b.w && b.x<a.x+a.w && a.y<b.y+b.h && b.y<a.y+a.h;
}
int main(void) {
    const Rect actions[]={cloud_back,cloud_primary,cloud_rename,cloud_delete,cloud_refresh,cloud_inspect};
    for(unsigned i=0;i<sizeof(actions)/sizeof(*actions);++i) {
        assert(actions[i].x>=167 && actions[i].y>388 &&
               actions[i].x+actions[i].w<=840 && actions[i].y+actions[i].h<=480);
        for(unsigned j=i+1;j<sizeof(actions)/sizeof(*actions);++j)assert(!overlap(actions[i],actions[j]));
    }
    uint64_t bytes=0;char date[21],out[6];
    assert(cloud_parse_bytes("0",&bytes) && bytes==0);
    assert(cloud_parse_bytes("18446744073709551615",&bytes) && bytes==UINT64_MAX);
    assert(!cloud_parse_bytes("18446744073709551616",&bytes));
    assert(!cloud_parse_bytes("",&bytes) && !cloud_parse_bytes("-1",&bytes));
    assert(cloud_display_date(date,"2026-12-21T17:07:53.777Z") && !strcmp(date,"2026-12-21 17:07:53"));
    assert(cloud_display_date(date,"2026-12-21T17:07:53+00:00"));
    assert(cloud_display_date(date,"2026-12-21T17:07:53-03:00") && !strcmp(date,"2026-12-21 20:07:53"));
    assert(!cloud_display_date(date,"2026-12-21T27:07:53Z") && !*date);
    assert(!cloud_display_date(date,"2026-12-21T17:07:53junkZ") && !*date);
    cloud_copy_text(out,sizeof(out),"abcññ");assert(!strcmp(out,"abcñ"));
    cloud_copy_text(out,sizeof(out),"a\nb");assert(!strcmp(out,"a b"));
    char wrap[192],joined[160]="";
    const char *hard="WWWWWWWñΩWWWWWWWñΩWWWWWWWñΩWWWWWWWñΩWWWWWWWñΩWWWWWWWñΩWW";
    for(const char *cursor=hard;*cursor;) {
        const size_t used=cloud_line(wrap,cursor,134,1);
        assert(used && cloud_measure(wrap,1)<=134);
        strcat(joined,wrap);cursor+=used;
    }
    assert(!strcmp(joined,hard));
    assert(cloud_line(wrap,"Dos palabras distintas",74,1)==4 && !strcmp(wrap,"Dos"));
    for(measured_height=BODY_HEIGHT;measured_height<=22;++measured_height) {
        DriveView d={.drive_created={true}};
        strcpy(d.files[0],"Copa Estrella, respaldo anterior de Wii U para probar wrapping regional");
        strcpy(d.modified_utc[0],"2026-12-21 17:07:53");
        strcpy(d.uploaded_utc[0],"2026-12-20 22:53:43");
        heads=values=font_max_y=0;memset(row_used,0,sizeof(row_used));
        draw_cloud_overview(&d,0);
        assert(values==5 && heads>=6 && font_max_y<=(unsigned)cloud_inspect.y);
        strcpy(d.uploaded_from[0],"Computadora del estudio con nombre larguísimo y acento");
        heads=values=font_max_y=0;memset(row_used,0,sizeof(row_used));
        draw_cloud_overview(&d,0);
        assert(values==6 && heads>=6 && font_max_y<=(unsigned)cloud_inspect.y);
        has_avatar=true;heads=values=font_max_y=0;memset(row_used,0,sizeof(row_used));
        draw_cloud_overview(&d,0);
        assert(values==6&&heads>=6&&font_max_y<=(unsigned)cloud_inspect.y);
        has_avatar=false;
    }
    return 0;
}
""".replace("BODY_HEIGHT",str(font_height))
with tempfile.TemporaryDirectory() as td:
    dst=Path(td)
    (dst/"check.c").write_text(spanish_c(stub+decl+ui_funcs+meta_funcs+checks),encoding="utf-8")
    exe = "check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c",str(root/'third_party/cJSON.c')] if shutil.which("cl") else ["cc","-std=c11","-I",str(root),"check.c",str(root/'third_party/cJSON.c'),"-o",exe]
    subprocess.run(cmd,cwd=dst,check=True)
    subprocess.run([str(dst/exe)],cwd=dst,check=True)
print("Drive timestamps, missing legacy metadata, UTF-8 wrapping and non-overlapping actions passed with measured 16 pt typography.")

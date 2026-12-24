"""Exercise native Inicio geometry, actual semantic glyphs, palette-tinted logo,
hit targets, and measured bilingual copy. Optional contact sheet uses real C
raster for every surface, glyph and mark; only captions use host typography."""
from pathlib import Path
import os, sys, json, re, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
header=(root/'ui.h').read_text(encoding='utf8')
# Extract the production semantic glyph enum used by actual icon functions.
save_glyphs=re.search(r"enum \{ SAVE_GLYPH_NONE.*?\};",header,re.S).group(0)
def cut(a,b):
    i=ui.index(a);return ui[i:ui.index(b,i+len(a))]
base=r'''
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "appearance_theme.h"
#include "wallpaper_render.h"
#include "panel_pattern_render.h"
#include "music_visualizer.h"
enum{WIDTH=854,HEIGHT=480,CAPTURE_STRIDE=WIDTH*3};
typedef struct{int x,y,w,h;}Rect;typedef Rect SDL_Rect;
#include "material_clip.h"
static CcContentClip content_clip;
static Rect music_preview_box;static const Palette *music_preview_palette;static bool music_preview_interaction;
#include "home_layout.h"
static uint32_t canvas[WIDTH*HEIGHT],accent,background,beige,border;
static bool sc_frame_only,sc_partial_rows,dark_mode,material_shadow_skip,compact_drawer;
static unsigned solid_style,current_pattern,current_pattern_intensity;static uint8_t *capture;
static Rect sc_clip; static unsigned sc_paint=1;
static int rounded_opaque_inset(int radius,int edge);
static unsigned writes;
static bool sc_point(int x,int y){return x>=sc_clip.x&&x<sc_clip.x+sc_clip.w&&y>=sc_clip.y&&y<sc_clip.y+sc_clip.h;}
static void horizontal(int x,int y,int w,uint32_t c){
    if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h||w<=0)return;
    int end=x+w;if(x<sc_clip.x)x=sc_clip.x;if(end>sc_clip.x+sc_clip.w)end=sc_clip.x+sc_clip.w;
    if(content_clip.count&&!cc_content_span(&content_clip,y,&x,&end))return;
    for(;x<end;x++){canvas[y*WIDTH+x]=c;++writes;}
}
static void paint(uint32_t tone){for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=tone;}
static bool contains(Rect r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
static bool overlap(Rect a,Rect b){return a.x<b.x+b.w&&a.x+a.w>b.x&&a.y<b.y+b.h&&a.y+a.h>b.y;}
enum { UI_NONE=-1,UI_LOCAL=2,UI_CLOUD=4,UI_SAVED=6,UI_FILES=8,UI_HISTORY=10,UI_SETTINGS=12 };
#include "prototype_art.inc"
'''
code=base+save_glyphs+"\n"+cut("typedef struct {SDL_Rect r;uint32_t expected;} MusicInputRim;","static unsigned music_input_button_strength(")+cut('static Rect home_tile(unsigned i)','static Rect proto_nav_row')+cut('static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{','static uint32_t theme_fill(')+cut('static unsigned pill_coverage(','static const uint8_t glyphs[')+cut('static int material_radius(Rect r,unsigned material,bool control)\n{','static void focus_line(Rect rect)')+cut('typedef enum { ICON_NONE','static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{')+cut('#include "controller_art.h"', 'static void device_icon(')+cut('static void draw_favorite_star(int x,int y)\n{','static void draw_game_context(')+cut('static uint32_t home_mark_tone(', 'static void draw_launcher(')+r'''
static int hit(int x,int y){
'''+cut('        const int hits[] = {UI_LOCAL, UI_CLOUD, UI_SAVED, UI_FILES, UI_HISTORY, UI_SETTINGS};','\n    }')+r'''
}
static uint64_t hash(Rect r){
    uint64_t h=UINT64_C(1469598103934665603);
    for(int y=r.y;y<r.y+r.h;y++)for(int x=r.x;x<r.x+r.w;x++)
        h=(h^canvas[y*WIDTH+x])*UINT64_C(1099511628211);
    return h;
}
static bool encloses(Rect parent,Rect r){
    return r.x>=parent.x&&r.y>=parent.y&&r.x+r.w<=parent.x+parent.w&&r.y+r.h<=parent.y+parent.h;
}
static void draw_native(unsigned theme,unsigned material,bool dark,bool wide,FILE *raster,FILE *meta){
    const Palette *p=appearance_material_palette(theme,dark,material);
    compact_drawer=wide;solid_style=material;dark_mode=dark;current_pattern=raster?PANEL_PATTERN_WAVES:PANEL_PATTERN_NONE;
    accent=p->primary;background=p->base;border=p->outline;beige=p->panel;
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};
    paint(background);music_input_count=0;
    const Rect hero=home_hero_box(wide);
    HomeHeroSurface h=launcher_hero_surface(hero,p);
    draw_home_mark(h.mark,p);
    assert(encloses(hero,h.title)&&encloses(hero,h.detail)&&encloses(hero,h.kicker)&&encloses(hero,h.mark));
    assert(!overlap(h.title,h.detail)&&!overlap(h.title,h.kicker)&&!overlap(h.title,h.mark)&&!overlap(h.kicker,h.mark)&&!overlap(h.detail,h.mark));
    assert(hit(hero.x+20,hero.y+20)==UI_NONE);
    uint64_t arts[HOME_TILES];
    static const int actions[]={UI_LOCAL,UI_CLOUD,UI_SAVED,UI_FILES,UI_HISTORY,UI_SETTINGS};
    HomeTileSurface skins[HOME_TILES];
    for(unsigned i=0;i<HOME_TILES;i++){
        Rect tile=home_tile(i);
        assert(tile.h==HOME_TILE_H&&tile.h>89&&tile.y>=hero.y+hero.h+12&&tile.y+tile.h<=HEIGHT-12);
        assert(tile.x>=hero.x&&tile.x+tile.w<=hero.x+hero.w);
        assert(hit(tile.x+tile.w/2,tile.y+tile.h/2)==actions[i]);
        assert(hit(tile.x+tile.w-1,tile.y+tile.h-1)==actions[i]);
        if(i%HOME_COLUMNS<2)assert(hit(tile.x+tile.w+HOME_TILE_GAP_X/2,tile.y+20)==UI_NONE);
        if(i<HOME_COLUMNS)assert(hit(tile.x+20,tile.y+tile.h+HOME_TILE_GAP_Y/2)==UI_NONE);
        const HomeTileSurface skin=launcher_tile_surface(tile,p,i==0);
        uint64_t blank=hash(skin.art);
        draw_home_illustration(i,&skin,p);
        arts[i]=hash(skin.art);assert(arts[i]!=blank);
        bool themed=false;
        for(int y=skin.art.y;y<skin.art.y+skin.art.h;y++)
            for(int x=skin.art.x;x<skin.art.x+skin.art.w;x++)if(canvas[y*WIDTH+x]==p->primary)themed=true;
        assert(themed);
        for(unsigned j=0;j<i;j++){assert(!overlap(tile,home_tile(j)));assert(arts[i]!=arts[j]);}
        assert(encloses(tile,skin.art)&&encloses(tile,skin.title)&&encloses(tile,skin.detail)&&encloses(skin.art,skin.icon));
        assert(!overlap(skin.art,skin.title)&&!overlap(skin.art,skin.detail)&&!overlap(skin.title,skin.detail));
        assert(skin.detail.h>=48&&skin.detail.w>=196&&skin.title.h>=33);
        skins[i]=skin;
    }
    if(raster&&meta){
        for(unsigned i=0;i<WIDTH*HEIGHT;i++){uint32_t c=canvas[i];fputc(c>>24,raster);fputc(c>>16&255,raster);fputc(c>>8&255,raster);}
        fprintf(meta,"%u %u %u %u %u %u %u\n",theme,material,dark,wide,p->text>>8,p->primary>>8,p->secondary>>8);
        fprintf(meta,"%d %d %d %d\n",hero.x,hero.y,hero.w,hero.h);
        const Rect hero_text[]={h.kicker,h.title,h.detail};
        for(unsigned i=0;i<3;i++)fprintf(meta,"%d %d %d %d\n",hero_text[i].x,hero_text[i].y,hero_text[i].w,hero_text[i].h);
        for(unsigned i=0;i<HOME_TILES;i++){
            Rect a=skins[i].title,b=skins[i].detail;
            fprintf(meta,"%d %d %d %d\n%d %d %d %d\n",a.x,a.y,a.w,a.h,b.x,b.y,b.w,b.h);
        }
    }
}
static void test_graphite_filled_icons(void){
    /* Real Bell and favourite-star masks: hatching is strictly inside the
       visible shape. Their unchanged edge samples keep icons recognisable. */
    const Palette *p=appearance_material_palette(0,false,MATERIAL_GRAFITO);
    const Rect r={20,20,100,45};sc_clip=(Rect){0,0,WIDTH,HEIGHT};accent=p->primary;
    uint32_t before[100*45];
    solid_style=MATERIAL_SOLID;paint(p->surface);draw_solid_icon(32,25,4,ICON_BELL,accent);draw_favorite_star(78,32);
    for(int y=0;y<r.h;y++)memcpy(before+y*r.w,canvas+(r.y+y)*WIDTH+r.x,r.w*sizeof(uint32_t));
    solid_style=MATERIAL_GRAFITO;paint(p->surface);draw_solid_icon(32,25,4,ICON_BELL,accent);draw_favorite_star(78,32);
    unsigned star=0,bell=0;
    for(int y=0;y<r.h;y++)for(int x=0;x<r.w;x++){
        uint32_t old=before[y*r.w+x],now=canvas[(r.y+y)*WIDTH+r.x+x];
        assert((old==p->surface)==(now==p->surface));
        if(old!=now){
            assert(x>0&&x+1<r.w&&y>0&&y+1<r.h);
            assert(before[y*r.w+x-1]!=p->surface&&before[y*r.w+x+1]!=p->surface&&before[(y-1)*r.w+x]!=p->surface&&before[(y+1)*r.w+x]!=p->surface);
            if(x<50)bell++;else star++;
        }
    }
    assert(bell>10&&star>5);
}
static void test_scaled_brand(void){
    for(unsigned theme=0;theme<THEME_COUNT;theme++){
        const Palette *p=appearance_material_palette(theme,false,MATERIAL_AERO);
        for(int size=38;size<=110;size+=36){
            sc_clip=(Rect){0,0,WIDTH,HEIGHT};paint(0x102233ff);
            Rect r={24,24,size,size};draw_home_mark(r,p);
            uint64_t first=hash(r);unsigned count=0;
            for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++){
                if(x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h)count+=canvas[y*WIDTH+x]!=0x102233ff;
                else assert(canvas[y*WIDTH+x]==0x102233ff);
            }
            assert(count>(unsigned)(size*size/10));
            paint(0x102233ff);draw_home_mark(r,p);assert(first==hash(r));
        }
    }
}
int main(int argc,char **argv){
    test_scaled_brand();test_graphite_filled_icons();
    for(unsigned theme=0;theme<THEME_COUNT;theme++)
        for(unsigned m=0;m<MATERIAL_COUNT;m++)for(unsigned d=0;d<2;d++)for(unsigned w=0;w<2;w++)
            draw_native(theme,m,d!=0,w!=0,NULL,NULL);
    assert(home_mark_tone(appearance_material_palette(0,false,0),75)!=home_mark_tone(appearance_material_palette(2,false,0),75));
    assert(home_mark_tone(appearance_material_palette(0,true,0),220)!=home_mark_tone(appearance_material_palette(2,true,0),220));
    puts("Native Inicio palette/material/mode/width renders: distinct semantic accents, actual themed glyphs and mark, 6 exact hit IDs, larger non-overlapping title/detail bounds.");
    if(argc==3){
        FILE *raster=fopen(argv[1],"wb"),*meta=fopen(argv[2],"wb");assert(raster&&meta);
        draw_native(0,MATERIAL_AERO,false,false,raster,meta);
        draw_native(2,MATERIAL_SOLID,false,true,raster,meta);
        draw_native(1,MATERIAL_AERO,true,false,raster,meta);
        draw_native(4,MATERIAL_ENAMEL,true,true,raster,meta);
        draw_native(0,MATERIAL_SERIGRAFIA,false,true,raster,meta);
        draw_native(0,MATERIAL_SERIGRAFIA,true,true,raster,meta);
        fclose(raster);fclose(meta);
    }
    return 0;
}
'''
assert 'unsigned row=view.home_selected/3,column=view.home_selected%3' in main
assert 'view.home_selected=row*3+column;' in main
assert 'draw_home_illustration(i,&skin,p)' in ui and 'draw_home_mark(hero.mark,p)' in ui
assert 'setup_copy(skin.detail,1,p->secondary,details[i],false)' in ui
entries={}
for line in (root/'localization_catalog.inc').read_text(encoding='utf8').splitlines()[1:]:
 m=re.fullmatch(r'CC_ITEM\((\w+), (\d+), (.*)\)',line)
 entries[m[1]]=json.loads('['+m[3]+']')
titles=['CC_TX_LAN_CONNECTION_0298','CC_TX_CLOUD_0713','CC_TX_SAVED_GAMES_0481','CC_TX_STORAGE_0157','CC_TX_ACTIVITY_0139','CC_TX_SETTINGS_0154']
details=['CC_TX_HOME_CONNECT','CC_TX_HOME_DRIVE','CC_TX_HOME_SAVES','CC_TX_HOME_STORAGE','CC_TX_HOME_ACTIVITY','CC_TX_HOME_SETTINGS']
hero=['CC_TX_WII_U_BACKUP_STATION_1095','CC_TX_YOUR_SAVES_SAFE_1034','CC_TX_HOME_TAGLINE']
font_root=Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'
try:
 from PIL import Image,ImageDraw,ImageFont
 try:
    body=ImageFont.truetype(str(font_root/'segoeui.ttf'),16)
    big=ImageFont.truetype(str(font_root/'segoeuib.ttf'),24)
 except OSError:
    body=ImageFont.truetype('DejaVuSans.ttf',16)
    big=ImageFont.truetype('DejaVuSans-Bold.ttf',24)
except ImportError:
 # Same bounded bitmap fallback metrics used by cloud_measure/cloud_font_height.
 # Pillow is needed only for an optional contact sheet; source checks stay portable.
 class BitmapFont:
    def __init__(self,size):self.size=size
    def getlength(self,value):return 6*self.size*len(value)
    def getmetrics(self):return 7*self.size,0
 body,big=BitmapFont(1),BitmapFont(3)
 Image=None
def wrap(font,text,width):
 lines=[];line=''
 for word in text.split():
    assert font.getlength(word)<=width,(word,width)
    if line and font.getlength(line+' '+word)>width:lines.append(line);line=word
    else:line=(line+' '+word).strip()
 if line:lines.append(line)
 return lines
for key in details:
 for value in entries[key]:
    lines=wrap(body,value,196)
    assert len(lines)==1 and sum(body.getmetrics())<=48,(key,lines)
for key in titles:
 for value in entries[key]:
    # setup_copy falls back to the body font for a lengthy 24pt title.
    try:
        lines=wrap(big,value,196);assert len(lines)==1 and sum(big.getmetrics())<=33
    except AssertionError:
        lines=wrap(body,value,196);assert len(lines)==1 and sum(body.getmetrics())<=33
with tempfile.TemporaryDirectory(prefix='cream-home-') as tmp:
 d=Path(tmp);(d/'check.c').write_text(code,encoding='utf8');exe=d/('check.exe' if os.name=='nt' else 'check')
 cmd=['cl','/nologo','/std:c11','/O2','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I'+str(root),'check.c','-lm','-o',str(exe)]
 subprocess.run(cmd,cwd=d,check=True)
 if len(sys.argv)==3 and sys.argv[1]=='--preview':
    assert Image is not None,'Optional preview requires Pillow'
    raw=d/'frames.rgb';meta=d/'frames.txt'
    subprocess.run([str(exe),str(raw),str(meta)],cwd=d,check=True)
    data=raw.read_bytes();block=854*480*3
    positions=iter(meta.read_text().splitlines())
    page=Image.new('RGB',(1660,1477),'#202724');draw=ImageDraw.Draw(page)
    title_font=ImageFont.truetype(str(font_root/'segoeuib.ttf'),28) if (font_root/'segoeuib.ttf').exists() else big
    draw.text((20,8),'CreamCloud · Inicio ampliado',font=title_font,fill='#eef1ea')
    draw.text((20,42),'Superficies, ilustraciones e icono de marca del renderer nativo; texto de muestra en fuente de host.',font=body,fill='#bfcac3')
    for i,title in enumerate(['Aero Café · Claro · Clásico','Sólido Azul · Claro · Retráctil','Aero Verde · Oscuro · Clásico','Retro Pastel · Oscuro · Retráctil','Serigrafía Café · Claro · Retráctil','Serigrafía Café · Oscuro · Retráctil']):
        theme,mat,dark,wide,text,accent,secondary=map(int,next(positions).split())
        rgb=lambda n:((n>>16)&255,(n>>8)&255,n&255)
        hero_box=tuple(map(int,next(positions).split()))
        frame=Image.frombytes('RGB',(854,480),data[i*block:(i+1)*block]);fd=ImageDraw.Draw(frame)
        def label(rect,key,style,ink):
            x,y,w,h=rect;v=entries[key][0];font=style
            try:
                rows=wrap(font,v,w);assert len(rows)*sum(font.getmetrics())+2*(len(rows)-1)<=h
            except AssertionError:
                font=body;rows=wrap(font,v,w)
            row_h=sum(font.getmetrics())+2;top=y+(h-(row_h*len(rows)-2))//2
            for j,line in enumerate(rows):fd.text((x,top+j*row_h),line,font=font,fill=rgb(ink))
        for j,key in enumerate(hero):
            rect=tuple(map(int,next(positions).split()))
            label(rect,key,big if j==1 else body,accent if j==0 else text if j==1 else secondary)
        for j in range(6):
            label(tuple(map(int,next(positions).split())),titles[j],big,text)
            label(tuple(map(int,next(positions).split())),details[j],body,secondary)
        x=(i%2)*820+20;y=(i//2)*462+74
        draw.text((x,y),title,fill='#e0e9de',font=body)
        # Crop only the actual content area; the navigation rail and notch are
        # outside this requested redesign, not mocked as false screenshots.
        hx=hero_box[0]
        page.paste(frame.crop((hx-8,72,850,479)),(x,y+24))
    page.save(Path(sys.argv[2]))
 else:subprocess.run([str(exe)],cwd=d,check=True)
print("All six Spanish/English descriptions fit on one line at the new native tile widths.")

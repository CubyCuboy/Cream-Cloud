"""Exercise the production scroll raster path against full paints (no model mocks)."""
from pathlib import Path
import os,shutil,subprocess,tempfile,sys
r=Path(__file__).resolve().parents[1];ui=(r/'ui.c').read_text('utf8')
def section(a,b):return ui[ui.index(a):ui.index(b,ui.index(a))]
code=r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stdlib.h>
#include "appearance_theme.h"
enum {WIDTH=330,HEIGHT=196,CAPTURE_STRIDE=WIDTH*3};
typedef struct{int x,y,w,h;}Rect;
static uint32_t canvas[WIDTH*HEIGHT],reference[WIDTH*HEIGHT],accent=0xb3642aff,background=0xf4e9daff,beige=0xecd7c3ff,border=0x344658ff;

static bool sc_frame_only,dark_mode,material_shadow_skip;static unsigned solid_style;static uint8_t *capture;
static unsigned writes;static Rect sc_clip;
static unsigned sc_paint=1;
static int rounded_opaque_inset(int radius,int edge);
static const unsigned SC_CARD_MAX=42000;
#define SC_CARD_SLOTS 14
static unsigned sc_card_epoch=1;
static struct {uint32_t *pixels;size_t capacity,idx;unsigned epoch;int kind,w,h;} sc_cards[SC_CARD_SLOTS];
static void horizontal(int x,int y,int w,uint32_t c){
    if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h||w<=0)return;
    int end=x+w;if(x<sc_clip.x)x=sc_clip.x;if(end>sc_clip.x+sc_clip.w)end=sc_clip.x+sc_clip.w;
    for(;x<end;x++){canvas[y*WIDTH+x]=c;++writes;}
}
"""+section("static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{","static uint32_t theme_fill(")+section("static unsigned pill_coverage(","static const uint8_t glyphs[")+section("static int material_radius(Rect r,unsigned material,bool control)\n{","static void focus_line(Rect rect)").replace("*q=shadow_over(*q,cast,alpha);","{*q=shadow_over(*q,cast,alpha);++writes;}")+section("static int sc_card_slot(","static bool dock_panel_valid;")+r"""
static void paint(uint32_t tone){for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=tone;}
static unsigned rgb_sum(uint32_t c){return (c>>24)+(c>>16&255)+(c>>8&255);}
static double luminance(uint32_t c){
    static const double weights[]={0.2126,0.7152,0.0722};double l=0;
    for(unsigned i=0;i<3;++i){double x=((c>>(24-8*i))&255u)/255.0;l+=(x<=0.04045?x/12.92:pow((x+0.055)/1.055,2.4))*weights[i];}
    return l;
}
static double contrast(uint32_t a,uint32_t b){double l=luminance(a),r=luminance(b);return l>r?(l+.05)/(r+.05):(r+.05)/(l+.05);}
static void material_tests(void){
 for(int mode=0;mode<2;mode++)for(int theme=0;theme<THEME_COUNT;theme++)for(unsigned style=0;style<MATERIAL_COUNT;style++){
    const Palette *p=appearance_material_palette(theme,mode!=0,style);
    solid_style=style;dark_mode=mode!=0;background=p->base;beige=p->panel;border=p->outline;accent=p->primary;
    const Rect small={40,25,130,40},large={40,20,210,110};
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};sc_frame_only=false;
    paint(background);material_control(small,border,p->surface,p->panel,style,dark_mode,false);
    unsigned soft[7];
    for(int i=0;i<7;++i)soft[i]=rgb_sum(canvas[(small.y+small.h+i)*WIDTH+small.x+small.w/2]);
    assert(soft[0]<rgb_sum(background)&&soft[6]<rgb_sum(background));
    assert(soft[0]<=soft[3]&&soft[3]<=soft[6]&&soft[0]<soft[6]);
    assert(canvas[(small.y+small.h+7)*WIDTH+small.x+small.w/2]==background);
    /* Feather a second, different underlay instead of stamping an opaque
       global-background strip. The same pixel keeps its actual base. */
    const uint32_t contact=canvas[(small.y+small.h)*WIDTH+small.x+small.w/2];
    paint(0xA8B0B8FF);material_control(small,border,p->surface,p->panel,style,dark_mode,false);
    assert(canvas[(small.y+small.h)*WIDTH+small.x+small.w/2]!=contact);
    paint(background);card(large,border,p->surface);
        /* Validate readable text on the actual painted face, not just tokens. */
    const uint32_t text[]={p->text,p->secondary,p->primary,p->success};
    for(int y=large.y+8;y<large.y+large.h-8;++y)
        for(unsigned i=0;i<4;++i)assert(contrast(canvas[y*WIDTH+large.x+large.w/2],text[i])>=4.5);
    unsigned hard=rgb_sum(canvas[(large.y+large.h)*WIDTH+large.x+large.w/2]);
    assert(hard<soft[0] && canvas[(large.y+large.h+7)*WIDTH+large.x+large.w/2]!=background);
    assert(canvas[(large.y+large.h+8)*WIDTH+large.x+large.w/2]==background);
    /* The shadow, shape and material skin survive scrolling twice exactly,
       including AA corner compositing over a different patterned backdrop. */
    sc_frame_only=true;sc_card_store(large,style);
    for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=(i*1537u+71u)*0x10203ffu|255u;
    Rect moved=large;moved.y+=10;
    assert(sc_card_copy(moved,style,border,p->surface));memcpy(reference,canvas,sizeof(canvas));
    for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=(i*1537u+71u)*0x10203ffu|255u;
    card(moved,border,p->surface);assert(!memcmp(reference,canvas,sizeof(canvas)));
    if(style==MATERIAL_AERO){
        paint(background);card(large,border,p->surface);
        assert(canvas[(large.y+10)*WIDTH+large.x+large.w/2]!=canvas[(large.y+large.h/2)*WIDTH+large.x+large.w/2]);
    }else if(style==MATERIAL_SOLID){
        paint(background);card(large,border,p->surface);
        assert(canvas[(large.y+10)*WIDTH+large.x+large.w/2]==p->surface);
        assert(canvas[(large.y+large.h/2)*WIDTH+large.x+large.w/2]==p->surface);
    }
 }
 for(unsigned i=0;i<SC_CARD_SLOTS;++i)free(sc_cards[i].pixels);
}
/* Optional trace visualization: real C raster output, not a second imitation
   of the surface renderer. Six frames, mode-major then material-major. */
static void preview(const char *path){
 FILE *f=fopen(path,"wb");assert(f);
 sc_clip=(Rect){0,0,WIDTH,HEIGHT};sc_frame_only=false;
 for(int mode=0;mode<2;++mode)for(unsigned style=0;style<MATERIAL_COUNT;++style){
    const Palette *p=appearance_material_palette(0,mode!=0,style);
    solid_style=style;dark_mode=mode!=0;background=p->base;beige=p->panel;border=p->outline;accent=p->primary;
    if(style==MATERIAL_AERO){
        for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,icon_mix(icon_mix(background,0xFFFFFFFF,dark_mode?10:112),icon_mix(background,accent,dark_mode?9:12),(unsigned)y*255/(HEIGHT-1)));
    }else paint(background);
    card((Rect){15,13,300,116},border,p->surface);
    horizontal(31,75,268,p->outline);
    pill((Rect){30,28,31,30},material_radius((Rect){30,28,31,30},style,true),p->panel);
    horizontal(72,32,139,p->primary);horizontal(72,44,97,p->secondary);
    material_control((Rect){26,88,128,29},border,p->surface,p->panel,style,dark_mode,false);
    material_control((Rect){174,88,128,29},accent,p->panel,p->surface,style,dark_mode,true);
    material_control((Rect){50,148,108,32},border,p->surface,p->panel,style,dark_mode,false);
    material_control((Rect){172,148,108,32},accent,p->panel,p->surface,style,dark_mode,true);
    for(int i=0;i<WIDTH*HEIGHT;++i){uint32_t c=canvas[i];fputc(c>>24,f);fputc(c>>16&255,f);fputc(c>>8&255,f);}
 }
 fclose(f);
}
int main(int argc,char **argv){
 if(argc>1){preview(argv[1]);return 0;}
 material_tests();
 Rect cards[]={{5,4,150,90},{-6,-10,90,61},{31,48,80,26},{-7,33,20,57},{20,-4,26,27}};
 Rect clips[]={{0,0,WIDTH,HEIGHT},{12,8,44,33},{31,27,18,68},{0,0,7,40},{0,0,0,0}};
 for(int s=0;s<MATERIAL_COUNT*2;s++)for(int c=0;c<5;c++)for(int k=0;k<5;k++){
    solid_style=s/2;dark_mode=(s&1)!=0;
    unsigned old=0;
    for(int fast=0;fast<2;fast++){
        for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=(i*1737u+17)*0x123ffu;
        sc_clip=clips[k];sc_frame_only=fast;writes=0;card(cards[c],0x344658ff,0xdbbe83ff);
        assert(!memcmp(&sc_clip,&clips[k],sizeof(Rect)));
        if(!fast){old=writes;memcpy(reference,canvas,sizeof(canvas));}
        else {assert(!memcmp(reference,canvas,sizeof(canvas)));assert(writes<=old);if(!c&&!k)assert(writes<old*70/100);}
    }
 }
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(code,encoding='utf8');exe='check.exe' if os.name=='nt' else 'check'
    cc=['cl','/nologo','/std:c11','/O2','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I',str(r),'check.c','-lm','-o',exe]
    subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
    if len(sys.argv)==3 and sys.argv[1]=='--preview':
        from PIL import Image, ImageDraw, ImageFont
        raw=p/'surfaces.rgb';subprocess.run([str(p/exe),str(raw)],cwd=p,check=True)
        data=raw.read_bytes();assert len(data)==330*196*3*6
        # Typography and labels only are added here; all styled surfaces are
        # emitted by the real renderer above, including opacity and bevels.
        factor=2;w,h=330*factor,196*factor;gap=20;margin=30;head=100;label=38
        page=Image.new('RGB',(3*w+2*gap+2*margin,head+2*(h+label)+gap+margin),'#202724')
        draw=ImageDraw.Draw(page)
        font_dir=Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'
        try: title=ImageFont.truetype(str(font_dir/'segoeuib.ttf'),34);small=ImageFont.truetype(str(font_dir/'segoeui.ttf'),20)
        except OSError:title=small=ImageFont.load_default()
        draw.text((margin,22),'CreamCloud  ·  Materiales del render nativo',font=title,fill='#f4f5ef')
        draw.text((margin,65),'Comparación de panel firme y botones con sombra suave · raster real de host',font=small,fill='#bfcbc4')
        names=['Aero: cristal','Sólido: plano','Retro: carcasa']
        for row in range(2):
            for col in range(3):
                i=row*3+col;start=i*330*196*3;frame=Image.frombytes('RGB',(330,196),data[start:start+330*196*3])
                x=margin+col*(w+gap);y=head+row*(h+label+gap)
                draw.text((x,y),f'{names[col]}   /   '+('Oscuro' if row else 'Claro'),font=small,fill='#e0e9de')
                page.paste(frame.resize((w,h),Image.Resampling.NEAREST),(x,y+label))
        page.save(Path(sys.argv[2]))
print('150 normal/scroll raster pairs identical; 42 material/palette/mode pairs with feathered buttons, deeper panels, actual underlay compositing and exact cache; large-card writes reduced by at least 30%.')

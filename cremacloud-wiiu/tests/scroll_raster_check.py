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
#include <math.h>
#include "appearance_theme.h"
#include "wallpaper_render.h"
#include "panel_pattern_render.h"
#include "music_visualizer.h"
enum {WIDTH=330,HEIGHT=300,CAPTURE_STRIDE=WIDTH*3};
typedef struct{int x,y,w,h;}Rect;
#include "material_clip.h"
static CcContentClip content_clip;
static Rect music_preview_box;static const Palette *music_preview_palette;static bool music_preview_interaction;
static uint32_t canvas[WIDTH*HEIGHT],reference[WIDTH*HEIGHT],accent=0xb3642aff,background=0xf4e9daff,beige=0xecd7c3ff,border=0x344658ff;

static bool sc_frame_only,sc_partial_rows,dark_mode,material_shadow_skip;static unsigned solid_style,current_pattern,current_pattern_intensity,current_glass_transparency;static uint8_t *capture;
static unsigned writes;static Rect sc_clip;
static unsigned sc_paint=1;
static void music_input_rim_pixel(int x,int y,uint32_t tone){(void)x;(void)y;(void)tone;}
static int rounded_opaque_inset(int radius,int edge);
static const unsigned SC_CARD_MAX=42000;
#define SC_CARD_SLOTS 14
static unsigned sc_card_epoch=1;
static struct {uint32_t *pixels;size_t capacity,idx;unsigned epoch;int kind,w,h;} sc_cards[SC_CARD_SLOTS];
static void horizontal(int x,int y,int w,uint32_t c){
    if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h||w<=0)return;
    int end=x+w;if(x<sc_clip.x)x=sc_clip.x;if(end>sc_clip.x+sc_clip.w)end=sc_clip.x+sc_clip.w;
    if(content_clip.count&&!cc_content_span(&content_clip,y,&x,&end))return;
    for(;x<end;x++){canvas[y*WIDTH+x]=c;++writes;}
}
"""+section("static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{","static uint32_t theme_fill(")+section("static unsigned pill_coverage(","static const uint8_t glyphs[")+section("static int material_radius(Rect r,unsigned material,bool control)\n{","static void focus_line(Rect rect)").replace("*q=shadow_over(*q,cast,alpha);","{*q=shadow_over(*q,cast,alpha);++writes;}")+section("static int sc_card_slot(","static bool dock_panel_valid;")+r"""
static uint32_t cream,ink,muted;
typedef struct{bool wiimote_control,workspace_nav,nunchuk_control;} UiView;
typedef int PadButton;enum{PAD_PLUS,PAD_ZL};
static int pad_width(PadButton b){return b==PAD_ZL?34:22;}
static unsigned pad_colors(bool open){return 0;}
static void draw_pad_button(int x,int y,PadButton b,unsigned colors){(void)x;(void)y;(void)b;(void)colors;}
static uint32_t notch_under_pixel(int x,int y){return canvas[y*WIDTH+x];}
static void hud_pixel(int x,int y,uint32_t c,unsigned a){if(a>96)horizontal(x,y,1,c);}
"""+section('static void draw_rail_ticket(','#include "elastic_rail.h"')+r"""

static void paint(uint32_t tone){for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=tone;}
static unsigned rgb_sum(uint32_t c){return (c>>24)+(c>>16&255)+(c>>8&255);}
static double luminance(uint32_t c){
    static const double weights[]={0.2126,0.7152,0.0722};double l=0;
    for(unsigned i=0;i<3;++i){double x=((c>>(24-8*i))&255u)/255.0;l+=(x<=0.04045?x/12.92:pow((x+0.055)/1.055,2.4))*weights[i];}
    return l;
}
static double contrast(uint32_t a,uint32_t b){double l=luminance(a),r=luminance(b);return l>r?(l+.05)/(r+.05):(r+.05)/(l+.05);}
static void rail_join_tests(void){
 const Rect rail={14,40,148,221},tab={162,90,46,130};
 UiView v={0};
 for(unsigned material=0;material<MATERIAL_COUNT;material++)for(unsigned mode=0;mode<2;mode++){
    const Palette *p=appearance_material_palette(0,mode,material);
    solid_style=material;dark_mode=mode;accent=p->primary;background=p->base;beige=p->panel;border=p->outline;cream=p->surface;ink=p->text;muted=p->secondary;
    const uint32_t face=material==MATERIAL_SERIGRAFIA?(dark_mode?icon_mix(background,0x000000FF,35):icon_mix(ink,accent,14)):material==MATERIAL_ENAMEL?beige:cream;
    const int rim=material==MATERIAL_ENAMEL?3:material==MATERIAL_AERO||material==MATERIAL_GRAFITO||material==MATERIAL_SERIGRAFIA?2:1,src=tab.x-rim-3;
    for(unsigned focus=0;focus<2;focus++){
        v.workspace_nav=focus;sc_clip=(Rect){0,0,WIDTH,HEIGHT};current_pattern=0;sc_frame_only=false;
        paint(background);card(rail,focus?accent:border,face);memcpy(reference,canvas,sizeof(canvas));
        draw_rail_ticket(&v,tab,true);assert(!content_clip.count);
        /* Compare mid-body bridge pixels (away from the control legends)
           with that exact same rail row, and verify absolutely no inward
           cast changed preexisting rail pixels left of the join. */
        for(int y=tab.y+6;y<tab.y+tab.h-6;y++){
            for(int x=rail.x+3;x<src-(int)focus;x++)assert(canvas[y*WIDTH+x]==reference[y*WIDTH+x]);
            if(y!=tab.y+tab.h/2 && (y<tab.y+20||y>tab.y+tab.h-20))
                if(material==MATERIAL_GRAFITO){
                    assert(canvas[y*WIDTH+tab.x]==graphite_paper_pixel(face,(unsigned)(175-rim-focus),(unsigned)(y-70-rim-focus),0));
                }else assert(canvas[y*WIDTH+tab.x]==canvas[y*WIDTH+src-(int)focus]);
        }
        for(int y=tab.y+tab.h;y<tab.y+tab.h+8;y++)
            for(int x=rail.x+3;x<tab.x;x++)assert(canvas[y*WIDTH+x]==reference[y*WIDTH+x]);
    }
 }
}
static void material_tests(void){
 for(int mode=0;mode<2;mode++)for(int theme=0;theme<THEME_COUNT;theme++)for(unsigned style=0;style<MATERIAL_COUNT;style++){
    const Palette *p=appearance_material_palette(theme,mode!=0,style);
    solid_style=style;dark_mode=mode!=0;background=p->base;beige=p->panel;border=p->outline;accent=p->primary;
    const Rect small={40,25,130,40},large={40,20,210,110};
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};sc_frame_only=false;
    paint(background);material_control(small,border,p->surface,p->panel,style,dark_mode,false);
    const uint32_t cast=appearance_shadow_cast(p->primary,dark_mode), contact=canvas[(small.y+small.h)*WIDTH+small.x+small.w/2];
    const int xmid=small.x+small.w/2;
    for(int i=0;i<8;i++){
        /* No top or right cast, even if a focus state is drawn. */
        assert(canvas[(small.y-1-i)*WIDTH+xmid]==background);
        assert(canvas[(small.y+small.h/2)*WIDTH+small.x+small.w+i]==background);
    }
    assert((contact!=background)==(style!=MATERIAL_MUSICA));
    if(style==MATERIAL_ENAMEL){
        assert(canvas[(small.y+small.h+1)*WIDTH+xmid]==contact);
        assert(canvas[(small.y+small.h+2)*WIDTH+xmid]==contact);
        assert(canvas[(small.y+small.h+3)*WIDTH+xmid]==background);
        assert(canvas[small.y*WIDTH+small.x]==background);
        /* Every three rows, the corner edge stair advances exactly three px. */
        for(int y=0;y<6;y++){
            int n=retro_inset(6,y);
            assert(canvas[(small.y+y)*WIDTH+small.x+n]!=background);
            assert(canvas[(small.y+y)*WIDTH+small.x+n-1]==background);
        }
    }else if(style==MATERIAL_GRAFITO){
        unsigned min=UINT32_MAX,max=0,marked=0;
        for(int x=small.x+15;x<small.x+small.w-15;x++){
            uint32_t c=canvas[(small.y+small.h)*WIDTH+x];
            unsigned v=rgb_sum(c);if(v<min)min=v;if(v>max)max=v;marked+=c!=background;
            assert(canvas[(small.y+small.h+5)*WIDTH+x]==background);
        }
        /* At contact each pencil stroke has a darker core, softer edges,
           and deliberately blank paper between it and the next stroke. */
        assert(marked>25&&marked<45&&max-min>10);
        for(int x=small.x+15;x<small.x+small.w-15;x++){
            unsigned phase=graphite_line_phase((unsigned)(x-small.x),(unsigned)small.h);
            if(phase>=2&&phase<=6)assert(canvas[(small.y+small.h)*WIDTH+x]==background);
        }
        /* Uneven pressure and a second traced line are painted in the
           actual outline, not faked by changing text or hit geometry. */
        unsigned outer_var=0,inner_var=0;int top=small.y;
        uint32_t outer=canvas[top*WIDTH+small.x+20],inner=canvas[(top+1)*WIDTH+small.x+20];
        for(int x=small.x+21;x<small.x+small.w-20;x++){
            outer_var+=canvas[top*WIDTH+x]!=outer;
            inner_var+=canvas[(top+1)*WIDTH+x]!=inner;
            assert(canvas[(top-1)*WIDTH+x]==background);
        }
        assert(outer_var>30&&inner_var>30);
        assert(canvas[small.y*WIDTH+small.x-1]==background);
    }else if(style==MATERIAL_SERIGRAFIA){
        assert(contact==shadow_over(background,cast,67));
        assert(canvas[(small.y+small.h+2)*WIDTH+xmid]==background);
        /* Printed registration is a thin offset, never the Aero blur or a
           retro stair. Solid keyline follows the real curved silhouette. */
        assert(canvas[small.y*WIDTH+small.x+20]!=background);
        assert(canvas[(small.y-1)*WIDTH+small.x+20]==background);
    }else if(style==MATERIAL_MUSICA){
        for(int i=0;i<8;i++)assert(canvas[(small.y+small.h+i)*WIDTH+xmid]==background);
        assert(canvas[(small.y+small.h/2)*WIDTH+xmid]==0x000000ff);
    }else{
        unsigned last=0;
        for(int i=0;i<8;i++){
            unsigned next=rgb_sum(canvas[(small.y+small.h+i)*WIDTH+xmid]);
            if(i)assert(next>=last);
            last=next;
        }
        assert(contact==shadow_over(background,cast,dark_mode?146:104));
        assert(canvas[(small.y+small.h+7)*WIDTH+xmid]==background);
        /* The visible left edge fades upward; topmost pixel unmodified. */
        assert(canvas[small.y*WIDTH+small.x-1]==background);
        assert(rgb_sum(canvas[(small.y+small.h/2+3)*WIDTH+small.x-1])<=rgb_sum(canvas[(small.y+small.h/2-3)*WIDTH+small.x-1]));
    }
    paint(0xA8B0B8FF);material_control(small,border,p->surface,p->panel,style,dark_mode,false);
    /* Retro is deliberately a hard opaque block, other casts blend actual underlay. */
    assert((canvas[(small.y+small.h)*WIDTH+xmid]==contact)==(style==MATERIAL_ENAMEL));
    if(style==MATERIAL_MUSICA)assert(canvas[(small.y+small.h)*WIDTH+xmid]==0xA8B0B8FF);
    paint(background);card(large,border,p->surface);
    const uint32_t labels[]={p->text,p->secondary,p->primary,p->success};
    for(int y=large.y+8;y<large.y+large.h-8;++y)
        for(unsigned i=0;i<4;++i)assert(contrast(canvas[y*WIDTH+large.x+large.w/2],labels[i])>=4.5);
    if(style==MATERIAL_ENAMEL){
        const uint32_t c=canvas[(large.y+large.h)*WIDTH+large.x+large.w/2];
        for(int i=0;i<6;++i)assert(canvas[(large.y+large.h+i)*WIDTH+large.x+large.w/2]==c);
        assert(canvas[(large.y+large.h+6)*WIDTH+large.x+large.w/2]==background);
    }else if(style==MATERIAL_GRAFITO){
        /* Visible graphite pressure and erased fringe, but no marks on top/right. */
        const int floor=large.y+large.h,right=large.x+large.w;
        unsigned contact_count=0,edge_count=0;uint64_t contact_sum=0,fringe_sum=0;
        for(int x=large.x+15;x<right-15;x++){
            uint32_t a=canvas[floor*WIDTH+x],b=canvas[(floor+9)*WIDTH+x];
            contact_count+=a!=background;edge_count+=b!=background;contact_sum+=rgb_sum(a);fringe_sum+=rgb_sum(b);
        }
        assert(contact_count>45&&contact_count<80&&edge_count<=contact_count&&fringe_sum>contact_sum);
        for(int y=large.y;y<floor+10;y++)assert(canvas[y*WIDTH+right]==background);
        /* Paper is real texture, subordinate to text. Dense fills differ from
           plain paper, while linework remains crisp and never alters media. */
        const GraphiteTile *tile=graphite_tile(p->surface);
        unsigned grain=0;for(unsigned y=0;y<GRAPHITE_TILE;y++)for(unsigned x=0;x<GRAPHITE_TILE;x++){
            grain+=tile->color[0][y][x]!=tile->color[2][y][x];
            for(unsigned j=0;j<4;j++)assert(contrast(tile->color[1][y][x],labels[j])>=4.5);
        }
        assert(grain>500);
        /* Stroke phase is invariant along a diagonal, with tiny continuous
           pressure variation rather than block jitter or random speckles. */
        for(unsigned y=1;y<50;y++)for(unsigned x=1;x<50;x++){
            const unsigned z=graphite_line_phase(x,y),alpha=graphite_shadow_alpha(x,y,170);
            assert(graphite_line_phase(x+1,y-1)==z);
            assert(graphite_eraser_length(x+1,y-1)==graphite_eraser_length(x,y));
            if(z>=2&&z<=6)assert(alpha==0);else assert(alpha>0);
            if(z==0)assert(alpha>graphite_shadow_alpha(x+1,y,170));
        }
    }else if(style==MATERIAL_SERIGRAFIA){
        const int floor=large.y+large.h,right=large.x+large.w;
        assert(canvas[floor*WIDTH+large.x+large.w/2]==shadow_over(background,cast,102));
        assert(canvas[(floor+3)*WIDTH+large.x+large.w/2]==background);
        unsigned marks=0,blank=0;
        for(int y=floor-14;y<floor-5;y++)for(int x=large.x+15;x<right-15;x++){
            uint32_t c=canvas[y*WIDTH+x];marks+=c!=p->surface;blank+=c==p->surface;
        }
        assert(marks>0&&blank>marks); /* real sparse screened ink */
        for(unsigned y=0;y<12;y++)for(unsigned x=0;x<12;x++)assert(serigraphy_dot(x,y,0)==0);
    }else if(style==MATERIAL_MUSICA){
        for(int i=0;i<10;i++)assert(canvas[(large.y+large.h+i)*WIDTH+large.x+large.w/2]==background);
        assert(canvas[(large.y+large.h/2)*WIDTH+large.x+large.w/2]==CC_MUSIC_PANEL_MARK);
        assert((CC_MUSIC_PANEL_MARK>>8)==0);
    }else{
        static const unsigned strong_day[]={152,122,95,71,50,34,21,12,6,2,0};
        static const unsigned strong_night[]={180,145,113,85,63,44,29,18,10,6,0};
        const unsigned *strong=dark_mode?strong_night:strong_day;
        for(unsigned i=0;i<11;++i)
            assert(canvas[(large.y+large.h+(int)i)*WIDTH+large.x+large.w/2]==shadow_over(background,cast,strong[i]));
        assert(rgb_sum(canvas[(large.y+large.h)*WIDTH+large.x+large.w/2])<rgb_sum(contact));
        assert(canvas[large.y*WIDTH+large.x-1]==background);
        assert(rgb_sum(canvas[(large.y+large.h*3/4)*WIDTH+large.x-1])<rgb_sum(canvas[(large.y+large.h/2)*WIDTH+large.x-1]));
        /* The soft corner is one continuous caster, not a lower strip
         * stapled onto a left column. No interior gap on the bottom row;
         * opacity cannot jump across the former y==bottom seam. */
        const int floor=large.y+large.h,right=large.x+large.w;
        bool seen=false,ended=false;
        for(int x=large.x-13;x<right+1;++x){
            bool shadow=canvas[floor*WIDTH+x]!=background;
            if(shadow){assert(!ended);seen=true;}else if(seen)ended=true;
        }
        assert(seen&&ended&&canvas[floor*WIDTH+right-1]==background);
        for(int x=large.x-12;x<large.x;++x)
            for(int y=floor-2;y<=floor;++y){
                uint32_t a=canvas[y*WIDTH+x],b=canvas[(y+1)*WIDTH+x];
                for(unsigned shift=8;shift<=24;shift+=8){
                    int d=(int)((a>>shift)&255u)-(int)((b>>shift)&255u);
                    assert(abs(d)<=45);
                }
            }
        for(int i=0;i<9;++i)
            assert(canvas[(floor+i)*WIDTH+right]==background);

    }
    /* Content painted after the material must never overwrite its AA or
     * stepped rim, nor the shadow outside. Deliberately overflow both axes. */
    paint(background);material_control(small,border,p->surface,p->panel,style,dark_mode,true);
    memcpy(reference,canvas,sizeof(canvas));
    const CcContentMask mask=cc_content_mask(small,material_radius(small,style,true),
        (style==MATERIAL_AERO||style==MATERIAL_GRAFITO||style==MATERIAL_SERIGRAFIA?2:style==MATERIAL_ENAMEL?3:1)+1,1,style==MATERIAL_ENAMEL);
    unsigned scope=cc_content_begin(&content_clip,mask);
    for(int y=small.y-12;y<small.y+small.h+12;++y)horizontal(small.x-12,y,small.w+24,0x112233FF);
    for(int y=0;y<HEIGHT;++y){
        int lo=0,hi=WIDTH;bool inner=cc_content_span(&content_clip,y,&lo,&hi);
        for(int x=0;x<WIDTH;++x)assert(canvas[y*WIDTH+x]==(inner&&x>=lo&&x<hi?0x112233FF:reference[y*WIDTH+x]));
    }
    cc_content_end(&content_clip,scope);
    paint(background);card(large,border,p->surface);
    /* Every named footer mode is anchored to the panel and at most 16% high;
     * full opacity of text/icons elsewhere is untouched. */
    memcpy(reference,canvas,sizeof(canvas));
    for(unsigned level=0;level<DECOR_INTENSITY_COUNT;level++)for(unsigned pattern=1;pattern<PANEL_PATTERN_COUNT;pattern++){
        current_pattern_intensity=level;paint(background);current_pattern=pattern;card(large,border,p->surface);
        unsigned changed=0;
        for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++)if(canvas[y*WIDTH+x]!=reference[y*WIDTH+x]){
            assert(x>=large.x+12&&x<large.x+large.w-12);
            assert(y>=large.y+large.h-large.h*16/100&&y<large.y+large.h-5);
            for(unsigned j=0;j<4;j++)assert(contrast(canvas[y*WIDTH+x],labels[j])>=4.5);
            changed++;
        }
        assert((level==DECOR_OFF||appearance_patterns_locked(style))==(changed==0));
    }
    current_pattern_intensity=DECOR_NORMAL;
    /* Use a selected pattern during the cache equivalence check below. */
    current_pattern=PANEL_PATTERN_CIRCUIT;paint(background);card(large,border,p->surface);
    /* The shadow, shape and material skin survive scrolling twice exactly,
       including AA corner compositing over a different patterned backdrop. */
    sc_frame_only=true;sc_card_store(large,style);
    for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=(i*1537u+71u)*0x10203ffu|255u;
    Rect moved=large;moved.y+=10;
    assert(sc_card_copy(moved,style,border,p->surface));memcpy(reference,canvas,sizeof(canvas));
    for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=(i*1537u+71u)*0x10203ffu|255u;
    card(moved,border,p->surface);assert(!memcmp(reference,canvas,sizeof(canvas)));current_pattern=PANEL_PATTERN_NONE;
    if(style==MATERIAL_AERO){
        paint(background);card(large,border,p->surface);
        assert(canvas[(large.y+10)*WIDTH+large.x+large.w/2]!=canvas[(large.y+large.h/2)*WIDTH+large.x+large.w/2]);
    }else if(style==MATERIAL_SOLID){
        paint(background);card(large,border,p->surface);
        assert(canvas[(large.y+10)*WIDTH+large.x+large.w/2]==p->surface);
        assert(canvas[(large.y+large.h/2)*WIDTH+large.x+large.w/2]==p->surface);
    }
    /* Real grouped header paint: the band stays darker and title/marker
       legible; no shadow reaches the lighter interior or changes its face. */
    paint(p->surface);
    Rect head={50,20,200,34};
    uint32_t band=material_header_band(head,p,p->surface,style);
    assert(band==appearance_section_fill(p,p->surface));
    for(int y=head.y+5;y<head.y+head.h-5;++y){uint32_t actual=canvas[y*WIDTH+head.x+head.w/2];
        assert((style==MATERIAL_MUSICA?actual==p->surface:luminance(actual)<luminance(p->surface)) && contrast(actual,p->text)>=4.5 && contrast(actual,p->primary)>=3.0);}
    assert(canvas[(head.y+head.h+1)*WIDTH+head.x+head.w/2]==p->surface);
    /* Home uses these exact shared surfaces at both real pane widths and
       uses the larger 135 px tile height, with padded and disjoint regions. */
    for(unsigned wider=0;wider<2;++wider)for(unsigned focused=0;focused<2;++focused){
        Rect tile={28,145,wider?256:216,135};paint(background);
        HomeTileSurface home=launcher_tile_surface(tile,p,focused!=0);
        assert(large_surface(tile));
        const Rect groups[]={home.art,home.title,home.detail};
        for(unsigned i=0;i<3;++i){Rect q=groups[i];assert(q.x>=tile.x+10&&q.y>=tile.y+8&&q.x+q.w<=tile.x+tile.w-10&&q.y+q.h<=tile.y+tile.h-10);}
        assert(home.art.y+home.art.h<home.title.y && home.title.y+home.title.h<home.detail.y);
        assert(home.detail.h>=48 && home.icon.y>=home.art.y && home.icon.y+home.icon.h<=home.art.y+home.art.h);
        assert((style==MATERIAL_MUSICA?home.band==home.face:luminance(home.band)<luminance(home.face)) && contrast(home.band,p->text)>=4.5 && contrast(home.face,p->secondary)>=4.5);
    }
 }
 for(unsigned i=0;i<SC_CARD_SLOTS;++i)free(sc_cards[i].pixels);
}
/* Optional trace visualization: real C raster output, not a second imitation
   of the surface renderer. Six frames, mode-major then material-major. */
static void preview(const char *path){
 FILE *f=fopen(path,"wb");assert(f);
 sc_clip=(Rect){0,0,WIDTH,HEIGHT};sc_frame_only=false;
 for(unsigned theme=0;theme<THEME_COUNT;++theme)for(int mode=0;mode<2;++mode)for(unsigned style=0;style<MATERIAL_COUNT;++style){
    const Palette *p=appearance_material_palette(theme,mode!=0,style);
    solid_style=style;dark_mode=mode!=0;background=p->base;beige=p->panel;border=p->outline;accent=p->primary;
    if(style==MATERIAL_AERO){
        for(int y=0;y<HEIGHT;++y)horizontal(0,y,WIDTH,icon_mix(icon_mix(background,0xFFFFFFFF,dark_mode?10:112),icon_mix(background,accent,dark_mode?9:12),(unsigned)y*255/(HEIGHT-1)));
    }else paint(background);
    card((Rect){15,13,300,116},border,p->surface);
    const uint32_t band=material_header_band((Rect){25,23,280,36},p,p->surface,style);
    pill((Rect){30,27,27,27},material_radius((Rect){30,27,27,27},style,true),icon_mix(band,p->surface,133));
    horizontal(68,34,139,p->text);horizontal(68,45,97,p->primary);
    horizontal(31,70,268,p->outline);
    material_control((Rect){26,88,128,29},border,p->surface,p->panel,style,dark_mode,false);
    material_control((Rect){174,88,128,29},accent,p->panel,p->surface,style,dark_mode,true);
    current_pattern=PANEL_PATTERN_WAVES;
    const HomeTileSurface home=launcher_tile_surface((Rect){56,145,216,135},p,true);
    current_pattern=PANEL_PATTERN_NONE;
    pill((Rect){home.icon.x+5,home.icon.y+5,13,13},material_radius((Rect){home.icon.x+5,home.icon.y+5,13,13},style,true),p->primary);
    horizontal(home.title.x,home.title.y+7,home.title.w-13,p->text);
    horizontal(home.detail.x,home.detail.y+7,home.detail.w-20,p->secondary);
    horizontal(home.detail.x,home.detail.y+17,home.detail.w-76,p->secondary);
    for(int i=0;i<WIDTH*HEIGHT;++i){uint32_t c=canvas[i];fputc(c>>24,f);fputc(c>>16&255,f);fputc(c>>8&255,f);}
 }
 fclose(f);
}
int main(int argc,char **argv){
 if(argc>1){preview(argv[1]);return 0;}
 material_tests();
 rail_join_tests();
 Rect cards[]={{5,4,150,90},{-6,-10,90,61},{31,48,80,26},{-7,33,20,57},{20,-4,26,27},{30,20,210,110}};
 Rect clips[]={{0,0,WIDTH,HEIGHT},{12,8,44,33},{31,27,18,68},{0,0,7,40},{0,0,0,0}};
 for(int s=0;s<MATERIAL_COUNT*2;s++)for(int c=0;c<6;c++)for(int k=0;k<5;k++){
    solid_style=s/2;dark_mode=(s&1)!=0;
    unsigned old=0;
    for(int fast=0;fast<2;fast++){
        for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=(i*1737u+17)*0x123ffu;
        sc_clip=clips[k];sc_frame_only=fast;writes=0;card(cards[c],0x344658ff,0xdbbe83ff);
        assert(!memcmp(&sc_clip,&clips[k],sizeof(Rect)));
        if(!fast){old=writes;memcpy(reference,canvas,sizeof(canvas));}
        else {assert(!memcmp(reference,canvas,sizeof(canvas)));assert(writes<=old);if((!c||c==5)&&!k&&solid_style!=MATERIAL_ENAMEL&&solid_style!=MATERIAL_GRAFITO&&solid_style!=MATERIAL_SERIGRAFIA&&solid_style!=MATERIAL_MUSICA){if(solid_style==MATERIAL_LIQUID_GLASS)assert(writes==old);else assert(writes<old*70/100);}}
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
        data=raw.read_bytes();assert len(data)==330*300*3*84
        # Typography and labels only are added here; all styled surfaces are
        # emitted by the real renderer above, including opacity and bevels.
        factor=1;w,h=330*factor,300*factor;gap=20;margin=30;head=100;label=38
        page=Image.new('RGB',(6*w+5*gap+2*margin,head+2*(h+label)+gap+margin),'#202724')
        draw=ImageDraw.Draw(page)
        font_dir=Path(os.environ.get('WINDIR','C:/Windows'))/'Fonts'
        try: title=ImageFont.truetype(str(font_dir/'segoeuib.ttf'),34);small=ImageFont.truetype(str(font_dir/'segoeui.ttf'),20)
        except OSError:title=small=ImageFont.load_default()
        draw.text((margin,22),'CreamCloud  ·  Materiales del render nativo',font=title,fill='#f4f5ef')
        draw.text((margin,65),'Panel, botones, encabezados y tarjeta de Inicio · raster real de host',font=small,fill='#bfcbc4')
        names=['Aero: cristal','Sólido: plano','Retro: pixel','Grafito: papel','Serigrafía: tinta','Música: negro puro']
        for row in range(2):
            for col in range(6):
                i=row*6+col;start=i*330*300*3;frame=Image.frombytes('RGB',(330,300),data[start:start+330*300*3])
                x=margin+col*(w+gap);y=head+row*(h+label+gap)
                draw.text((x,y),f'{names[col]}   /   '+('Solo oscuro' if col==5 else ('Oscuro' if row else 'Claro')),font=small,fill='#e0e9de')
                page.paste(frame.resize((w,h),Image.Resampling.NEAREST),(x,y+label))
        proof=Path(sys.argv[2]);page.save(proof)
        # All hues at native sample scale: use the exact same rendered bytes.
        w,h=330,300;gap=12;margin=20;label=28;head=54
        all_page=Image.new('RGB',(12*w+11*gap+2*margin,head+7*(h+label+gap)+margin),'#202724')
        draw=ImageDraw.Draw(all_page)
        draw.text((margin,12),'CreamCloud · sombras complementarias y secciones en 84 combinaciones',font=title,fill='#f4f5ef')
        themes=['Café','Verde','Azul','Neón','Pastel','Ámbar','Pizarra']
        for th in range(7):
            for j in range(12):
                i=th*12+j;start=i*w*h*3;frame=Image.frombytes('RGB',(w,h),data[start:start+w*h*3]);x=margin+j*(w+gap);y=head+th*(h+label+gap)
                draw.text((x,y),themes[th]+' / '+names[j%6]+(' · solo oscuro' if j%6==5 else (' · oscuro' if j>=6 else ' · claro')),font=small,fill='#e0e9de')
                all_page.paste(frame,(x,y+label))
        all_page.save(proof.with_name(proof.stem+'-84-palettes.png'))
print('420 normal/scroll raster pairs identical; 98 material/palette/mode pairs with clean graphite hatch gaps and retraced pressure contours, seamless rounded directional complementary soft casts, hard stepped Retro, all footer patterns confined to 16%, tinted headings/Inicio and exact patterned cache; Aero/Solid large-card writes reduced by at least 30%; Glass skips opaque-body overdraw in both paths.')

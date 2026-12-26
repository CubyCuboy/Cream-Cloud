"""Original physical controller coverage and production materials/transport geometry."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1];u=(r/"ui.c").read_text("utf8");setup=(r/"setup_ui.inc").read_text("utf8")
def cut(a,b):i=u.index(a);return u[i:u.index(b,i)]
assert "cc_controller_depiction(view->rest_controller_kinds[ch]" in u
assert "cc_controller_depiction(kind,(ControllerStyle)ui_controller_style(),view->nunchuk_control)" in u
assert "cc_controller_depiction(CC_PAD_PRO,(ControllerStyle)option,false)" in setup
assert "if(icon==ICON_GAMEPAD){draw_controller_art" in u
assert "draw_keycap_state(x+(w-cap)/2,y,cap,physical==PAD_ZR" in u and "physical==PAD_ZR,colors,CONTROL_WIIU,pressure" in u
assert "action_icon(x-8,y-8,2,forward?ICON_SEEK_FWD:ICON_SEEK_BACK,color);" in u
assert "action_icon(x-8,y-8,2,forward?ICON_SKIP_NEXT:ICON_SKIP_PREV,color);" in u
assert "MUSIC_ORDER_SHUFFLE?ICON_SHUFFLE:order==MUSIC_ORDER_SEQUENTIAL?ICON_IN_ORDER:ICON_MANUAL" in u
assert "draw_media_timeline(rest_seek_track,pos,duration,border,accent);" in u
assert "draw_value_layers(out,&progress.value,alpha);" in u
assert "music_time_key(at,duration)!=music_time_painted" in u and "rest_repaint=true; /* one existing scene repaint" in u
source=r"""
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "controller_art.h"
#include "control_key_art.h"
#include "appearance_theme.h"
#include "graphite_material.h"
typedef struct{int x,y,w,h;}Rect;
typedef struct{uint32_t surface,outline,legend;}PadColors;
enum{WIDTH=90,HEIGHT=80,CAPTURE_STRIDE=WIDTH*3};
static uint32_t canvas[WIDTH*HEIGHT];
static uint8_t capture_buffer[CAPTURE_STRIDE*HEIGHT],*capture;
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static bool dark_mode,render_pad_preview;static unsigned solid_style;
static uint32_t accent=0x73d9c0ff;
static void music_input_rim_pixel(int x,int y,uint32_t expected){(void)x;(void)y;(void)expected;}
static bool sc_point(int x,int y){return x>=sc_clip.x&&x<sc_clip.x+sc_clip.w&&y>=sc_clip.y&&y<sc_clip.y+sc_clip.h;}
static uint32_t icon_mix(uint32_t from,uint32_t to,unsigned amount){
    uint32_t result=255;
    for(unsigned s=8;s<=24;s+=8)result|=((((from>>s)&255)*(255-amount)+((to>>s)&255)*amount+127)/255)<<s;
    return result;
}
static void horizontal(int x,int y,int w,uint32_t c){
    for(int px=x;px<x+w;px++)if(px>=0&&px<WIDTH&&y>=0&&y<HEIGHT&&sc_point(px,y)){
        if(capture){uint8_t *p=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+px*3;p[0]=c>>8;p[1]=c>>16;p[2]=c>>24;}
        else canvas[y*WIDTH+px]=c;
    }
}
"""+cut("static void paint_glyph_pixel(","static void draw_solid_icon(")+cut("typedef struct{int x,y;} KeyCenter;","static void key_centered_legend(")+r"""
#include "value_material.h"
typedef void SDL_Renderer;
static unsigned timeline_calls;static CcValuePlan captured;
static CcValuePlan live_value_plan(Rect t,int at,bool focus,bool compact,bool knob,uint32_t ref,uint32_t tone){
    captured=cc_value_plan(solid_style,0xf4e9daff,ref,tone,0x332211ff,t,at,focus,compact,knob);return captured;
}
static unsigned draw_value_layers(SDL_Renderer *out,const CcScrollPlan *p,unsigned alpha){assert(!out&&alpha==255&&p->count);timeline_calls++;return p->count;}
"""+cut("static uint64_t music_time_painted=","static void draw_sound_settings(")+r"""
enum{ICON_PAUSE,ICON_SKIP_PREV,ICON_SKIP_NEXT,ICON_SEEK_BACK,ICON_SEEK_FWD,ICON_SHUFFLE,ICON_IN_ORDER,ICON_MANUAL};
"""+cut("static bool icon_circle(","static bool action_glyph(")+r"""
static bool media(int icon,float x,float y){
    switch(icon){
"""+cut("    case ICON_PAUSE:","    case ICON_FOLDER:")+r"""
    default:return false;}
}
static void clear(void){for(unsigned i=0;i<WIDTH*HEIGHT;i++)canvas[i]=0x203040ff;memset(capture_buffer,0x33,sizeof(capture_buffer));}
static unsigned bounds(Rect r){
    unsigned count=0;
    for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++){
        const bool changed=canvas[y*WIDTH+x]!=0x203040ff;
        if(x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h&&sc_point(x,y))count+=changed;
        else assert(!changed);
    }
    return count;
}
static uint64_t signature(void){uint64_t n=1469598103934665603ull;for(size_t i=0;i<WIDTH*HEIGHT;i++)n=(n^canvas[i])*1099511628211ull;return n;}
static unsigned right_wire(const uint8_t *a,unsigned w,unsigned h){
    unsigned count=0;for(unsigned x=9*w/10;x<w;x++)for(unsigned y=h/3;y<2*h/3;y++)count+=a[w*y+x]>128;
    return count;
}
int main(void){
    static uint8_t a[CC_ART_MAX_PIXELS];
    for(unsigned style=0;style<CONTROL_STYLE_COUNT;style++){
        assert(cc_controller_button_style(CC_PAD_GAMEPAD,style)==CONTROL_WIIU);
        assert(cc_controller_button_style(CC_PAD_REMOTE,style)==CONTROL_WIIU);
        assert(cc_controller_button_style(CC_PAD_CLASSIC,style)==CONTROL_WIIU);
        assert(cc_controller_button_style(CC_PAD_UNKNOWN,style)==CONTROL_WIIU);
        assert(cc_controller_button_style(CC_PAD_PRO,style)==style);
        assert(cc_controller_depiction(CC_PAD_GAMEPAD,style,false)==CC_ART_GAMEPAD);
        assert(cc_controller_depiction(CC_PAD_REMOTE,style,false)==CC_ART_REMOTE);
        assert(cc_controller_depiction(CC_PAD_REMOTE,style,true)==CC_ART_NUNCHUK);
        assert(cc_controller_depiction(CC_PAD_CLASSIC,style,true)==CC_ART_CLASSIC);
        assert(cc_controller_depiction(CC_PAD_UNKNOWN,style,false)==CC_ART_NONE);
        assert(cc_controller_depiction(CC_PAD_PRO,style,false)==(style==CONTROL_PS4?CC_ART_PS:style==CONTROL_XBOX?CC_ART_XBOX:CC_ART_PRO));
    }
    uint64_t signatures[CC_ART_NONE];
    for(unsigned i=0;i<CC_ART_NONE;i++){
        CcControllerArt c=cc_controller_art(i);
        assert(cc_controller_decode(c,a,sizeof(a)));
        unsigned n=0,edge=0;for(unsigned j=0;j<c.w*c.h;j++){n+=a[j]>128;edge+=a[j]>0&&a[j]<255;}
        assert(n>c.w*c.h/3&&n<c.w*c.h*95/100&&edge>40);
        for(unsigned w=16;w<=64;w+=8)for(unsigned h=12;h<=48;h+=8){
            unsigned x,y;assert(cc_controller_fit(c,w,h,&x,&y)&&x<=w&&y<=h);
            assert(abs((int)(x*c.h)-(int)(y*c.w))<=(int)(c.w>c.h?c.w:c.h)/2+1);
        }
        if(i==CC_ART_REMOTE)assert(c.w>3*c.h);
        if(i==CC_ART_NUNCHUK){
            assert(c.w>c.h&&c.w<2*c.h&&right_wire(a,c.w,c.h)>30);
            /* Two horizontal bodies occupy separate bands with a real gap. */
            unsigned separator=0;for(unsigned y=c.h/3;y<2*c.h/3;y++)separator+=a[y*c.w+c.w/3]==0;
            assert(separator>5);
        }
        Rect r={8,11,44,27};clear();sc_clip=(Rect){0,0,WIDTH,HEIGHT};
        draw_controller_art(r,i,0x73d9c0ff);assert(bounds(r)>60);signatures[i]=signature();
        for(unsigned j=0;j<i;j++)assert(signatures[j]!=signatures[i]);
        clear();sc_clip=(Rect){15,17,20,12};draw_controller_art(r,i,0xffcc77ff);assert(bounds(r)>2);
        clear();capture=capture_buffer;draw_controller_art(r,i,0xffcc77ff);capture=NULL;
        unsigned changed=0;for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++){
            const uint8_t *p=capture_buffer+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;bool c=p[0]!=0x33||p[1]!=0x33||p[2]!=0x33;
            if(sc_point(x,y)&&x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h)changed+=c;else assert(!c);
        }assert(changed>2);
    }
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};
    const PadColors p={0xf0e4d8ff,0x826753ff,0x302723ff};
    uint64_t key[6];const unsigned modes[]={MATERIAL_AERO,MATERIAL_SOLID,MATERIAL_ENAMEL,MATERIAL_GRAFITO,MATERIAL_SERIGRAFIA,MATERIAL_MUSICA};
    for(unsigned i=0;i<6;i++){
        solid_style=modes[i];clear();draw_keycap(10,10,22,true,p,CONTROL_WIIU);assert(bounds((Rect){10,10,22,22})>250);key[i]=signature();
        clear();dark_mode=true;draw_keycap(10,10,34,false,(PadColors){0x4c3c34ff,0x836b59ff,0xffffeeff},CONTROL_PS4);
        assert(bounds((Rect){10,10,34,22})>500);dark_mode=false;
        for(unsigned family=0;family<3;family++)for(int round=0;round<2;round++){
            unsigned shadow=0,face=0;
            for(unsigned y=0;y<22;y++)for(unsigned x=0;x<28;x++){
                uint8_t parts[CC_KEY_PARTS];cc_key_coverage(i,family,round!=0,28,22,x,y,parts);
                assert(parts[0]+parts[1]+parts[2]+parts[3]==16);shadow+=parts[1];face+=parts[3];
            }
            assert(face>16*300);assert((shadow==0)==(i==CC_KEY_SOLID||i==CC_KEY_PRINT));
        }
    }
    for(unsigned i=0;i<6;i++)for(unsigned j=0;j<i;j++)assert(key[i]!=key[j]);
    for(unsigned i=0;i<6;i++){
        solid_style=modes[i];clear();(void)draw_keycap_state(10,10,22,true,p,CONTROL_WIIU,255);
        assert(bounds((Rect){10,10,22,22})>250&&signature()!=key[i]);
    }
    assert(input_symbol(CONTROL_XBOX,PAD_HOME)==CONTROL_GUIDE);
    for(unsigned i=0;i<8;i++){
        unsigned area=0;for(unsigned y=0;y<48;y++)for(unsigned x=0;x<48;x++)area+=media(i,(x+.5f)/48,(y+.5f)/48);
        assert(area>200&&area<1500);
    }
    assert(media(ICON_SHUFFLE,.5f,.5f)&&media(ICON_SHUFFLE,.86f,.25f)&&media(ICON_SHUFFLE,.86f,.75f));
    assert(!media(ICON_IN_ORDER,.86f,.25f)&&media(ICON_IN_ORDER,.55f,.5f));
    assert(media(ICON_SKIP_NEXT,.81f,.5f)&&!media(ICON_SEEK_FWD,.81f,.19f));
    for(unsigned y=0;y<32;y++)for(unsigned x=0;x<32;x++){
        float a=(x+.5f)/32,b=(y+.5f)/32;
        assert(media(ICON_SKIP_NEXT,a,b)==media(ICON_SKIP_PREV,1-a,b));
        assert(media(ICON_SEEK_FWD,a,b)==media(ICON_SEEK_BACK,1-a,b));
    }
    timeline_calls=0;draw_media_timeline((Rect){20,10,50,6},0,4000,0,1);
    assert(timeline_calls==2&&captured.rail.layers[0].box.w==50&&captured.rail.layers[0].box.h==4&&captured.thumb.x==16&&captured.thumb.w==8&&captured.at==0);
    timeline_calls=0;draw_media_timeline((Rect){20,10,50,6},2000,4000,0,1);
    assert(timeline_calls==2&&captured.value.layers[0].box.w==25&&captured.thumb.x==41&&captured.at==25&&music_time_painted==music_time_key(2000,4000));
    timeline_calls=0;draw_media_timeline((Rect){20,10,50,6},9000,4000,0,1);
    assert(timeline_calls==2&&captured.value.layers[0].box.w==50&&captured.thumb.x==66&&captured.at==50);
    timeline_calls=0;draw_media_timeline((Rect){20,10,50,6},0,0,0,1);assert(!timeline_calls);
    assert(music_time_key(0,300000)==music_time_key(10,300000)&&music_time_key(1000,300000)!=music_time_key(0,300000));
    puts("Seven original silhouettes, isotropic fit, wire, clipped tint, material-only keycaps and distinct transport glyphs passed.");
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(source,"utf8");exe='check.exe' if os.name=='nt' else 'check'
    cc=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-lm','-o',exe]
    subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

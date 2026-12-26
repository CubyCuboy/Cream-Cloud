"""Render the actual open/grip material and effect commands at the same IR point."""
import hashlib,os,re,shutil,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf8')
# Compare compiled pixels to the lossless RGBA crops of the author's P1 images,
# not the unnumbered generic pose. Protects the real numeral and outline.
for header,stamp in [('wiimote_point.h','a172290e0534730e7aac6adaf0a7e5f7799f00ea8569483904fa5873ad8a80e5'),
                     ('wiimote_grip.h','4bc176d88d7b4cf7546167af8a54c97909fd7ce6937ce2b3a339975293d8c4a2')]:
    rows=(root/header).read_text('ascii').split(']={',1)[1].split('};',1)[0]
    assert hashlib.sha256(bytes(map(int,re.findall(r'\d+',rows)))).hexdigest()==stamp
def section(a,b): return ui[ui.index(a):ui.index(b,ui.index(a))]
defn = section('static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{','static uint32_t theme_fill(')
metrics = section('static uint32_t hand_fill(void)','static bool hold_over_cup(int x,int y)\n{')
motion = section('static unsigned pointer_motion(','static unsigned draw_controller_pointer(')
soft = section('static void draw_pointer_os(','static void present(OSScreenID screen,')
assert 'if(!reduce)' in soft and '!cursor.grabbing' not in soft
assert 'pose_palm_offset(cursor.grabbing,pointer_scale(now,reduce),&px,&py)' in soft
assert 'pointer_os_arc(screen,work,stride,cursor.x,cursor.y' in soft
src=r"""
#include <assert.h>
#include <string.h>
#include "wiimote_fx.h"
#include "pointer_art.h"
#include "wiimote_point.h"
#include "wiimote_grip.h"
#include "music_input_fx.h"
typedef uint64_t OSTime;
static OSTime OSGetSystemTime(void){return 0;}
static unsigned music_input_strength(unsigned k,OSTime now,bool red){return 0;}
static uint32_t music_input_tone(uint32_t c,unsigned strength,OSTime now,unsigned slot){return c;}
static uint32_t music_frame_tint(OSTime now,unsigned slot){return 0xff0000ffu;}
static bool dark_mode=true;
static uint32_t accent=0x26aa77ffu,cream=0xffefdfffu;
static uint8_t *private_hand_rgba,*private_grip_rgba;
static PointerArtBounds private_hand_bounds,private_grip_bounds;
static PointerArtLook private_hand_look;
static unsigned private_hand_width,private_grip_width;
static WiiPointerFx pointer_fx;
static struct {unsigned pointer_size,pointer_trail,pointer_light;} control_prefs={100,2,2};
static unsigned input_pointer_scale(unsigned x){return x;}
static unsigned input_effect_alpha(unsigned setting,unsigned a){return setting?a:0;}
typedef int SDL_Renderer,SDL_BlendMode;
enum {SDL_BLENDMODE_BLEND};
static int SDL_GetRenderDrawBlendMode(int *r,int *b){*b=0;return 0;}
static int SDL_SetRenderDrawBlendMode(int *r,int b){return 0;}
typedef struct {int x,y,r;unsigned n,c,a;} Mark;
typedef struct {int ax,ay,bx,by;unsigned alpha;} PointerTrailSegment;
static Mark rings[10],halo;
static unsigned nr,nh,nt;
static void hud_ring(int *o,int x,int y,int r,unsigned n,unsigned c,unsigned a){rings[nr++]=(Mark){x,y,r,n,c,a};}
static unsigned hud_spotlight(int *o,int x,int y,unsigned c,unsigned a,int r){++nh;halo=(Mark){x,y,r,0,c,a};return 1;}
static unsigned pointer_trail_batch(int *o,PointerTrailSegment *s,unsigned n,unsigned c,int r){nt=n;return n!=0;}
static unsigned pointer_hold_target_ms(WiiPointerFx *p){return 525;}
static unsigned hold_progress_segments(unsigned a,bool cup){return a>525?24:a*24/525;}
"""+defn+metrics+motion+r"""
int main(void){
    uint32_t poses[5]={0x26aa77ffu,0x8846c1ffu,0xd76b2affu,0xf4f2eaffu,0x202020ffu};
    for(int t=0;t<5;t++){
        accent=poses[t];
        unsigned whites=0,blacks=0,tones=0;
        for(unsigned i=0;i<CC_GRAB_W*CC_GRAB_H;i++){
            const uint8_t *p=cc_grab_rgba+4*i;
            uint32_t col=grip_pixel(i%CC_GRAB_W,i/CC_GRAB_W);
            assert((col&255)==p[3]);
            if(p[3]!=255)continue;
            if(!(p[0]|p[1]|p[2])){assert(col==0x000000ffu);blacks++;}
            if(p[0]==255&&p[1]==255&&p[2]==255){assert(col==0xffffffffu);whites++;}
            unsigned lum=pointer_art_luma(p[0],p[1],p[2]);
            assert(col==pointer_art_tint(p,accent));
            tones+=lum>70&&lum<230;
        }
        assert(whites>100&&blacks>100&&tones>20);
        /* The core strokes of each P1 stay legible against the adjacent glove,
           including dark, light and near-gray theme accents. */
        for(unsigned n=0;n<2;n++){
            unsigned a=n?grip_pixel(19,23):pointer_tex_pixel(19,34);
            unsigned b=n?grip_pixel(15,23):pointer_tex_pixel(15,34);
            assert(pointer_art_luma(b>>24,(b>>16)&255,(b>>8)&255)>
                   pointer_art_luma(a>>24,(a>>16)&255,(a>>8)&255)+48u);
        }
        for(unsigned y=0;y<CC_POINT_H;++y)for(unsigned x=0;x<CC_POINT_W;++x)
            assert(pointer_tex_pixel(x,y)==pointer_art_tint(cc_point_rgba+4*(y*CC_POINT_W+x),accent));
    }
    uint8_t ref[]={7,7,7,255, 15,115,198,255, 231,231,231,255};
    private_hand_rgba=ref;private_hand_bounds=(PointerArtBounds){0,0,3,1,0,0};private_hand_width=3;

    private_grip_rgba=ref;private_grip_bounds=private_hand_bounds;private_grip_width=3;
    for(int t=0;t<5;t++){accent=poses[t];
        for(unsigned i=0;i<3;i++)assert(grip_pixel(i,0)==pointer_tex_pixel(i,0));
    }
    /* A private pointing pose with a colored outline and P1 uses its
     * actual reference ramps to recolor the original closed pose. */
    uint8_t colored[32*32*4]={0};
    for(unsigned y=2;y<30;++y)for(unsigned x=4;x<28;++x){
        uint8_t *p=colored+4*(y*32+x);
        bool line=x<6||x>=26||y<4||y>=28||
            (y>=17&&y<25&&(x==16||x==15&&y<19));
        p[0]=line?12:238;p[1]=line?y<15?70:45:238;p[2]=line?y<15?230:140:238;p[3]=255;
    }
    private_hand_rgba=colored;private_hand_width=32;private_grip_rgba=NULL;
    assert(pointer_art_bounds(colored,32,32,&private_hand_bounds));
    private_hand_look=pointer_art_reference_look(colored,32,private_hand_bounds);
    assert(private_hand_look.colored&&private_hand_look.numbered);
    assert(private_hand_look.edge[0]!=private_hand_look.edge[3]);
    for(int t=0;t<5;t++){
        accent=poses[t];unsigned edges=0,marks=0;
        for(unsigned y=0;y<CC_GRAB_H;y++)for(unsigned x=0;x<CC_GRAB_W;x++){
            const uint8_t *p=cc_grab_rgba+4*(y*CC_GRAB_W+x);
            uint32_t actual=grip_pixel(x,y);
            assert((actual&255)==p[3]); /* exact silhouette and antialiasing */
            unsigned lum=pointer_art_luma(p[0],p[1],p[2]);
            if(p[3]==255&&!lum){assert(actual!=0xffu);++edges;}
            if(p[3]==255&&x>=15&&x<21&&y>=17&&y<30&&pointer_art_chroma(p)>18&&lum<120){
                assert(actual!=pointer_art_tint(p,accent));++marks;
            }
        }
        assert(edges>100&&marks>10);
        unsigned number=grip_pixel(19,23),adjacent=grip_pixel(15,23);
        assert(pointer_art_luma(adjacent>>24,(adjacent>>16)&255,(adjacent>>8)&255)>
               pointer_art_luma(number>>24,(number>>16)&255,(number>>8)&255)+48);
    }
    private_hand_rgba=private_grip_rgba=NULL;
    int out=0;WiiPointerCursor c={.x=250,.y=100,.visible=true,.held=true,.pressed_ms=1000};
    wii_fx_update(&pointer_fx,c,1000);c.x+=10;wii_fx_update(&pointer_fx,c,1050);
    unsigned calls=pointer_motion(&out,c,1100,false);assert(calls>=6&&nh==1&&nr==5&&nt>=1);
    Mark r[5],h=halo;memcpy(r,rings,sizeof(r));int ox,oy;
    pose_palm_offset(false,pointer_scale(1100,false),&ox,&oy);
    assert(h.x==c.x+ox&&h.y==c.y+oy);
    assert(r[2].x==c.x&&r[2].y==c.y);
    c.held=false;c.grabbing=true;wii_fx_update(&pointer_fx,c,1100);
    nr=nh=nt=0;assert(pointer_motion(&out,c,1100,false)==calls);
    assert(nr==5&&nh==1&&nt>=1&&!memcmp(r,rings,sizeof(r)));
    assert(halo.r==h.r&&halo.c==h.c&&halo.a==h.a);
    pose_palm_offset(true,pointer_scale(1100,false),&ox,&oy);
    assert(halo.x==c.x+ox&&halo.y==c.y+oy);
    nr=nh=nt=0;assert(!pointer_motion(&out,c,1100,true)&&!nr&&!nh&&!nt);
    assert(pointer_scale(1100,true)==100);
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(src,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cc=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Open/grip palette, hotspot, palm light, click/hold, trail and reduced motion passed.')

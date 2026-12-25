"""The complete bilingual Rest rotation, measured card copy and bounded rail."""
from pathlib import Path
import os,re,json,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8')
def cut(a,b):
    i=u.index(a);return u[i:u.index(b,i+len(a))]
phase=cut('static const struct { CcTextId kind,text; int key; } rest_hints','static void rest_center')
measure=cut('static int cloud_measure(const char *text,int size)\n{','static int cloud_wrap(')
flow=cut('typedef struct {char line[2][192];unsigned count;','static void player_repeat_glyph(')
mix=cut('static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{','static uint32_t theme_fill(')
entries={}
for l in (root/'localization_catalog.inc').read_text('utf8').splitlines():
    m=re.fullmatch(r'CC_ITEM\((\w+), (\d+), (.*)\)',l)
    if m:entries[m[1]]=(int(m[2]),*json.loads('['+m[3]+']'))
new=[(k,*v) for k,v in entries.items() if k.startswith('CC_TX_REST_EXTRA_')]
assert len(new)==60
assert all(5550<=i<=5649 and es and en and len(es)<=68 and len(en)<=68 for k,i,es,en in new)
assert len({es for k,i,es,en in new})==len({en for k,i,es,en in new})==60
assert sum('_TIP_' in k for k,i,es,en in new)==26
assert sum('_JOKE_' in k for k,i,es,en in new)==24
assert sum('_QUIET_' in k for k,i,es,en in new)==10
added=[(k,*v) for k,v in entries.items() if k.startswith('CC_TX_REST_11_')]
assert len(added)==44
assert all(5800<=i<=5869 and es and en and len(es)<=68 and len(en)<=68 for k,i,es,en in added)
combined=new+added
assert len({es for k,i,es,en in combined})==len({en for k,i,es,en in combined})==104
assert sum('_TIP_' in k for k,i,es,en in added)==22
assert sum('_JOKE_' in k for k,i,es,en in added)==22
assert set(k for k,i,es,en in added)==set(re.findall(r'CC_TX_REST_11_\w+',phase))
rest_keys=re.findall(r'\{CC_TX_\w+,(CC_TX_\w+),[^}]+\}',phase)
assert len(rest_keys)==len(set(rest_keys))==122
assert len({entries[k][1] for k in rest_keys})==len({entries[k][2] for k in rest_keys})==122

assert 'rest_hint_button(300' in u and 'rest_hint_copy(300,-1' in u
assert 'pill(rest_hint_progress(hint,tips),2,light)' in u
assert 'if(!view->rest_volume_open&&!view->rest_seek_open)' in u
assert 'draw_font_mode(body_font,lx,ly,w,row,light,flow.line[i],false,true)' in flow
code=r"""
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "appearance_theme.h"
#include "wallpaper_render.h"
enum{WIDTH=854,HEIGHT=480,REST_ART_COLS=6,REST_ART_ROWS=3,REST_ART_FRAME_MS=37,REST_HINT_MS=12000,
    CONTROL_WIIU,PAD_MINUS,PAD_X,PAD_A,PAD_LEFT,PAD_RIGHT,PAD_B,PAD_ZR,PAD_R,PAD_Y};
typedef int PadButton,PadColors,TTF_Font;
typedef struct {int x,y,w,h;} Rect;
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static int face,width_per_glyph=10,height_per_line=19;
static TTF_Font *body_font=&face,*title_font=&face;
static int TTF_SizeUTF8(TTF_Font *f,const char *t,int *w,int *h){
    (void)f;int n=0;for(;*t;++t)if(((unsigned char)*t&0xc0)!=0x80)++n;
    if(w)*w=n*width_per_glyph;if(h)*h=height_per_line;return 0;
}
static int TTF_FontHeight(TTF_Font *f){(void)f;return height_per_line;}
static unsigned lang,lines,badges;
static bool visible=true;
static int badge_end,body_text_x;
static char drawn[400];
static const char *const es[CC_TX_COUNT]={
#define CC_ITEM(id,number,s,e) [id]=s,
#include "localization_catalog.inc"
#undef CC_ITEM
};
static const char *const en[CC_TX_COUNT]={
#define CC_ITEM(id,number,s,e) [id]=e,
#include "localization_catalog.inc"
#undef CC_ITEM
};
const char *cc_text(CcTextId id){return lang?en[id]:es[id];}
static int pad_width(PadButton k){return k==PAD_LEFT||k==PAD_RIGHT?40:38;}
static PadColors pad_colors(bool x){return x?1:0;}
static bool visible_pad_button(PadButton k){(void)k;return visible;}
static void draw_pad_button(int x,int y,PadButton k,PadColors pc){
    (void)pc;assert(x>=121&&y>=300&&x+pad_width(k)<=733&&y+22<=338);
    if(x+pad_width(k)>badge_end)badge_end=x+pad_width(k);++badges;
}
static void draw_pad_button_as(int x,int y,PadButton k,PadColors c,int style){(void)style;draw_pad_button(x,y,k,c);}
static void record(const char *text,int x,int y,int w,int h){
    assert(x>=121&&y>=300&&x+w<=733&&y+h<=338&&w>0&&h>0&&lines<2);
    assert(!badge_end||x>=badge_end+9);
    if(lines)strcat(drawn," ");strcat(drawn,text);++lines;
    if(x<body_text_x)body_text_x=x;
}
static bool draw_font_mode(TTF_Font *font,int x,int y,int w,int h,uint32_t color,const char *t,bool fit,bool whole){
    (void)color;assert(!fit&&whole);
    if(!font)return false;
    record(t,x,y,w,h);
    int measured=0;TTF_SizeUTF8(font,t,&measured,NULL);assert(measured<=w);
    return true;
}
static void label(int x,int y,int w,int size,uint32_t color,const char *t){
    (void)color;record(t,x,y,w,7*size);
    int n=0;for(;*t;++t)if(((unsigned char)*t&0xc0)!=0x80)++n;assert(n*6*size<=w);
}
"""+mix+phase+measure+flow+r"""
static void exercise_copy(unsigned i,const char *text,int key){
    const Rect saved=sc_clip;
    drawn[0]=0;lines=badges=0;badge_end=0;body_text_x=999;
    rest_hint_copy(300,key,text,0xffffffff);
    assert(lines>=1&&lines<=2&&!strcmp(drawn,text));
    assert((key>=0)==(badges>0));
    assert(!memcmp(&saved,&sc_clip,sizeof(saved)));
}
static void exercise_widths(void){
    unsigned count=(unsigned)(sizeof(rest_hints)/sizeof(rest_hints[0]));
    unsigned tip=0,joke=0,quiet=0,prior=0;
    for(unsigned i=0;i<count;++i){
        unsigned f,h;rest_phase((uint64_t)i*REST_HINT_MS,false,&f,&h);assert(f==0&&h==i);
        rest_phase((uint64_t)i*REST_HINT_MS+REST_HINT_MS-1,true,&f,&h);assert(f==17&&h==i);
        Rect r=rest_hint_progress(i,count);assert(r.x>=(WIDTH-150)/2&&r.x+r.w<=(WIDTH+150)/2&&r.w==8&&r.h==4&&r.y==346);
        if(i)assert((unsigned)r.x>prior);prior=r.x;
        tip+=rest_hints[i].kind==CC_TX_TIP_0237;
        joke+=rest_hints[i].kind==CC_TX_JOKE_BREAK_0736;
        quiet+=rest_hints[i].kind==CC_TX_REST_QUIET_KIND;
        if(i>=18)assert(rest_hints[i].key<0);
    }
    assert(count==122&&tip>=48&&joke>=46&&quiet==10);
    unsigned f,h;rest_phase((uint64_t)count*REST_HINT_MS,false,&f,&h);assert(f==0&&h==0);
    rest_phase((uint64_t)count*REST_HINT_MS*50000000ull+5*REST_HINT_MS,false,&f,&h);assert(f==0&&h==5);
    for(lang=0;lang<2;++lang)for(unsigned mode=0;mode<3;++mode){
        body_font=mode==0?NULL:&face;width_per_glyph=mode==2?14:10;height_per_line=mode==2?20:19;
        for(unsigned i=0;i<count;++i){
            const char *text=cc_text(rest_hints[i].text);assert(text&&*text);
            exercise_copy(i,text,rest_hints[i].key);
            if(rest_hints[i].key>=0){
                /* Missing physical binding uses the actual fallback rather
                   than displaying a phantom glyph. Keep it fully readable. */
                drawn[0]=0;lines=badges=0;badge_end=0;visible=false;
                rest_hint_button(300,(PadButton)rest_hints[i].key,rest_hints[i].text,0xffffffff);
                assert(lines>=1&&lines<=2&&!badges);visible=true;
            }
        }
    }
}
static void contrast(void){
 for(unsigned t=0;t<THEME_COUNT;++t)for(unsigned m=0;m<MATERIAL_COUNT;++m)for(unsigned d=0;d<2;++d){
    const Palette *p=appearance_material_palette(t,d!=0,m);
    uint32_t night=icon_mix(0x161319FF,p->primary,46),light=icon_mix(0xFFF9EDFF,p->surface,32);
    uint32_t surface=icon_mix(night,p->primary,65);
    assert((wallpaper_luminance(light)+0.05)/(wallpaper_luminance(surface)+0.05)>=4.5);
 }
}
int main(void){exercise_widths();contrast();puts("Rest: 122 bilingual hints, exact 12-second cycle and wrap, full UTF-8 copy for bitmap/standard/wide fonts, key fallback and rail bounds; contrast across all materials/palettes passed.");}
"""
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);(d/'check.c').write_text(code,'utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/O2','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-O2','-I'+str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)

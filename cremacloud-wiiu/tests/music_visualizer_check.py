"""Exercise the real Music native upload/crop compositor. No music is played."""
from pathlib import Path
import os,shutil,subprocess,tempfile,sys
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8')
def cut(a,b):i=u.index(a);return u[i:u.index(b,i+len(a))]
rim=cut('static void music_stamp_rim(','/* Real glass, flat solid')
stamp=cut('static void music_stamp_footer(','\nstatic void card(')
preview=cut('static void music_visualizer_preview(','/* A category band')
pill=cut('static unsigned pill_coverage(','static const uint8_t glyphs[')
inset=cut('static int rounded_opaque_inset(int radius,int edge)\n{','/* The Retro bezel')
slide=cut('    if(transition_local==3 || transition_local==4 || transition_local==15 || transition_local==CLOUD_ENTRANCE_TRANSITION){','    if(transition_local==10){')
assert 'return music_scene_upload_part(area,start);' in u
assert 'if(solid_style==CC_MUSIC_STYLE)music_stamp_footer(rect)' in u
assert 'capture?CC_MUSIC_BLACK:CC_MUSIC_PANEL_MARK' in u
assert 'capture?CC_MUSIC_BLACK:CC_MUSIC_BG_MARK' in u
assert 'music_frame_begin(start);' in u
assert 'music_scene_or_default(renderer,texture,previous_texture,view,scene_now,notch_present,start)' in u
assert 'music_scene_or_default(pad_renderer,pad_texture,pad_previous,view,scene_now,notch_present,start)' in u
assert 'music_composition_begin(out,v,now)' in u and 'music_composition_end();' in u
assert 'if(tagged)for(size_t i=0;i<WIDTH*HEIGHT;++i)canvas[i]=cc_music_dim_retain' in u
assert 'return music_visual_due(view,now) || steam_due' in u
code=r"""
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "ui.h"
#include "audio.h"
#include "video.h"
#include "appearance_theme.h"
#include "music_visualizer.h"
#include "performance_mode.h"
#include "workspace_slide.h"
#include "gallery_slide.h"
#include "cloud_entrance.h"
typedef struct{int x,y,w,h;}Rect;
#include "material_clip.h"
#include "home_layout.h"
enum{WIDTH=854,HEIGHT=480,NOTCH_REDUCE_MOTION=64};
typedef uint64_t OSTime;
#define OSMillisecondsToTicks(v) ((uint64_t)(v))
static unsigned solid_style=CC_MUSIC_STYLE,current_theme=3,notch_options;
static bool dark_mode=true,capture,performance_mode;
static uint32_t canvas[WIDTH*HEIGHT],snapshot[WIDTH*HEIGHT];
static Rect sc_clip={0,0,WIDTH,HEIGHT},music_preview_box;
static const Palette *music_preview_palette;static bool music_preview_interaction;
static CcContentClip content_clip;
static OSTime last_present,transition_start,gpu_notch_started,gpu_dock_tab_started,gpu_dock_exit_started,gpu_lan_close_exit_started;
static bool sc_frame_only;static bool sc_moving(void){return sc_frame_only;}
static CcMusicPrefs prefs;
const CcMusicPrefs *cc_music_prefs(void){return &prefs;}
static VideoStatus vid=VIDEO_IDLE;
VideoStatus video_status(void){return vid;}
static bool paused,muted,available=true,tracks=true;static int volume=100;
static unsigned real_levels[AUDIO_SPECTRUM_BARS],reads;
bool audio_has_tracks(void){return tracks;}
bool audio_music_output_available(void){return available;}
bool audio_paused_music(void){return paused;}
bool audio_music_silenced(void){return muted;}
int audio_level(unsigned kind){(void)kind;return volume;}
void audio_music_spectrum(unsigned *out){++reads;memcpy(out,real_levels,sizeof real_levels);}
typedef uint8_t Uint8;
typedef struct{float x,y;}FPoint;
typedef struct{Uint8 r,g,b,a;}SDL_Color;
typedef struct{FPoint position;SDL_Color color;FPoint uv;}SDL_Vertex;
typedef Rect SDL_Rect;
typedef int SDL_BlendMode;
enum{SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,SDL_BLENDMODE_NONE,SDL_BLENDMODE_BLEND,SDL_ScaleModeLinear};
typedef struct SDL_Renderer SDL_Renderer;
typedef struct {uint32_t *pixels;SDL_Renderer *out;int blend;Uint8 alpha,r,g,b;bool primary;} SDL_Texture;
struct SDL_Renderer{uint32_t pixels[WIDTH*HEIGHT],color;unsigned copies,draws,geometry,uploads,tint_uploads,partial;
    bool clipped;Rect clip;int blend;};
static SDL_Renderer tv,pad,*renderer=&tv,*pad_renderer=&pad;
static SDL_Texture a,b,c,d,*texture=&a,*pad_texture=&b,*previous_texture=&c,*pad_previous=&d;
static unsigned primary_uploads,extra_uploads,last_rows;static bool geometry_fallback,tint_failure;
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned m){
    uint32_t o=255;for(unsigned shift=8;shift<=24;shift+=8)o|=((((a>>shift)&255)*(255-m)+((b>>shift)&255)*m+127)/255)<<shift;return o;
}
static SDL_Texture *SDL_CreateTexture(SDL_Renderer *out,int f,int a,int w,int h){
    (void)f;(void)a;assert(w==WIDTH&&h==HEIGHT);if(tint_failure)return NULL;
    SDL_Texture *t=calloc(1,sizeof(*t));t->pixels=calloc(WIDTH*HEIGHT,4);t->out=out;t->alpha=t->r=t->g=t->b=255;return t;
}
static void SDL_DestroyTexture(SDL_Texture *t){assert(!t->primary);free(t->pixels);free(t);}
static int SDL_SetTextureBlendMode(SDL_Texture *t,int m){t->blend=m;return 0;}
static int SDL_GetTextureBlendMode(SDL_Texture *t,int *m){*m=t->blend;return 0;}
static int SDL_SetTextureAlphaMod(SDL_Texture *t,Uint8 a){t->alpha=a;return 0;}
static int SDL_GetTextureAlphaMod(SDL_Texture *t,Uint8 *a){*a=t->alpha;return 0;}
static int SDL_SetTextureColorMod(SDL_Texture *t,Uint8 r,Uint8 g,Uint8 b){t->r=r;t->g=g;t->b=b;return 0;}
static int SDL_SetTextureScaleMode(SDL_Texture *t,int m){(void)t;(void)m;return 0;}
static int SDL_UpdateTexture(SDL_Texture *t,const SDL_Rect *area,const uint32_t *data,int pitch){
    assert(pitch==WIDTH*4);SDL_Rect q=area?*area:(SDL_Rect){0,0,WIDTH,HEIGHT};assert(q.x==0&&q.w==WIDTH&&q.h>0);
    if(t->primary){++primary_uploads;++t->out->uploads;last_rows=q.h;if(area)++t->out->partial;}
    else{++extra_uploads;++t->out->tint_uploads;}
    for(int y=0;y<q.h;++y)memcpy(t->pixels+(q.y+y)*WIDTH,data+y*WIDTH,WIDTH*4);return 0;
}
static int SDL_SetRenderDrawColor(SDL_Renderer *o,unsigned r,unsigned g,unsigned b,unsigned a){o->color=((r&255)<<24)|((g&255)<<16)|((b&255)<<8)|(a&255);return 0;}
static int SDL_GetRenderDrawBlendMode(SDL_Renderer *o,int *m){*m=o->blend;return 0;}
static int SDL_SetRenderDrawBlendMode(SDL_Renderer *o,int m){o->blend=m;return 0;}
static bool SDL_RenderIsClipEnabled(SDL_Renderer *o){return o->clipped;}
static void SDL_RenderGetClipRect(SDL_Renderer *o,SDL_Rect *r){*r=o->clip;}
static void SDL_RenderSetClipRect(SDL_Renderer *o,const SDL_Rect *r){o->clipped=r!=NULL;if(r)o->clip=*r;}
static bool in(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static void draw_pixel(SDL_Renderer *o,int x,int y,uint32_t c,unsigned alpha){
    if(x<0||y<0||x>=WIDTH||y>=HEIGHT||(o->clipped&&!in(o->clip,x,y)))return;
    uint32_t *px=&o->pixels[(size_t)y*WIDTH+x];*px=icon_mix(*px,c,alpha);
}
static void gpu_rect(SDL_Renderer *o,Rect r,uint32_t c,int m){
    for(int y=r.y;y<r.y+r.h;++y)for(int x=r.x;x<r.x+r.w;++x)draw_pixel(o,x,y,c,m==SDL_BLENDMODE_NONE?255:c&255u);
}
static int SDL_RenderFillRects(SDL_Renderer *o,const SDL_Rect *r,int n){
    assert(n>0&&n<=CC_MUSIC_MAX_BARS);++o->draws;
    for(int i=0;i<n;++i){assert(r[i].w>0&&r[i].h>0);gpu_rect(o,r[i],o->color,o->blend);}return 0;
}
static int SDL_RenderGeometry(SDL_Renderer *o,SDL_Texture*t,const SDL_Vertex *v,int n,const int *index,int ni){
    (void)t;(void)index;assert(n%4==0&&ni==n/4*6);if(geometry_fallback)return -1;++o->geometry;
    for(int i=0;i<n;i+=4){const SDL_Color c=v[i].color;
        Rect r={(int)v[i].position.x,(int)v[i].position.y,(int)(v[i+3].position.x-v[i].position.x),(int)(v[i+3].position.y-v[i].position.y)};
        assert(r.w>0&&r.h>0&&r.x>=0&&r.y>=0&&r.x+r.w<=WIDTH&&r.y+r.h<=HEIGHT);
        gpu_rect(o,r,((uint32_t)c.r<<24)|((uint32_t)c.g<<16)|((uint32_t)c.b<<8)|c.a,o->blend);
    }return 0;
}
static int SDL_RenderCopy(SDL_Renderer *o,SDL_Texture *t,const SDL_Rect *src,const SDL_Rect *dst){
    ++o->copies;Rect s=src?*src:(Rect){0,0,WIDTH,HEIGHT},d=dst?*dst:(Rect){0,0,WIDTH,HEIGHT};
    for(int y=d.y;y<d.y+d.h;++y)for(int x=d.x;x<d.x+d.w;++x){
        int sx=s.x+(x-d.x)*s.w/d.w,sy=s.y+(y-d.y)*s.h/d.h;
        assert(sx>=0&&sy>=0&&sx<WIDTH&&sy<HEIGHT);uint32_t p=t->pixels[(size_t)sy*WIDTH+sx];
        unsigned a=t->blend==SDL_BLENDMODE_BLEND?(p&255u)*t->alpha/255u:255;
        uint32_t c=((p>>24)*t->r/255u<<24)|((p>>16&255u)*t->g/255u<<16)|((p>>8&255u)*t->b/255u<<8)|255u;
        draw_pixel(o,x,y,c,a);
    }return 0;
}
static void horizontal(int x,int y,int w,uint32_t c){
    int right=x+w;if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h||w<1)return;
    if(x<sc_clip.x)x=sc_clip.x;if(right>sc_clip.x+sc_clip.w)right=sc_clip.x+sc_clip.w;
    if(content_clip.count&&!cc_content_span(&content_clip,y,&x,&right))return;
    for(;x<right;++x)canvas[y*WIDTH+x]=c;
}
static int rounded_opaque_inset(int radius,int edge);
"""+pill+inset+rim+stamp+preview+r"""
#include "music_visualizer_ui.inc"
static void fill(uint32_t v){for(size_t i=0;i<WIDTH*HEIGHT;++i)canvas[i]=v;}
static void mock_card(Rect r,uint32_t color){
    pill(r,18,color);Rect body={r.x+2,r.y+2,r.w-4,r.h-4};
    pill(body,16,CC_MUSIC_PANEL_MARK);music_stamp_rim(body,16);music_stamp_footer(r);
}
static void band(Rect r,uint32_t c){for(int y=r.y;y<r.y+r.h;++y)horizontal(r.x,y,r.w,c);}
static void paint(Rect card){
    fill(CC_MUSIC_BG_MARK);mock_card(card,0x8af3d4ff);
    CcMusicBox foot=cc_music_footer((CcMusicBox){card.x,card.y,card.w,card.h});
    band((Rect){card.x+20,foot.y+2,14,8},0xcaf0ffff);
    canvas[80*WIDTH+40]=CC_MUSIC_BLACK;canvas[80*WIDTH+41]=0x01020300;
}
static uint32_t at(SDL_Renderer *o,int x,int y){return o->pixels[y*WIDTH+x];}
static unsigned lum(uint32_t p){return (p>>24)+(p>>16&255)+(p>>8&255);}
static void primary(SDL_Texture *t,SDL_Renderer *o){
    t->out=o;t->primary=true;t->alpha=t->r=t->g=t->b=255;t->pixels=calloc(WIDTH*HEIGHT,4);assert(t->pixels);
}
static void swap(void){SDL_Texture *t=texture;texture=previous_texture;previous_texture=t;t=pad_texture;pad_texture=pad_previous;pad_previous=t;}
static void compose(SDL_Renderer *o,SDL_Texture *t,UiView *v,OSTime now){
    music_composition_begin(o,v,now);assert(!music_scene_copy(o,t,NULL,NULL));music_composition_end();
}
/* Extract the actual Cloud/workspace slide branch and route its real slices
 * through the same reactive copy engine. */
static unsigned transition_local=CLOUD_ENTRANCE_TRANSITION;
static int transition_direction=1;
static WsRect workspace_transition_zone={0,70,WIDTH,HEIGHT-70};
static unsigned workspace(SDL_Renderer *renderer,SDL_Texture *texture,SDL_Texture *previous_texture,unsigned elapsed){
"""+slide+r"""
    return 0;
}
int main(int argc,char **argv){
    prefs=cc_music_defaults();prefs.speed=CC_MUSIC_SPEED_FAST;
    primary(&a,&tv);primary(&b,&pad);primary(&c,&tv);primary(&d,&pad);
    UiView v={.home=true};Rect panel={120,130,240,160};
    paint(panel);
    assert(music_scene_upload_part(NULL,canvas));MusicScene *s=music_source(texture);assert(s&&s->model.count==1);
    assert(primary_uploads==2&&extra_uploads==2&&music_upload_rows==HEIGHT);
    assert(texture->pixels[80*WIDTH+40]==CC_MUSIC_BLACK&&texture->pixels[80*WIDTH+41]==0x010203ff);
    assert(texture->pixels[0]==0);
    CcMusicBox foot=cc_music_footer((CcMusicBox){panel.x,panel.y,panel.w,panel.h});
    assert(foot.y>=panel.y+panel.h-panel.h*18/100&&foot.h<=panel.h*18/100);
    assert(s->model.foot[0].y==foot.y&&s->model.foot[0].h==foot.h);
    assert(texture->pixels[170*WIDTH+190]==cc_music_glass_alpha(&prefs));
    assert(texture->pixels[(foot.y+3)*WIDTH+foot.x]==cc_music_marker_alpha(CC_MUSIC_FOOT_MARK,&prefs));
    assert(s->tint_tv->pixels[0]==0xffffff00&&s->tint_tv->pixels[80*WIDTH+40]==0xffffff00);
    unsigned old_uploads=primary_uploads,old_tint=extra_uploads;
    /* Silence leaves black glass; real sample drives one shared frame. */
    music_frame_begin(1000);compose(&tv,texture,&v,1000);assert(!music_bg_count&&!music_energy);
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i)real_levels[i]=45+i*7;
    reads=0;music_frame_begin(1034);
    compose(&tv,texture,&v,1034);compose(&pad,pad_texture,&v,1034);
    assert(reads==1&&music_frame_energy(1090)>0&&music_frame_tint(1110,2)&&reads==1);
    assert(!memcmp(tv.pixels,pad.pixels,sizeof canvas));
    assert(tv.geometry==1&&pad.geometry==1);
    assert(at(&tv,panel.x+20,foot.y+2)==0xcaf0ffff);
    assert(at(&tv,40,80)==CC_MUSIC_BLACK&&at(&tv,41,80)==0x010203ff);
    assert(primary_uploads==old_uploads&&extra_uploads==old_tint);
    unsigned visible=0;
    for(int y=panel.y+20;y<panel.y+panel.h-50;++y)for(int x=panel.x+20;x<panel.x+panel.w-20;++x)visible+=lum(at(&tv,x,y))>0;
    assert(visible>300); /* true background light and panel tint through glass */
    memcpy(snapshot,tv.pixels,sizeof snapshot);
    // Bounded hardware fallback agrees exactly with normal single geometry.
    geometry_fallback=true;compose(&tv,texture,&v,1034);
    assert(!memcmp(snapshot,tv.pixels,sizeof snapshot));geometry_fallback=false;
    // Scroll paint moves a native card, but its background stays anchored.
    Rect moved={120,100,240,160};paint(moved);Rect dirty={0,96,WIDTH,198};
    assert(music_scene_upload_part(&dirty,canvas+dirty.y*WIDTH));assert(music_upload_rows==dirty.h&&last_rows==dirty.h);
    assert(tv.partial==1&&pad.partial==1&&primary_uploads==old_uploads+2&&extra_uploads==old_tint+2);
    s=music_source(texture);assert(s->model.count==1&&s->model.foot[0].y==foot.y-30);
    compose(&tv,texture,&v,1034);compose(&pad,pad_texture,&v,1034);
    assert(!memcmp(tv.pixels,pad.pixels,sizeof canvas)&&reads==1);
    for(int y=95;y<350;++y)for(int x=20;x<85;++x)assert(at(&tv,x,y)==snapshot[y*WIDTH+x]);
    // Native previous/current transitions retain both exact endpoint models.
    SDL_Texture *prior=texture;swap();paint((Rect){430,118,260,180});assert(music_scene_upload_part(NULL,canvas));
    assert(music_source(prior)->model.foot[0].y==foot.y-30);
    music_frame_begin(1067);music_composition_begin(&tv,&v,1067);assert(workspace(&tv,texture,previous_texture,80)>=2);music_composition_end();
    assert(music_bg_count==prefs.bar_count&&music_source(texture)->footer_count>0);
    WsSlideFrame wf=ws_slide_frame(workspace_transition_zone,1,80);
    assert(wf.old_dst.h>0&&wf.new_dst.h>0);
    for(int y=75;y<HEIGHT-5;++y)for(int x=20;x<85;++x)if(x!=40&&x!=41)assert(at(&tv,x,y)==snapshot[y*WIDTH+x]);
    // User count, height, glow/speed, separate glass+tint and rainbow.
    prefs.transparency=100;prefs.bar_count=64;prefs.microbars=24;prefs.rainbow=1;prefs.bar_height=100;
    assert(music_scene_upload_part(&dirty,canvas+dirty.y*WIDTH)&&music_upload_rows==HEIGHT);
    assert(texture->pixels[150*WIDTH+555]==cc_music_glass_alpha(&prefs)&&cc_music_glass_alpha(&prefs)==143);
    prefs.border_glow=0;prefs.reactive_color=0;
    music_frame_begin(1100);assert(music_bg_count==64);
    assert(music_frame_tint(1100,0)!=music_frame_tint(1100,1));
    assert(music_scene_upload_part(NULL,canvas));s=music_source(texture);assert(!s->mask_key);
    compose(&tv,texture,&v,1100);assert(s->footer_count==24);
    // An explicit overlay keeps originally tagged backdrop dim and live;
    // unverified ordinary black pixels never become holes.
    assert(cc_music_dim_retain(cc_music_marker_class(CC_MUSIC_BG_MARK),CC_MUSIC_BLACK)==CC_MUSIC_DIM_BG_MARK);
    assert(cc_music_dim_retain(cc_music_marker_class(CC_MUSIC_FOOT_MARK),CC_MUSIC_BLACK)==CC_MUSIC_DIM_FOOT_MARK);
    assert(cc_music_dim_retain(cc_music_marker_class(CC_MUSIC_BLACK),CC_MUSIC_BLACK)==CC_MUSIC_BLACK);
    assert(cc_music_dim_retain(1,0x204040ff)==0x204040ff);
    fill(CC_MUSIC_DIM_BG_MARK);mock_card((Rect){160,100,530,330},0x90b7ffff);
    v.alerts_modal=true;assert(music_scene_upload_part(NULL,canvas));music_frame_begin(1134);compose(&tv,texture,&v,1134);
    assert(lum(at(&tv,40,350))>0);v.alerts_modal=false;
    // Live customization preview stays inside its own pane even on drag.
    fill(CC_MUSIC_BG_MARK);music_visualizer_preview((Rect){80,210,220,186},appearance_material_palette(2,true,solid_style),true);
    prefs.bar_count=36;assert(music_scene_upload_part(NULL,canvas));music_frame_begin(1168);
    compose(&tv,texture,&v,1168);
    for(int y=0;y<HEIGHT;++y)for(int x=330;x<WIDTH;++x)assert(at(&tv,x,y)==CC_MUSIC_BLACK);
    visible=0;for(int y=220;y<390;++y)for(int x=85;x<290;++x)visible+=lum(at(&tv,x,y))>50;assert(visible>500);
    old_uploads=primary_uploads;old_tint=extra_uploads;real_levels[0]=8;
    music_frame_begin(1202);compose(&tv,texture,&v,1202);assert(primary_uploads==old_uploads&&extra_uploads==old_tint);
    memcpy(snapshot,tv.pixels,sizeof snapshot);
    prefs.button_enabled=prefs.pointer_enabled=prefs.touch_enabled=prefs.trail_enabled=0;
    music_frame_begin(1203);compose(&tv,texture,&v,1203);
    assert(memcmp(snapshot,tv.pixels,sizeof snapshot)&&primary_uploads==old_uploads&&extra_uploads==old_tint);
    // Due poll consumes its pending sample once; controls remain live even
    // when the configured background and footers are disabled.
    prefs.bar_height=prefs.footer_intensity=0;last_present=1202;reads=0;
    assert(music_visual_due(&v,1236));music_frame_begin(1237);
    assert(reads==1&&!music_bg_count&&music_frame_energy(1238)>0);
    /* Performance mode doubles idle sample/presentation cadence without
       removing the actual reactive spectrum or its one-sample consumption. */
    performance_mode=true;last_present=1237;reads=0;
    assert(!music_visual_due(&v,1270)&&reads==0);
    assert(music_visual_due(&v,1303)&&reads==1);
    music_frame_begin(1303);assert(reads==1&&music_frame_energy(1303)>0);
    performance_mode=false;
    muted=true;music_frame_begin(1304);assert(!music_frame_energy(1304)&&!music_bg_count);muted=false;
    paused=true;music_frame_begin(1305);assert(!music_energy);paused=false;
    volume=0;music_frame_begin(1339);assert(!music_energy);volume=100;
    notch_options=NOTCH_REDUCE_MOTION;music_frame_begin(1373);assert(!music_energy&&!music_bg_count);notch_options=0;
    vid=VIDEO_PLAYING;assert(!music_visual_allowed(&v));vid=VIDEO_IDLE;
    v.resting=true;assert(!music_visual_allowed(&v));v.resting=false;
    memset(real_levels,0,sizeof real_levels);music_frame_begin(1407);assert(!music_energy&&!music_bg_count);
    // Exact clipping under a parent region; no extra footer tags or draw.
    fill(CC_MUSIC_BG_MARK);sc_clip=(Rect){145,140,200,100};mock_card(panel,0x8af3d4ff);
    for(int y=0;y<HEIGHT;++y)for(int x=0;x<WIDTH;++x)if(!in(sc_clip,x,y))assert(canvas[y*WIDTH+x]==CC_MUSIC_BG_MARK);
    sc_clip=(Rect){0,0,WIDTH,HEIGHT};
    // The optional mask is allowed to fail: other packages free it, and
    // re-entering Music retains the real primary scene and reactive bars.
    solid_style=MATERIAL_SOLID;assert(music_scene_upload_part(NULL,canvas));
    assert(!music_scene_upload&&!music_tint_upload&&!music_source(texture));
    solid_style=CC_MUSIC_STYLE;prefs=cc_music_defaults();prefs.speed=CC_MUSIC_SPEED_FAST;
    music_preview_box=(Rect){0};music_preview_palette=NULL;music_preview_interaction=false;
    tint_failure=true;paint(panel);assert(music_scene_upload_part(NULL,canvas));
    s=music_source(texture);assert(s&&!s->tint_tv&&!s->tint_pad);
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i)real_levels[i]=70;
    music_frame_begin(1440);compose(&tv,texture,&v,1440);assert(music_bg_count&&at(&tv,panel.x+20,foot.y+2)==0xcaf0ffff);
    tint_failure=false;solid_style=MATERIAL_SOLID;assert(music_scene_upload_part(NULL,canvas));solid_style=CC_MUSIC_STYLE;
    // A local illustrative visual still: native masks, artificial amplitude
    // values only, not an audio recording or console screenshot.
    if(argc>1){
        music_preview_box=(Rect){0};music_preview_palette=NULL;
        prefs=cc_music_defaults();prefs.speed=CC_MUSIC_SPEED_FAST;prefs.rainbow=1;prefs.transparency=88;prefs.reactive_intensity=60;
        fill(CC_MUSIC_BG_MARK);current_theme=2;
        mock_card(home_hero_box(true),0x92b5cbff);
        for(unsigned i=0;i<HOME_TILES;++i)mock_card(home_tile_box(true,i),0x789db0ff);
        real_levels[0]=88;real_levels[1]=67;real_levels[2]=92;real_levels[3]=55;
        real_levels[4]=76;real_levels[5]=40;real_levels[6]=64;real_levels[7]=24;
        assert(music_scene_upload_part(NULL,canvas));music_frame_begin(1500);compose(&tv,texture,&v,1500);
        FILE *f=fopen(argv[1],"wb");assert(f);
        for(size_t i=0;i<WIDTH*HEIGHT;++i){uint32_t p=tv.pixels[i];unsigned char rgba[]={p>>24,p>>16,p>>8,255};assert(fwrite(rgba,1,4,f)==4);}
        fclose(f);
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8')
 exe=p/('check.exe' if os.name=='nt' else 'check')
 cmd=['cl','/nologo','/std:c11','/O2','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-O2','-I'+str(root),'check.c','-o',str(exe)]
 subprocess.run(cmd,cwd=p,check=True)
 args=[str(exe)]
 if len(sys.argv)>1:args.append(str(Path(sys.argv[1]).resolve()))
 subprocess.run(args,cwd=p,check=True)
print('Music: exact native glass/tint/footer masks, one spectrum frame, dirty scroll upload, anchored workspace slices, real isolated preview, rainbow/count/height, overlay/silence/mute/reduced and renderer fallback passed.')

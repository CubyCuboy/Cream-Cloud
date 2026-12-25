"""Now Playing only reacts to committed track revisions; real overlay geometry."""
from pathlib import Path
import os, re, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
main=(root/"main.c").read_text(encoding="utf-8")
notch_route=main[main.index("        if(view.now_playing&&external_nunchuk_notch"):main.index("        if(view.now_playing){",main.index("        if(view.now_playing&&external_nunchuk_notch"))]
source=r"""
#include "now_playing_state.h"
#include <assert.h>
#define VPAD_BUTTON_MINUS 32u
#define UI_NONE -1
typedef struct { bool now_playing, expansion, content; NowPlayingState now_music; } RouteView;
static bool ui_dock_allows_expansion(void){return true;}
static bool ui_dock_has_content(RouteView *v){return v->content;}
static unsigned route(RouteView *v,bool external_nunchuk_notch,unsigned buttons){
 RouteView view=*v;bool dirty=false;int hit=123;
"""+notch_route+r"""
 *v=view;
 if(dirty)assert(hit==UI_NONE);
 return buttons;
}
int main(void){
 RouteView view={.now_playing=true,.content=true};
 assert(route(&view,true,VPAD_BUTTON_MINUS)==VPAD_BUTTON_MINUS&&!view.now_playing);
 view.now_playing=true;view.now_music.drag=1;assert(route(&view,true,VPAD_BUTTON_MINUS)==VPAD_BUTTON_MINUS&&view.now_playing);
 view.now_music.drag=0;view.content=false;assert(route(&view,true,VPAD_BUTTON_MINUS)==VPAD_BUTTON_MINUS&&view.now_playing);
 view.content=true;assert(route(&view,false,VPAD_BUTTON_MINUS)==VPAD_BUTTON_MINUS&&view.now_playing);
    NowPlayingState s={0}; bool open=false;
    assert(!np_observe(&s,&open,1,true,true,100)); assert(!np_visible(&s,100));
    assert(np_observe(&s,&open,2,true,true,1000));
    assert(np_visible(&s,1000) && np_toast_x(&s,1000,false)==854);
    assert(np_toast_x(&s,1180,false)==(854-16-NP_W) && np_toast_x(&s,1100,true)==(854-16-NP_W));
    NpPaintedToast painted={{700,NP_TOAST_Y,NP_W,NP_H},s.revision,s.since,true};
    assert(np_painted_hit(&painted,&s,700,80)&&np_painted_hit(&painted,&s,853,80));
    assert(!np_painted_hit(&painted,&s,699,80)&&!np_painted_hit(&painted,&s,854,80));
    assert(!np_painted_hit(&painted,&s,720,73)&&!np_painted_hit(&painted,&s,720,170));
    painted.revision--;assert(!np_painted_hit(&painted,&s,710,80));painted.revision++;
    painted.painted=false;assert(!np_painted_hit(&painted,&s,710,80));
    NpContact t={0},ir={0};bool activate=false;
    assert(np_contact(&t,true,true,true,&activate)&&activate);
    /* Toast moved/closed mid-press: never release onto the Cloud behind it. */
    assert(np_contact(&t,false,true,false,&activate)&&!activate);
    assert(np_contact(&t,false,false,false,&activate)&&!activate);
    assert(!np_contact(&t,false,false,false,&activate)&&!activate);
    assert(!np_contact(&t,true,true,false,&activate)&&!activate);
    /* Independent Remote latch drains hold/release; one click only. */
    assert(np_contact(&ir,true,true,true,&activate)&&activate);
    assert(np_contact(&ir,true,true,true,&activate)&&!activate);
    assert(np_contact(&ir,false,false,false,&activate)&&!activate);
    assert(!np_contact(&ir,true,true,false,&activate)&&!activate);
    np_open(&s,1200,false);open=true;
    assert(!np_visible(&s,1200));NpBox a=np_modal_box(&s,1200,false),b=np_modal_box(&s,1380,false);
    assert(a.w==NP_W&&a.x==(854-16-NP_W)&&b.x==NP_LEFT&&b.y==NP_TOP&&b.w==NP_RIGHT-NP_LEFT);
    assert(np_contains(np_control(0),np_control(0).x+4,np_control(0).y+4)&&!np_contains(np_control(1),np_control(0).x+4,np_control(0).y+4));
    assert(np_percent(-1,NP_SLIDER_X,NP_SLIDER_W)==0&&np_percent(1000,NP_SLIDER_X,NP_SLIDER_W)==100);
    assert(np_observe(&s,&open,3,true,true,1500)&&open&&!np_visible(&s,1500));
    assert(np_observe(&s,&open,4,true,false,1600)&&!open&&!np_visible(&s,1600));
    assert(!np_observe(&s,&open,4,true,true,1700)&&!np_visible(&s,1700));
    assert(np_observe(&s,&open,5,true,true,2000));assert(np_visible(&s,5399));
    assert(np_observe(&s,&open,5,true,true,5400)&&!np_visible(&s,5400));
    NpBox c=np_close_box();assert(c.x>=NP_LEFT&&c.x<NP_LEFT+40&&c.y+c.h<NP_BOTTOM&&c.y>np_control(4).y+np_control(4).h);
    NpBox art=np_album_box();assert(art.w==226&&art.h==226&&art.x>=NP_LEFT&&art.y>=NP_TOP);
    for(unsigned i=0;i<NP_CONTROL_COUNT;++i){NpBox r=np_control(i);assert(r.x>=NP_LEFT&&r.x+r.w<=NP_RIGHT&&r.y>=NP_TOP&&r.y+r.h<=NP_BOTTOM&&!np_contains(c,r.x,r.y));
        assert(r.x>=art.x+art.w||r.y>=art.y+art.h);
        for(unsigned j=0;j<i;++j){NpBox q=np_control(j);assert(r.x+r.w<=q.x||q.x+q.w<=r.x||r.y+r.h<=q.y||q.y+q.h<=r.y);}
    }
    assert(np_vertical(NP_PLAY,-1,true)==NP_VOLUME&&np_vertical(NP_VOLUME,-1,true)==NP_SEEK);
    assert(np_vertical(NP_VOLUME,-1,false)==NP_VOLUME&&np_transport_step(NP_NEXT,1)==NP_REPEAT&&np_transport_step(NP_REPEAT,1)==NP_ORDER&&np_transport_step(NP_ORDER,1)==NP_PREV);
    assert(np_transport_step(NP_ORDER,-1)==NP_REPEAT&&!np_transport(NP_MUTE));
    assert(np_vertical(NP_PREV,-1,true)==NP_MUTE&&np_vertical(NP_MUTE,1,true)==NP_PREV);
    assert(np_vertical(NP_MUTE,-1,true)==NP_SEEK&&np_vertical(NP_SEEK,1,true)==NP_VOLUME);
    NpBox speaker=np_control(NP_MUTE);NpBox volume=np_control(NP_VOLUME);
    assert(speaker.x+speaker.w<volume.x&&speaker.y==volume.y);
    NpBox rail=np_slider_track(NP_VOLUME);
    assert(speaker.w>=150&&speaker.w-45>=100&&rail.w>=260&&rail.x>=volume.x);
    assert(rail.x+rail.w+12<=volume.x+volume.w&&volume.x+volume.w<NP_VOLUME_PCT_X);
    assert(NP_VOLUME_PCT_X+NP_VOLUME_PCT_W<NP_RIGHT&&NP_VOLUME_PCT_W>=66);
    NowPlayingState wait={0};bool wait_open=false;
    assert(!np_observe_art(&wait,&wait_open,1,true,true,false,1));
    assert(np_observe_art(&wait,&wait_open,2,true,true,true,10)&&!np_visible(&wait,10));
    assert(!np_observe_art(&wait,&wait_open,2,true,true,true,10+NP_ART_WAIT_MS-1));
    assert(np_observe_art(&wait,&wait_open,2,true,true,false,10+NP_ART_WAIT_MS)&&np_visible(&wait,10+NP_ART_WAIT_MS));
    assert(np_observe_art(&wait,&wait_open,3,true,true,true,2000)&&!np_visible(&wait,2000));
    assert(!np_observe_art(&wait,&wait_open,3,true,true,true,2000+NP_ART_WAIT_MS-1));
    assert(np_observe_art(&wait,&wait_open,3,true,true,true,2000+NP_ART_WAIT_MS)&&np_visible(&wait,2000+NP_ART_WAIT_MS));
    assert(np_observe_art(&wait,&wait_open,4,true,true,true,5000)&&!np_visible(&wait,5000));
    np_open(&wait,5100,true);wait_open=true;
    assert(!np_observe_art(&wait,&wait_open,4,true,true,false,5200)&&wait_open&&!np_visible(&wait,5200));
    NowPlayingState late={0};bool late_open=false;
    assert(!np_observe_art_ready(&late,&late_open,1,true,true,false,false,1));
    assert(np_observe_art_ready(&late,&late_open,2,true,true,true,false,100));
    assert(np_observe_art_ready(&late,&late_open,2,true,true,true,false,2100)&&late.late_art_wait);
    assert(np_observe_art_ready(&late,&late_open,2,true,true,true,false,5600)&&!np_visible(&late,5600));
    assert(np_observe_art_ready(&late,&late_open,2,true,true,false,true,7000)&&np_visible(&late,7000)&&!late.late_art_wait);
    assert(!np_observe_art_ready(&late,&late_open,2,true,true,false,true,7100)); // once only
    assert(np_observe_art_ready(&late,&late_open,3,true,true,true,false,8000));
    assert(np_observe_art_ready(&late,&late_open,3,true,true,true,false,10000)&&late.late_art_wait);
    assert(np_observe_art_ready(&late,&late_open,3,true,true,true,false,14000)&&!np_visible(&late,14000));
    assert(!np_observe_art_ready(&late,&late_open,3,true,true,false,false,15000)&&!np_visible(&late,15000)); // missing art no repeat

    assert(np_hit_control(speaker.x+8,speaker.y+15,true)==NP_MUTE);
    assert(np_hit_control(volume.x+5,volume.y+15,true)==NP_VOLUME);
    assert(np_hit_control(NP_SLIDER_X,NP_SEEK_Y,false)==NP_CONTROL_COUNT);
    for(unsigned i=0;i<NP_CONTROL_COUNT;++i){
        NpBox r=np_control(i);
        for(int y=r.y;y<r.y+r.h;++y)for(int x=r.x;x<r.x+r.w;++x)assert(np_hit_control(x,y,true)==i);
    }
    NpBox order=np_order_box(16);assert(order.y+order.h<=np_control(NP_ORDER).y);
    for(unsigned i=0;i<3;++i){NpBox row=np_order_row(i,16);assert(np_contains(order,row.x,row.y)&&np_contains(order,row.x+row.w-1,row.y+row.h-1));}
    np_open(&s,5500,true);assert(!np_visible(&s,5500)&&np_modal_box(&s,5500,true).x==NP_LEFT);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/"np.c").write_text(source)
    cl=shutil.which("cl")
    if cl:
        exe=p/"np.exe";subprocess.run([cl,"/nologo","/std:c11",f"/I{root}",str(p/"np.c"),f"/Fe{exe}"],cwd=p,check=True)
    else:
        cc=shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        assert cc
        exe=p/"np.exe";subprocess.run([cc,"-std=c11","-I",str(root),str(p/"np.c"),"-o",str(exe)],cwd=p,check=True)
    subprocess.run([str(exe)],check=True)
ui=(root/"now_playing_ui.inc").read_text(encoding="utf-8-sig")
main=(root/"main.c").read_text(encoding="utf-8")
assert "SDL_UpdateTexture" in ui and "np_tile_generation" in ui
assert "audio_music_timeline" in ui and "audio_music_seek" in main
assert "audio_music_revision()" in main and "np_observe" in main
assert "audio_now_playing_enabled()" in ui and "np_blur_region" in ui and "audio_music_artist()" in ui
assert "shortcut_id((Rect){c.x,c.y,c.w,c.h},CC_TX_B_BACK_0208)" in ui
assert "audio_music_art_toast" in ui and "np_art(np_rect(np_album_box()),art,w,h)" in ui
assert "np_modal_surface_art_revision" in ui and "np_identity();" in ui
assert "draw_player_control(np_rect(np_control(NP_REPEAT))" in ui and "player_order_button(np_rect(np_control(NP_ORDER))" in ui
assert "audio_toggle_music_loop()" in main and "UI_NOW_ORDER_ROW0" in main and "audio_toggle_music_silence()" in main
main_touch=main[main.index("static NpContact np_pad_contact"):main.index("const bool slider_touch=audio_slider_contact")]
assert "ui_now_playing_toast_at" in main_touch and "ui_scroll_abort(1)" in main_touch and "np_pad_activate?ui_touch" in main_touch
main_ir=main[main.index("static NpContact np_remote_contact"):main.index("if(remote_drawer.began",main.index("static NpContact np_remote_contact"))]
assert "ui_now_playing_toast_at" in main_ir and "ui_scroll_abort(2)" in main_ir and "np_remote_activate?ui_touch" in main_ir
assert "np_painted_hit(&np_painted" in ui and "np_painted=(NpPaintedToast)" in ui
# Build the actual settled-player hit routing and main-loop input block with
# real audio preference and mute/gain functions. Hardware calls and media
# transitions are stubbed: no library files, audio playback or SD writes.
touch=ui[ui.index("static int np_touch("):]
start=main.index("            if(ready&&pointer&&!n->drag")
drag=main[start:main.index("            if(hit==UI_NOW_CLOSE",start)]
start=main.index("                unsigned f=n->focus;",start)
actions=main[start:main.index("            }\n            hit=UI_NONE;buttons=0;goto update_input_finished;",start)]
audio=(root/"audio.c").read_text(encoding="utf8")
levels=audio[audio.index("int audio_level(unsigned kind)"):audio.index("bool audio_adjust(",audio.index("int audio_level(unsigned kind)"))]
silence=audio[audio.index("void audio_toggle_music_silence(void)"):audio.index("static bool music_restart(",audio.index("void audio_toggle_music_silence(void)"))]
h=(root/"ui.h").read_text(encoding="utf8")
ids=h[h.index("enum { UI_NOW_OPEN="):h.index("};",h.index("enum { UI_NOW_OPEN="))+2]
route=r"""
#include "now_playing_state.h"
#include <stdio.h>
#include <stddef.h>
#include <assert.h>
#define UI_NONE -1
#define MUSIC_ORDER_COUNT 3
"""+ids+r"""
enum { VPAD_BUTTON_A=1,VPAD_BUTTON_B=2,VPAD_BUTTON_X=4,VPAD_BUTTON_Y=8,
       VPAD_BUTTON_UP=16,VPAD_BUTTON_DOWN=32,VPAD_BUTTON_LEFT=64,VPAD_BUTTON_RIGHT=128,
       VPAD_BUTTON_L=256,VPAD_BUTTON_R=512,VPAD_BUTTON_ZR=1024 };
typedef NpBox Rect;
typedef struct {NowPlayingState now_music;bool now_playing,wiimote_control;} UiView;
static bool has_timeline=true;
static unsigned seek_n,skip_n,loop_n,play_n,stored;
static uint32_t seek_target;
static int levels[]={65,100,100},device;
static bool music_silenced;
static char mount_path[1]={0};
static uint64_t np_time(void){return 200;}
static bool ui_notice_reduced_motion(void){return false;}
static int np_order_offset(const UiView *v,uint64_t now){(void)v;(void)now;return 0;}
static Rect np_rect(NpBox b){return b;}
static bool contains(Rect r,int x,int y){return np_contains(r,x,y);}
static bool ui_now_playing_toast_at(const UiView *v,int x,int y){(void)v;(void)x;(void)y;return false;}
static bool audio_music_timeline(uint32_t *p,uint32_t *d){if(p)*p=32000;if(d)*d=100000;return has_timeline;}
static void audio_skip_track(int n){assert(n==1||n==-1);++skip_n;}
static void audio_toggle_music(void){++play_n;}
static void audio_toggle_music_loop(void){++loop_n;}
static void audio_music_seek(uint32_t v){++seek_n;seek_target=v;}
static bool audio_has_tracks(void){return true;}
static void SDL_LockAudioDevice(int d){(void)d;}
static void SDL_UnlockAudioDevice(int d){(void)d;}
static void save_playback_preferences(void){++stored;}
static void audio_path(char *out,const char *name){(void)name;*out=0;}
"""+levels+silence+touch+r"""
typedef struct {int x,y; bool held,visible,clicked;} IRStub;
static unsigned input(UiView *p,unsigned buttons,int hit,bool touching,bool clicked,int px,int py,bool remote){
 UiView view=*p;NowPlayingState *n=&view.now_music;bool dirty=false,ready=true;
 const bool pointer_touch=touching&&!remote,pointer_ir=touching&&remote;
 const bool pointer=touching,fresh_touch=clicked&&!remote,pad_sample=true;
 IRStub ir={px,py,remote&&touching,remote&&touching,remote&&clicked};
 uint32_t pos=0,dur=0;bool timeline=audio_music_timeline(&pos,&dur)&&dur;
"""+drag+actions+r"""
update_input_finished:
 *p=view;return dirty;
}
static int hit_at(UiView *v,unsigned i){
 NpBox r=np_control(i);return np_touch(v,r.x+4,r.y+r.h/2);
}
int main(void){
 UiView v={.now_playing=true};np_open(&v.now_music,1,false);
 NpBox speaker=np_control(NP_MUTE),gain=np_control(NP_VOLUME);
 // Actual touch hit, including the earlier mute button's obsolete position:
 // that position is now repeat, never another mute control.
 assert(hit_at(&v,NP_MUTE)==UI_NOW_MUTE&&hit_at(&v,NP_VOLUME)==UI_NOW_VOLUME);
 assert(np_touch(&v,speaker.x+speaker.w+1,291)==UI_NONE);
 assert(np_touch(&v,400,368)==UI_NOW_NEXT&&np_touch(&v,470,368)==UI_NOW_REPEAT);
 // Touch/select icon toggles only the silence flag; a held touch or release
 // cannot retarget the slider, and subsequent unmute restores exact gain.
 for(int remote=0;remote<2;++remote){
    int x=speaker.x+12,y=speaker.y+11;
    assert(input(&v,0,np_touch(&v,x,y),true,true,x,y,remote));
    assert(music_silenced&&audio_level(0)==65&&v.now_music.focus==NP_MUTE&&!v.now_music.drag);
    input(&v,0,UI_NONE,true,false,gain.x+100,gain.y,remote);
    input(&v,0,UI_NONE,false,false,x,y,remote);
    assert(music_silenced&&audio_level(0)==65);
    input(&v,0,np_touch(&v,x,y),true,true,x,y,remote);
    input(&v,0,UI_NONE,false,false,x,y,remote);
    assert(!music_silenced&&audio_level(0)==65);
 }
 // D-pad + A uses the SAME icon; right moves to slider without a gain
 // change or seeking. Up/down preserve reachability with no elapsed time.
 v.now_music.focus=NP_PREV;
 input(&v,VPAD_BUTTON_UP,UI_NONE,false,false,0,0,false);
 assert(v.now_music.focus==NP_MUTE);
 input(&v,VPAD_BUTTON_A,UI_NONE,false,false,0,0,false);
 assert(music_silenced&&audio_level(0)==65);
 input(&v,VPAD_BUTTON_LEFT,UI_NONE,false,false,0,0,false);
 assert(v.now_music.focus==NP_MUTE&&seek_n==0);
 input(&v,VPAD_BUTTON_RIGHT,UI_NONE,false,false,0,0,false);
 assert(v.now_music.focus==NP_VOLUME&&audio_level(0)==65&&music_silenced);
 input(&v,VPAD_BUTTON_RIGHT,UI_NONE,false,false,0,0,false);
 assert(audio_level(0)==70&&!music_silenced); // raising gain unmutes
 input(&v,VPAD_BUTTON_DOWN,UI_NONE,false,false,0,0,false);
 assert(v.now_music.focus==NP_PLAY);
 // An actual drag on the distinct bar adjusts gain, including via Remote,
 // not silence. It remains captured until release even over the speaker.
 for(int remote=0;remote<2;++remote){
    int x=NP_VOLUME_X+(NP_VOLUME_W+1)/2,y=NP_VOLUME_Y;
    input(&v,0,np_touch(&v,x,y),true,true,x,y,remote);
    assert(v.now_music.drag==1&&v.now_music.focus==NP_VOLUME&&audio_level(0)==50&&!music_silenced);
    input(&v,0,UI_NONE,true,false,speaker.x+2,y,remote);
    assert(v.now_music.drag==1&&audio_level(0)==0&&!music_silenced);
    input(&v,0,UI_NONE,false,false,0,0,remote);
    assert(!v.now_music.drag&&!music_silenced);
 }
 has_timeline=false;v.now_music.focus=NP_PREV;
 input(&v,VPAD_BUTTON_UP,UI_NONE,false,false,0,0,false);
 assert(v.now_music.focus==NP_MUTE&&hit_at(&v,NP_SEEK)==UI_NONE);
 input(&v,VPAD_BUTTON_UP,UI_NONE,false,false,0,0,false);
 assert(v.now_music.focus==NP_MUTE&&seek_n==0);
 assert(!skip_n&&!loop_n&&!play_n&&stored==6);
 // Modal order chooser exclusively owns its rows; underlying icon and
 // slider must not leak actions while that chooser is fully shown.
 v.now_music.order_phase=1;
 assert(np_touch(&v,speaker.x+5,speaker.y+5)==UI_NONE);
 assert(np_touch(&v,np_order_row(2,0).x+5,np_order_row(2,0).y+5)==UI_NOW_ORDER_ROW0-2);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/"route.c").write_text(route,"utf8")
    exe=p/"route.exe"
    cmd=[shutil.which("cl"),"/nologo","/std:c11",f"/I{root}","route.c",f"/Fe{exe}"] if shutil.which("cl") else [shutil.which("cc"),"-std=c11",f"-I{root}","route.c","-o",str(exe)]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(exe)],cwd=p,check=True)
assert "silent?ICON_SPEAKER_OFF:ICON_SPEAKER" in ui and "np_hit_control" in touch
# Check the complete localized label and largest percentage at the actual
# native body font size; never rely on fit_label truncating them.
catalog=(root/"localization_catalog.inc").read_text("utf8")
labels=re.search(r'CC_ITEM\(CC_TX_NOW_VOLUME, \d+, "([^"]+)", "([^"]+)"\)',catalog).groups()
try:
 from PIL import ImageFont
 for face in [Path(os.environ.get("WINDIR","/none"))/"Fonts"/"segoeui.ttf",Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")]:
  if face.exists():
   font=ImageFont.truetype(str(face),16)
   assert max(font.getlength(text) for text in labels)<109 and font.getlength("100%")<70
except ImportError:
 pass

assert "draw_player_control(np_rect(np_control(NP_MUTE))" not in ui

# Exercise the actual O(N) blur against the old naive convolution; no audio or
# texture backend in this fixture.
blur=ui[ui.index("static void np_accumulate"):ui.index("static void np_surface")]
blur_src=r"""
#include "now_playing_state.h"
#include <assert.h>
#include <stddef.h>
#define WIDTH 854
#define HEIGHT 480
static uint32_t np_blur_h[NP_W*NP_H],np_blur[NP_W*NP_H];
static unsigned reads;
static int np_bound(int v,int hi){return v<0?0:v>hi?hi:v;}
static uint32_t color(int x,int y){return (uint32_t)((x*7+y*3)&255)<<24|(uint32_t)((x*5+y*11)&255)<<16|(uint32_t)((x*13+y)&255)<<8|255u;}
static uint32_t np_pixel(int x,int y){assert(x>=0&&x<WIDTH&&y>=0&&y<HEIGHT);reads++;return color(x,y);}
"""+blur+r"""
static uint32_t reference(int left,int top,int x,int y){
 int r=0,g=0,b=0;
 for(int j=-5;j<=5;j++){
   int r0=0,g0=0,b0=0;
   for(int i=-5;i<=5;i++)np_accumulate(color(np_bound(left+x+i,WIDTH-1),np_bound(top+np_bound(y+j,NP_H-1),HEIGHT-1)),1,&r0,&g0,&b0);
   r+=r0/11;g+=g0/11;b+=b0/11;
 }
 return np_average(r,g,b);
}
int main(void){
 const int x=854-16-NP_W,y=NP_TOAST_Y;
 np_blur_region(x,y);
 assert(reads<NP_W*NP_H*3);
 for(int j=0;j<NP_H;j+=3)for(int i=0;i<NP_W;i+=3)assert(np_blur[j*NP_W+i]==reference(x,y,i,j));
 assert(np_blur[NP_W*NP_H-1]==reference(x,y,NP_W-1,NP_H-1));
 return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/"blur.c").write_text(blur_src,"utf8")
 exe=p/"blur.exe";cmd=[shutil.which("cl"),"/nologo","/std:c11",f"/I{root}","blur.c",f"/Fe{exe}"] if shutil.which("cl") else [shutil.which("cc"),"-std=c11",f"-I{root}","blur.c","-o",str(exe)]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(exe)],check=True)
print("Now Playing: revision, exact painted hit, touch/IR drain, real cached blur, seek and volume pass.")

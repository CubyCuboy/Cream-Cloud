"""Actual Rockola reveal: native texture slices, fixed notch, reverse and dispatch."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8');m=(root/'main.c').read_text('utf8')
a=u.index('    if(transition_local==ROCKOLA_TRANSITION){',u.index('static unsigned copy_scene('))
branch=u[a:u.index('    if(transition_local==3 || transition_local==4',a)]
assert 'workspace_transition_source(rockola_zone,rockola_interrupt)' in u
assert 'rockola_changed)redraw=true' in u
assert 'if(rockola_settled){transition_start=0;workspace_snapshot_valid=false;redraw=true;}' in u
assert 'ws_repaint(rockola_inflight,rockola_safe&&!rockola_changed,rockola_safe,visual_elapsed,WS_SLIDE_MS,redraw,&rockola_entry_pending)' in u
assert 'if(ui_rockola_transition_active())return UI_NONE;' in u
assert 'if(ui_rockola_transition_active()){buttons&=VPAD_BUTTON_B;hit=UI_NONE;}' in m
assert '!ui_rockola_transition_active()?SC_ROCKOLA:SC_NONE' in u
assert 'rockola_motion?view->rest_rockola:' in u
code=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "workspace_slide.h"
typedef WsRect SDL_Rect;typedef int SDL_Texture,SDL_Renderer;
enum {ROCKOLA_TRANSITION=18,W=854,H=480};
static int transition_local=ROCKOLA_TRANSITION,transition_direction=1;
static WsRect workspace_transition_zone={0,49,W,H-49};
static uint32_t old[W*H],fresh[W*H],painted[W*H],frozen[W*H],third[W*H];
static SDL_Texture old_tex=1,new_tex=2;
static unsigned copies;
static void music_scene_copy(SDL_Renderer*out,SDL_Texture*t,const SDL_Rect*from,const SDL_Rect*to){
    (void)out;const uint32_t *p=*t==1?old:fresh;++copies;
    if(!from){assert(!to);memcpy(painted,p,sizeof painted);return;}
    assert(from->w==to->w&&from->h==to->h&&from->h>0);
    assert(from->y>=49&&to->y>=49&&from->y+from->h<=H&&to->y+to->h<=H);
    for(int y=0;y<from->h;++y)memcpy(painted+(to->y+y)*W+to->x,p+(from->y+y)*W+from->x,from->w*4);
}
static unsigned compose(unsigned elapsed){
    SDL_Renderer *renderer=NULL;SDL_Texture *texture=&new_tex,*previous_texture=&old_tex;copies=0;
'''+branch+r'''
    return 0;
}
static void init(void){
 for(int y=0;y<H;++y)for(int x=0;x<W;++x){
    old[y*W+x]=0x10000000u|(y<<10)|x;fresh[y*W+x]=0x20000000u|(y<<10)|x;
    third[y*W+x]=0x30000000u|(y<<10)|x;
 }
}
int main(void){
 for(int dir=-1;dir<=1;dir+=2){
    init();transition_direction=dir;
    for(unsigned ms=0;ms<=WS_SLIDE_MS;++ms){
        WsSlideFrame f=ws_slide_frame(workspace_transition_zone,dir,ms);
        unsigned n=compose(ms);assert(n==copies&&n<=3);
        assert(!memcmp(painted,old,49*W*4));
        memcpy(frozen,old,sizeof frozen);
        ws_freeze_slide(frozen,fresh,W,workspace_transition_zone,dir,ms);
        assert(!memcmp(painted,frozen,sizeof painted));
        if(!ms)assert(!memcmp(old,painted,sizeof old));
        if(ms==WS_SLIDE_MS)assert(!memcmp(painted+49*W,fresh+49*W,(H-49)*W*4));
    }
    compose(73);memcpy(frozen,painted,sizeof frozen);
    ws_freeze_slide(old,fresh,W,workspace_transition_zone,dir,73);
    assert(!memcmp(old,frozen,sizeof old));
    memcpy(fresh,third,sizeof fresh);transition_direction=-dir;compose(0);
    assert(!memcmp(painted,frozen,sizeof painted)); /* no jump on reversal */
 }
 bool pending=false;
 assert(!ws_repaint(true,true,true,130,WS_SLIDE_MS,true,&pending)&&pending);
 assert(ws_repaint(true,true,true,WS_SLIDE_MS,WS_SLIDE_MS,false,&pending)&&!pending);
 puts("Rockola: exact 220 ms native body slide, fixed notch, no endpoint jump on reversal, deferred repaint and input ownership.");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.c').write_text(code,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/O2','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-O2','-std=c11','-I'+str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

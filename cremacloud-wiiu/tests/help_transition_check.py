"""FAQ's real immutable GPU body transition: exact crop, blend restoration, coalesced redraw and input ownership."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8'); inp=(root/'help_input.inc').read_text('utf8')
assert 'const bool help_move=cc_help_scene_changed(' in u
assert 'kind=search_changed?SEARCH_RESULTS_TRANSITION:' in u
assert 'if(kind==HELP_PAGE_TRANSITION&&!help_safe)wanted=false;' in u
assert '!layout_change&&!reset_output&&!(notch_options&NOTCH_REDUCE_MOTION)' in u
assert 'ws_repaint(help_inflight,help_safe&&same_route,help_safe,visual_elapsed,HELP_PAGE_MS,redraw,&help_entry_pending)' in u
assert 'if(help_inflight&&(!help_safe||!same_route||visual_elapsed>=HELP_PAGE_MS)){transition_start=0;redraw=true;}' in u
assert 'ui_help_transition_active()&&view.settings_open&&!view.queue_open&&!view.alerts_modal' in inp
assert 'if(transition_local==HELP_PAGE_TRANSITION)return y>=DOCK_TOP;' in u
assert 'if(cloud_entry_started||workspace_entry_started)transition_start=OSGetSystemTime();' in u
assert '||kind==HELP_PAGE_TRANSITION;' in u
# Real crossfade branch (all existing kinds remain unchanged).
a=u.index('    if(transition_local==2 || transition_local==4 || transition_local==5 ||')
b=u.index('    if(shift>=zone.w)',a)
paint=u[a:b]
assert 'HELP_PAGE_TRANSITION' in paint
zone=u[u.index('    if(transition_local==HELP_PAGE_TRANSITION)zone='):u.index('\n',u.index('    if(transition_local==HELP_PAGE_TRANSITION)zone='))]
source=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "help_catalog.h"
#include "workspace_slide.h"
enum {WIDTH=854,HEIGHT=480,DOCK_TOP=49,SEARCH_RESULTS_TRANSITION=19,HELP_PAGE_TRANSITION=20,HELP_PAGE_MS=180,SDL_BLENDMODE_NONE=0,SDL_BLENDMODE_BLEND=1};
typedef int SDL_Renderer,SDL_BlendMode;
typedef uint8_t Uint8;
typedef struct {int x,y,w,h;} SDL_Rect;
typedef struct {unsigned alpha;int blend;} SDL_Texture;
static unsigned transition_local=HELP_PAGE_TRANSITION;
static SDL_Texture fresh={255,0},old={173,8};static unsigned calls,shown;
static SDL_Rect rect;
static void SDL_GetTextureBlendMode(SDL_Texture*t,SDL_BlendMode*m){*m=t->blend;}
static void SDL_GetTextureAlphaMod(SDL_Texture*t,Uint8*a){*a=t->alpha;}
static void SDL_SetTextureBlendMode(SDL_Texture*t,SDL_BlendMode m){t->blend=m;}
static void SDL_SetTextureAlphaMod(SDL_Texture*t,Uint8 a){t->alpha=a;}
static void music_scene_copy(SDL_Renderer*r,SDL_Texture*t,const SDL_Rect*src,const SDL_Rect*dst){
 (void)r;assert(calls<2);
 if(calls==0)assert(t==&fresh&&!src&&!dst);
 else {assert(t==&old&&src&&dst&&t->blend==SDL_BLENDMODE_BLEND&&!memcmp(src,dst,sizeof(*src)));rect=*src;shown=t->alpha;}
 ++calls;
}
static unsigned frame(unsigned elapsed){
 SDL_Renderer *renderer=NULL;SDL_Texture *texture=&fresh,*previous_texture=&old;calls=0;
 float t=(float)(HELP_PAGE_MS-elapsed)/HELP_PAGE_MS;SDL_Rect zone={0};
'''+zone+'\n'+paint+r'''
 return 0;
}
int main(void){
 unsigned last=255;
 for(unsigned t=0;t<=HELP_PAGE_MS;t++){
  assert(frame(t)==2&&calls==2&&rect.x==0&&rect.y==DOCK_TOP&&rect.w==WIDTH&&rect.h==HEIGHT-DOCK_TOP);
  assert(shown<=last&&old.alpha==173&&old.blend==8);last=shown;
 }
 assert(last==0);
 bool pending=false;
 assert(!ws_repaint(true,true,true,5,HELP_PAGE_MS,true,&pending)&&pending);
 assert(!ws_repaint(true,true,true,179,HELP_PAGE_MS,false,&pending)&&pending);
 assert(ws_repaint(true,true,true,180,HELP_PAGE_MS,false,&pending)&&!pending);
 CcHelpState s={0};size_t focus=cc_help_scene_focus(&s,162);
 s.focus=3;assert(!cc_help_scene_changed(162,162,cc_help_scene_focus(&s,162),focus));
 s.page=1;assert(cc_help_scene_changed(162,162,cc_help_scene_focus(&s,162),focus));
 s=(CcHelpState){.title_only=true};assert(cc_help_scene_changed(162,162,cc_help_scene_focus(&s,162),focus));
 s=(CcHelpState){.category=1};assert(cc_help_scene_changed(162,162,cc_help_scene_focus(&s,162),focus));
 s.article=17;focus=cc_help_scene_focus(&s,163);s.step_page=4;assert(cc_help_scene_changed(163,163,cc_help_scene_focus(&s,163),focus));
 assert(cc_help_scene_changed(165,163,cc_help_scene_focus(&s,165),focus));
 assert(cc_help_scene_changed(163,165,focus,cc_help_scene_focus(&s,165)));
 assert(!cc_help_scene_changed(164,162,0,0)&&!cc_help_scene_changed(162,164,0,0));
 assert(cc_help_scene_changed(162,67,0,0)&&cc_help_scene_changed(67,162,0,0));
 assert(!cc_help_scene_changed(3,4,0,0)&&!cc_help_scene_changed(50,162,0,0));
 puts("FAQ 180ms native body dissolve, immutable crop/opacity, held redraw, exact page keys and independent keyboard passed.");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(source,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

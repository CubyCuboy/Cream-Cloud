"""Exercise gesture/output arbitration, capture/restore and the actual completion logger."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text("utf8")
health=(root/"runtime_health.c").read_text("utf8")
def section(s,a,b):
    p=s.index(a);return s[p:s.index(b,p)]
schedule=ui[ui.index("bool ui_scroll_draw_due("):]
body=schedule[:schedule.index("void ui_scroll_did_draw")]+schedule[schedule.index("void ui_scroll_did_draw"):].split("\n}",1)[0]+"\n}\n"
snap=section(ui,"static void scroll_tile_copy(","static Rect sc_cached_begin(int kind")
stats=section(health,"static struct {unsigned scope,input,n,moved,partial;","void cc_runtime_event(")
source="""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "kinetic_scroll.h"
typedef struct{int x,y,w,h;}Rect;
enum{WIDTH=854,HEIGHT=480,LOG_LINE=208};
static uint32_t canvas[WIDTH*HEIGHT],reference[WIDTH*HEIGHT],store[WIDTH*HEIGHT];
enum {SC_SETTINGS=1,SC_GALLERY,SC_DOCK_PEER,SC_DOCK_TX,SC_ROCKOLA};
static struct {uint32_t *bg;size_t cap,count,rejected;Rect r,back;int owner,ctx;unsigned birth;bool valid;} scroll_tile;
static unsigned OSGetSystemTime(void){return 111;}
#define OSTicksToMilliseconds(v) (v)
static int sc_owner,sc_output_px,pos;static bool moving=true;
static uint64_t sc_deadline30;static CcScrollPacing sc_pacing;
static int sc_pos(void){return pos;}
static bool sc_moving(void){return moving;}
static char log_line[LOG_LINE];static bool running=true;
static void enqueue(const char *s){snprintf(log_line,sizeof(log_line),"%s",s);}
"""+snap+body+stats+r"""
int main(void){
  /* A pointer-only/steam present must not consume the next list deadline.
     Both types of controller share these exact production entry points. */
  for(int fast=0;fast<2;fast++)for(int pointer=1;pointer<=2;pointer++){
    sc_owner=1;sc_output_px=0;pos=0;sc_deadline30=0;sc_pacing=(CcScrollPacing){.fast=fast};
    unsigned delivered=0,repeats=0;
    for(uint64_t ms=0;ms<1000;ms++){
      if(ms%17==1)pos+=pointer;
      if(ui_scroll_draw_due(ms)){
        ui_scroll_did_draw(ms);++delivered;
      }else if(ui_scroll_overlay_allowed(ms)){
        uint64_t old=sc_deadline30;ui_scroll_did_animate(ms);assert(old==sc_deadline30);++repeats;
      }else if(pos!=sc_output_px){assert(!ui_scroll_overlay_allowed(ms));}
    }
    if(fast)assert(delivered>=58&&delivered<=60&&repeats);else assert(delivered>=29&&delivered<=31&&repeats);
  }
  /* A patterned backdrop and previous scrollbar cursor must restore exactly,
     without overwriting stationary pixels on the left, top or bottom. */
  for(int i=0;i<WIDTH*HEIGHT;i++)reference[i]=canvas[i]=0xff000000u+(unsigned)i*713;
  const Rect clip={168,142,WIDTH-168,281};
  scroll_tile_copy(clip,store,true);
  for(int y=clip.y;y<clip.y+clip.h;y++)for(int x=clip.x;x<WIDTH;x++)canvas[y*WIDTH+x]=0;
  scroll_tile_copy(clip,store,false);assert(!memcmp(reference,canvas,sizeof(canvas)));
  /* New shared Rockola snapshot has precisely the content viewport and
     excludes header, footer and visualizer margins. Other scroll scopes
     keep their reserved rail clearing behavior. */
  Rect rockola={52,147,720,239};
  scroll_tile_capture(SC_ROCKOLA,rockola,80,7);
  assert(scroll_tile.valid&&scroll_tile.owner==SC_ROCKOLA&&scroll_tile.ctx==7&&scroll_tile.count==80&&scroll_tile.birth==111);
  assert(!memcmp(&scroll_tile.r,&rockola,sizeof(Rect))&&!memcmp(&scroll_tile.back,&rockola,sizeof(Rect)));
  for(int y=rockola.y;y<rockola.y+rockola.h;y++)for(int x=rockola.x;x<rockola.x+rockola.w;x++)canvas[y*WIDTH+x]=0;
  scroll_tile_copy(scroll_tile.back,scroll_tile.bg,false);assert(!memcmp(reference,canvas,sizeof(canvas)));
  scroll_tile_capture(SC_SETTINGS,clip,99,8);assert(scroll_tile.back.w==WIDTH-clip.x);
  free(scroll_tile.bg);
  /* Includes 60 pointer frames, but only 30 changing positions: don't
     report repeated output as a higher scroll frame rate. */
  for(unsigned i=0;i<=60;i++)cc_runtime_scroll_present(6,2,(int)i/2,(i&1)==0,11,4,12,100000+16667ull*i);
  assert(strstr(log_line,"input=2")&&strstr(log_line,"presented=61")&&strstr(log_line,"moves=30"));
  assert(strstr(log_line,"retained=31")&&strstr(log_line,"max-gap-us=16667"));
  return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);(d/"check.c").write_text(source,encoding="utf8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=(["cl","/nologo","/std:c11","/O2",f"/I{root}","check.c"] if shutil.which("cl")
         else ["cc","-std=c11","-O2","-I",str(root),"check.c","-lm","-o",exe])
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
print("Retained scroll: adaptive 30/60Hz deadlines, interleaved overlay fairness, exact patterned background and rail, and post-present unique-position diagnostics passed.")

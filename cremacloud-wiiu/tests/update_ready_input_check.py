"""Exercise the shipping, pre-global-input READY gate without SD, FTP or hardware."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
src=(root/'main.c').read_text('utf8')
at=src.index('        if(update_ready_fence()){',src.index('const bool pad_sample=VPADRead'))
# Extract only the READY owner. The independent physical-button capture
# follows it and is exercised by diagnostics_check; neither may own input
# while the update's terminal fence is active.
stop=src.index('        /* The raw action test owns input',at)
scroll=src.index('        const uint32_t scroll_nav=',stop)
assert at<stop<scroll<src.index('if(ui_scroll_frame(&view,',scroll)
assert src.index('update_input_finished:',stop)>src.index('dirty|=update_input(hit,buttons,&network,&ac,busy)',stop)
gate=src[at:stop]
assert "if(update_exit_requested)break;" in gate
code=r"""
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include "update.h"
enum{UI_NONE=-1,UI_UPDATE_EXIT=-206,UI_UPDATE_CANCEL=-207,UI_UPDATE_RESTART=-3111,UI_UPDATE_LATER=-3116,UI_UPDATE_PAGE=16,VPAD_BUTTON_A=1,VPAD_BUTTON_X=2,VPAD_BUTTON_B=4,SOUND_BACK=1,VPAD_CHAN_0=0,VPAD_TP_854X480=1};
typedef struct {int x,y,touched;} VPADTouchData;
typedef struct {int x,y;bool visible,clicked,grab_block;} Cursor;
static UpdateView doc;
const UpdateView *update_view(void){return &doc;}
static bool parked;bool update_ready_fence(void){return doc.phase==UPDATE_READY&&!parked;}
bool update_ready_available(void){return doc.phase==UPDATE_READY;}
static struct { bool settings_open,queue_open,workspace_nav,resting,alerts_modal,update_notes_full,update_confirm;
 unsigned settings_page,cache_page,rest_progress,rest_arc_progress; char settings_notice[30]; Cursor controller_pointer;int touch_fx;}view;
static struct {uint32_t trigger; VPADTouchData tpNormal;}pad;
static bool restart_supported,update_exit_requested,update_ready_presented,update_ready_touch,graphics=true,pad_sample=true,network,ac,dirty,touch_enabled=true,busy_now;
static int globals,returns,aborts,calibrates;
typedef struct {unsigned source;bool settled;} RestHold;
static RestHold rest_hold,remote_rest_hold;
static void rest_abort_hold(RestHold*h){h->settled=true;}
static void audio_rest_fill(bool enabled){assert(!enabled);}
static uint32_t external_buttons;
static Cursor ir;
static void ui_scroll_abort(int id){assert(id==1||id==2);aborts++;}
static void touch_fx_suspend(int *v){(void)v;}
bool update_restart_supported(void){return restart_supported;}
bool update_is_recovery(void){return false;}
void update_recovery_abort(void){}
static void audio_play(int x){(void)x;}
static bool ui_touch_enabled(void){return touch_enabled;}
static void VPADGetTPCalibratedPointEx(int chan,int mode,VPADTouchData *out,const VPADTouchData *p){++calibrates;*out=*p;}
/* The actual rectangle and all points on either side are exercised in update_ui_check. */
static int ui_touch(int x,int y,const void *v){return x==50&&y==60?UI_UPDATE_EXIT:UI_NONE;}
static struct {bool busy,loading;} work;
static void *never(void){return 0;}
#define drive_view() (&work)
#define file_browser_view() (&work)
#define lan_transfer_active() (busy_now)
#define send_queue_busy() (false)
#define saves_background_busy() (false)
#define audio_picker_busy() (false)
static bool update_input(int hit,uint32_t b,bool *n,bool *a,bool blocked){
 if(hit==UI_UPDATE_LATER){parked=true;return true;}
 assert((hit==UI_UPDATE_EXIT||hit==UI_UPDATE_RESTART)&&!b);++returns;if(!blocked)update_exit_requested=true;return true;
}
static void step(void){
 do {
"""+gate+r"""
 ++globals;
 update_input_finished:;
 } while(false);
}
int main(void){
 step();assert(globals==1);
 doc.phase=UPDATE_READY;pad.trigger=~0u;pad.tpNormal=(VPADTouchData){50,60,1};
 view.update_notes_full=view.workspace_nav=view.queue_open=view.resting=view.alerts_modal=true;
 view.rest_progress=10;view.rest_arc_progress=240;
 step();assert(returns==0&&globals==1&&aborts==2&&view.settings_open&&view.settings_page==16);
 assert(!view.update_notes_full&&!view.workspace_nav&&!view.queue_open&&!view.resting&&!view.alerts_modal);
 assert(!view.rest_progress&&!view.rest_arc_progress&&rest_hold.settled&&remote_rest_hold.settled);
 pad.trigger=VPAD_BUTTON_X;external_buttons=pad.trigger;step();assert(!returns&&calibrates==0);
 pad.tpNormal.touched=0;step();pad.tpNormal=(VPADTouchData){40,20,1};step();assert(!returns&&calibrates==1);
 pad.tpNormal.touched=0;step();pad.tpNormal=(VPADTouchData){50,60,1};touch_enabled=false;step();assert(!returns);
 pad.tpNormal.touched=0;step();touch_enabled=true;pad.tpNormal.touched=1;busy_now=true;step();assert(returns==1&&!update_exit_requested);
 ir=(Cursor){40,20,true,true,false};external_buttons=VPAD_BUTTON_A;step();assert(returns==1);
 ir.x=50;ir.y=60;ir.grab_block=true;step();assert(returns==1);
 ir.grab_block=false;step();assert(returns==2);
 ir.clicked=false;pad.trigger=VPAD_BUTTON_A;step();assert(returns==3&&!update_exit_requested);
 busy_now=false;pad.trigger=0;ir.visible=false;restart_supported=true;external_buttons=VPAD_BUTTON_X;step();
 assert(returns==4&&update_exit_requested&&globals==1);
 step();assert(returns==4&&globals==1);
 update_exit_requested=false;external_buttons=0;pad.trigger=VPAD_BUTTON_B;step();assert(parked);
 pad.trigger=0;step();assert(globals==2);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.c').write_text(code,encoding='utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('READY: no global dispatch, stale gesture ignored, exact touch, pointer and controller return only, one shot.')

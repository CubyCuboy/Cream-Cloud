"""Host tests for long-press ownership, exact identities, disabled actions, and modal contacts."""
from pathlib import Path
import subprocess,shutil,tempfile,os
root=Path(__file__).resolve().parents[1]
fixture=r'''
#include <assert.h>
#include <stdio.h>
#include "concentration.h"
static CcFocusTarget target(unsigned kind){
 CcFocusTarget t={.kind=kind,.row=2,.identity=42,.count=4};
 strcpy(t.stable,"real-id");
 for(unsigned i=0;i<t.count;i++)t.actions[i]=(CcFocusAction){(int)i,0,i!=1};
 return t;
}
int main(void){
    CcFocusModal wait={.target={.kind=CC_FOCUS_GAME,.count=9},.opened=100,.wait_first_paint=true};
    assert(!cc_focus_interactive(&wait,900,false)&&!cc_focus_interactive(&wait,900,true));
    assert(cc_focus_travel(&wait,900,false)==0&&cc_focus_action_progress(&wait,8,900,false)==0);
    wait.wait_first_paint=false;wait.visual_started=900;
    assert(cc_focus_travel(&wait,900,false)==0&&!cc_focus_interactive(&wait,901,false));
    assert(cc_focus_interactive(&wait,1400,false));

 CcFocusTarget t=target(CC_FOCUS_GAME),changed=t;CcFocusHold h={0};
 assert(cc_focus_available(t));
 assert(cc_focus_hold(&h,t,true,true,false,120,140,100)==CC_FOCUS_DEFER);
 assert(cc_focus_hold(&h,t,false,true,false,124,143,200)==CC_FOCUS_DEFER);
 assert(cc_focus_hold(&h,t,false,false,false,124,143,220)==CC_FOCUS_SHORT);
 assert(cc_focus_hold(&h,t,false,false,false,124,143,230)==CC_FOCUS_IGNORE);
 assert(cc_focus_hold(&h,t,true,true,false,120,140,500)==CC_FOCUS_DEFER);
 assert(cc_focus_hold(&h,t,false,true,false,120,140,979)==CC_FOCUS_DEFER);
 assert(cc_focus_hold(&h,t,false,true,false,120,140,980)==CC_FOCUS_LONG);
 assert(cc_focus_hold(&h,t,false,true,false,120,140,990)==CC_FOCUS_SWALLOW);
 assert(cc_focus_hold(&h,t,false,false,false,120,140,1010)==CC_FOCUS_SWALLOW);
 assert(cc_focus_hold(&h,t,true,true,false,120,140,1100)==CC_FOCUS_DEFER);
 assert(cc_focus_hold(&h,t,false,true,false,140,140,1180)==CC_FOCUS_SWALLOW);
 assert(cc_focus_hold(&h,t,false,false,false,120,140,1200)==CC_FOCUS_SWALLOW); // return to anchor never taps
 assert(cc_focus_hold(&h,t,true,true,false,120,140,1300)==CC_FOCUS_DEFER);
 assert(cc_focus_hold(&h,t,false,true,true,120,140,1360)==CC_FOCUS_SWALLOW); // A first, B claims chord
 assert(cc_focus_hold(&h,t,false,false,false,120,140,1800)==CC_FOCUS_SWALLOW);
 assert(cc_focus_hold(&h,t,true,true,true,120,140,2000)==CC_FOCUS_SWALLOW); // simultaneous chord
 assert(cc_focus_hold(&h,t,false,false,false,120,140,2500)==CC_FOCUS_SWALLOW);
 assert(cc_focus_hold(&h,t,true,true,false,-1,-1,2600)==CC_FOCUS_DEFER);
 strcpy(changed.stable,"replacement-at-same-row");
 assert(cc_focus_hold(&h,changed,false,false,false,-1,-1,2700)==CC_FOCUS_SWALLOW);
 assert(cc_focus_hold(&h,t,true,true,false,-1,-1,2800)==CC_FOCUS_DEFER);
 assert(cc_focus_hold(&h,t,false,false,false,-1,-1,3500)==CC_FOCUS_LONG); // delayed release, not a short click
 t.actions[0].enabled=false;t.actions[2].enabled=false;assert(!cc_focus_available(t));
 assert(cc_focus_hold(&h,t,true,true,false,120,140,3600)==CC_FOCUS_IGNORE);
 t=target(CC_FOCUS_MEDIA);assert(cc_focus_step(t,0,1)==2);assert(cc_focus_step(t,2,-1)==0);
 assert(cc_focus_move(t,0,1,0)==2);assert(cc_focus_move(t,2,0,1)==3);assert(cc_focus_move(t,3,-1,0)==0);assert(cc_focus_move(t,0,0,1)==0);
 for(unsigned count=2;count<=CC_FOCUS_MAX;count++){
   t.count=count;for(unsigned i=0;i<count;i++)t.actions[i].enabled=i!=1;
   for(unsigned i=0;i<count;i++){
       CcFocusRect r=cc_focus_action_rect(count,i);assert(r.x>=0&&r.y>=0&&r.x+r.w<=854&&r.y+r.h<=480);
       assert(cc_focus_hit(t,r.x+r.w/2,r.y+r.h/2)==(i==1?-2:(int)i));
       assert(!cc_focus_contains(r,427,240));
   }
   assert(cc_focus_hit(t,427,240)==-1);
 }
 CcFocusClick c={0};const int none=-4,close=-8000,action=-8010;
 assert(cc_focus_click(&c,9,true,true,false,90,120,action,none)==none);
 assert(cc_focus_click(&c,9,false,false,false,90,120,action,none)==action);
 assert(cc_focus_click(&c,9,false,false,false,90,120,action,none)==none);
 assert(cc_focus_click(&c,9,true,true,false,1,1,close,none)==none);
 assert(cc_focus_click(&c,9,false,false,false,1,1,close,none)==close);
 assert(cc_focus_click(&c,9,true,true,false,90,120,action,none)==none);
 assert(cc_focus_click(&c,10,false,false,false,90,120,action,none)==none);
 assert(cc_focus_click(&c,9,true,true,false,90,120,action,none)==none);
 assert(cc_focus_click(&c,9,false,false,false,95,125,close,none)==none);
 CcFocusModal modal={.target=target(CC_FOCUS_MEDIA),.opened=1000};
 assert(!cc_focus_interactive(&modal,1000,false));
 assert(cc_focus_travel(&modal,1000,false)==0&&cc_focus_travel(&modal,1210,false)==256);
 assert(cc_focus_action_progress(&modal,1,1102,false)==0);
 assert(cc_focus_action_progress(&modal,0,1200,false)==256);
 assert(cc_focus_interactive(&modal,1500,false));
 cc_focus_close(&modal,1500,2,false);
 assert(!cc_focus_interactive(&modal,1501,false)&&!cc_focus_closed(&modal,1501,false));
 assert(cc_focus_travel(&modal,1510,false)<256&&cc_focus_closed(&modal,1685,false));
 assert(modal.close_choice==2);
 modal=(CcFocusModal){.target=target(CC_FOCUS_MEDIA),.opened=2000};
 cc_focus_close(&modal,2010,-1,false);
 assert(!cc_focus_action_progress(&modal,0,2011,false)); /* no ghost actions while early closing */
 puts("Concentration: short/long exactly once, drag/chord/stale identity fences, disabled hits, side geometry and outside dismiss.");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.c').write_text(fixture,'utf8')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
main=(root/'main.c').read_text('utf8');ui=(root/'ui.c').read_text('utf8');catalog=(root/'concentration_input.inc').read_text('utf8')
assert 'cc_focus_hold(h,t,begin,down,blocked||v->concentration.target.kind' in catalog
assert 'concentration_revalidate(v,m->target)' in catalog and 'm->target.actions[choice].command!=t.actions[choice].command' in catalog
assert 'drive_cloud_item_id(row)' in catalog and 'snprintf(t.stable,sizeof(t.stable),"%s",id)' in catalog
assert 'if(cc_focus_closed(m,controller_now,reduced))' in main and 'if(hit!=UI_NONE)goto concentration_dispatch;' in main
assert 'focus_ir_block=gamepad_action||!ir.visible||ir.grab_block||ir_drawer||ir_grip||ir_rail_grip' in main
assert 'ui_modal_cached_blur(1);draw_concentration(view)' in ui
for context in ('GAME','PROFILE','ACCOUNT','MEDIA','CLOUD','FILE','PEER','EFFECT'):
 assert 'CC_FOCUS_'+context in catalog

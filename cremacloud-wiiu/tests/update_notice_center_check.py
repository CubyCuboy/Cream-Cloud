"""Real issue insertion and exact persistent notice synchronization without network or card."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
m=(root/'main.c').read_text('utf8')
a=m.index('static void transfer_toast(');b=m.index('static LanServer visible_target;',a);impl=m[a:b]
n=(root/'notice_input.inc').read_text('utf8')
start=n.index('    if(row.kind==NC_UPDATE){',n.index('static bool inbox_run('))
action=n[start:n.index('    if(action==NA_OPEN)',start)]
start=m.index('static bool update_return_to_notice(void)')
helper=m[start:m.index('static bool update_staging',start)]

code=("#define HAS_DIRTY_GUARD 1\n" if "ui_music_custom_is_dirty" in action else "#define HAS_DIRTY_GUARD 0\n")+r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "update.h"
#include "audio.h"
#include "localization.h"
const char *cc_text_in(CcTextId id,CcLanguageMode locale){(void)id;(void)locale;return "";}
bool cc_language_english(void){return false;}
static UiView view;static CcUpdatePolicy policy;static unsigned audio_count;
static UpdateView doc;const UpdateView *update_view(void){return &doc;}
bool update_ready_available(void){return doc.phase==UPDATE_READY;}
static bool dirty_editor;static unsigned editor_exit_requests;
static bool ui_music_custom_is_dirty(const UiView *v){(void)v;return dirty_editor;}
static bool ui_music_custom_request_exit(UiView *v,unsigned d){(void)v;(void)d;editor_exit_requests++;return true;}
uint64_t OSGetSystemTime(void){return 100;}
const CcUpdatePolicy *update_policy(void){return &policy;}
bool update_notification_popups(void){return policy.popups;}
bool update_notice_visible(const CcUpdateNotice *n){return n&&!(n->flags&CC_UPDATE_NOTICE_DISMISSED);}
bool update_notice_flag(const char *version,unsigned flag,bool enabled){int i=cc_policy_notice_index(&policy,version);if(i<0)return false;if(enabled)policy.notices[i].flags|=flag;else policy.notices[i].flags&=~flag;return true;}
const char *cc_source(CcTextId i){if(i==CC_TX_UP_BG_READY)return "Actualización lista";if(i==CC_TX_UP_BG_RECEIPT_FAILED)return "No se guardó recordatorio";assert(i==CC_TX_UP_NEW_TITLE);return "Nueva versión disponible";}
void audio_notice(AudioNotice n){(void)n;audio_count++;}
static unsigned opens,later;
static void open_section(int section){assert(section==UI_SETTINGS);opens++;view.home=false;view.saved=false;}
bool update_notice_later(const char *version){(void)version;later++;return true;}
'''+impl+helper+r'''
static bool notice_action(unsigned action,const TransferIssue *e){
    NoticeRow row={.kind=NC_UPDATE};
'''+action+r'''
    return false;
}
static unsigned update_rows(void){unsigned n=0;for(unsigned i=0;i<view.issue_count;i++)n+=view.issues[i].notice_kind==NC_UPDATE;return n;}
int main(void){
 policy=cc_policy_defaults();policy.popups=false;
 assert(cc_policy_notice_record(&policy,"0.11.0-fix1"));assert(update_notice_sync()&&view.issue_count==1&&update_rows()==1&&!view.toast_started);
 unsigned serial=view.issues[0].serial;assert(!cc_policy_notice_record(&policy,"0.11.0-fix1")&&!update_notice_sync()&&view.issues[0].serial==serial);
 assert(!strcmp(view.issues[0].update_version,"0.11.0-fix1"));
 assert(update_notice_flag("0.11.0-fix1",CC_UPDATE_NOTICE_READ,true)&&update_notice_sync()&&view.issues[0].read);
 assert(cc_policy_notice_record(&policy,"0.11.0-fix2")&&update_notice_sync()&&update_rows()==2&&view.issues[0].serial!=serial);
 assert(!strcmp(view.issues[0].update_version,"0.11.0-fix2"));
 for(unsigned i=0;i<ISSUE_LIMIT+5;i++)assert(add_transfer_issue(ISSUE_GENERAL,0,"fixture","",AUDIO_NOTICE_INFO));
 assert(view.issue_count==ISSUE_LIMIT&&update_rows()==2&&!view.toast_started&&audio_count==ISSUE_LIMIT+5&&!update_notice_sync());
 for(unsigned i=0;i<view.issue_count;i++)if(view.issues[i].notice_kind==NC_UPDATE&&!strcmp(view.issues[i].update_version,"0.11.0-fix2")){assert(remove_transfer_issue(i));break;}
 assert(update_rows()==1&&!update_notice_sync()&&!cc_policy_notice_record(&policy,"0.11.0-fix2"));
 policy.popups=true;assert(add_transfer_issue(ISSUE_GENERAL,0,"visible",NULL,AUDIO_NOTICE_INFO)&&view.toast_started==100);
 unsigned i=0;while(i<view.issue_count&&view.issues[i].notice_kind!=NC_UPDATE)i++;assert(i<view.issue_count);
 view.alerts_modal=true;view.saved=true;view.settings_open=false;view.settings_selected=7;
 strcpy(view.settings_notice,"original workspace");
 assert(notice_action(NA_UPDATE_DETAILS,&view.issues[i])&&!view.alerts_modal&&view.saved&&!view.settings_open&&!opens);
 assert(!strcmp(view.update_notice_request,"0.11.0-fix1")&&!strcmp(view.update_notice_return,"0.11.0-fix1")&&view.update_notice_notes);
 assert(add_transfer_issue(ISSUE_GENERAL,0,"other recent notice","",AUDIO_NOTICE_INFO));
 view.offer_pending=true;view.update_notes_full=true;assert(update_return_to_notice());
 assert(view.alerts_modal&&view.saved&&!view.settings_open&&view.settings_selected==7&&!view.update_notice_return[0]&&!view.update_notes_full&&!opens);
 assert(!strcmp(view.issues[view.alerts_cursor-1].update_version,"0.11.0-fix1")&&!strcmp(view.settings_notice,"original workspace"));
 #if HAS_DIRTY_GUARD
 dirty_editor=true;assert(notice_action(NA_UPDATE_OPEN,&view.issues[view.alerts_cursor-1])&&editor_exit_requests==1&&!opens&&view.saved&&!view.settings_open);
 dirty_editor=false;view.alerts_modal=true;
 #endif
 assert(notice_action(NA_UPDATE_OPEN,&view.issues[view.alerts_cursor-1])&&opens==1&&!view.alerts_modal&&view.settings_open&&view.settings_page==UI_UPDATE_PAGE&&!view.update_notice_return[0]&&!view.update_notice_notes);
 doc.phase=UPDATE_READY;doc.ready_persisted=true;strcpy(doc.version,"0.11.0-fix1");
 assert(update_notice_sync()&&update_rows()==1&&!update_notice_sync());
 i=0;while(i<view.issue_count&&view.issues[i].notice_kind!=NC_UPDATE)i++;assert(i<view.issue_count);
 assert(!strcmp(view.issues[i].title,"Actualización lista")&&!view.issues[i].read&&!remove_transfer_issue(i));
 doc.ready_persisted=false;assert(update_notice_sync()&&!strcmp(view.issues[i].message,"No se guardó recordatorio"));
 assert(!update_notice_sync()&&update_rows()==1);
 bool last=false,closing=false;uint64_t since=0;unsigned frame=0;
 assert(nc_motion_tick(true,false,false,100,&last,&since,&closing,&frame)&&since==100&&!closing&&nc_motion_alpha(since,closing,100)==0);
 assert(nc_motion_tick(true,false,false,190,&last,&since,&closing,&frame)&&nc_motion_alpha(since,closing,190)>100);
 assert(nc_motion_tick(true,false,false,280,&last,&since,&closing,&frame)&&!since);
 assert(nc_motion_tick(false,false,false,300,&last,&since,&closing,&frame)&&closing&&nc_motion_alpha(since,closing,300)==255);
 assert(nc_motion_tick(false,false,false,390,&last,&since,&closing,&frame)&&nc_motion_alpha(since,closing,390)<200);
 assert(nc_motion_tick(false,false,false,480,&last,&since,&closing,&frame)&&!since&&!closing);
 assert(nc_motion_tick(true,false,true,600,&last,&since,&closing,&frame)&&!since); /* reduced motion */
 assert(nc_motion_tick(false,true,false,700,&last,&since,&closing,&frame)&&!since); /* route change never stacks */
 puts("Update inbox: one exact version row, durable read/dismiss, no duplicate, capacity preservation, no popup without preference, bounded open/close motion.");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(root),'check.c','/link','/STACK:16777216'] if shutil.which('cl') else ['cc','-std=c11','-D_POSIX_C_SOURCE=200809L','-I',str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

# Actual renderer's pixel blends: Aero only, preserve text draw ordering and clip,
# opaque solid/retro, both canvas and capture-backed raster.
u=(root/'ui.c').read_text('utf8')
a=u.index('static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)');b=u.index('\n}',a)+2
blend=u[a:b];a=u.index('static void notice_frost(');b=u.index('static void draw_alerts_modal(',a);raster=blend+'\n'+u[a:b]
render=r'''
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "notice_center.h"
enum{WIDTH=854,HEIGHT=480,CAPTURE_STRIDE=2564,MATERIAL_AERO=0,MATERIAL_SOLID=1,MATERIAL_ENAMEL=2};
typedef struct{int x,y,w,h;}Rect;typedef struct{uint64_t alerts_motion_since;bool alerts_motion_closing;}UiView;
static uint32_t canvas[WIDTH*HEIGHT],blur[WIDTH*HEIGHT],*alerts_backdrop=blur;
static uint8_t bytes[HEIGHT*CAPTURE_STRIDE],*capture;static bool alerts_backdrop_ready=true;static unsigned solid_style=MATERIAL_AERO;
static const Rect alerts_panel={23,40,808,407};static Rect sc_clip={0,0,WIDTH,HEIGHT};static uint64_t now;
uint64_t OSGetSystemTime(void){return now;}uint64_t OSTicksToMilliseconds(uint64_t ms){return ms;}
'''+raster+r'''
int main(void){
 const uint32_t top=0xddddddff,base=0x112233ff;for(unsigned i=0;i<WIDTH*HEIGHT;i++){canvas[i]=top;blur[i]=base;}
 Rect r={100,100,96,50};notice_frost(r,67);assert(canvas[110*WIDTH+110]==icon_mix(top,base,67));assert(canvas[100*WIDTH+100]==top);
 solid_style=MATERIAL_SOLID;notice_frost((Rect){210,100,96,50},67);assert(canvas[110*WIDTH+220]==top);
 solid_style=MATERIAL_ENAMEL;notice_frost((Rect){310,100,96,50},67);assert(canvas[110*WIDTH+320]==top);
 solid_style=MATERIAL_AERO;sc_clip=(Rect){450,100,10,50};notice_frost((Rect){400,100,100,50},67);
 assert(canvas[110*WIDTH+455]==icon_mix(top,base,67)&&canvas[110*WIDTH+440]==top);
 sc_clip=(Rect){0,0,WIDTH,HEIGHT};capture=bytes;uint8_t *p=bytes+(HEIGHT-1-110)*CAPTURE_STRIDE+110*3;p[0]=top>>8;p[1]=top>>16;p[2]=top>>24;
 notice_frost(r,67);uint32_t expected=icon_mix(top,base,67);assert(p[0]==((expected>>8)&255)&&p[1]==((expected>>16)&255)&&p[2]==(expected>>24));capture=NULL;
 UiView v={.alerts_motion_since=100};now=100;canvas[200*WIDTH+200]=top;notice_sheet_fade(&v);assert(canvas[200*WIDTH+200]==base);
 now=280;canvas[200*WIDTH+200]=top;notice_sheet_fade(&v);assert(canvas[200*WIDTH+200]==top);
 v.alerts_motion_closing=true;now=280;notice_sheet_fade(&v);assert(canvas[200*WIDTH+200]==base);
 puts("Aero frosted notification pixels use cached backdrop, exact clipping and capture; solid/retro remain opaque.");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'render.c').write_text(render,'utf8');exe='render.exe' if os.name=='nt' else 'render'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'render.c'] if shutil.which('cl') else ['cc','-std=c11','-D_POSIX_C_SOURCE=200809L','-I',str(root),'render.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

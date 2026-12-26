"""The actual switch paint and sound document controls use bounded, shared geometry."""
import os,shutil,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
s=(root/'ui.c').read_text('utf8'); setup=(root/'setup_ui.inc').read_text('utf8')
def part(src,a,b):
 i=src.index(a);return src[i:src.index(b,i+len(a))]
geometry=part(s,'static const Rect sound_viewport=','static Rect theme_card(')
flag=part(s,'static bool sound_control_enabled(size_t i){','static const char *music_order_label(')
paint=part(setup,'static void setting_switch_keyed(','static void shared_control_tile(')
route=part(s,'bool ui_toggle_notch_setting(','bool ui_notice_reduced_motion(')
c=r'''
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include "appearance_theme.h"
#include "setup_wizard.h"
typedef struct{int x,y,w,h;}Rect;
#include "setup_layout.h"
#include "switch_motion.h"
static CcSwitchMotion switch_motion[CC_SWITCH_COUNT];static bool capture,switch_reduced=true;static uint64_t fake_now=1;
#define OSGetSystemTime() fake_now
#define OSTicksToMilliseconds(t) (t)
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned f){uint32_t c=0;for(int i=0;i<=24;i+=8){unsigned x=(a>>i)&255u,y=(b>>i)&255u;c|=((x*(255-f)+y*f+127)/255)<<i;}return c;}
static Rect painted[3];static uint32_t tint[3];static unsigned calls;
static void pill(Rect r,int radius,uint32_t color){assert(calls<3);painted[calls]=r;tint[calls++]=color;}
static unsigned casts,solid_style;
#define retro_fill pill
static void surface_shadow_profile(Rect r,int radius,bool firm,bool dark,unsigned material){assert(radius==(solid_style==MATERIAL_ENAMEL?6:r.h/2)&&!firm);++casts;}
static bool has,output;
static bool audio_has_tracks(void){return has;}
static bool audio_music_output_available(void){return output;}
enum {UI_NOTCH_POPUPS_OPTION=9,UI_NOTCH_MUSIC_OPTION=10};
static bool general_popup=true,music_popup=true;
static unsigned notch_options=31,appearance_writes;
static bool update_notification_popups(void){return general_popup;}
static bool update_set_notification_popups(bool v){general_popup=v;return true;}
static bool audio_now_playing_enabled(void){return music_popup;}
static bool audio_set_now_playing_enabled(bool v){music_popup=v;return true;}
static bool write_appearance(const char *mount){(void)mount;appearance_writes++;return true;}
'''+geometry+flag+paint+route+r'''
int main(void){
 assert(ui_toggle_notch_setting(NULL,UI_NOTCH_MUSIC_OPTION)&&!music_popup&&general_popup&&notch_options==31&&!appearance_writes);
 assert(ui_toggle_notch_setting(NULL,UI_NOTCH_POPUPS_OPTION)&&!music_popup&&!general_popup&&notch_options==31&&!appearance_writes);
 assert(ui_toggle_notch_setting(NULL,UI_NOTCH_MUSIC_OPTION)&&music_popup&&!general_popup&&!appearance_writes);
 assert(ui_toggle_notch_setting(NULL,7)&&music_popup&&!general_popup&&!notch_options&&appearance_writes==1);
 for(unsigned dark=0;dark<2;++dark)for(unsigned theme=0;theme<THEME_COUNT;++theme){
  const Palette*p=appearance_palette(theme,dark);Rect r={100,80,52,28};
  calls=casts=0;setting_switch(r,p,false,true);assert(casts==1&&calls==3&&painted[2].x==104&&painted[2].w==20&&tint[2]==p->text);
  calls=casts=0;setting_switch(r,p,true,true);assert(casts==1&&calls==3&&painted[2].x==128&&tint[2]==p->base);
  calls=casts=0;setting_switch(r,p,true,false);assert(casts==0&&calls==3&&painted[2].x==128&&tint[2]==p->secondary);
 }
 /* A real user can read settings for seconds before toggling. Remember the
    unchanged thumb instead of snapping after an arbitrary idle expiry. */
 for(solid_style=0;solid_style<MATERIAL_COUNT;solid_style++){
    const Palette *p=appearance_material_palette(0,false,solid_style);Rect r={100,80,52,28};
    CcSwitchMotion *m=&switch_motion[1];*m=(CcSwitchMotion){0};switch_reduced=false;
    fake_now=1000;calls=casts=0;setting_switch_keyed(r,p,false,true,1);
    const uint32_t off=tint[1];assert(painted[2].x==104&&painted[2].w==20);
    fake_now=9000;calls=casts=0;setting_switch_keyed(r,p,true,true,1);
    assert(m->moving&&painted[2].x==104&&painted[2].w==20&&cc_switch_due(m,fake_now));
    fake_now+=100;calls=casts=0;setting_switch_keyed(r,p,true,true,1);
    assert(painted[2].w>24&&painted[2].x>=104&&painted[2].x+painted[2].w<=148&&tint[1]!=off&&tint[1]!=p->primary);
    CcSwitchPose stretched=cc_switch_pose(m,fake_now);
    calls=casts=0;setting_switch_keyed(r,p,false,true,1);
    CcSwitchPose reversed=cc_switch_pose(m,fake_now);
    assert(reversed.left==stretched.left&&reversed.right==stretched.right&&reversed.progress==stretched.progress);
    fake_now+=320;calls=casts=0;setting_switch_keyed(r,p,false,true,1);
    assert(painted[2].x==104&&painted[2].w==20&&!cc_switch_due(m,fake_now));
    switch_reduced=true;fake_now+=1;calls=casts=0;setting_switch_keyed(r,p,true,true,1);
    assert(painted[2].x==128&&painted[2].w==20&&!cc_switch_due(m,fake_now));
 }
 /* Three independently timed switches: actual painter, opposite values,
    alternating samples, across each material and palette. */
 solid_style=0;switch_reduced=false;
 for(unsigned dark=0;dark<2;++dark)for(unsigned style=0;style<MATERIAL_COUNT;++style){
    solid_style=style;const Palette *p=appearance_material_palette(0,dark,style);Rect r={100,80,52,28};
    switch_motion[9]=(CcSwitchMotion){0};switch_motion[10]=(CcSwitchMotion){0};switch_motion[11]=(CcSwitchMotion){0};
    for(unsigned t=0;t<8;++t){fake_now=1000+40*t;
       calls=casts=0;setting_switch_keyed(r,p,false,true,9);assert(painted[2].x==104&&tint[2]==p->text);
       calls=casts=0;setting_switch_keyed(r,p,true,true,10);assert(painted[2].x==128&&tint[2]==p->base);
       calls=casts=0;setting_switch_keyed(r,p,false,true,11);assert(painted[2].x==104&&tint[2]==p->text);
    }
    fake_now+=500;calls=casts=0;setting_switch_keyed(r,p,true,true,11);
    fake_now+=400;calls=casts=0;setting_switch_keyed(r,p,true,true,11);assert(painted[2].x==128);
    calls=casts=0;setting_switch_keyed(r,p,false,true,9);assert(painted[2].x==104);
    calls=casts=0;setting_switch_keyed(r,p,true,true,10);assert(painted[2].x==128);
 }
 solid_style=0;
 for(unsigned h=0;h<2;++h)for(unsigned o=0;o<2;++o){has=h;output=o;
  for(unsigned i=0;i<SOUND_OPTION_COUNT;++i)assert(sound_control_enabled(i)==((i>=4&&i!=8)||(h&&o)));}
 assert(SETTINGS_SECTION_H>=35);
 for(unsigned g=0;g<4;++g){
    const unsigned first[]={CONTROL_WIIU,CONTROL_TOUCH_OPTION,CONTROL_TOUCH_TRAIL,CONTROL_POINTER_SIZE};
    assert(control_document_top(first[g])>=control_document_headings[g]+SETTINGS_SECTION_H);
    const unsigned first_sound[]={0,11,4,10};
    assert(player_controls[first_sound[g]].y>=sound_heading_tops[g]+SETTINGS_SECTION_H);
 }
 for(unsigned i=0;i<CONTROL_OPTION_COUNT;++i){Rect r=control_document_box(i,168,145,654);
  assert(r.x>=168&&r.x+r.w<=822&&r.h>=44);
  if(i==CONTROL_TOUCH_OPTION||i==CONTROL_REDUCE_MOTION)assert(r.x==168+CONTROL_DOC_INSET&&r.w==654-2*CONTROL_DOC_INSET);
 }
 for(unsigned i=0;i<SOUND_OPTION_COUNT;++i){Rect r=player_controls[i];assert(r.x>=sound_viewport.x&&r.x+r.w<=sound_viewport.x+sound_viewport.w&&r.h>=44);bool visible=false;
  for(int y=0;y<=SOUND_DOC_RANGE;++y){Rect item=sound_display(r,y);if(item.y>=sound_viewport.y&&item.y+item.h<=sound_viewport.y+sound_viewport.h){visible=true;assert(item.y+item.h<=sound_back.y);}}
  assert(visible);
 }
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(c)
 args=['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o','check']
 subprocess.run(args,cwd=p,check=True);subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)
controller=part(s,'static void draw_controller_settings(','static bool sound_control_enabled(size_t i){')
sound=part(s,'static void draw_sound_settings(','static void draw_saved_shelf_card(')
assert 'sc_open(SC_INPUT_SETTINGS' in controller and 'sc_close();' in controller
assert 'sc_open(SC_SETTINGS_OTHER' in sound and 'sc_close();' in sound
assert 'pill((Rect){829,' not in controller and 'pill((Rect){807,' not in sound
assert controller.count('card(panel,border,cream)')==1 and sound.count('card(sound_viewport,border,cream)')==1
assert 'card(pc,border,cream)' not in sound and 'settings_panel_row(' in sound and 'settings_panel_choice(' in sound
shared=part(setup,'static void shared_control_tile(','static void shared_controls_headings(')
assert 'setup_outline(' not in shared and 'settings_panel_choice(' in shared and 'settings_panel_row(' in shared
assert 'setup_outline((Rect){27,111,780,CONTROL_DOC_H}' in setup
heading=part(setup,'static void settings_panel_heading(','static void shared_controls_headings(')
assert ',3,p->text,title,false)' in heading and 'SETTINGS_SECTION_H-2' in heading
assert 'settings_panel_heading(pane_x(pane_wide,180)' in sound
assert 'audio_shared_playback(),true,11' in sound and 'audio_now_playing_enabled()' not in sound
assert 'i==UI_NOTCH_MUSIC_OPTION?audio_now_playing_enabled()' in s
assert 'setting_switch_keyed((Rect)' in setup and 'shared_control_tile(r,p,focus,control_document_order[i]' in setup
assert 'if(i<7||i==UI_NOTCH_POPUPS_OPTION||i==UI_NOTCH_MUSIC_OPTION)setting_switch_keyed((Rect){r.x+r.w-65' in s and 'contains(sound_display(player_controls[i],sound_pos),x,y)' in s
appearance=part(s,'/* Scroll only the document. Fixed heading','    const char *titles[]={cc_text(CC_TX_SETTINGS_0301)')
assert appearance.count('card(viewport,border,cream)')==1 and 'appearance_heading(APP_COLOR_HEADING-appearance_pos,CC_TX_STYLE_COLORS)' in appearance
assert 'card(notch_doc_viewport,border,cream)' in appearance and 'notch_option_panel_row(r,p' in appearance and 'sc_open(SC_SETTINGS_OTHER,notch_doc_viewport' in appearance
assert 'setup_outline((Rect){27,111,780,SETUP_APPEARANCE_H}' in setup and 'setup_appearance_headings[i]' in setup
print('Settings Fix: real switch positions in all fourteen palettes, exact enabled audio controls, full-width accessible rows and scroll bounds.')

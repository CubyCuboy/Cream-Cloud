"""Probe a disposable SD image; distinguish migration from a new folder and resume a draft after a crash."""
import os,shutil,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parent.parent
code=r'''
#include "setup_wizard.h"
#include <assert.h>
int main(int argc,char **argv){
 assert(argc==3); const char *sd=argv[1],*legacy=argv[2];SetupWizard w={0},restored={0};
 assert(setup_probe(sd,&w)==SETUP_FRESH);assert(setup_probe(NULL,&w)==SETUP_FRESH);
 assert(setup_probe(legacy,&w)==SETUP_EXISTING);
 char oldp[512];setup_path(oldp,sizeof oldp,legacy,"setup.draft");FILE *oldf=fopen(oldp,"wb");assert(oldf);
 fputs("CCSETUP2 4 2 6 1 0 1 1 1 2 0 2 1\n",oldf);fclose(oldf);
 assert(setup_probe(legacy,&restored)==SETUP_RESUME && restored.step==SETUP_PRIVACY && restored.prefs.input.style==CONTROL_PS4 && restored.prefs.input.hover==2 && restored.prefs.input.touch_enabled);
 assert(setup_store(legacy,&w,true));
 assert(setup_done(legacy));assert(setup_items(&(SetupWizard){.first=true})==4);
 w.first=true; w.prefs=(SetupOptions){.lang=0,.theme=6,.hover=1,.live=1};
 assert(setup_edit(&w,1,1) && w.prefs.lang==2);w.step=1;
 assert(setup_edit(&w,0,1)&&w.prefs.theme==0);assert(setup_edit(&w,6,-1)&&w.prefs.theme==6);
 assert(setup_edit(&w,7,1)&&w.prefs.dark);assert(setup_edit(&w,8,1)&&w.prefs.solid==1);assert(setup_edit(&w,8,1)&&w.prefs.solid==2);assert(setup_edit(&w,8,1)&&w.prefs.solid==MATERIAL_GRAFITO);assert(setup_edit(&w,8,1)&&w.prefs.solid==MATERIAL_SERIGRAFIA);assert(setup_edit(&w,8,1)&&w.prefs.solid==MATERIAL_MUSICA);assert(!setup_edit(&w,7,1)&&w.prefs.dark);assert(setup_edit(&w,0,1)&&w.prefs.music_theme==1&&w.prefs.theme==6);assert(setup_edit(&w,8,1)&&w.prefs.solid==MATERIAL_LIQUID_GLASS);assert(setup_edit(&w,8,1)&&w.prefs.solid==MATERIAL_AERO);assert(setup_edit(&w,8,-1)&&w.prefs.solid==MATERIAL_LIQUID_GLASS);assert(setup_edit(&w,8,-1)&&w.prefs.solid==MATERIAL_MUSICA);assert(setup_edit(&w,8,-1)&&w.prefs.solid==MATERIAL_SERIGRAFIA);assert(!setup_edit(&w,SETUP_PATTERN_FIRST+PANEL_PATTERN_CIRCUIT,1));assert(setup_edit(&w,8,-1)&&w.prefs.solid==MATERIAL_GRAFITO);assert(setup_edit(&w,9,1)&&w.prefs.drawer);
 assert(setup_edit(&w,10,1)&&w.prefs.tv==1);assert(setup_edit(&w,11,1)&&w.prefs.grid==1);assert(setup_edit(&w,12,1)&&w.prefs.clock==1);
 assert(setup_edit(&w,SETUP_WALLPAPER_FIRST+WALLPAPER_LEAVES,1)&&w.prefs.wallpaper==WALLPAPER_LEAVES);
 assert(setup_edit(&w,SETUP_PATTERN_FIRST+PANEL_PATTERN_CIRCUIT,1)&&w.prefs.pattern==PANEL_PATTERN_CIRCUIT);
 assert(setup_edit(&w,SETUP_WALLPAPER_INTENSITY,1)&&w.prefs.wallpaper_intensity==DECOR_STRONG);
 for(unsigned i=0;i<3;i++)assert(setup_edit(&w,SETUP_PATTERN_INTENSITY,1));
 assert(w.prefs.pattern_intensity==DECOR_SOFT);
 w.step=SETUP_PRIVACY;assert(setup_edit(&w,0,1)&&w.prefs.private_ips);assert(setup_edit(&w,2,1)&&w.prefs.quiet_notifications);
 w.step=SETUP_CONTROLS;assert(setup_edit(&w,4,1)&&w.prefs.reduce);assert(setup_edit(&w,1,1)&&w.prefs.button_style==1);
 assert(setup_edit(&w,3,1)&&!w.prefs.input.touch_enabled);assert(setup_edit(&w,9,1)&&w.prefs.input.pointer_size==2);
 w.focus=12;setup_reveal_control(&w);assert(w.control_scroll==control_document_top(CONTROL_HOVER)+control_document_height(CONTROL_HOVER)-CONTROL_DOC_H+5 && setup_option_visible(&w,w.focus) && w.prefs.input_staged);
 char prev[512];setup_path(prev,sizeof prev,sd,"setup.draft");FILE *v4=fopen(prev,"wb");assert(v4);
 fputs("CCSETUP4 1 2 6 1 0 2 1 1 2 0 1 0 1 1 1 1 1 1 1 1 1 2 1\n",v4);fclose(v4);
 assert(setup_load_file(sd,"setup.draft",&restored)&&restored.prefs.wallpaper==WALLPAPER_ORIGINAL&&restored.prefs.display_staged&&restored.prefs.wallpaper_intensity==DECOR_NORMAL&&restored.prefs.pattern_intensity==DECOR_NORMAL);
 assert(setup_store(sd,&w,false));char p[512];setup_path(p,sizeof p,sd,"runtime.log");FILE *f=fopen(p,"wb");assert(f);fputs("first run log",f);fclose(f);
 assert(setup_probe(sd,&restored)==SETUP_RESUME && restored.step==SETUP_CONTROLS && restored.prefs.input_staged && restored.prefs.input.pointer_size==2 && !restored.prefs.input.touch_enabled && restored.prefs.button_style==1 && restored.prefs.display_staged && restored.prefs.grid==1 && restored.prefs.clock==1 && restored.prefs.tv==1 && restored.prefs.wallpaper==WALLPAPER_LEAVES && restored.prefs.pattern==PANEL_PATTERN_CIRCUIT && restored.prefs.wallpaper_intensity==DECOR_STRONG && restored.prefs.pattern_intensity==DECOR_SOFT&&restored.prefs.music_theme==1);
 w.step=SETUP_NOTIFICATIONS;assert(setup_edit(&w,0,1)&&w.prefs.notice_popups&&w.prefs.notices_staged);
 assert(setup_edit(&w,1,1)&&w.prefs.notice_music);assert(setup_edit(&w,2,1)&&w.prefs.update_auto);
 w.lan_state=SETUP_LAN_PING_OK;w.lan_count=1;w.lan_ms=50;strcpy(w.lan_name,"ephemeral device");
 assert(setup_store(sd,&w,false));restored=(SetupWizard){0};
 assert(setup_probe(sd,&restored)==SETUP_RESUME && restored.step==SETUP_NOTIFICATIONS && restored.prefs.notice_popups && restored.prefs.notice_music && restored.prefs.update_auto && restored.prefs.notices_staged);
 assert(!restored.lan_count&&!restored.lan_name[0]&&restored.lan_state==SETUP_LAN_IDLE);
 w.step=SETUP_REVIEW;assert(setup_store(sd,&w,false));assert(setup_probe(sd,&restored)==SETUP_RESUME && restored.step==SETUP_REVIEW);
 assert(setup_store(sd,&w,true) && setup_done(sd));assert(!setup_exists(sd,"setup.draft"));
 assert(setup_probe(sd,&restored)==SETUP_EXISTING && setup_store(sd,&w,true));
 assert(setup_items(&(SetupWizard){.step=SETUP_REVIEW,.first=false})==SETUP_REVIEW+3);assert(!setup_store(NULL,&w,false));
 return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp)
 for folder in ('sd','old'):
  (d/folder/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True)
 old=d/'old/wiiu/apps/Cream_Cloud/confi/theme.cfg';old.write_bytes(b'legacy sentinel')
 (d/'w.c').write_text(code,encoding='utf8')
 if shutil.which('cl'):cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','w.c']
 else:cmd=['cc','-std=c11','-I',str(root),'w.c','-o','w']
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/('w.exe' if os.name=='nt' else 'w')),str(d/'sd'),str(d/'old')],cwd=d,check=True)
 assert old.read_bytes()==b'legacy sentinel'
main=(root/'main.c').read_text('utf8');ui=(root/'ui.c').read_text('utf8');inp=(root/'setup_input.inc').read_text('utf8')
assert main.index('setup_probe(setup_mount,')<main.index('cc_runtime_init(setup_mount)')
assert main.index('#include "setup_input.inc"')<main.index('const uint32_t scroll_nav=')
assert 'goto update_input_finished' in inp and 'VPAD_BUTTON_HOME' not in inp
assert 'if(!w->first)' in inp and 'if(w->step==SETUP_PAGES-1)' in inp
assert 'UI_SETUP_SETTINGS_TILE' in main and 'UI_SETUP_SETTINGS_TILE' in ui
assert 'view->setup.active' in ui and 'cc_text_in' in (root/'setup_ui.inc').read_text('utf8')
print('Setup: fresh/migrated/missing-SD, durable draft/resume, scope, bounded choices, completion, navigation and preservation passed.')

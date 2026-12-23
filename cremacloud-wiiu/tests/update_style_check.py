"""Updater visual phase rail truthfulness and themed icon wiring."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
start=ui.index('static int update_completed_steps(')
end=ui.index('static void draw_update_settings(',start)
draw=ui[end:ui.index('static void draw_music_library(',end)]
assert 'ICON_UPDATE' in draw
assert 'case ICON_UPDATE:' in ui
assert 'Actualizaciones' in ui and 'return ICON_UPDATE' in ui
assert 'if(phase==UPDATE_DOWNLOADING||phase==UPDATE_READY)' in draw
assert 'phase==UPDATE_READY?100:percent' in draw
assert '(Rect){750,217,68,3}' not in draw
assert 'else if(phase!=UPDATE_CHECKING&&update_ui_busy(phase)' in draw
assert 'if(is_active&&phase!=UPDATE_CHECKING' in draw
assert 'update_ui_busy(phase)&&!reduced&&!view->update_confirm' in draw
assert 'update_confirm_cancel' in draw and 'update_confirm_ok' in draw
assert 'cc_text(CC_TX_UPDATE_FINALIZE_ON_EXIT)' in draw and 'cc_text(CC_TX_UPDATE_STAGE_CONSENT)' in draw
assert tx('La versión anterior se conserva.') in draw
code='#include <assert.h>\n#include "update.h"\n'+ui[start:end]+r"""
int main(void){
 assert(update_completed_steps(UPDATE_IDLE)==0);
 assert(update_active_step(UPDATE_CHECKING)==0);
 assert(update_completed_steps(UPDATE_CURRENT)==1 && update_active_step(UPDATE_CURRENT)==-1);
 assert(update_completed_steps(UPDATE_AVAILABLE)==1 && update_active_step(UPDATE_AVAILABLE)==1);
 assert(update_completed_steps(UPDATE_DOWNLOADING)==1 && update_active_step(UPDATE_DOWNLOADING)==1);
 assert(update_completed_steps(UPDATE_VERIFYING)==2 && update_active_step(UPDATE_VERIFYING)==2);
 assert(update_completed_steps(UPDATE_INSTALLING)==3 && update_active_step(UPDATE_INSTALLING)==3);
 assert(update_completed_steps(UPDATE_READY)==4 && update_active_step(UPDATE_READY)==-1);
 assert(update_completed_steps(UPDATE_ERROR)==0 && update_active_step(UPDATE_ERROR)==-1);
 return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 subprocess.run(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print('Updater visual phase rail matches real stages; percentages only reflect measured progress or verified-ready.')

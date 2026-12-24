"""Updater visual phase rail truthfulness and themed icon wiring."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
start=ui.index('static int update_completed_steps(')
end=ui.index('static void update_version_pair(',start)
draw=ui[end:ui.index('static void draw_music_library(',end)]
assert 'ICON_UPDATE' in draw and 'ICON_TRAY' in draw
assert 'case ICON_UPDATE:' in ui
assert 'if(phase==UPDATE_DOWNLOADING)' in draw
assert 'progress_bar((Rect){42,278,770,4},(int)percent,tone);' in draw
assert 'card(s,' not in draw and 'pill((Rect){cx-17,208,34,34}' in draw
assert 'update_confirm_cancel' in draw and 'update_confirm_ok' in draw
assert 'cc_text(CC_TX_UPDATE_STAGE_CONSENT)' in draw
assert 'draw_proto_shell' not in draw and 'draw_notch(' not in draw
assert 'update_version_pair(' in draw and 'update_note_installed' not in draw and 'update_notes_open' in draw and 'update_reader_installed' in draw
code='#include <assert.h>\n#include "update.h"\n'+ui[start:end]+r"""
int main(void){
 assert(update_completed_steps(UPDATE_IDLE)==0);
 assert(update_active_step(UPDATE_CHECKING)==0);
 assert(update_completed_steps(UPDATE_CURRENT)==1 && update_active_step(UPDATE_CURRENT)==-1);
 assert(update_completed_steps(UPDATE_AVAILABLE)==1 && update_active_step(UPDATE_AVAILABLE)==-1);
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

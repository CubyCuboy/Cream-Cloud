"""Opt-in display routing checks on host: persistence and real UI dispatch."""
from pathlib import Path
import subprocess, shutil, tempfile
root=Path(__file__).resolve().parents[1]
src=r'''
#include "experimental_display.h"
#include <assert.h>
static CcExperimentalPrefs read_text(const char *s) {
    FILE *f=tmpfile();assert(f&&fputs(s,f)>=0);rewind(f);
    CcExperimentalPrefs p=cc_experimental_read(f);fclose(f);return p;
}
int main(void){
    CcExperimentalPrefs p=cc_experimental_defaults();
    assert(!p.enabled&&p.mode==CC_ASYM_MIRROR);
    assert(!cc_asym_cycle(&p));
    const char *bad[]={"","0 1 2","1 2 2","1 1 3","1 1 -1","1 1","1 1 2 garbage"};
    for(unsigned n=0;n<sizeof(bad)/sizeof(*bad);n++){
        p=read_text(bad[n]);assert(!p.enabled&&p.mode==CC_ASYM_MIRROR);
    }
    p=read_text("1 0 2\n");assert(!p.enabled&&p.mode==CC_ASYM_MIRROR);
    cc_experimental_toggle(&p);
    assert(p.enabled&&p.mode==CC_ASYM_MIRROR);
    assert(cc_asym_cycle(&p)&&p.mode==CC_ASYM_TV_STATUS);
    assert(cc_asym_route(p,true,false,true)==CC_ASYM_TV_STATUS);
    for(unsigned dual=0;dual<2;dual++)for(unsigned blocked=0;blocked<2;blocked++)for(unsigned scope=0;scope<2;scope++)
        assert(cc_asym_route(p,dual,blocked,scope)==(dual&&!blocked&&scope?CC_ASYM_TV_STATUS:CC_ASYM_MIRROR));
    assert(cc_asym_cycle(&p)&&p.mode==CC_ASYM_PAD_STATUS);
    FILE *f=tmpfile();assert(f&&cc_experimental_write(f,p));rewind(f);
    p=cc_experimental_read(f);fclose(f);
    assert(p.enabled&&p.mode==CC_ASYM_PAD_STATUS);
    assert(cc_asym_route(p,true,false,true)==CC_ASYM_PAD_STATUS);
    cc_experimental_toggle(&p);
    assert(!p.enabled&&p.mode==CC_ASYM_MIRROR);
    cc_experimental_toggle(&p);
    assert(p.enabled&&p.mode==CC_ASYM_MIRROR);
    assert(cc_asym_tab(0,-1)==1&&cc_asym_tab(1,1)==0);
    assert(cc_asym_tab(1,0)==1);
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp);(tmp/'check.c').write_text(src)
    if shutil.which('cl'):
        subprocess.run(['cl','/nologo','/std:c11',f'/I{root}','check.c'],cwd=tmp,check=True)
        exe=tmp/'check.exe'
    else:
        exe=tmp/'check';subprocess.run(['cc','-std=c11','-Wall','-Werror','-I',str(root),str(tmp/'check.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
ui=(root/'ui.c').read_text()
main=(root/'main.c').read_text()
dashboard=(root/'experimental_display_ui.inc').read_text()
assert 'UI_EXPERIMENTAL_TILE)' in main and 'view.settings_page=UI_EXPERIMENTAL_PAGE' in main
assert 'ui_experimental_toggle(sd?' in main
assert 'view.settings_page==1 && index==UI_ASYM_CHOICE' in main
assert 'experimental_prefs.enabled && contains(asym_appearance_row(),x,y)' in ui
assert 'if(dy>0&&experimental_prefs.enabled)return UI_ASYM_CHOICE;' in ui
assert 'if(current==UI_ASYM_CHOICE)return !experimental_prefs.enabled||dy<0?APPEARANCE_PROFILES:current;' in ui
assert 'SDL_WINDOW_WIIU_TV_ONLY | SDL_WINDOW_WIIU_PREVENT_SWAP' in ui
assert 'SDL_WINDOW_WIIU_GAMEPAD_ONLY' in ui
assert ui.count('asym_dashboard(renderer,view,split)')==2
assert ui.count('asym_dashboard(pad_renderer,view,split)')==2
assert 'asym_presented=split;' in ui
assert 'ui_asym_presented_mode()' in main
assert 'split_drawn==CC_ASYM_TV_STATUS||asym_external_fence' in main
assert 'split_drawn==CC_ASYM_PAD_STATUS||asym_pad_touch_fence' in main
assert 'external_buttons=0;ir=(WiiPointerCursor){0}' in main
assert 'pad.tpNormal.touched=0' in main
assert 'ui_asym_gamepad_seen(pad_sample' in main
for guard in ('v->setup.active','update_ready_fence()','v->resting','v->now_playing','v->concentration.target.kind','v->delete_dialog','v->transfer.page!=TRANSFER_NONE','v->media_detail','v->save_detail'):
    assert guard in dashboard
for model in ('saves_game(v->game_selected)','saves_game_count()','media_count()','drive_view()->linked','v->queue->active','v->queue->pending'):
    assert model in dashboard
print('Experimental defaults/persistence/cycle, safe dual-display route, real presentation, settings dispatch and isolated inputs: passed.')

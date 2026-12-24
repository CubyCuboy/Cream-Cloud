"""Independent page/focus layers and LAN test/discovery action separation."""
from pathlib import Path
import os,subprocess,shutil,tempfile
r=Path(__file__).resolve().parents[1];u=(r/'ui.c').read_text('utf8');m=(r/'main.c').read_text('utf8')
def cut(s,a,b):i=s.index(a);return s[i:s.index(b,i+len(a))]
rail=cut(u,'static void draw_workspace_rail(', 'static void draw_proto_shell(')
assert 'i==active || focused' not in rail and 'i==active||focused' not in rail
assert 'nav_mark_frame(&nav_selection' in rail and 'nav_mark_frame(&nav_cursor' in rail
layer=cut(u,'static unsigned draw_nav_led(', 'static unsigned draw_shared_scroll(')
assert 'nav_sync(v,(unsigned)active,ms,visible)' in layer
assert 'nav_fill_gpu(out,selected,nav_dark_alpha())' in layer and 'nav_pointer_owns_outline(v)' in layer
assert 'draw_nav_led(renderer,view,notch_present)' in u and 'draw_nav_led(pad_renderer,view,notch_present)' in u
assert 'workspace_entry_started=transition_local==3' in u and 'if(cloud_entry_started||workspace_entry_started)transition_start=OSGetSystemTime();' in u
assert 'draw_lan_close_exit(renderer,previous_texture,notch_present)' in u and 'draw_lan_close_exit(pad_renderer,pad_previous,notch_present)' in u
assert 'prior_close_lan&&!close_lan' in u and 'gpu_lan_close_exit_started=notch_present' in u
assert 'notch_ticket_palette(view->queue_open)' in u and 'notch_ticket_palette(detailed)' in u
assert 'const uint32_t glyph=ticket.legend' in u
assert 'hud_ring_fraction(out,rest_hold_button.x+rest_hold_button.w/2,rest_hold_button.y+20,21,view->rest_arc_progress' in u
assert 'rest_gpu_arc!=view->rest_arc_progress' in u
assert 'const bool update_keys=ui_update_sheet(layout)' in m
assert 'WPAD_BUTTON_1)||near_1) buttons |= (layout->lan_ip_open||account_keys)?VPAD_BUTTON_Y:(update_keys||gallery_keys)?VPAD_BUTTON_L:VPAD_BUTTON_X' in m
assert 'WPAD_BUTTON_2)||near_2) buttons |= account_keys?VPAD_BUTTON_X:(layout->lan_ip_open||archive_key)?VPAD_BUTTON_PLUS:' in m and 'layout->update_layer==UPDATE_LAYER_OFFER)?VPAD_BUTTON_R:VPAD_BUTTON_Y' in m
assert 'const bool account_keys=layout->saved&&layout->save_accounts&&!layout->account_panel&&!layout->queue_open&&' in m
assert 'CC_TX_ACCOUNT_REMOTE_SET:CC_TX_ACCOUNT_BUTTON_SET' in u and 'CC_TX_ACCOUNT_REMOTE_REMOVE:CC_TX_ACCOUNT_BUTTON_REMOVE' in u
assert "case CC_NC_DETAIL:buttons|=VPAD_BUTTON_ZR" in m and "case CC_NC_RAIL:buttons|=VPAD_BUTTON_ZL" in m
handler=cut(m,'if (view.connections_open && !view.lan_ip_open && !view.target && !view.queue_open && !view.settings_open &&','lan_detail_done: ;')
assert 'lan_screen_command(hit,(buttons&VPAD_BUTTON_X)!=0,' in handler
assert 'remote_current&&(buttons&VPAD_BUTTON_Y)' in handler
assert 'lan_focus_command(view.lan_action,active)' in handler
assert 'lan_focus_step(view.lan_action' in handler and 'archive_key=layout->history' in m
body=cut(handler,'} else if (hit == UI_TEST_ALL) {','} else if (view.connection_selected < count')
assert 'connection_queue_probe(outbound,&view.connections[i].device,false)' in body
assert 'hit=UI_NONE;buttons=0;' in body and 'start_scan(' not in body and 'UI_SEARCH' not in body
assert '!remote_current && (buttons & VPAD_BUTTON_X)' not in handler
source=r"""
#include <assert.h>
#include <stdbool.h>
#include "smooth_ring.h"
enum{UI_NONE=-1,UI_SEARCH=-2,UI_TEST_ALL=-3,UI_STOP=-4,UI_HOST=-5,UI_DROP_LINK=-6,UI_LAN_IP=-7,UI_LAN_SHOW_IP=-8};
#include "lan_screen_input.h"
int main(void){
    /* Device presence cannot change the command. X remains test, not find. */
    assert(lan_screen_command(UI_NONE,true,false,false,false)==UI_TEST_ALL);
    assert(lan_screen_command(UI_NONE,false,true,false,false)==UI_SEARCH);
    assert(lan_screen_command(UI_TEST_ALL,false,true,false,false)==UI_TEST_ALL);
    assert(lan_screen_command(UI_TEST_ALL,false,false,false,true)==UI_TEST_ALL);
    assert(lan_screen_command(UI_SEARCH,true,false,false,false)==UI_SEARCH);
    assert(lan_screen_command(UI_NONE,true,true,false,false)==UI_TEST_ALL);
    assert(lan_screen_command(UI_NONE,false,false,true,true)==UI_STOP);
    assert(lan_screen_command(UI_NONE,false,false,true,false)==UI_HOST);
    assert(lan_screen_command(UI_NONE,false,false,false,false)==UI_NONE);
    /* Both host and manual IP remain reachable with zero devices. */
    unsigned focus=4,mask=0;
    for(unsigned i=0;i<7;++i){mask|=1u<<focus;focus=lan_focus_step(focus,1,0,0,false,false,false);}
    assert(mask==((1u<<4)|(1u<<1)|(1u<<5)|(1u<<6)));
    assert(lan_focus_command(4,false)==UI_HOST&&lan_focus_command(4,true)==UI_STOP);
    assert(lan_focus_command(5,false)==UI_LAN_IP);
    focus=4;mask=0;
    for(unsigned i=0;i<7;++i){mask|=1u<<focus;focus=lan_focus_step(focus,1,0,2,true,true,true);}
    assert(mask==0x3f && !(mask&(1u<<6)));
    unsigned distinct=0,last=0;
    for(unsigned f=1;f<=CC_RING_UNITS;f++){
       unsigned n=cc_ring_vertices(f);assert(n>=1&&n<=72&&n>=last);
       if(n!=last)distinct++;last=n;
    }
    assert(distinct==72);
    /* 21px radius is the enlarged cup ring; its exact endpoint still has
       fractional coverage between the same 24 legacy subdivisions. */
    assert(cc_ring_coverage_fraction(21,0,21,590)<cc_ring_coverage_fraction(21,0,21,600));
    assert(cc_ring_coverage_fraction(21,0,21,600)<cc_ring_coverage_fraction(21,0,21,610));
    assert(cc_ring_coverage_fraction(17,0,17,590)<cc_ring_coverage_fraction(17,0,17,600));
    assert(cc_ring_coverage_fraction(17,0,17,600)<cc_ring_coverage_fraction(17,0,17,610));
    for(unsigned s=0;s<=24;s++)assert(cc_ring_coverage(17,0,17,s)==cc_ring_coverage_fraction(17,0,17,s*100));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(source,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 args=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-lm','-o',exe]
 subprocess.run(args,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Actual activation distinct from focus, retained panel slide, theme-aware notch handles, Cerrar LAN departure, fine cup arc, and non-overlapping LAN commands passed.")

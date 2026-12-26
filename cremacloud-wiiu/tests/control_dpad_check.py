"""Designed controller D-pads: exact directional rotations and distinct silhouettes."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root = Path(__file__).resolve().parents[1]
ui = (root/'ui.c').read_text(encoding='utf-8')
assert 'draw_control_dpad(x,y,button,colors,style);return;' in ui
assert 'draw_control_dpad(x,y,direction,colors,CONTROL_WIIU);' in ui
setup=(root/'setup_ui.inc').read_text(encoding='utf-8')
shared=setup[setup.index('static void shared_control_tile('):setup.index('static void shared_controls_headings(')]
assert 'draw_pad_preview_as(r.x+12,r.y+35,PAD_DOWN,colors,(ControllerStyle)option)' in shared
assert 'if(option<CONTROL_STYLE_COUNT)' in shared
assert 'shared_control_tile(pane_rect(pane_wide,r)' in ui and 'shared_control_tile(r,p,focus,control_document_order[i]' in setup
assert 'if(!visible_pad_button(button))return;' in ui
assert 'draw_direction_caption(' in ui and 'draw_pad_button(x,y-4,direction' in ui
assert 'settings_scroll_down={' not in ui and 'settings_scroll_up={' not in ui
assert 'settings_root_hit(x,y,sc_owner==SC_SETTINGS?' in ui
assert 'settings_scroll_axis' not in ui and 'draw_direction_caption(panel.x+118,451' in ui
assert 'if(direction==PAD_UP && second==PAD_DOWN)' in ui
assert '!(notch_options&NOTCH_REDUCE_MOTION) && !add_motion' in ui
source=r"""
#include "control_dpad.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    const uint32_t colors[DPAD_PART_COUNT]={0,0x8e4f2bff,0xfdf0e0ff,0xc99a6aff,0x673c29ff,0xfdf0e0ff};
    for(unsigned s=0;s<CONTROL_STYLE_COUNT;++s){
        ControllerStyle style=(ControllerStyle)s;
        unsigned count[DPAD_PART_COUNT]={0};
        for(int y=-DPAD_SAMPLE_HALF;y<=DPAD_SAMPLE_HALF;y+=2)
            for(int x=-DPAD_SAMPLE_HALF;x<=DPAD_SAMPLE_HALF;x+=2) {
                DpadPart down=dpad_part(style,PAD_DOWN,x,y);
                ++count[down];
                assert(down==dpad_part(style,PAD_LEFT,-y,x));
                assert(down==dpad_part(style,PAD_RIGHT,y,-x));
                assert(down==dpad_part(style,PAD_UP,-x,-y));
            }
        assert(count[DPAD_CLEAR] && count[DPAD_RIM] && count[DPAD_FACE] &&
               count[DPAD_BEVEL] && count[DPAD_ACTIVE] && count[DPAD_ARROW]>=100);
        for(unsigned y=0;y<DPAD_SIDE;++y)for(unsigned x=0;x<DPAD_SIDE;++x){
            const uint32_t down=dpad_pixel(style,PAD_DOWN,x,y,colors);
            assert(down==dpad_pixel(style,PAD_LEFT,DPAD_SIDE-1-y,x,colors));
            assert(down==dpad_pixel(style,PAD_RIGHT,y,DPAD_SIDE-1-x,colors));
            assert(down==dpad_pixel(style,PAD_UP,DPAD_SIDE-1-x,DPAD_SIDE-1-y,colors));
        }
        unsigned active=0;
        for(unsigned yy=0;yy<DPAD_SIDE;yy++)for(unsigned xx=0;xx<DPAD_SIDE;xx++){
            unsigned glow=cc_axis_mask(style,xx,yy);active+=glow;
            assert(glow==cc_axis_mask(style,xx,DPAD_SIDE-1-yy));
        }
        assert(active>2550 && !cc_axis_mask(style,DPAD_SIDE+1,4));
        assert(!dpad_pixel(style,PAD_DOWN,0,0,colors));
    }
    for(unsigned t=0;t<1800u;t++){
        unsigned a=cc_axis_glow(t,0),b=cc_axis_glow(t,1);
        assert(a>=24 && a<=198 && b==cc_axis_glow(t+900u,0));
        if(t<900)assert(a<=cc_axis_glow(t+1u,0));
    }
    assert(cc_axis_glow(0,1)>cc_axis_glow(0,0));
    assert(dpad_part(CONTROL_WIIU,PAD_DOWN,0,0)==DPAD_BEVEL);
    assert(dpad_part(CONTROL_WIIU,PAD_DOWN,40,40)==DPAD_CLEAR);
    assert(dpad_part(CONTROL_PS4,PAD_DOWN,0,0)==DPAD_CLEAR);
    assert(dpad_part(CONTROL_PS4,PAD_DOWN,0,7)==DPAD_CLEAR);
    assert(dpad_part(CONTROL_PS4,PAD_DOWN,40,40)==DPAD_CLEAR);
    assert(dpad_part(CONTROL_PS4,PAD_DOWN,0,51)==DPAD_ARROW);
    assert(dpad_part(CONTROL_PS4,PAD_DOWN,0,-51)==DPAD_FACE);
    assert(dpad_part(CONTROL_XBOX,PAD_DOWN,40,40)==DPAD_BEVEL);
    assert(dpad_part(CONTROL_XBOX,PAD_DOWN,78,78)==DPAD_CLEAR);
    assert(!input_remote_has_button(PAD_R) && !input_remote_has_button(PAD_ZL));
    assert(input_remote_has_button(PAD_LEFT) && input_remote_has_button(PAD_DOWN));
    puts("Three native D-pad styles: four exact 90-degree rotations, antialias, separated Sony pieces, Xbox facets, physical Wii Remote mapping.");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(source,encoding='utf-8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c','/Fe:'+exe] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)

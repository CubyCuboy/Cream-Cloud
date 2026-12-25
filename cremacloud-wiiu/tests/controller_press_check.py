"""Actual sampled held/trigger paths, pressure motion, non-pointing focus and power guard."""
from pathlib import Path
import os,shutil,subprocess,tempfile,json,re
r=Path(__file__).resolve().parents[1];m=(r/"main.c").read_text("utf8");u=(r/"ui.c").read_text("utf8")
def cut(a,b):return m[m.index(a):m.index(b,m.index(a))]
# Independently allocated synthetic API bit values compile the native mapping.
vpad="A B X Y L R ZL ZR STICK_L STICK_R PLUS MINUS LEFT RIGHT UP DOWN HOME".split()
remote="A B 1 2 PLUS MINUS LEFT RIGHT UP DOWN HOME".split()
defs="\n".join(f"#define {family}_BUTTON_{name} (1u<<{i})" for family,names in (("VPAD",vpad),("WPAD_PRO",vpad),("WPAD",remote),("WPAD_NUNCHUK",["C","Z"])) for i,name in enumerate(names))
assert "cc_visual_gamepad((pad.hold|pad.trigger)&~pad.release)" in m
assert "cc_visual_remote(held,nh,extended)" in m and "const uint32_t held=(pad.hold|pad.trigger)&~pad.release;" in m
assert "external_visual_held[channel]=cc_visual_pro(lcdkeys,pro)" in m
assert "dirty|=cc_pad_pressure(&press,source,held,ms,reduce,view.controller_press);" in m
assert "wiimote_focus_navigation(track,(pad.trigger&arrows)||nunchuk_nav," in m
assert "case CC_NC_ALT1:near_1=true;" in m and "case CC_NC_ALT2:near_2=true;" in m
assert "if ((in & WPAD_BUTTON_1)||near_1)" in m and "if ((in & WPAD_BUTTON_2)||near_2)" in m
assert "case CC_NC_NOTCH:external_nunchuk_notch=true;buttons|=VPAD_BUTTON_MINUS;" in m
assert "case CC_NC_RAIL:buttons|=VPAD_BUTTON_ZL;" in m
assert "return external_nunchuk_notch?VPAD_BUTTON_MINUS:buttons;" in m
assert "view->nunchuk_control?PAD_ZL:view->wiimote_control?PAD_PLUS:PAD_ZL" in u
assert "cc_remote_live_hint(render_press,button,render_nunchuk,render_nunchuk_c_alias)" in u
assert "const int x=r.x+(r.w-legend_w)/2,y=r.y+REST_LCD_EYE_H+3;" in u
assert "if(power){sc_close();alerts_blur();draw_rest_controllers(view);}" in u
assert "view.rest_sleep_disconnect=false;view.rest_display_error=false;" in m
assert "audio_rest_mode(true);rest_display_close(&view.rest_display,controller_now);" in m
assert "rest_power_unchanged(&view)" in m and "view.rest_power_generations[ch]!=external_episode[ch].generation" in m
src=r'''
#include <assert.h>
#include <stdio.h>
#include "control_press.h"
#include "control_key_art.h"
#include "wiimote_pointer.h"
#include "rest_controller_power.h"
'''+defs+"\n"+cut("static uint32_t cc_visual_gamepad(","static bool external_lcd_latch")+r'''
int main(void){
    const uint32_t all=(1u<<CC_PRESS_KEYS)-2;
    assert(cc_visual_gamepad((1u<<17)-1)==(all&~CC_PAD_BIT(PAD_STYLUS)));
    assert(cc_visual_pro((1u<<17)-1,false)==(all&~(CC_PAD_BIT(PAD_STYLUS)|CC_PAD_BIT(PAD_L3)|CC_PAD_BIT(PAD_R3))));
    assert(cc_visual_pro((1u<<17)-1,true)==(all&~CC_PAD_BIT(PAD_STYLUS)));
    const uint32_t remote=cc_visual_remote(WPAD_BUTTON_1|WPAD_BUTTON_PLUS|WPAD_BUTTON_UP,3,false);
    assert(remote==(CC_PAD_BIT(PAD_X)|CC_PAD_BIT(PAD_PLUS)|CC_PAD_BIT(PAD_UP)));
    assert(cc_visual_remote(WPAD_BUTTON_1|WPAD_BUTTON_PLUS|WPAD_BUTTON_UP,3,true)==(remote|CC_PAD_BIT(PAD_ZL)|CC_PAD_BIT(PAD_ZR)));
    CcPadPressure p={0};uint8_t out[CC_PRESS_KEYS]={0};
    cc_pad_pressure(&p,0,CC_PAD_BIT(PAD_A),100,false,out);
    assert(!out[PAD_A]);unsigned prev=0;
    for(unsigned n=100;n<=176;n++){cc_pad_pressure(&p,0,CC_PAD_BIT(PAD_A),n,false,out);assert(out[PAD_A]>=prev&&!out[PAD_X]);prev=out[PAD_A];}
    assert(out[PAD_A]==255);
    cc_pad_pressure(&p,0,0,200,false,out);assert(out[PAD_A]==255);prev=255;
    for(unsigned n=201;n<=237;n++){cc_pad_pressure(&p,0,0,n,false,out);assert(out[PAD_A]<=prev);prev=out[PAD_A];}
    assert(prev>0&&prev<255);
    cc_pad_pressure(&p,0,CC_PAD_BIT(PAD_A),237,false,out);assert(out[PAD_A]==prev);
    cc_pad_pressure(&p,0,CC_PAD_BIT(PAD_A),313,false,out);assert(out[PAD_A]==255);
    cc_pad_pressure(&p,1,CC_PAD_BIT(PAD_B),314,false,out);assert(!out[PAD_A]&&!out[PAD_B]);
    cc_pad_pressure(&p,1,CC_PAD_BIT(PAD_B),390,true,out);assert(out[PAD_B]==255);
    cc_pad_pressure(&p,-1,0,391,false,out);assert(!out[PAD_B]);
    memset(out,0,sizeof out);assert(cc_remote_live_hint(out,PAD_X,true,false)==PAD_PLUS);
    out[PAD_X]=180;assert(cc_remote_live_hint(out,PAD_X,true,false)==PAD_X);
    out[PAD_PLUS]=20;assert(cc_remote_live_hint(out,PAD_X,true,false)==PAD_PLUS);
    assert(cc_remote_hint(PAD_X,false,false)==PAD_X&&cc_remote_hint(PAD_Y,true,true)==PAD_ZR&&cc_remote_hint(PAD_Y,true,false)==PAD_Y);
    assert(cc_remote_hint(PAD_MINUS,true,true)==PAD_MINUS&&cc_remote_hint(PAD_MINUS,true,false)==PAD_MINUS);
    assert(cc_remote_hint(PAD_MINUS,false,true)==PAD_MINUS&&cc_remote_hint(PAD_Y,false,true)==PAD_Y);
    memset(out,0,sizeof out);assert(cc_remote_live_hint(out,PAD_Y,true,true)==PAD_ZR);
    out[PAD_Y]=180;assert(cc_remote_live_hint(out,PAD_Y,true,true)==PAD_Y);
    out[PAD_ZR]=20;assert(cc_remote_live_hint(out,PAD_Y,true,true)==PAD_ZR);
    for(int rest=0;rest<2;rest++)for(int notch=0;notch<2;notch++)for(unsigned preview=0;preview<3;preview++){
        bool alias=cc_nunchuk_c_alias(rest,notch,preview);
        assert(alias==(!rest&&!notch&&!preview));
        assert(cc_nunchuk_shortcut(false,true,false,false,false,false,false,false,false,alias)==CC_NC_NOTCH);
        assert(cc_nunchuk_shortcut(false,true,false,false,true,true,false,false,false,alias)==CC_NC_NOTCH);
        assert(cc_nunchuk_shortcut(false,false,false,false,true,false,false,false,false,alias)==(alias?CC_NC_ALT2:CC_NC_DETAIL));
        assert(cc_nunchuk_shortcut(false,false,false,false,false,true,false,false,false,alias)==CC_NC_RAIL);
        assert(cc_nunchuk_shortcut(true,false,false,false,false,false,false,false,false,alias)==CC_NC_ALT1);
        assert(cc_nunchuk_shortcut(false,false,false,false,true,true,false,false,true,alias)==CC_NC_NONE);
        assert(cc_nunchuk_shortcut(false,true,false,false,false,false,true,false,false,alias)==CC_NC_NONE);
        assert(cc_nunchuk_shortcut(false,true,false,false,false,false,false,true,false,alias)==CC_NC_NONE);
        assert(cc_nunchuk_shortcut(false,false,true,false,true,false,false,false,false,alias)==CC_NC_NONE);
        assert(cc_nunchuk_shortcut(false,false,false,true,false,true,false,false,false,alias)==CC_NC_NONE);
    }
    for(unsigned material=0;material<CC_KEY_MATERIALS;material++)for(unsigned family=0;family<CONTROL_STYLE_COUNT;family++){
        for(int w=22;w<=34;w+=6)for(int round=0;round<2;round++){
            CcKeyFace initial=cc_key_face(material,w,22,0),pressed=cc_key_face(material,w,22,255);
            assert(pressed.t>initial.t&&pressed.b<=22*8&&pressed.r<=w*8&&pressed.l>=0);
            assert(pressed.t+pressed.b>initial.t+initial.b);
            if(material==CC_KEY_RETRO)assert(pressed.l+pressed.r>initial.l+initial.r);
            for(unsigned step=0;step<=255;step+=51){
                CcKeyFace f=cc_key_face(material,w,22,step);
                assert(f.l>=0&&f.t>=0&&f.r<=8*w&&f.b<=176);
                const int cx=(f.l+f.r)/2,cy=(f.t+f.b)/2;
                assert(cc_key_part_state(material,family,round,w,22,cx,cy,step)==CC_KEY_FACE);
                for(int y=0;y<22;y++)for(int x=0;x<w;x++){
                    uint8_t q[CC_KEY_PARTS];cc_key_coverage_state(material,family,round,w,22,x,y,step,q);
                    assert(q[0]+q[1]+q[2]+q[3]==16);
                }
            }
        }
    }
    WiiPointerTrack t={0};
    assert(wiimote_pointer_sample(&t,100,true,0,0,false,false,false));
    assert(wiimote_pointer_sample(&t,101,false,0,0,false,false,false));
    assert(!wiimote_focus_navigation(&t,false,false,false));
    assert(!wiimote_focus_navigation(&t,true,true,false)); /* simultaneous A must not activate */
    assert(!wiimote_focus_navigation(&t,true,false,true)); /* captured gestures own A/B */
    assert(wiimote_focus_navigation(&t,true,false,false)); /* explicit stick or cross edge */
    assert(!wiimote_pointer_sample(&t,120,false,0,0,true,true,false)); /* focused A */
    assert(wiimote_pointer_sample(&t,130,true,0,0,true,true,false)&&!t.cursor.clicked);
    WiiRestChord chord={0};WiiRestKeys x=wii_rest_keys(&chord,true,false);assert(!x.plus_tap);
    x=wii_rest_keys(&chord,true,true);assert(x.pressed&&x.held);
    x=wii_rest_keys(&chord,false,true);assert(x.released&&!x.plus_tap);
    x=wii_rest_keys(&chord,false,false);assert(!x.minus_tap);
    for(unsigned mask=0;mask<16;mask++)for(unsigned live=0;live<2;live++)for(unsigned display=0;display<2;display++){
        unsigned drop=99;bool ok=rest_controller_plan(REST_POWER_ALL,mask,-1,live,display,&drop);
        assert(ok==(live&&display&&mask!=0));if(ok)assert(drop==mask);
        ok=rest_controller_plan(REST_POWER_LCD,mask,-1,live,display,&drop);assert(ok==(live&&display));if(ok)assert(!drop);
        for(int keep=-1;keep<=4;keep++){
            ok=rest_controller_plan(REST_POWER_KEEP,mask,keep,live,display,&drop);
            bool expected=keep>=0&&keep<4&&display&&(mask&(1u<<keep))&&(mask&~(1u<<keep));
            assert(ok==expected);if(ok)assert(drop==(mask&~(1u<<keep))&&!(drop&(1u<<keep)));
        }
    }
    unsigned kinds[]={1,2,3,4};
    assert(rest_controller_signature(7,1,kinds)!=rest_controller_signature(7,0,kinds));
    unsigned old=rest_controller_signature(7,1,kinds);kinds[2]=2;assert(old!=rest_controller_signature(7,1,kinds));
    puts("Physical mapping, safe retarget/release, actual face geometry, Nunchuk focus/chords and exhaustive controller power plans passed.");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(src,"utf8");exe='check.exe' if os.name=='nt' else 'check'
 cc=['cl','/nologo','/std:c11','/utf-8','/I'+str(r),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(r),'check.c','-o',exe]
 subprocess.run(cc,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

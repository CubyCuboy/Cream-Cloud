"""Real shared section spacing and scroll geometry in both Wii U navigation widths.
No live console or preferences needed."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text(encoding='utf8')
def cut(a,b):
    i=u.index(a);return u[i:u.index(b,i+len(a))]
def one(prefix):return next(l for l in u.splitlines() if l.startswith(prefix))
geometry=cut('static const Rect sound_viewport=','static const Rect proto_settings_back=')+cut('enum { CACHE_DOC_H=','/* Full-screen update wizard;')+cut('enum { SETTINGS_DOC_TOP=','int ui_update_primary(')+cut('enum { NOTCH_DOC_TOP=','static Rect demo_option(')+one('static Rect language_choice(')+'\n'+cut('static const Rect internet_run=','static bool connection_speed_testing(')
branch=cut('            if(!contains(notch_doc_viewport,x,y))return UI_NONE;','\n        }')
control_geometry=cut('static Rect controller_tile(unsigned style){','static int movement_touch(')+cut('static Rect touch_pref_card(void){','/* Move to the adjacent visual row/column, not enum order. */')
code=r'''
#include <assert.h>
#include <stdio.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "appearance_theme.h"
#include "setup_wizard.h"
typedef struct {int x,y,w,h;} Rect;
#include "appearance_document.h"
#include "experimental_display.h"
enum {UI_ASYM_CHOICE=1000};
static CcExperimentalPrefs experimental_prefs;
#include "setup_layout.h"
#include "workspace_width.h"
#include "online_export_layout.h"
enum {WIDTH=854,HEIGHT=480,UI_NONE=-1,UI_NOTCH_PREVIEW_OPTION=8,UI_NOTCH_POPUPS_OPTION=9,UI_NOTCH_MUSIC_OPTION=10};
typedef struct {unsigned settings_page;} UiView;
static void audio_scroll_step(bool horizontal,int direction){(void)horizontal;(void)direction;}
#include "scroll_viewport.inc"
static int sc_scope(const UiView *v){return v->settings_page==11?SC_SETTINGS_OTHER:SC_NONE;}
static int sc_context(const UiView *v){return v->settings_page;}
static bool compact_drawer;static unsigned current_theme,solid_style;
static bool contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static bool overlap(Rect a,Rect b){return a.x<b.x+b.w&&a.x+a.w>b.x&&a.y<b.y+b.h&&a.y+a.h>b.y;}
'''+geometry+control_geometry+r'''
static int notch_hit(int x,int y){
'''+branch+r'''
}
static void gap(int head,int first,int last,int next){
    assert(first-head-SETTINGS_SECTION_H==SETTINGS_PAD);
    assert(next-last==SETTINGS_PAD);
}
int main(void){
    /* Four appearance controls and the wallpaper picker, including every
       option in each 480p document and the staged first-run document. */
    assert(APP_COLOR_HEADING-APP_DOC_TOP==SETTINGS_PAD);
    gap(APP_COLOR_HEADING,app_palette_card(0).y,app_palette_card(6).y+APP_COLOR_H,APP_MATERIAL_HEADING);
    gap(APP_MATERIAL_HEADING,appearance_aero.y,appearance_liquid_glass.y+appearance_liquid_glass.h,APP_PACKAGE_NOTE_TOP);
    assert(APP_MODE_HEADING-APP_PACKAGE_NOTE_TOP-APP_PACKAGE_NOTE_H==SETTINGS_PAD);
    assert(appearance_package_scroll.y==APP_PACKAGE_SCROLL_TOP&&appearance_package_scroll.h>=44);
    assert(APP_PACKAGE_SCROLL_TOP-(appearance_menu.y+appearance_menu.h)==SETTINGS_PAD);
    gap(APP_MODE_HEADING,appearance_light.y,appearance_light.y+appearance_light.h,APP_DISPLAY_HEADING);
    gap(APP_DISPLAY_HEADING,appearance_resolution.y,appearance_resolution.y+appearance_resolution.h,APP_NAV_HEADING);
    gap(APP_NAV_HEADING,appearance_menu.y,appearance_package_scroll.y+appearance_package_scroll.h,APP_WALLPAPER_HEADING);
    gap(APP_WALLPAPER_HEADING,app_intensity_card(false).y,app_wallpaper_card(WALLPAPER_COUNT-1).y+APP_WALLPAPER_H,APP_PATTERN_HEADING);
    gap(APP_PATTERN_HEADING,app_intensity_card(true).y,app_pattern_card(PANEL_PATTERN_COUNT-1).y+APP_PATTERN_H,APP_DECOR_END);
    assert(app_profiles_card(MATERIAL_AERO).y+APP_PROFILES_H+SETTINGS_PAD==APP_DOC_END);
    for(unsigned wide=0;wide<2;wide++){
        compact_drawer=wide;
        Rect p=settings_root_viewport();
        const unsigned ids[]={CONTROL_WIIU,CONTROL_TOUCH_OPTION,CONTROL_TOUCH_TRAIL,CONTROL_POINTER_SIZE};
        const unsigned ends[]={CONTROL_WIIU,CONTROL_REDUCE_MOTION,CONTROL_TOUCH_VIBRATION,CONTROL_HOVER};
        for(unsigned k=0;k<4;k++){
            gap(control_document_headings[k],control_document_top(ids[k]),control_document_top(ends[k])+control_document_height(ends[k]),
                k<3?control_document_headings[k+1]:CONTROL_DOC_END);
            Rect rows=control_document_box(ids[k],168,145,654),r=pane_rect(wide,rows);
            assert(r.x>=pane_x(wide,180)&&r.x+r.w<=pane_x(wide,810));
        }
        /* Rows and columns have a genuine 14px gutter and the selected
           hit bounds are no larger than the safe padded scroll viewport. */
        Rect a=control_document_box(CONTROL_POINTER_LIGHT,168,145,654),
             b=control_document_box(CONTROL_HOVER,168,145,654);
        assert(b.x-a.x-a.w>=14);
        Rect upper=control_document_box(CONTROL_POINTER_SIZE,168,145,654);
        assert(a.y-upper.y-upper.h>=14);
        for(unsigned i=0;i<CONTROL_OPTION_COUNT;i++){
            Rect box=control_document_box(i,168,145,654);
            assert(box.x>=173&&box.x+box.w<=817);
            const int pos=settings_document_reveal(0,box,150,CONTROL_DOC_H-10,CONTROL_DOC_RANGE);
            Rect shown=settings_document_row(box,pos);
            assert(shown.y>=150&&shown.y+shown.h<=145+CONTROL_DOC_H-5);
        }
        for(unsigned i=0;i<3;i++){
            Rect a=proto_settings_tile(i*4),b=proto_settings_tile(i*4+2);
            int head=SETTINGS_DOC_TOP+SETTINGS_PAD+i*SETTINGS_GROUP_H;
            gap(head,a.y,b.y+b.h,head+SETTINGS_GROUP_H);
            assert(a.x==p.x+12&&a.y+a.h+SETTINGS_ROW_GAP==b.y);
        }
        /* The system group retains its layout; Experimental/Diagnostics
           occupy the first row in the newly appended fourth group. */
        Rect new_a=proto_settings_tile(12),new_b=proto_settings_tile(13);
        int group4=SETTINGS_DOC_TOP+SETTINGS_PAD+3*SETTINGS_GROUP_H;
        assert(new_a.y==group4+SETTINGS_GROUP_HEAD+SETTINGS_PAD);
        assert(new_a.y==new_b.y&&!overlap(new_a,new_b));
        assert(new_b.x+new_b.w<=p.x+p.w-12);
        for(unsigned id=0;id<APPEARANCE_END;id++){
            Rect a=app_choice(id),r=pane_rect(wide,a);
            assert(r.x>=pane_x(wide,180)&&r.x+r.w<=pane_x(wide,828));
            for(unsigned i=0;i<id;i++)assert(!overlap(a,app_choice(i)));
        }
        /* Notch options still have 44px-height targets; a real shared rail
           is registered just once, separate from Sound's same scope key. */
        gap(NOTCH_HEAD_A,notch_setting_row(0).y,notch_setting_row(5).y+NOTCH_ROW_H,NOTCH_HEAD_B);
        gap(NOTCH_HEAD_B,notch_setting_row(6).y,notch_setting_row(8).y+NOTCH_ROW_H,NOTCH_HEAD_C);
        gap(NOTCH_HEAD_C,notch_setting_row(9).y,notch_setting_row(10).y+NOTCH_ROW_H,NOTCH_DOC_END);
        UiView v={.settings_page=11};
        sc_reset();sc_open(SC_SETTINGS_OTHER,notch_doc_viewport,1,1,NOTCH_DOC_H,0,NOTCH_DOC_H+NOTCH_DOC_RANGE,0);sc_close();
        assert(sc_scrollable(SC_SETTINGS_OTHER)&&sc_context(&v)==11);
        Rect rail=sc_track(SC_SETTINGS_OTHER,&notch_doc_viewport);
        assert(rail.x>notch_doc_viewport.x+notch_doc_viewport.w);
        /* Tested both physical input sources; drag the rail to its end. */
        for(int input=1;input<=2;input++){
            sc_reset();sc_open(SC_SETTINGS_OTHER,notch_doc_viewport,1,1,NOTCH_DOC_H,0,NOTCH_DOC_H+NOTCH_DOC_RANGE,0);sc_close();
            assert(ui_scroll_begin(&v,input,rail.x+2,rail.y+1,100));
            assert(ui_scroll_drag(input,rail.x+2,rail.y+rail.h-1,132));
            assert(sc_pos()>=NOTCH_DOC_RANGE-2);ui_scroll_release(input,143,false);
        }
        for(unsigned i=0;i<=UI_NOTCH_MUSIC_OPTION;i++){
            Rect a=notch_setting_row(i);assert(a.h>=44);
            notch_doc_pos=settings_document_reveal(0,a,NOTCH_DOC_TOP,NOTCH_DOC_H,NOTCH_DOC_RANGE);
            Rect r=settings_document_row(a,notch_doc_pos),z=pane_rect(wide,r);
            assert(contains(notch_doc_viewport,r.x+r.w/2,r.y+r.h/2));
            assert(notch_hit(pane_unx(wide,z.x+z.w/2),z.y+z.h/2)==(int)i);
            assert(notch_hit(r.x,NOTCH_DOC_TOP-1)==UI_NONE&&notch_hit(r.x,NOTCH_DOC_TOP+NOTCH_DOC_H)==UI_NONE);
            for(unsigned j=0;j<i;j++)assert(!overlap(a,notch_setting_row(j)));
        }
        for(notch_doc_pos=0;notch_doc_pos<=NOTCH_DOC_RANGE;notch_doc_pos++){
            const int headings[]={NOTCH_HEAD_A,NOTCH_HEAD_B,NOTCH_HEAD_C};
            for(unsigned h=0;h<3;h++){
                int y=headings[h]+SETTINGS_SECTION_H/2-notch_doc_pos;
                if(y>=NOTCH_DOC_TOP&&y<NOTCH_DOC_TOP+NOTCH_DOC_H)assert(notch_hit(210,y)==UI_NONE);
            }
        }
    }
    assert(sound_heading_tops[0]-sound_viewport.y==SETTINGS_PAD);
    gap(sound_heading_tops[0],player_card.y,player_controls[6].y+player_controls[6].h,sound_heading_tops[1]);
    gap(sound_heading_tops[1],player_controls[11].y,player_controls[11].y+player_controls[11].h,sound_heading_tops[2]);
    assert(SOUND_OPTION_COUNT==13);
    gap(sound_heading_tops[2],player_controls[4].y,player_controls[9].y+player_controls[9].h,sound_heading_tops[3]);
    gap(sound_heading_tops[3],player_controls[10].y,player_controls[5].y+player_controls[5].h,SOUND_DOC_END);
    gap(connection_headings[0],connection_options[0].y,connection_options[2].y+connection_options[2].h,connection_headings[1]);
    gap(connection_headings[1],connection_options[3].y,connection_options[4].y+connection_options[4].h,connection_headings[2]);
    assert(CONNECTION_OPTIONS==8&&sizeof(connection_headings)/sizeof(connection_headings[0])==3);
    assert(connection_options[5].y-connection_headings[2]-SETTINGS_SECTION_H==SETTINGS_PAD);
    assert(connection_options[CONNECTION_OPTIONS-1].y+connection_options[CONNECTION_OPTIONS-1].h==CONNECTION_DOC_TOP+CONNECTION_DOC_H+CONNECTION_DOC_RANGE);
    for(unsigned wide=0;wide<2;wide++){
        compact_drawer=wide;
        int pos=0;
        for(unsigned i=0;i<CONNECTION_OPTIONS;i++){
            Rect a=connection_options[i];
            if(i&&i!=3&&i!=5)assert(a.y-connection_options[i-1].y-connection_options[i-1].h==SETTINGS_ROW_GAP);
            for(unsigned j=0;j<i;j++)assert(!overlap(a,connection_options[j]));
            pos=settings_document_reveal(pos,a,CONNECTION_DOC_TOP,CONNECTION_DOC_H,CONNECTION_DOC_RANGE);
            assert(settings_document_fully_visible(a,CONNECTION_DOC_TOP,CONNECTION_DOC_H,pos));
            Rect shown=pane_rect(wide,settings_document_row(a,pos));
            assert(shown.x>=pane_x(wide,168)&&shown.x+shown.w<=pane_x(wide,822));
        }
        assert(pos==CONNECTION_DOC_RANGE);
    }
    assert(CACHE_DOC_TOP-(140+SETTINGS_SECTION_H)==SETTINGS_PAD);
    assert(language_choice(0).y-(170+SETTINGS_SECTION_H)==SETTINGS_PAD);
    const unsigned first[]={0,7,9,SETUP_WALLPAPER_INTENSITY,SETUP_PATTERN_INTENSITY},last[]={6,8,12,SETUP_PATTERN_FIRST-1,SETUP_PATTERN_INTENSITY-2};
    for(unsigned i=0;i<5;i++)gap(setup_appearance_headings[i],setup_appearance_top(first[i]),setup_appearance_top(last[i])+setup_appearance_height(last[i]),
        i==1?SETUP_PACKAGE_NOTE_TOP:i<4?setup_appearance_headings[i+1]:SETUP_APPEARANCE_END);
    assert(setup_appearance_headings[2]-SETUP_PACKAGE_NOTE_TOP-SETUP_PACKAGE_NOTE_H==SETTINGS_PAD);
    assert(online_settings_info.y>=(140+SETTINGS_SECTION_H)+4);
    Rect online[]={online_settings_info,online_settings_export,online_settings_share,online_settings_cache,online_settings_status};
    for(unsigned i=0;i<sizeof online/sizeof online[0];++i){
        Rect a=online[i];assert(a.x>=online_settings_panel.x&&a.x+a.w<=online_settings_panel.x+online_settings_panel.w);
        const int pos=settings_document_reveal(0,a,ONLINE_DOC_TOP,ONLINE_DOC_H,ONLINE_DOC_RANGE);
        assert(settings_document_fully_visible(a,ONLINE_DOC_TOP,ONLINE_DOC_H,pos));
        Rect shown=settings_document_row(a,pos);assert(shown.x>=online_settings_viewport.x&&shown.x+shown.w<=online_settings_viewport.x+online_settings_viewport.w);
        if(i)assert(a.y>=online[i-1].y+online[i-1].h+4);
        for(unsigned j=0;j<i;++j)assert(!overlap(a,online[j]));
    }
    assert(ONLINE_DOC_END-(online_settings_status.y+online_settings_status.h)>=SETTINGS_PAD);
    Rect power=controller_option_rect(CONTROL_POWER_SETTINGS),sensor=controller_option_rect(CONTROL_SENSOR_BAR);
    assert(power.y-(145+CONTROL_POWER_HEADING+SETTINGS_SECTION_H)==SETTINGS_PAD);
    assert(sensor.y-power.y-power.h==14);
    assert(!overlap(power,sensor));
    for(unsigned i=CONTROL_POWER_SETTINGS;i<CONTROL_SETTINGS_COUNT;++i){
        Rect row=controller_option_rect(i);
        int pos=settings_document_reveal(0,row,150,CONTROL_DOC_H-10,CONTROL_SETTINGS_DOC_RANGE);
        assert(settings_document_fully_visible(row,150,CONTROL_DOC_H-10,pos));
        assert(row.x>=173&&row.x+row.w<=817);
    }
    puts("Symmetric heading/option spacing across 10 grouped screens, both navigation widths, real notch rail/touch/IR scope, non-overlapping setup and live appearance options passed.");
    return 0;
}
'''
assert 'case 2:case 11:return SC_SETTINGS_OTHER;' in u
assert 'sc_open(SC_SETTINGS_OTHER,notch_doc_viewport' in u and 'if(!contains(notch_doc_viewport,x,y))return UI_NONE;' in u
assert 'else if(v->settings_page==11)notch_doc_pos=target' in u
assert 'notch_doc_last=v->settings_selected' in u
with tempfile.TemporaryDirectory(prefix='cream-spacing-') as tmp:
 d=Path(tmp);(d/'test.c').write_text(code,encoding='utf8');exe=d/('test.exe' if os.name=='nt' else 'test')
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'test.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'test.c','-lm','-o',str(exe)]
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(exe)],cwd=d,check=True)

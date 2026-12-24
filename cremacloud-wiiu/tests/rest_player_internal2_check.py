"""Actual Rest geometry, reversible selector and live rhythm bounds (no playback)."""
from pathlib import Path
import json, os, re, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
u=(root/'ui.c').read_text('utf8');m=(root/'main.c').read_text('utf8')
rect_name=['rest_player','rest_music_prev','rest_music_play','rest_music_next','rest_music_mute',
           'rest_music_loop','rest_music_order','rest_music_rockola','rest_music_art','rest_title_lane','rest_seek_summary',
           'rest_order_panel','rockola_frame','rockola_order_badge','rest_seek_panel','rest_volume_panel']
rects={name:tuple(map(int,re.search(r'\b'+name+r'=\{(\d+),(\d+),(\d+),(\d+)\}',u).groups())) for name in rect_name}
def intersects(a,b):
 return a[0]<b[0]+b[2] and b[0]<a[0]+a[2] and a[1]<b[1]+b[3] and b[1]<a[1]+a[3]
def within(a,b):
 return b[0]<=a[0] and b[1]<=a[1] and a[0]+a[2]<=b[0]+b[2] and a[1]+a[3]<=b[1]+b[3]
a,b,c=(rects[n] for n in ['rest_music_art','rest_title_lane','rest_seek_summary'])
assert a[0]+a[2]<b[0] and b[0]+b[2]<c[0] and abs((2*b[1]+b[3])-(2*c[1]+c[3]))<=8
assert b[2]>=350 and c[2]>=290 # preserve both title and real timeline
assert rects['rest_order_panel'][1]+rects['rest_order_panel'][3]+16<=rects['rest_music_order'][1]
assert not intersects(rects['rest_order_panel'],rects['rockola_order_badge'])
assert all(within(rects[n],rects['rest_player']) for n in rect_name[1:11])
order=u[u.index('static void draw_rest_order('):u.index('static void draw_pro_family_icon',u.index('static void draw_rest_order('))]
assert 'CC_TX_A_SELECT_0085' in order and 'PAD_B' not in order and 'CC_TX_B_' not in order
controls=u[u.index('static void draw_player_control'):u.index('static void rockola_cup_icon')]
assert '"2x"' not in controls and 'active?0:audio_level(0)' in controls
rest=m[m.index('const bool order_toggle=hit==UI_REST_ORDER_OPEN'):m.index('}else if(!view.rest_rockola && !audio_loop_music',m.index('const bool order_toggle=hit==UI_REST_ORDER_OPEN'))]
select=rest[rest.index('bool saved=audio_set_music_order'):];assert 'view.rest_order_phase=' not in select
assert 'order_toggle' in rest and 'buttons&VPAD_BUTTON_B' in rest and 'rest_order_reverse_since' in rest
assert 'rest_title_lane.x,rest_title_lane.y' in u and 'contains(rest_seek_summary,x,y)' in u
assert 'rest_rhythm_sample(live,levels,AUDIO_SPECTRUM_BARS' in u and 'rest_rhythm_segments(live,view->rest_rockola' in u
assert 'if(!renderer||capture)' in u[u.index('static void draw_rest(const UiView'):u.index('draw_rest_lcd_control(view,night,glow,light)')]
assert 'if(!view->rest_rockola||view->rest_order_phase)return calls' in u
# Both locale labels, at the actual body-font size and worst-case 34px shoulder.
catalog=(root/'localization_catalog.inc').read_text('utf8')
labels=[]
for name in ('CC_TX_REST_ORDER_SHORT','CC_TX_ORDER_SHUFFLE','CC_TX_ORDER_MANUAL'):
 match=re.search(r'CC_ITEM\('+name+r', \d+, (.+)\)',catalog);assert match
 labels+=json.loads('['+match[1]+']')
assert 'Mezcla' in labels and 'Shuffle' in labels
try:
 from PIL import ImageFont
 faces=[Path(os.environ.get('WINDIR','/none'))/'Fonts'/'segoeui.ttf',Path('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf')]
 for face in faces:
  if face.exists():
   font=ImageFont.truetype(str(face),16)
   assert max(font.getlength(x) for x in labels)<=rects['rest_music_order'][2]-40-41
   assert font.getlength('100%')<=rects['rest_music_mute'][2]-42-30
   print(face.name,'max order width',max(font.getlength(x) for x in labels),'available',rects['rest_music_order'][2]-81)
except ImportError: pass
assert all(len(x)*6<=rects['rest_music_order'][2]-81 for x in labels)
src=r"""
#include "rest_player_layout.h"
#include <assert.h>
int main(void){
 assert(rest_order_motion_offset(1,1000,1000)==16);
 assert(rest_order_motion_offset(1,1000,1236)==0);
 assert(rest_order_motion_offset(2,1000,1000)==0);
 assert(rest_order_motion_offset(2,1000,1236)==16);
 for(unsigned p=1;p<=2;p++)for(unsigned age=0;age<=REST_ORDER_MOTION_MS;age++){
    const uint64_t now=1000+age;
    int a=rest_order_motion_offset(p,1000,now);
    int b=rest_order_motion_offset(3-p,rest_order_reverse_since(1000,now),now);
    assert(a>=b-1&&a<=b+1);
 }
 assert(rest_order_key(false,false,false,0,true,false));
 assert(!rest_order_key(false,false,false,0,false,true));
 assert(rest_order_key(true,true,true,0,true,false)); /* physical Z */
 assert(!rest_order_key(true,true,false,0,false,true)); /* Nunchuk Y action */
 assert(rest_order_key(true,false,false,0,false,true)); /* plain Remote 2 */
 assert(!rest_order_key(true,false,true,0,false,true)); /* Rockola exclusion */
 assert(rest_order_key(true,false,true,1,false,true)); /* close open selector */
 unsigned levels[8]={0};RestRhythmRect r[REST_RHYTHM_BARS];
 assert(!rest_rhythm_layout(levels,8,false,r));
 for(unsigned i=0;i<8;i++)levels[i]=12*i+4;
 for(unsigned mode=0;mode<2;mode++){
    unsigned n=rest_rhythm_layout(levels,8,mode,r);
    assert(n==(mode?4:16));
    for(unsigned i=0;i<n;i+=2){
        RestRhythmRect a=r[i],b=r[i+1];
        assert(a.x+a.w+b.x==854&&a.w==b.w&&a.h==b.h&&a.y==b.y);
        assert(a.y>=110&&a.y+a.h<197); /* no overlap with order even mid-flight */
        assert(a.x+a.w<347&&b.x>507); /* real center cup */
        if(mode)assert(a.x+a.w<38&&b.x>=816); /* Rockola panel exclusive */
        if(i)assert(a.h>=r[i-2].h);
    }
 }
 /* Segments are real samples with measured peak hold, same geometry on TV/DRC. */
 RestRhythmState s={0};RestRhythmSegment seg[REST_RHYTHM_SEG_MAX];
 for(unsigned i=0;i<8;i++)levels[i]=100;
 rest_rhythm_sample(&s,levels,8,7,1000);
 assert(rest_rhythm_segments(&s,false,seg)==192);
 for(unsigned i=0;i<8;i++)levels[i]=0;
 rest_rhythm_sample(&s,levels,8,7,1010);assert(s.level[0]==100);
 rest_rhythm_sample(&s,levels,8,7,1040);assert(!s.level[0]&&s.peak[0]==100);
 unsigned n=rest_rhythm_segments(&s,false,seg);assert(n==32);
 for(unsigned i=0;i<n;i++)assert(seg[i].tone==3);
 rest_rhythm_sample(&s,levels,8,7,1240);assert(s.peak[0]<100);
 rest_rhythm_sample(&s,levels,8,8,1250);assert(!rest_rhythm_segments(&s,false,seg)); /* new track, real silence */
 for(unsigned i=0;i<8;i++)levels[i]=100;
 rest_rhythm_sample(&s,levels,8,8,1280);
 for(unsigned mode=0;mode<2;++mode){
    n=rest_rhythm_segments(&s,mode,seg);
    assert(n==(mode?32:192)&&n<REST_RHYTHM_SEG_MAX);
    for(unsigned i=0;i<n;++i){RestRhythmRect a=seg[i].rect;
       assert(a.y>=110&&a.y+a.h<197);
       assert((a.x+a.w<347)||(a.x>507));
       if(mode)assert(a.x+a.w<38||a.x>=816);
    }
 }
 return 0;
}
"""
with tempfile.TemporaryDirectory() as t:
 p=Path(t);(p/'check.c').write_text(src,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8',f'/I{root}','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Title/timeline, bilingual order/percentage, real mirrored rhythm and selector reversal/mapped input passed.')

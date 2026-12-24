"""Execute actual update-note card geometry/content with a clipped raster recorder."""
from pathlib import Path
import os, shutil, subprocess, tempfile

root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
start=ui.index('static void draw_update_note_content(')
end=ui.index('static void draw_update_notes_actions(',start)
paint=ui[start:end]
assert 'draw_update_notes_actions(view);' in ui
assert 'update_notes_due(&up_notes_motion,false)' in ui
assert 'update_notes_presented(&up_notes_motion,now,up_notes_sample_ms,reduce)' in ui
assert 'draw_update_note_cards(v,now,false);' in ui

code=r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "update_motion.h"
#include "localization.h"
typedef struct {int x,y,w,h;} Rect;
typedef enum {PAD_X,PAD_Y,PAD_L,PAD_R} PadButton;
typedef struct {bool wiimote_control;} UiView;
enum {ICON_INFO};
static bool capture;
static Rect sc_clip={0,0,854,480};
static const Rect up_notes_band={0,318,854,102};
static const Rect update_notes_open={24,326,UPDATE_NOTES_W,UPDATE_NOTES_H};
static UpdateNotesMotion up_notes_motion;
static uint64_t up_notes_sample_ms;
static bool up_notes_older;
static char up_notes_version[32];
static UpdateView doc;
static unsigned language,card_count,label_count,key_count;
static int body_font_h=19;
static Rect card_rect[2],label_rect[4];
static const char *label_text[4];
static PadButton pad_keys[2];
static uint32_t accent=1,ink=2,muted=3,cream=4;
static const char *catalog[CC_TX_COUNT][2]={
#define CC_ITEM(id,n,es,en) [id]={es,en},
#include "localization_catalog.inc"
#undef CC_ITEM
};
const char *cc_text(CcTextId id){assert(catalog[id][language]);return catalog[id][language];}
const UpdateView *update_view(void){return &doc;}
static bool overlaps(Rect a,Rect b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
static Rect intersect(Rect a,Rect b){
    const int x=a.x>b.x?a.x:b.x,y=a.y>b.y?a.y:b.y;
    const int ar=a.x+a.w,br=b.x+b.w,ab=a.y+a.h,bb=b.y+b.h;
    const int r=ar<br?ar:br,bot=ab<bb?ab:bb;
    return (Rect){x,y,r>x?r-x:0,bot>y?bot-y:0};
}
static void card(Rect r,uint32_t edge,uint32_t fill){
    assert(card_count<2&&r.w>0&&r.h==74);
    assert(r.x>=24&&r.x+r.w<=830&&r.y==326);
    card_rect[card_count++]=r;
}
static uint32_t icon_mix(uint32_t a,uint32_t b,unsigned t){return b;}
static uint32_t pad_colors(bool on){return ink;}
static int pad_width(PadButton key){return key==PAD_L||key==PAD_R?28:22;}
static void zone(Rect r){
    Rect clipped=intersect(r,sc_clip);
    if(!clipped.w||!clipped.h)return;
    assert(clipped.x>=24&&clipped.x+clipped.w<=830&&clipped.y>=326&&clipped.y+clipped.h<=400);
}
static void action_icon(int x,int y,int size,int icon,uint32_t col){zone((Rect){x,y,24,24});}
static void draw_pad_button(int x,int y,PadButton key,uint32_t colors){
    Rect raw={x,y,pad_width(key),22};zone(raw);
    Rect clipped=intersect(raw,sc_clip);
    if(clipped.w&&clipped.h){assert(key_count<2);pad_keys[key_count++]=key;}
}
static void draw_touch_chevron(int x,int y,bool forward,uint32_t color){assert(forward);zone((Rect){x-6,y-6,12,12});}
static int cloud_measure(const char *s,int size){
    int w=0;
    for(;*s;++s)if(((unsigned char)*s&0xc0)!=0x80)
        w+=*s==' '?4:body_font_h>=21?9:8;
    return w;
}
static void fit_label(int x,int y,int width,int size,uint32_t color,const char *s){
    assert(width>0&&cloud_measure(s,size)<=width); /* all fixture labels fit fully */
    Rect rect={x,y+(7*size-body_font_h)/2,cloud_measure(s,size),body_font_h};
    zone(rect);rect=intersect(rect,sc_clip);
    if(!rect.w||!rect.h)return;
    for(unsigned i=0;i<label_count;++i)assert(!overlaps(label_rect[i],rect));
    assert(label_count<4);label_rect[label_count]=rect;label_text[label_count++]=s;
}
"""+paint+r"""
static void reset(void){card_count=label_count=key_count=0;}
static bool saw(const char *s){for(unsigned i=0;i<label_count;++i)if(!strcmp(label_text[i],s))return true;return false;}
int main(void){
    /* Retarget from the displayed frame, never from a theoretical goal. */
    UpdateNotesMotion m={0};
    assert(update_notes_sync(&m,false,100,false)&&m.settled);
    assert(update_notes_widths(update_notes_split(&m,100,false)).left==806);
    assert(update_notes_sync(&m,true,120,false)&&update_notes_due(&m,false));
    update_notes_presented(&m,128,120,false);
    m.painted=update_notes_split(&m,248,false);
    const unsigned mid=m.painted;assert(mid>100&&mid<900);
    assert(update_notes_sync(&m,false,248,false)&&update_notes_split(&m,248,false)==mid);
    update_notes_presented(&m,250,248,false);
    assert(update_notes_split(&m,490,false)==0);
    update_notes_presented(&m,500,490,false);assert(!update_notes_due(&m,false));
    assert(update_notes_sync(&m,true,506,true)&&m.painted==1000);
    UpdateNotesWidths final=update_notes_widths(m.painted);assert(final.left==397&&final.right==397&&final.gap==12);
    for(language=0;language<2;++language)for(body_font_h=17;body_font_h<=23;body_font_h+=2)
    for(unsigned remote=0;remote<2;++remote){
        UiView v={.wiimote_control=remote};
        up_notes_motion=(UpdateNotesMotion){0};doc.phase=UPDATE_CURRENT;
        update_notes_sync(&up_notes_motion,false,100,true);
        reset();draw_update_note_cards(&v,100,true);
        assert(card_count==1&&card_rect[0].w==806&&key_count==1);
        assert(pad_keys[0]==(remote?PAD_X:PAD_L));
        assert(label_count==2&&saw(cc_text(CC_TX_UP_VIEW_NOTES_ACTION))&&saw(CREAM_UPDATE_VERSION));
        assert(label_rect[0].x<150&&label_rect[1].x>615); /* left action/right version */
        assert(sc_clip.w==854&&sc_clip.h==480);
        doc.phase=UPDATE_AVAILABLE;
        snprintf(doc.version,sizeof(doc.version),"0.9.10-fix2");
        snprintf(up_notes_version,sizeof(up_notes_version),"%s",doc.version);
        for(unsigned older=0;older<2;++older){
            up_notes_older=older;
            up_notes_motion=(UpdateNotesMotion){0};
            update_notes_sync(&up_notes_motion,true,500,false);
            update_notes_presented(&up_notes_motion,500,500,false);
            for(unsigned t=500;t<=740;t+=10){
                reset();draw_update_note_cards(&v,t,false);
                assert(card_count>=1&&card_count<=2);
                if(card_count==2)assert(!overlaps(card_rect[0],card_rect[1]));
            }
            assert(card_count==2&&card_rect[0].w==397&&card_rect[1].w==397);
            assert(card_rect[0].x-card_rect[1].x-card_rect[1].w==12);
            assert(key_count==2&&pad_keys[0]==(remote?PAD_Y:PAD_R)&&pad_keys[1]==(remote?PAD_X:PAD_L));
            assert(saw(cc_text(CC_TX_UP_NOTES_INSTALLED_CARD)));
            assert(saw(cc_text(older?CC_TX_UP_NOTES_SELECTED_CARD:CC_TX_UP_NOTES_NEW_CARD)));
            assert(saw(CREAM_UPDATE_VERSION)&&saw(doc.version));
        }
        /* A long unusual tag can use a second text row, with no overlap. */
        snprintf(doc.version,sizeof(doc.version),"123456789.1234567.123456789");
        snprintf(up_notes_version,sizeof(up_notes_version),"%s",doc.version);
        up_notes_motion=(UpdateNotesMotion){0};
        update_notes_sync(&up_notes_motion,true,800,true);
        reset();draw_update_note_cards(&v,800,true);
        assert(saw(doc.version)&&saw(cc_text(CC_TX_UP_NOTES_SELECTED_CARD)));
        assert(up_notes_motion.painted==1000&&sc_clip.w==854);
    }
    puts("Updater note cards: aligned left action/right version, actual split/gutter, clipped retarget, no overlapped texts, ES/EN and controller hints.");
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    subprocess.run(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else
                   ['cc','-std=c11','-I',str(root),'check.c','-o',exe],cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)

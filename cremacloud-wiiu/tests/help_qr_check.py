"""Technical QR prompts: extract real painter, bounded UTF-8 QR and scanner roundtrip when ZXing is installed."""
from pathlib import Path
import os,json,re,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
doc=(root/'help_ui.inc').read_text('utf8'); ui=(root/'ui.c').read_text('utf8'); catalog=(root/'localization_catalog.inc').read_text('utf8')
entries={}
for row in catalog.splitlines()[1:]:
 m=re.fullmatch(r'CC_ITEM\((\w+), (\d+), (.*)\)',row);entries[m.group(1)]=json.loads('['+m.group(3)+']')
# The phone reader, not the AI, decodes the QR: only the extracted text is sent.
es_hint,en_hint=entries['CC_TX_HELP_QR_HINT']
assert 'Escanea el QR con una app lectora del teléfono.' in es_hint
assert 'Copia el texto del prompt y envíalo a tu IA preferida.' in es_hint
assert 'Scan the QR with a reader app on your phone.' in en_hint
assert 'Copy the prompt text and send it to your chosen AI.' in en_hint
assert 'foto' not in es_hint.lower() and 'photo' not in en_hint.lower()
assert 'No incluye ni solicita credenciales' in entries['CC_TX_HELP_QR_PRIVATE'][0]
assert 'No credentials included or requested' in entries['CC_TX_HELP_QR_PRIVATE'][1]
for i in (0,1,15,16,17,18):
 for text in entries[f'CC_TX_HELP_QR_{i}']:
  assert 100<len(text.encode('utf8'))<=350 and not text.startswith(('http://','https://'))
  assert ('secretos' in text or 'secrets' in text) and 'CreamCloud Wii U' in text
  assert 'AIza' not in text and 'apps.googleusercontent.com' not in text
assert 'SD:/wiiu/apps/Cream_Cloud/confi/creamcloud-wiiu-oauth.json' in entries['CC_TX_HELP_QR_16'][0]
assert 'https://www.googleapis.com/auth/drive.file' in entries['CC_TX_HELP_QR_15'][1]
assert 'if(s->qr)return UI_NONE;' in doc and 'if(s->qr){draw_help_prompt(v);return;}' in doc
assert 'pill((Rect){x,y,side,side},0,0xffffffffu)' in doc and '0x000000ffu' in doc
# Exact native QR surface on a 480p canvas, no actual account fields.
source=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "help_qr.h"
static const char *const es[CC_TX_COUNT]={
#define CC_ITEM(id,n,es,en) [id]=es,
#include "localization_catalog.inc"
#undef CC_ITEM
};
static const char *const en[CC_TX_COUNT]={
#define CC_ITEM(id,n,es,en) [id]=en,
#include "localization_catalog.inc"
#undef CC_ITEM
};
static bool english;
bool cc_language_english(void){return english;}
const char *cc_text_in(CcTextId id,CcLanguageMode l){return l==CC_LANG_ENGLISH?en[id]:es[id];}
const char *cc_text(CcTextId id){return cc_text_in(id,english?CC_LANG_ENGLISH:CC_LANG_SPANISH);}
typedef struct{int x,y,w,h;}Rect;
enum {WIDTH=854,HEIGHT=480};static uint8_t image[WIDTH*HEIGHT];static Rect white;static unsigned calls;
static void pill(Rect b,int radius,uint32_t rgba){
 assert(!radius&&b.x>=469&&b.y>=87&&b.x+b.w<=805&&b.y+b.h<=423&&b.w>0&&b.h>0);
 if(!calls){assert(rgba==0xffffffffu&&b.w==b.h);white=b;}
 else assert(rgba==0x000000ffu&&b.x>=white.x&&b.y>=white.y&&b.x+b.w<=white.x+white.w&&b.y+b.h<=white.y+white.h);
 for(int y=b.y;y<b.y+b.h;y++)memset(image+y*WIDTH+b.x,rgba==0xffffffffu?255:0,b.w);
 ++calls;
}
'''+doc[doc.index('static bool help_draw_prompt_qr('):doc.index('static void draw_help_prompt(')]+r'''
/* Real wrapping with deliberately conservative body metrics at 480p.
 * Verify all three instruction lines are displayed before the prompt card. */
enum { border=1,cream=2,ink=3,muted=4 };
typedef struct {CcHelpState help;} UiView;
static const Rect help_back={36,438,141,36};
static void card(Rect r,unsigned edge,unsigned fill){(void)edge;(void)fill;assert(r.x>=0&&r.y>=0&&r.x+r.w<=WIDTH&&r.y+r.h<=HEIGHT);}
static void fit_label(int x,int y,int w,int size,unsigned color,const char *text){(void)size;(void)color;(void)text;assert(x>=0&&x+w<=WIDTH&&y>=0&&y<HEIGHT);}
static void shortcut_id(Rect r,CcTextId id){(void)r;(void)id;}
static int cloud_measure(const char *s,int size){(void)size;int w=0;for(;*s;++s)if(((unsigned char)*s&0xc0)!=0x80)w+=11;return w;}
static int cloud_font_height(int size){(void)size;return 19;}
static char visible_hint[512];static unsigned hint_lines;
static void cloud_top_label(int x,int y,int w,int size,uint32_t color,const char *s){
    (void)size;(void)color;
    if(x!=36||y<138||y>=202)return;
    assert(w==414&&cloud_measure(s,1)<=w&&y+cloud_font_height(1)<=202);
    if(hint_lines++)strcat(visible_hint," ");
    strcat(visible_hint,s);
}
''' + ui[ui.index('static size_t cloud_line(char line[192],const char *text,int width,int size)\n{'):ui.index('static int cloud_center_wrap(')] + doc[doc.index('static void draw_help_prompt('):doc.index('static void draw_help(const UiView')] + r'''
int main(void){
 unsigned rendered=0;
 for(unsigned a=1;a<=CC_HELP_ARTICLES;a++){
    const CcTextId id=cc_help_qr_prompt(a);if(id==CC_TX_EMPTY)continue;
    for(unsigned l=0;l<2;l++){
        english=l;memset(image,42,sizeof image);calls=0;
        assert(help_draw_prompt_qr(a)&&calls>100);uint8_t qr[CC_HELP_QR_BUFFER];assert(cc_help_qr_encode(cc_text(id),qr));
        const int scale=cc_help_qr_scale(qr),modules=qrcodegen_getSize(qr),side=(modules+8)*scale;
        assert(scale>=4&&side==white.w);const int quiet=scale*4;
        for(int y=0;y<white.h;y++)for(int x=0;x<white.w;x++){
            uint8_t actual=image[(white.y+y)*WIDTH+white.x+x];
            if(y<quiet||x<quiet||y>=side-quiet||x>=side-quiet)assert(actual==255);
            else assert(actual==(qrcodegen_getModule(qr,(x-quiet)/scale,(y-quiet)/scale)?0:255));
        }
        char path[80];snprintf(path,sizeof path,"qr-%u-%u.pgm",a,l);FILE *f=fopen(path,"wb");assert(f);
        fprintf(f,"P5\n854 480\n255\n");assert(fwrite(image,1,sizeof image,f)==sizeof image);fclose(f);
        snprintf(path,sizeof path,"qr-%u-%u.txt",a,l);f=fopen(path,"wb");assert(f);
        const char *text=cc_text(id);assert(fwrite(text,1,strlen(text),f)==strlen(text));fclose(f);
        /* Cache retesting the same locale is deterministic. */
        uint8_t before[sizeof image];memcpy(before,image,sizeof image);calls=0;memset(image,42,sizeof image);
        assert(help_draw_prompt_qr(a)&&!memcmp(image,before,sizeof image));
        UiView view={0};view.help.article=a;
        calls=0;hint_lines=0;visible_hint[0]=0;
        draw_help_prompt(&view);
        assert(calls>100&&hint_lines>=1&&hint_lines<=3);
        assert(!strcmp(visible_hint,cc_text(CC_TX_HELP_QR_HINT)));
        ++rendered;
    }
 }
 assert(rendered==12);uint8_t qr[CC_HELP_QR_BUFFER];assert(!cc_help_qr_encode("",qr));
 char bad[CC_HELP_QR_MAX_BYTES+2];memset(bad,'a',sizeof bad);bad[sizeof bad-1]=0;assert(!cc_help_qr_encode(bad,qr));
 assert(!cc_help_qr_available(3)&&!help_draw_prompt_qr(3));
 puts("12 native 854x480 QR raster payloads, 4-module quiet zones, module scale, bounded capacity and cache checked.");
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(source,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 qrcode=root/'third_party/qrcodegen.c'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c',str(qrcode)] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c',str(qrcode),'-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
 try:
  import zxingcpp
  from PIL import Image
 except ImportError:
  print('Independent scanner not installed: native QR matrix/raster checks passed; optional decode requires zxing-cpp and Pillow.')
 else:
  for img in sorted(p.glob('qr-*.pgm')):
   expected=img.with_suffix('.txt').read_text('utf8');result=zxingcpp.read_barcode(Image.open(img))
   assert result is not None and result.valid,(img.name,result)
   assert result.text==expected,(img.name,result.text,expected)
  print('Independent ZXing decoded every native 480p QR in ES/EN with exact UTF-8 text (12/12).')

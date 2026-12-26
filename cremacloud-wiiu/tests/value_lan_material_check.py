"""Actual shared value/LAN material painter, CPU and retained GPU geometry.
Optional native raster proof (PPM): pass a destination path; no device/network."""
from pathlib import Path
import os,shutil,subprocess,tempfile,sys
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
def cut(a,b):i=ui.index(a);return ui[i:ui.index(b,i+1)]
assert 'draw_value_layers(out,&progress.value,alpha)' in ui
assert 'draw_value_layers(NULL,&progress.rail,255)' in ui
assert 'if(percent>=0)socket.w=at;' in ui
assert 'if(view->verification_phase!=LAN_VERIFY_PING)lan_verify_packet(' in ui
assert 'if(!lan_motion.kind||transition_start||gpu_notch_started||(notch_options&NOTCH_REDUCE_MOTION))return 0;' in ui
assert 'if(view->lan_receive_progress>=0)snprintf' in ui
assert 'draw_value_steps(' in (root/'setup_ui.inc').read_text('utf8')
code=r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "appearance_theme.h"
#include "graphite_material.h"
typedef struct{int x,y,w,h;}Rect;
#include "material_clip.h"
#include "lan_fx_material.h"
enum{WIDTH=1056,HEIGHT=690};
typedef uint8_t Uint8;
typedef Rect SDL_Rect;typedef struct{int x,y;}SDL_Point;
typedef struct{uint32_t color;}SDL_Renderer;
static uint32_t canvas[WIDTH*HEIGHT],reference[WIDTH*HEIGHT],cream,ink,border,accent;
static unsigned solid_style;
static uint8_t *capture;
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static int rounded_opaque_inset(int,int);
static void horizontal(int x,int y,int w,uint32_t c){
 if(y<sc_clip.y||y>=sc_clip.y+sc_clip.h)return;
 int hi=x+w;if(x<sc_clip.x)x=sc_clip.x;if(hi>sc_clip.x+sc_clip.w)hi=sc_clip.x+sc_clip.w;
 for(int px=x;px<hi;px++)canvas[y*WIDTH+px]=c;
}
static int SDL_SetRenderDrawColor(SDL_Renderer *out,Uint8 r,Uint8 g,Uint8 b,Uint8 a){out->color=((uint32_t)r<<24)|((uint32_t)g<<16)|((uint32_t)b<<8)|a;return 0;}
static int SDL_RenderFillRects(SDL_Renderer *out,const SDL_Rect *arr,int n){
 for(int i=0;i<n;i++)for(int y=arr[i].y;y<arr[i].y+arr[i].h;y++)for(int x=arr[i].x;x<arr[i].x+arr[i].w;x++)
  if(x>=0&&x<WIDTH&&y>=0&&y<HEIGHT)canvas[y*WIDTH+x]=cc_scroll_mix(canvas[y*WIDTH+x],out->color,out->color&255u);
 return 0;
}
static int SDL_RenderFillRect(SDL_Renderer *out,const SDL_Rect *r){return SDL_RenderFillRects(out,r,1);}
static int SDL_RenderDrawLines(SDL_Renderer *out,const SDL_Point *pts,int n){
 for(int i=1;i<n;i++){int x=pts[i-1].x,y=pts[i-1].y,bx=pts[i].x,by=pts[i].y,dx=abs(bx-x),dy=-abs(by-y),sx=x<bx?1:-1,sy=y<by?1:-1,err=dx+dy;
  for(;;){SDL_RenderFillRect(out,&(Rect){x,y,1,1});if(x==bx&&y==by)break;int twice=2*err;if(twice>=dy){err+=dy;x+=sx;}if(twice<=dx){err+=dx;y+=sy;}}
 }return 0;
}
"""+cut('static uint32_t icon_mix(uint32_t from, uint32_t to, unsigned amount)\n{','static uint32_t theme_fill(')+cut('static unsigned pill_coverage(','static const uint8_t glyphs[')+cut('static int rounded_opaque_inset(int radius,int edge)\n{','/* The Retro bezel')+cut('static void lan_render_fill(SDL_Renderer *output,Rect rect,uint32_t color)','static unsigned lan_render_dot(')+cut('static void capture_fill_gpu(void *ctx,Rect r,int radius,uint32_t color)\n{','static void capture_drc_gpu_badge(')+cut('static void shared_scroll_capsule(SDL_Renderer *out,Rect r,uint32_t color)','static unsigned save_rail_width(')+cut('static unsigned draw_value_layers(SDL_Renderer *out,const CcScrollPlan *p,unsigned opacity)','static CcValuePlan live_value_plan(')+cut('static unsigned lan_fx_paint(SDL_Renderer *out,const CcScrollPlan *plan,unsigned opacity)','static unsigned lan_fx_activity_draw(')+cut('static unsigned lan_material_outline(SDL_Renderer *out,Rect rect,int radius,uint32_t color,unsigned opacity)','static unsigned lan_draw_waves(')+r"""
static uint32_t muted,green;
static uint32_t theme_error(void){return 0xc44a48ff;}
static unsigned notch_options,registered_n;static Rect registered;
enum{NOTCH_REDUCE_MOTION=1,MOTION_LAN_ACTIVITY_IN=2,MOTION_LAN_ACTIVITY_OUT=3};
static int registered_kind;
static bool add_motion(Rect area,uint32_t color,int motion){registered_n++;registered=area;registered_kind=motion;return true;}
#define OSTicksToMilliseconds(t) (t)
static unsigned OSGetSystemTime(void){return 500;}
"""+cut('static CcValuePlan live_value_plan(','/* Discrete presets')+cut('static uint32_t lan_fx_tone(CcLanFxRole role)','static unsigned lan_fx_paint(')+cut('static unsigned lan_fx_activity_draw(','static unsigned lan_fx_handshake_draw(')+cut('static void lan_meter(Rect track,int percent,bool moving,CcLanFxRole role)','static bool sending(SendState state);')+r"""
static bool inside(Rect a,Rect b){return a.w>0&&a.h>0&&a.x>=b.x&&a.y>=b.y&&a.x+a.w<=b.x+b.w&&a.y+a.h<=b.y+b.h;}
static unsigned hash(const CcValuePlan *p){unsigned h=2166136261u;for(unsigned i=0;i<p->rail.count;i++)h=(h^p->rail.layers[i].shape^p->rail.layers[i].color)*16777619u;for(unsigned i=0;i<p->value.count;i++)h=(h^p->value.layers[i].shape^p->value.layers[i].color)*16777619u;return h;}
static double light(uint32_t c){double v=0,weight[]={.2126,.7152,.0722};for(unsigned i=0;i<3;i++){double x=(double)((c>>(24-i*8))&255)/255;v+=(x<=.04045?x/12.92:pow((x+.055)/1.055,2.4))*weight[i];}return v;}
static double ratio(uint32_t a,uint32_t b){double x=light(a),y=light(b);return (fmax(x,y)+.05)/(fmin(x,y)+.05);}
static uint32_t core(const CcScrollPlan *p,int x,int y){uint32_t c=0;for(unsigned i=0;i<p->count;i++){CcScrollLayer a=p->layers[i];if(a.shape!=CC_SCROLL_DOTS&&x>=a.box.x&&x<a.box.x+a.box.w&&y>=a.box.y&&y<a.box.y+a.box.h)c=a.color;}return c;}
static void paint(uint32_t color){for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=color;}
static void checked(const CcScrollPlan *p,Rect allowed){assert(p->count<=CC_SCROLL_LAYERS);for(unsigned i=0;i<p->count;i++){assert(inside(p->layers[i].box,allowed));}}
static void values(void){
 double min_ratio[MATERIAL_COUNT];unsigned signatures[MATERIAL_COUNT];for(unsigned m=0;m<MATERIAL_COUNT;m++)min_ratio[m]=99;
 for(unsigned m=0;m<MATERIAL_COUNT;m++)for(unsigned theme=0;theme<THEME_COUNT;theme++)for(unsigned mode=0;mode<2;mode++){
  const Palette *p=appearance_material_palette(theme,mode!=0,m);solid_style=m;cream=p->surface;accent=p->primary;ink=p->text;border=p->outline;
  const Rect track={80,40,200,8};
  for(unsigned compact=0;compact<2;compact++)for(unsigned hot=0;hot<2;hot++)for(unsigned v=0;v<=100;v++){
   int actual=cc_value_at(track,v,100);assert(actual==(int)v*track.w/100);
   CcValuePlan plan=cc_value_plan(m,cream,border,accent,ink,track,actual,hot,compact,true);
   assert(plan.at==actual&&plan.thumb.x+plan.thumb.w/2==track.x+actual&&plan.thumb.y+plan.thumb.h/2==track.y+track.h/2);
   Rect rail=plan.rail.layers[0].box;assert(rail.x==track.x&&rail.w==track.w);
   checked(&plan.rail,rail);
   Rect fill={rail.x,rail.y,actual,rail.h};
   for(unsigned i=0;i<plan.value.count;i++)assert(inside(plan.value.layers[i].box,fill)||inside(plan.value.layers[i].box,plan.thumb));
   if(v==50&&!hot&&!compact){
    uint32_t a=core(&plan.rail,260,44),b=core(&plan.value,130,44);assert(a&&b);
    double c=ratio(a,b);if(c<min_ratio[m])min_ratio[m]=c;
    if(theme==2&&!mode)signatures[m]=hash(&plan);
   }
  }
  /* The same production layer painter draws CPU and GPU, with exact core
   * location, clipped extents and material from the common plan. Edge AA may differ. */
  CcValuePlan plan=cc_value_plan(m,cream,border,accent,ink,track,100,true,false,true);
  paint(p->surface);draw_value_layers(NULL,&plan.rail,255);draw_value_layers(NULL,&plan.value,255);
  memcpy(reference,canvas,sizeof canvas);paint(p->surface);SDL_Renderer gpu={0};
  draw_value_layers(&gpu,&plan.rail,255);draw_value_layers(&gpu,&plan.value,255);
  assert(reference[44*WIDTH+180]==canvas[44*WIDTH+180]);
  for(int y=20;y<65;y++)for(int x=60;x<300;x++){
    Rect allowed={track.x-9,track.y-6,track.w+18,20};
    if(!inside((Rect){x,y,1,1},allowed))assert(canvas[y*WIDTH+x]==p->surface&&reference[y*WIDTH+x]==p->surface);
  }
  /* Fade overlays respect opacity exactly: zero is no draw, not a black rail. */
  paint(p->surface);assert(draw_value_layers(&gpu,&plan.value,0)==0);assert(canvas[44*WIDTH+180]==p->surface);
 }
 for(unsigned m=0;m<MATERIAL_COUNT;m++){
  printf("Value material %u minimum active/empty core contrast %.2f\n",m,min_ratio[m]);
  assert(min_ratio[m]>=3.0);
  for(unsigned n=0;n<m;n++)assert(signatures[m]!=signatures[n]);
 }
 assert(cc_value_at((Rect){4,4,123,8},UINT32_MAX-1,UINT32_MAX)==122&&cc_value_at((Rect){4,4,123,8},UINT32_MAX,UINT32_MAX)==123);
}
static void meter(void){
    solid_style=MATERIAL_AERO;const Palette *p=appearance_material_palette(0,false,solid_style);
    cream=p->surface;ink=p->text;accent=p->primary;border=p->outline;muted=p->secondary;green=p->success;
    const Rect track={50,60,107,6};paint(cream);
    registered_n=0;lan_meter(track,37,true,CC_LAN_SEND);
    assert(registered_n==1&&registered_kind==MOTION_LAN_ACTIVITY_OUT&&registered.w==107*37/100&&registered.x==track.x&&registered.h==2);
    registered_n=0;lan_meter(track,-1,true,CC_LAN_RECEIVE);
    assert(registered_n==1&&registered_kind==MOTION_LAN_ACTIVITY_IN&&registered.w==track.w);
    registered_n=0;lan_meter(track,20,false,CC_LAN_SEND);assert(!registered_n);
    lan_meter(track,0,true,CC_LAN_SEND);assert(!registered_n);
    notch_options=NOTCH_REDUCE_MOTION;lan_meter(track,75,true,CC_LAN_RECEIVE);assert(!registered_n);notch_options=0;
}
static void lan(void){
 for(unsigned m=0;m<MATERIAL_COUNT;m++)for(unsigned mode=0;mode<2;mode++){
  const Palette *p=appearance_material_palette(2,mode!=0,m);
  const uint32_t probe=cc_lan_fx_tone(CC_LAN_PROBE,p->primary,p->secondary,p->success,0xff4040ff);
  const uint32_t reply=cc_lan_fx_tone(CC_LAN_REPLY,p->primary,p->secondary,p->success,0xff4040ff);
  assert(reply==p->success&&cc_lan_fx_tone(CC_LAN_SEARCH,p->primary,p->secondary,p->success,0xff4040ff)==p->primary);
  const Rect socket={20,30,77,5},row={40,40,44,2};
  for(unsigned t=0;t<2700;t+=11){
   for(unsigned rev=0;rev<2;rev++){
    CcScrollPlan activity=cc_lan_fx_activity(m,socket,t,rev,probe,p->surface);checked(&activity,socket);
    for(unsigned i=0;i<activity.count;i++)assert(activity.layers[i].box.w<=12);
    CcScrollPlan packet=cc_lan_fx_verify_packet(m,(Rect){20,20,100,9},t,rev,probe,p->surface);
    assert((packet.count!=0)==(rev==(t%1600u>=800u)));checked(&packet,(Rect){20,20,100,9});
   }
   CcScrollPlan mark=cc_lan_fx_row_packet(m,row,(int)t-100,reply,p->surface);checked(&mark,row);
   CcScrollPlan handshake=cc_lan_fx_handshake(m,socket,t,probe,p->surface);checked(&handshake,socket);
   CcScrollPlan packet=cc_lan_fx_packet(m,80,80,t,probe,p->surface,p->text);checked(&packet,(Rect){64,64,32,32});
  }
  CcLanFxPoint points[25];Rect bounds={30,30,200,60};unsigned n=cc_lan_fx_outline(m,bounds,12,points);
  assert(n>=13&&n<=25&&points[0].x==points[n-1].x&&points[0].y==points[n-1].y);
  for(unsigned i=0;i<n;i++)assert(inside((Rect){points[i].x,points[i].y,1,1},bounds));
 }
}
"""+cut('static const uint8_t glyphs[95][7] = {','};\n')+r"""
};
static void word(int x,int y,const char *txt,uint32_t color,int scale){
 for(;*txt;txt++,x+=6*scale){unsigned ch=(unsigned char)*txt;if(ch<32||ch>126)continue;for(int r=0;r<7;r++)for(int c=0;c<5;c++)if(glyphs[ch-32][r]&(1u<<(4-c)))pill((Rect){x+c*scale,y+r*scale,scale,scale},0,color);}
}
static void proof(const char *path){
 paint(0x14181fff);word(20,12,"CONTROLES + LAN / RENDER NATIVO",0xffffffffu,2);
 static const char *names[]={"AERO","SOLIDO","RETRO","GRAFITO","SERIGRAFIA","MUSICA"};
 for(unsigned m=0;m<MATERIAL_COUNT;m++)for(unsigned mode=0;mode<2;mode++){
  solid_style=m;const Palette *p=appearance_material_palette(2,mode!=0,m);cream=p->surface;accent=p->primary;border=p->outline;ink=p->text;
  int x=12+(int)mode*522,y=39+(int)m*107;
  pill((Rect){x,y,510,101},6,p->base);pill((Rect){x+4,y+4,502,93},4,cream);
  word(x+12,y+10,names[m],ink,2);word(x+172,y+12,m==MATERIAL_MUSICA?"OSCURO FIJO":mode?"OSCURO":"CLARO",p->secondary,1);
  Rect v={x+28,y+43,195,8},seek={x+28,y+72,195,4};
  CcValuePlan vp=cc_value_plan(m,cream,border,accent,ink,v,cc_value_at(v,63,100),true,false,true);
  draw_value_layers(NULL,&vp.rail,255);draw_value_layers(NULL,&vp.value,255);word(x+230,y+42,"63%",ink,1);
  vp=cc_value_plan(m,cream,border,accent,ink,seek,cc_value_at(seek,30,100),false,true,true);
  draw_value_layers(NULL,&vp.rail,255);draw_value_layers(NULL,&vp.value,255);word(x+230,y+70,"30%",ink,1);
  Rect socket={x+286,y+45,194,5};
  vp=cc_value_plan(m,cream,border,accent,ink,socket,98,false,true,false);draw_value_layers(NULL,&vp.rail,255);draw_value_layers(NULL,&vp.value,255);
  CcScrollPlan a=cc_lan_fx_activity(m,(Rect){socket.x,socket.y+1,98,3},580,false,ink,cream);lan_fx_paint(NULL,&a,255);
  word(x+288,y+30,"ENVIO 50%",ink,1);
  CcScrollPlan hand=cc_lan_fx_handshake(m,(Rect){x+288,y+76,96,5},475,accent,cream);lan_fx_paint(NULL,&hand,255);
  CcScrollPlan packet=cc_lan_fx_packet(m,x+458,y+77,340,cc_lan_fx_tone(CC_LAN_RECEIVE,accent,p->secondary,p->success,0xe54c42ff),cream,ink);lan_fx_paint(NULL,&packet,255);
  lan_material_outline(NULL,(Rect){x+421,y+58,74,37},8,accent,190);word(x+288,y+60,"CONEXION",p->secondary,1);
 }
 FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n%d %d\n255\n",WIDTH,HEIGHT);
 for(int i=0;i<WIDTH*HEIGHT;i++){fputc(canvas[i]>>24,f);fputc(canvas[i]>>16,f);fputc(canvas[i]>>8,f);}assert(!fclose(f));
}
int main(int argc,char **argv){values();lan();meter();if(argc>1)proof(argv[1]);puts("All palette/material value geometry, CPU/GPU core, LAN bounded role animations and opacity passed.");return 0;}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)]+([str(Path(sys.argv[1]).resolve())] if len(sys.argv)>1 else []),cwd=p,check=True)

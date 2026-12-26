#pragma once
/* Shared hit/paint geometry in the classic 854x480 logical pane. The native
 * pane compositor maps every rect to retractable layout identically. */
enum{MUSIC_CUSTOM_VISUALIZER,MUSIC_CUSTOM_CONTAINERS,MUSIC_CUSTOM_INTERACTION,MUSIC_CUSTOM_PALETTES,MUSIC_CUSTOM_TABS};
enum{
 MC_BAR_HEIGHT,MC_BAR_COUNT,MC_GLOW,MC_SPEED,MC_MICROBARS,
 MC_REACTIVE_COLOR,MC_TRANSPARENCY,MC_REACTIVE_INTENSITY,MC_BORDER_GLOW,MC_FOOTER_INTENSITY,
 MC_BUTTON_ENABLED,MC_BUTTON_INTENSITY,MC_POINTER_ENABLED,MC_POINTER_INTENSITY,
 MC_TOUCH_ENABLED,MC_TOUCH_INTENSITY,MC_TRAIL_ENABLED,MC_TRAIL_INTENSITY,
 MC_PALETTE_FIRST,MC_PALETTE_RAINBOW=MC_PALETTE_FIRST+7,MC_FIELDS
};
enum{MC_TAB_HIT=100,MC_RESET_HIT=110,MC_SAVE_HIT=111,MC_EXIT_HIT=112,MC_SLIDER_KIND=100};
static inline unsigned mc_first(unsigned tab){return tab==MUSIC_CUSTOM_VISUALIZER?MC_BAR_HEIGHT:tab==MUSIC_CUSTOM_CONTAINERS?MC_REACTIVE_COLOR:tab==MUSIC_CUSTOM_INTERACTION?MC_BUTTON_ENABLED:MC_PALETTE_FIRST;}
static inline unsigned mc_end(unsigned tab){return tab==MUSIC_CUSTOM_VISUALIZER?MC_REACTIVE_COLOR:tab==MUSIC_CUSTOM_CONTAINERS?MC_BUTTON_ENABLED:tab==MUSIC_CUSTOM_INTERACTION?MC_PALETTE_FIRST:MC_FIELDS;}
static inline bool mc_switch(unsigned id){return id==MC_REACTIVE_COLOR||(id>=MC_BUTTON_ENABLED&&id<=MC_TRAIL_ENABLED&&(id-MC_BUTTON_ENABLED)%2==0);}
static inline bool mc_slider(unsigned id){return id<MC_PALETTE_FIRST&&!mc_switch(id);}
static inline Rect mc_tab(unsigned tab){return (Rect){169+(int)tab*168,138,161,31};}
static inline Rect mc_preview_panel(void){return (Rect){169,177,226,256};}
static inline Rect mc_preview_view(void){return (Rect){179,213,206,166};}
static inline Rect mc_controls_panel(void){return (Rect){404,177,434,256};}
static inline Rect mc_back(void){return (Rect){169,442,92,32};}
static inline Rect mc_reset(void){return (Rect){605,442,124,32};}
static inline Rect mc_save(void){return (Rect){737,442,101,32};}
/* Shared pane geometry, used by touch/stylus/IR and renderer. */
static inline Rect mc_exit_panel(void){return (Rect){203,179,599,183};}
static inline Rect mc_exit_button(unsigned i){return (Rect){216+(int)i*193,294,184,48};}
static inline Rect mc_row(unsigned id){
 if(id>=MC_PALETTE_FIRST){unsigned i=id-MC_PALETTE_FIRST;return (Rect){415+(int)(i%2)*208,222+(int)(i/2)*51,202,45};}
 if(id>=MC_BUTTON_ENABLED){unsigned i=id-MC_BUTTON_ENABLED;return (Rect){415,220+(int)(i/2)*51,412,49};}
 return (Rect){415,220+(int)(id<MC_REACTIVE_COLOR?id:id-MC_REACTIVE_COLOR)*41,412,39};
}
static inline Rect mc_toggle(unsigned id){Rect r=mc_row(id);return (Rect){r.x+r.w-50,r.y+3,46,23};}
static inline Rect mc_track(unsigned id){Rect r=mc_row(id);if(id>=MC_BUTTON_ENABLED)return (Rect){r.x+198,r.y+33,r.w-252,7};return (Rect){r.x+6,r.y+27,r.w-16,7};}
static inline Rect mc_slider_box(unsigned id){Rect r=mc_track(id);return (Rect){r.x-7,r.y-5,r.w+14,r.h+13};}
static inline bool mc_contains(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static inline int mc_exit_hit(int x,int y){
 for(unsigned i=0;i<3;++i)if(mc_contains(mc_exit_button(i),x,y))return MC_EXIT_HIT+(int)i;
 return -2;
}
static inline int mc_hit(unsigned tab,int x,int y){
 if(mc_contains(mc_back(),x,y))return -1; /* back */
 if(mc_contains(mc_reset(),x,y))return MC_RESET_HIT;
 if(mc_contains(mc_save(),x,y))return MC_SAVE_HIT;
 for(unsigned i=0;i<MUSIC_CUSTOM_TABS;i++)if(mc_contains(mc_tab(i),x,y))return MC_TAB_HIT+(int)i;
 for(unsigned i=mc_first(tab);i<mc_end(tab);i++){
  if(mc_switch(i)&&i>=MC_BUTTON_ENABLED){Rect row=mc_row(i);if(mc_contains((Rect){row.x,row.y,row.w,28},x,y))return(int)i;}
  else if(mc_slider(i)&&i>=MC_BUTTON_ENABLED){if(mc_contains(mc_slider_box(i),x,y))return(int)i;}
  else if(mc_contains(mc_row(i),x,y))return(int)i;
 }
 return -2; /* inert */
}
static inline unsigned mc_move(unsigned tab,unsigned id,int dx,int dy){
 const unsigned first=mc_first(tab),end=mc_end(tab);
 if(id<first||id>=end)return first;
 if(tab==MUSIC_CUSTOM_PALETTES){
  if(dx<0&&(id-first)%2)return id-1;if(dx>0&&!(id-first)%2)return id+1;
  if(dy<0&&id>=first+2)return id-2;if(dy>0&&id+2<end)return id+2;
 }else if(dy<0&&id>first)return id-1;
 else if(dy>0&&id+1<end)return id+1;
 return id;
}
static inline unsigned *mc_field(CcMusicPrefs *p,unsigned id){
 switch(id){
 case MC_BAR_HEIGHT:return&p->bar_height;case MC_BAR_COUNT:return&p->bar_count;case MC_GLOW:return&p->glow;case MC_SPEED:return&p->speed;case MC_MICROBARS:return&p->microbars;
 case MC_REACTIVE_COLOR:return&p->reactive_color;case MC_TRANSPARENCY:return&p->transparency;case MC_REACTIVE_INTENSITY:return&p->reactive_intensity;case MC_BORDER_GLOW:return&p->border_glow;case MC_FOOTER_INTENSITY:return&p->footer_intensity;
 case MC_BUTTON_ENABLED:return&p->button_enabled;case MC_BUTTON_INTENSITY:return&p->button_intensity;case MC_POINTER_ENABLED:return&p->pointer_enabled;case MC_POINTER_INTENSITY:return&p->pointer_intensity;
 case MC_TOUCH_ENABLED:return&p->touch_enabled;case MC_TOUCH_INTENSITY:return&p->touch_intensity;case MC_TRAIL_ENABLED:return&p->trail_enabled;case MC_TRAIL_INTENSITY:return&p->trail_intensity;
 default:return NULL;
 }
}
static inline void mc_range(unsigned id,unsigned *lo,unsigned *hi,unsigned *step){
 *lo=0;*hi=100;*step=5;
 if(id==MC_BAR_COUNT){*lo=CC_MUSIC_BAR_MIN;*hi=CC_MUSIC_BAR_MAX;*step=4;}
 else if(id==MC_MICROBARS){*lo=CC_MUSIC_MICRO_MIN;*hi=CC_MUSIC_MICRO_MAX;*step=1;}
 else if(id==MC_SPEED){*hi=CC_MUSIC_SPEED_FAST;*step=1;}
 else if(mc_switch(id)){*hi=1;*step=1;}
}
static inline unsigned mc_percent(unsigned id,unsigned value){
 unsigned lo,hi,step;mc_range(id,&lo,&hi,&step);(void)step;return (cc_music_limit(value,lo,hi)-lo)*100/(hi-lo);
}
static inline bool mc_set_percent(CcMusicPrefs *p,unsigned id,unsigned percent){
 unsigned *v=mc_field(p,id);if(!v||!mc_slider(id))return false;
 unsigned lo,hi,step;mc_range(id,&lo,&hi,&step);percent=cc_music_limit(percent,0,100);
 unsigned next=lo+((hi-lo)*percent+50)/100;
 if(id==MC_BAR_COUNT)next=lo+((next-lo+step/2)/step)*step;
 next=cc_music_limit(next,lo,hi);if(next==*v)return false;*v=next;return true;
}
static inline bool mc_adjust(CcMusicPrefs *p,unsigned id,int dir){
 unsigned *v=mc_field(p,id);if(!v||!dir)return false;
 unsigned lo,hi,step;mc_range(id,&lo,&hi,&step);
 int next=(int)*v+(dir<0?-(int)step:(int)step);
 if(mc_switch(id))next=dir>0;else if(next<(int)lo)next=(int)lo;else if(next>(int)hi)next=(int)hi;
 if(*v==(unsigned)next)return false;*v=(unsigned)next;return true;
}

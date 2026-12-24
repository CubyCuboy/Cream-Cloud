/* Shared virtual viewport, in logical pixels. Framebuffer rows, pointer and
 * hit-testing all use the same window. Registration occurs while drawing;
 * counts are never polled in the idle loop. Scrollers do not allocate. */
#include "kinetic_scroll.h"
#include "notes_hold.h"
enum { SC_NONE,SC_DOCK_SUM,SC_DOCK_PEER,SC_DOCK_TX,SC_ALERTS,SC_SETTINGS,
 SC_GALLERY,SC_SAVES,SC_ACCOUNTS,SC_CLOUD,SC_MUSIC_PICK,SC_MUSIC_LIB,
 SC_ROCKOLA,SC_PRIVACY,SC_FILES,SC_NOTES,SC_NOTES_FULL,SC_HISTORY,SC_ISSUES,
 SC_SETTINGS_OTHER,SC_SAVE_LEGACY,SC_RECEIVED,SC_QUEUE,SC_DRIVE,SC_DRIVE_DETAIL,SC_DEVICES,SC_TARGETS,SC_APPEARANCE,SC_LAN_MAP,SC_INPUT_SETTINGS,SC_CONNECTION_SETTINGS,SC_CACHE_SETTINGS,SC_DEBUG,SC_SETUP,SC_SAVE_PREVIEW,SC_TOTAL };
typedef struct {Rect r;int pitch,per,visible,horiz;size_t count,base;} ScZone;
static ScZone sc_z[SC_TOTAL];static KineticScroll sc_pan;
static int sc_owner,sc_key,sc_pointer,sc_paint,sc_diff,sc_extra,sc_hit,sc_output_px;
static uint64_t sc_deadline30; /* shared phase, period is measured 30/60Hz */
static CcScrollPacing sc_pacing;
static CcScrollFollow sc_follow;static bool sc_follow_owned;
static CcNotesHold sc_notes_hold;static bool sc_notes_running;
static struct {int kind,key;ScZone zone;float from,velocity;uint64_t ms;bool active;} sc_nav;
static uint64_t sc_sound_at;static bool sc_sound_played;
static size_t sc_hit_first,sc_mapped_base;
static bool sc_dock_target,sc_rail;static unsigned sc_revoked; /* bit per physical source */
static unsigned sc_bit(int id){return id==1?1u:id==2?2u:0u;}
static void sc_reset(void);
/* The track and thumb derive from exactly the same virtual viewport
 * as the rows. A 24 px hit strip stays friendly to IR at any distance.
 * Direct rail drags never fling or react to the orthogonal axis. */
static float sc_rail_offset;
/* Canonical visible rail and hit strip; reserve each viewport's actual gutter.
 * This used to paint a second rail alongside page-specific rails and could
 * grab a position the user was not pointing at (notably Notes and Rockola). */
static Rect sc_track(int k,const Rect *r){
 if(sc_z[k].horiz){int y=r->y+r->h+2;if(y>HEIGHT-8)y=HEIGHT-8;
    if(k==SC_SAVE_PREVIEW)return(Rect){r->x+52,395,r->w-104,5};
    return(Rect){r->x,y,r->w,5};}
 int x=r->x+r->w+2,y=r->y,h=r->h;
 switch(k){
  case SC_DOCK_SUM:case SC_DOCK_PEER:case SC_DOCK_TX:x=815;break;
  case SC_GALLERY:x=841;break;
  case SC_RECEIVED:x=r->x==48?841:769;break;
  case SC_ALERTS:x=810;break;
  case SC_SETTINGS:x=843;break;
  case SC_APPEARANCE:x=842;break;
  case SC_INPUT_SETTINGS:case SC_CONNECTION_SETTINGS:case SC_CACHE_SETTINGS:x=r->x+r->w+7;break;
  case SC_SETTINGS_OTHER:if(sc_z[k].pitch==1)x=r->x+r->w+7;break;
  case SC_QUEUE:x=808;break;
  case SC_FILES:x=809;break;
  case SC_MUSIC_LIB:x=r->x+r->w+14;break;
  case SC_ROCKOLA:x=r->x+r->w+20;break; /* exclusive rail; never cover favorite/exclude */
  case SC_NOTES_FULL:x=740;y=158;h=141;break; /* between the two real scroll buttons */
  case SC_DEBUG:x=r->x+r->w+10;break;
  case SC_SETUP:x=817;break;
  default:break;
 }
 if(x>WIDTH-9)x=WIDTH-9;return(Rect){x,y,5,h};
}
static bool sc_scrollable(int k){
 if(k<=SC_NONE||k>=SC_TOTAL)return false;
 const ScZone *z=&sc_z[k];return z->pitch>0&&z->per>0&&z->visible>0&&z->r.w>0&&z->r.h>0&&
    (z->count+(size_t)z->per-1)/(size_t)z->per>(size_t)z->visible;
}
static bool sc_is_rail(int k,const Rect *r,int x,int y){
 Rect t=sc_track(k,r);bool h=sc_z[k].horiz;
 if(k==SC_LAN_MAP)return false;
 return h?(x>=t.x&&x<t.x+t.w&&y>=t.y-10&&y<t.y+t.h+10):
    (x>=t.x-8&&x<t.x+t.w+12&&y>=t.y&&y<t.y+t.h);
}
static int sc_rail_length(int k,const ScZone *z){
 size_t rows=(z->count+(size_t)z->per-1)/(size_t)z->per;
 Rect track=sc_track(k,&z->r);int length=z->horiz?track.w:track.h;
 int thumb=rows?(int)((float)length*(float)z->visible/(float)rows):length;
 return thumb<18?(length<18?length:18):thumb;
}
static Rect sc_rail_thumb(int k,bool wide){
 ScZone *z=&sc_z[k];Rect track=sc_track(k,&z->r),thumb=track;
 size_t rows=(z->count+(size_t)z->per-1)/(size_t)z->per;
 float limit=rows>(size_t)z->visible?(float)(rows-z->visible)*z->pitch:0;
 float p=sc_owner==k?sc_pan.p:(float)(z->base/z->per)*z->pitch;
 int len=sc_rail_length(k,z),along=(z->horiz?track.w:track.h)-len;
 int off=limit>0?(int)(ks_clamp(p,limit)*along/limit):0;
 if(z->horiz){thumb.x+=off;thumb.w=len;if(wide){thumb.y-=4;thumb.h+=8;}}
 else{thumb.y+=off;thumb.h=len;if(wide){thumb.x-=4;thumb.w+=8;}}
 return thumb;
}
bool ui_scroll_handle_at(const UiView *v,int x,int y);
static void sc_rail_position(const ScZone *z,int along){
 Rect r=sc_track(sc_owner,&z->r);
 int length=(z->horiz?r.w:r.h)-sc_rail_length(sc_owner,z),start=z->horiz?r.x:r.y;
 sc_pan.p=length>0?ks_clamp((along-start-sc_rail_offset)*sc_pan.limit/length,sc_pan.limit):0;
 sc_pan.v=0;sc_pan.drag=true;
}
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static int sc_scope(const UiView *v);
static int sc_context(const UiView *v);
static int sc_pos(void){return (int)(sc_pan.p+0.5f);}
/* Physical grip follows raw axis; only sound feedback is discretized.
 * A continuous document registered as pitch=1 must not lock the audio
 * device on EVERY pixel, nor queue a burst after a fast swipe. */
static void sc_feedback(const ScZone *z,int before,int after,uint64_t ms){
 const int stride=z->pitch<32?32:z->pitch;
 int delta=after/stride-before/stride;
 if(!delta)return;
 if(sc_sound_played&&ms>=sc_sound_at&&ms-sc_sound_at<55u)return;
 audio_scroll_step(z->horiz,delta);sc_sound_played=true;sc_sound_at=ms;
}
static bool sc_follow_kind(int k){
 /* LAN topology and Debug keep their native discrete viewport; horizontal
  * saved shelves have their own transitions. Vertical gallery lists use
  * this same retargeting follow path, never the live video player. */
 return k!=SC_LAN_MAP&&k!=SC_DEBUG&&k!=SC_SAVES&&k!=SC_ACCOUNTS&&k!=SC_SAVE_LEGACY;
}
static void sc_nav_capture(const UiView *v,uint64_t ms,float from){
 int k=sc_scope(v);
 sc_nav.active=false;
 if(!sc_scrollable(k)||!sc_follow_kind(k))return;
 const ScZone *z=&sc_z[k];
 sc_nav.kind=k;sc_nav.key=sc_context(v);sc_nav.zone=*z;sc_nav.ms=ms;
 sc_nav.from=from<0?(float)(z->base/z->per)*z->pitch:from;sc_nav.velocity=0.f;sc_nav.active=true;
}
static void sc_nav_validate(const UiView *v,uint64_t ms){
 if(sc_nav.active&&(sc_nav.kind!=sc_scope(v)||sc_nav.key!=sc_context(v)||ms<sc_nav.ms||ms-sc_nav.ms>180u))sc_nav.active=false;
}
static bool sc_nav_same(const ScZone *a,const ScZone *b){
 return a->r.x==b->r.x&&a->r.y==b->r.y&&a->r.w==b->r.w&&a->r.h==b->r.h&&
       a->pitch==b->pitch&&a->per==b->per&&a->visible==b->visible&&a->horiz==b->horiz&&a->count==b->count;
}
static size_t sc_index(size_t nominal){return sc_hit?sc_hit_first:nominal;}
/* LAN's topology has six fixed nodes around a console. Gestures page the
  * graph as a unit; unlike a list, per-row hit coordinates must not move. */
static void sc_lan_register(Rect map,size_t count,size_t selected,int slots){
 size_t pages=(count+slots-1)/(size_t)slots;const int pitch=112;
 sc_z[SC_LAN_MAP]=(ScZone){map,pitch,1,1,0,pages,selected/(size_t)slots};
 if(sc_owner==SC_LAN_MAP){
  if(pages<=1){sc_reset();return;}
  sc_pan.limit=(float)(pages-1)*pitch;sc_pan.p=ks_clamp(sc_pan.p,sc_pan.limit);
 }
}
static size_t sc_lan_target(size_t count,size_t selected,int slots){
 if(!count)return 0;
 if(sc_owner!=SC_LAN_MAP)return selected<count?selected:count-1;
 int pitch=sc_z[SC_LAN_MAP].pitch;
 size_t page=(size_t)((sc_pos()+pitch/2)/pitch),target=page*slots+selected%(size_t)slots;
 return target<count?target:count-1;
}
/* This is used ONLY for a row-action code delivered by an actual pointer. */
size_t ui_scroll_dock_base(size_t nominal){return sc_dock_target?sc_mapped_base:nominal;}
static size_t sc_open(int kind,Rect viewport,int pitch,int per,int visible,int horiz,size_t count,size_t native){
 ScZone *z=&sc_z[kind];*z=(ScZone){viewport,pitch,per,visible,horiz,count,native};
 sc_paint=0;sc_diff=0;sc_extra=0;
 if(sc_nav.active&&sc_nav.kind==kind){
  sc_nav.active=false;
  if(!sc_owner&&sc_nav_same(z,&sc_nav.zone)&&sc_scrollable(kind)){
   const size_t rows=(count+per-1)/(size_t)per;
   const float limit=(float)(rows-visible)*pitch;
   const float target=ks_clamp((float)(native/per)*pitch,limit),from=ks_clamp(sc_nav.from,limit);
   const float distance=fabsf(target-from);
   /* A jump between distant pages is a real jump, not a long scrolling show. */
   if(distance>=2.f&&distance<=(float)(horiz?viewport.w:viewport.h)*1.5f){
    sc_owner=kind;sc_key=sc_nav.key;sc_follow_owned=true;sc_follow=(CcScrollFollow){0};
    cc_scroll_follow_retarget(&sc_follow,from,target,sc_nav.ms,sc_nav.velocity);
    sc_pan=(KineticScroll){.p=from,.limit=limit};sc_output_px=sc_pos();sc_deadline30=0;
   }
  }
 }
 if(sc_owner!=kind || pitch<=0)return native;
 size_t rows=(count+per-1)/(size_t)per;
 sc_pan.limit=rows>(size_t)visible?(float)(rows-visible)*pitch:0;
 if(!sc_pan.limit){sc_reset();return native;} /* all rows fit; retire the old drag even if the peer returns immediately */
 sc_pan.p=ks_clamp(sc_pan.p,sc_pan.limit);
 int px=sc_pos();
 sc_diff=px%pitch;sc_extra=sc_diff?per:0;sc_paint=kind;sc_clip=viewport;
#ifdef CC_SCROLL_PLANES
 sc_clip=sc_cached_begin(kind,viewport,horiz,px,count);
#endif
 return (size_t)(px/pitch)*per;
}
static Rect sc_box(Rect r){if(sc_paint){if(sc_z[sc_paint].horiz)r.x-=sc_diff;else r.y-=sc_diff;}return r;}
/* Include directional shadow extent. In a retained flat strip only exposed
 * rows need text measurement, icon raster and card compositing. */
static bool sc_row_visible(Rect r){
    if(!sc_paint)return true;
    const int bleed=12;
    return r.x-bleed<sc_clip.x+sc_clip.w&&r.x+r.w+bleed>sc_clip.x&&
           r.y-bleed<sc_clip.y+sc_clip.h&&r.y+r.h+bleed>sc_clip.y;
}
static void sc_close(void){
#ifdef CC_SCROLL_PLANES
 if(sc_paint)sc_cached_end();
#endif
 sc_paint=0;sc_extra=sc_diff=0;sc_clip=(Rect){0,0,WIDTH,HEIGHT};}
static bool sc_point(int x,int y){
    if(x<sc_clip.x||y<sc_clip.y||x>=sc_clip.x+sc_clip.w||y>=sc_clip.y+sc_clip.h)return false;
#ifdef CC_SC_CONTENT_CLIP
    if(content_clip.count){int lo=x,hi=x+1;return cc_content_span(&content_clip,y,&lo,&hi);}
#endif
    return true;
}
static void sc_reset(void){if(sc_pointer&&sc_pan.down)sc_revoked|=sc_bit(sc_pointer);sc_rail=false;sc_owner=0;sc_pointer=0;sc_deadline30=0;sc_pan=(KineticScroll){0};
 sc_follow=(CcScrollFollow){0};sc_follow_owned=false;sc_nav.active=false;sc_notes_running=false;sc_pacing=(CcScrollPacing){0};}
static int sc_gesture_type(int kind){return kind>0 && kind<SC_TOTAL;}
bool ui_scroll_at(const UiView *v,int x,int y){
 int k=sc_scope(v);if(!sc_scrollable(k))return false;
 const Rect r=sc_z[k].r;
 return (x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h)||sc_is_rail(k,&r,x,y);
}
bool ui_scroll_handle_at(const UiView *v,int x,int y){
 int k=sc_scope(v);return sc_scrollable(k)&&sc_is_rail(k,&sc_z[k].r,x,y);
}
/* Clamp the rendered pointer and the sampled drag to the same orthogonal
 * anchor, without changing raw IR tracking. Releasing restores both axes. */
bool ui_scroll_lock_pointer(int pointer,int *x,int *y){
 if(!sc_owner||sc_pointer!=pointer||!sc_pan.down)return false;
 if(!sc_scrollable(sc_owner)){sc_reset();return false;}
 const ScZone *z=&sc_z[sc_owner];
 if(sc_rail){
  Rect t=sc_track(sc_owner,&z->r);
  int *along=z->horiz?x:y,*across=z->horiz?y:x;
  float grip=(z->horiz?t.x:t.y)+sc_rail_offset;
  int begin=(int)floorf(grip);
  int end=(int)ceilf(grip+(z->horiz?t.w:t.h)-sc_rail_length(sc_owner,z));
  if(*along<begin)*along=begin;if(*along>end)*along=end;
  *across=z->horiz?t.y+t.h/2:t.x+t.w/2; /* hand stays ON its visible grip */
 }else if(z->horiz)*y=sc_pan.across;else *x=sc_pan.across;
 return true;
}
static bool sc_press(const UiView *v,int pointer,int x,int y,uint64_t ms){
 int k=sc_scope(v);unsigned bit=sc_bit(pointer);
 if(k==SC_NOTES_FULL){sc_notes_hold=(CcNotesHold){0};sc_notes_running=false;}
 if(!bit)return false;
 sc_revoked&=~bit; /* only a fresh press from this source clears its own revoked release */
 if(!ui_scroll_at(v,x,y))return false;
 ScZone *z=&sc_z[k];Rect r=z->r;
 if(sc_pointer && sc_pointer!=pointer && sc_pan.down){
  if(sc_pointer==1){sc_revoked|=bit;return true;} /* concurrent IR should neither steal touch nor activate a row */
  sc_revoked|=sc_bit(sc_pointer);
 }
 size_t rows=(z->count+z->per-1)/(size_t)z->per;
 if(rows<=(size_t)z->visible)return false;
 int ctx=sc_context(v);
 bool same=sc_owner==k&&sc_key==ctx;
 float p=same?sc_pan.p:(float)(z->base/z->per)*z->pitch;
 if(!same)sc_pan=(KineticScroll){0};
 /* Catch the last presented position if a D-pad easing is in flight. */
 if(sc_follow_owned&&same)p=(float)sc_output_px;
 sc_follow=(CcScrollFollow){0};sc_follow_owned=false;sc_nav.active=false;
 sc_rail=sc_is_rail(k,&r,x,y);sc_deadline30=0;sc_pacing=(CcScrollPacing){0};sc_owner=k;sc_key=ctx;sc_pointer=pointer;
 sc_sound_played=false;
 ks_begin(&sc_pan,p,(float)(rows-z->visible)*z->pitch,z->horiz?x:y,z->horiz?y:x,ms);
 if(!same)sc_output_px=sc_pos();
 if(sc_rail){const int before=sc_pos();
  Rect thumb=sc_rail_thumb(k,false);int along=z->horiz?x:y;
  int start=z->horiz?thumb.x:thumb.y,len=z->horiz?thumb.w:thumb.h;
  Rect track=sc_track(k,&r);
  int origin=z->horiz?track.x:track.y,travel=(z->horiz?track.w:track.h)-len;
  if(along>=start&&along<start+len){
   /* Use the precise fractional location, not the painted pixel's floor:
    * pressing a thumb at rest never jumps rows in a long virtual list. */
   sc_rail_offset=(float)(along-origin)-sc_pan.p*travel/sc_pan.limit;
   sc_pan.v=0;sc_pan.drag=true;
  }else{
   sc_rail_offset=len*.5f;sc_rail_position(z,along);
  }
  sc_feedback(z,before,sc_pos(),ms);}
 return true;
}
static bool sc_map(const UiView *v,int *x,int *y){
 int k=sc_owner;if(!sc_scrollable(k)||k==SC_LAN_MAP||k==SC_SETTINGS||k==SC_APPEARANCE||k==SC_INPUT_SETTINGS||k==SC_CACHE_SETTINGS||k==SC_CONNECTION_SETTINGS||k==SC_DEBUG||k==SC_SETUP||(k==SC_SETTINGS_OTHER&&sc_z[k].pitch==1)||sc_scope(v)!=k||sc_context(v)!=sc_key)return false; /* appearance uses continuous document-space targets */
 ScZone *z=&sc_z[k];Rect r=z->r;
 if(*x<r.x||*x>=r.x+r.w||*y<r.y||*y>=r.y+r.h)return false;
 int *along=z->horiz?x:y,start=z->horiz?r.x:r.y;
 int p=*along-start+sc_output_px;
 sc_hit_first=(size_t)(p/z->pitch)*z->per;
 /* Empty trailing cells must map to NONE, never fall back to a different row. */
 *along=start+p%z->pitch;sc_hit=k;return true;
}
bool ui_scroll_begin(const UiView *v,int id,int x,int y,uint64_t ms){return sc_press(v,id,x,y,ms);}
bool ui_scroll_drag(int id,int x,int y,uint64_t ms){
 if(sc_revoked&sc_bit(id))return true; /* consumed until that physical contact is lifted */
 if(sc_pointer!=id || !sc_owner)return false;
 if(!sc_scrollable(sc_owner)){sc_reset();return true;}
 const ScZone *z=&sc_z[sc_owner];
 const int before=sc_pos();
 const bool used=sc_rail || ks_drag(&sc_pan,z->horiz?x:y,z->horiz?y:x,ms);
 if(sc_rail)sc_rail_position(z,z->horiz?x:y);
 sc_feedback(z,before,sc_pos(),ms);
 return used;
}
bool ui_scroll_release(int id,uint64_t ms,bool reduce){
 if(sc_revoked&sc_bit(id)){sc_revoked&=~sc_bit(id);return true;}
 if(sc_pointer!=id)return false;
 if(!sc_scrollable(sc_owner)){sc_reset();sc_revoked&=~sc_bit(id);return true;}
 sc_pointer=0;sc_rail=false;
 bool used=ks_release(&sc_pan,ms,reduce);return used;
}
void ui_scroll_abort(int id){if(sc_pointer==id){sc_revoked|=sc_bit(id);sc_pointer=0;sc_rail=false;sc_pan.down=false;sc_pan.v=0;}}
static bool sc_moving(void){return sc_notes_running||sc_follow.active||(sc_pan.drag&&sc_pan.down) || (!sc_pan.down&&sc_pan.v!=0);}
static size_t sc_reveal_target(size_t old,const ScZone *z){
 size_t base=(size_t)(sc_pos()/z->pitch)*z->per;
 size_t end=base+(size_t)z->per*z->visible;
 return old<base?(base+old%z->per<z->count?base+old%z->per:base):old>=end?(end-z->per+old%z->per):old;
}

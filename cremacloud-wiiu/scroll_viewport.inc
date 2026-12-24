/* Shared virtual viewport, in logical pixels. Framebuffer rows, pointer and
 * hit-testing all use the same window. Registration occurs while drawing;
 * counts are never polled in the idle loop. Scrollers do not allocate. */
#include "kinetic_scroll.h"
enum { SC_NONE,SC_DOCK_SUM,SC_DOCK_PEER,SC_DOCK_TX,SC_ALERTS,SC_SETTINGS,
 SC_GALLERY,SC_SAVES,SC_ACCOUNTS,SC_CLOUD,SC_MUSIC_PICK,SC_MUSIC_LIB,
 SC_ROCKOLA,SC_PRIVACY,SC_FILES,SC_NOTES,SC_NOTES_FULL,SC_HISTORY,SC_ISSUES,
 SC_SETTINGS_OTHER,SC_SAVE_LEGACY,SC_RECEIVED,SC_QUEUE,SC_DRIVE,SC_DRIVE_DETAIL,SC_DEVICES,SC_TARGETS,SC_APPEARANCE,SC_LAN_MAP,SC_INPUT_SETTINGS,SC_CONNECTION_SETTINGS,SC_CACHE_SETTINGS,SC_DEBUG,SC_TOTAL };
typedef struct {Rect r;int pitch,per,visible,horiz;size_t count,base;} ScZone;
static ScZone sc_z[SC_TOTAL];static KineticScroll sc_pan;
static int sc_owner,sc_key,sc_pointer,sc_paint,sc_diff,sc_extra,sc_hit,sc_output_px;
static uint64_t sc_deadline30;
static size_t sc_hit_first,sc_mapped_base;
static bool sc_dock_target,sc_rail;static unsigned sc_revoked; /* bit per physical source */
static unsigned sc_bit(int id){return id==1?1u:id==2?2u:0u;}
static void sc_reset(void);
/* The track and thumb derive from exactly the same virtual viewport
 * as the rows. A 24 px hit strip stays friendly to IR at any distance.
 * Direct rail drags never fling or react to the orthogonal axis. */
static int sc_rail_offset;
static Rect sc_track(int k,const Rect *r){
 if(k==SC_DOCK_SUM||k==SC_DOCK_PEER||k==SC_DOCK_TX)return (Rect){815,104,5,r->h};
 if(sc_z[k].horiz){int y=r->y+r->h+2;if(y>HEIGHT-8)y=HEIGHT-8;return(Rect){r->x,y,r->w,5};}
 int x=r->x+r->w-4;if(k==SC_GALLERY)x=841;
 if(k==SC_ALERTS)x=810;
 if(k==SC_RECEIVED)x=r->x==48?841:769;
 if(x>WIDTH-8)x=WIDTH-8;return(Rect){x,r->y,5,r->h};
}
static bool sc_is_rail(int k,const Rect *r,int x,int y){
 Rect t=sc_track(k,r);bool h=sc_z[k].horiz;
 if(k==SC_LAN_MAP)return false;
 return h?(x>=t.x&&x<t.x+t.w&&y>=t.y-10&&y<t.y+t.h+10):
    (x>=t.x-8&&x<t.x+t.w+12&&y>=t.y&&y<t.y+t.h);
}
static int sc_rail_length(const ScZone *z){
 size_t rows=(z->count+(size_t)z->per-1)/(size_t)z->per;
 int length=z->horiz?z->r.w:z->r.h;
 int thumb=rows?(int)((float)length*(float)z->visible/(float)rows):length;
 return thumb<18?(length<18?length:18):thumb;
}
static Rect sc_rail_thumb(int k,bool wide){
 ScZone *z=&sc_z[k];Rect track=sc_track(k,&z->r),thumb=track;
 size_t rows=(z->count+(size_t)z->per-1)/(size_t)z->per;
 float limit=rows>(size_t)z->visible?(float)(rows-z->visible)*z->pitch:0;
 float p=sc_owner==k?sc_pan.p:(float)(z->base/z->per)*z->pitch;
 int len=sc_rail_length(z),along=(z->horiz?track.w:track.h)-len;
 int off=limit>0?(int)(ks_clamp(p,limit)*along/limit):0;
 if(z->horiz){thumb.x+=off;thumb.w=len;if(wide){thumb.y-=4;thumb.h+=8;}}
 else{thumb.y+=off;thumb.h=len;if(wide){thumb.x-=4;thumb.w+=8;}}
 return thumb;
}
bool ui_scroll_handle_at(const UiView *v,int x,int y);
static void sc_rail_position(const ScZone *z,int along){
 Rect r=sc_track(sc_owner,&z->r);
 int length=(z->horiz?r.w:r.h)-sc_rail_length(z),start=z->horiz?r.x:r.y;
 sc_pan.p=length>0?ks_clamp((along-start-sc_rail_offset)*sc_pan.limit/length,sc_pan.limit):0;
 sc_pan.v=0;sc_pan.drag=true;
}
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static int sc_scope(const UiView *v);
static int sc_context(const UiView *v);
static int sc_pos(void){return (int)(sc_pan.p+0.5f);}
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
static void sc_close(void){
#ifdef CC_SCROLL_PLANES
 if(sc_paint)sc_cached_end();
#endif
 sc_paint=0;sc_extra=sc_diff=0;sc_clip=(Rect){0,0,WIDTH,HEIGHT};}
static bool sc_point(int x,int y){return x>=sc_clip.x && y>=sc_clip.y && x<sc_clip.x+sc_clip.w && y<sc_clip.y+sc_clip.h;}
static void sc_reset(void){if(sc_pointer&&sc_pan.down)sc_revoked|=sc_bit(sc_pointer);sc_rail=false;sc_owner=0;sc_pointer=0;sc_deadline30=0;sc_pan=(KineticScroll){0};}
static int sc_gesture_type(int kind){return kind>0 && kind<SC_TOTAL;}
bool ui_scroll_at(const UiView *v,int x,int y){
 int k=sc_scope(v);if(!sc_gesture_type(k))return false;
 const ScZone *z=&sc_z[k];const Rect r=z->r;
 return ((x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h)||sc_is_rail(k,&r,x,y))&&z->pitch>0&&z->per>0&&
        (z->count+z->per-1)/(size_t)z->per>(size_t)z->visible;
}
bool ui_scroll_handle_at(const UiView *v,int x,int y){
 int k=sc_scope(v);if(!sc_gesture_type(k))return false;
 const ScZone *z=&sc_z[k];
 return z->pitch>0&&z->per>0&&(z->count+z->per-1)/(size_t)z->per>(size_t)z->visible&&sc_is_rail(k,&z->r,x,y);
}
/* Clamp the rendered pointer and the sampled drag to the same orthogonal
 * anchor, without changing raw IR tracking. Releasing restores both axes. */
bool ui_scroll_lock_pointer(int pointer,int *x,int *y){
 if(!sc_owner||sc_pointer!=pointer||!sc_pan.down)return false;
 if(sc_z[sc_owner].horiz)*y=sc_pan.across;else *x=sc_pan.across;return true;
}
static bool sc_press(const UiView *v,int pointer,int x,int y,uint64_t ms){
 int k=sc_scope(v);unsigned bit=sc_bit(pointer);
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
 sc_rail=sc_is_rail(k,&r,x,y);sc_deadline30=0;sc_owner=k;sc_key=ctx;sc_pointer=pointer;
 ks_begin(&sc_pan,p,(float)(rows-z->visible)*z->pitch,z->horiz?x:y,z->horiz?y:x,ms);
 if(!same)sc_output_px=sc_pos();
 if(sc_rail){const int before=sc_pos()/z->pitch;
  Rect thumb=sc_rail_thumb(k,false);int along=z->horiz?x:y;
  int start=z->horiz?thumb.x:thumb.y,len=z->horiz?thumb.w:thumb.h;
  sc_rail_offset=along>=start&&along<start+len?along-start:len/2;
  sc_rail_position(z,along);
  const int delta=sc_pos()/z->pitch-before;if(delta)audio_scroll_step(z->horiz,delta);}
 return true;
}
static bool sc_map(const UiView *v,int *x,int *y){
 int k=sc_owner;if(!k||k==SC_LAN_MAP||k==SC_APPEARANCE||k==SC_INPUT_SETTINGS||k==SC_CACHE_SETTINGS||k==SC_CONNECTION_SETTINGS||k==SC_DEBUG||sc_scope(v)!=k||sc_context(v)!=sc_key)return false; /* appearance uses continuous document-space targets */
 ScZone *z=&sc_z[k];Rect r=z->r;
 if(*x<r.x||*x>=r.x+r.w||*y<r.y||*y>=r.y+r.h)return false;
 int *along=z->horiz?x:y,start=z->horiz?r.x:r.y;
 int p=*along-start+sc_pos();
 sc_hit_first=(size_t)(p/z->pitch)*z->per;
 /* Empty trailing cells must map to NONE, never fall back to a different row. */
 *along=start+p%z->pitch;sc_hit=k;return true;
}
bool ui_scroll_begin(const UiView *v,int id,int x,int y,uint64_t ms){return sc_press(v,id,x,y,ms);}
bool ui_scroll_drag(int id,int x,int y,uint64_t ms){
 if(sc_revoked&sc_bit(id))return true; /* consumed until that physical contact is lifted */
 if(sc_pointer!=id || !sc_owner)return false;
 const ScZone *z=&sc_z[sc_owner];
 const int stride=z->pitch>0?z->pitch:1;
 const int before=sc_pos()/stride;
 const bool used=sc_rail || ks_drag(&sc_pan,z->horiz?x:y,z->horiz?y:x,ms);
 if(sc_rail)sc_rail_position(z,z->horiz?x:y);
 const int after=sc_pos()/stride;
 if(after!=before)audio_scroll_step(z->horiz,after-before);
 return used;
}
bool ui_scroll_release(int id,uint64_t ms,bool reduce){
 if(sc_revoked&sc_bit(id)){sc_revoked&=~sc_bit(id);return true;}
 if(sc_pointer!=id)return false;sc_pointer=0;sc_rail=false;
 bool used=ks_release(&sc_pan,ms,reduce);return used;
}
void ui_scroll_abort(int id){if(sc_pointer==id){sc_revoked|=sc_bit(id);sc_pointer=0;sc_rail=false;sc_pan.down=false;sc_pan.v=0;}}
static bool sc_moving(void){return (sc_pan.drag&&sc_pan.down) || (!sc_pan.down&&sc_pan.v!=0);}
static size_t sc_reveal_target(size_t old,const ScZone *z){
 size_t base=(size_t)(sc_pos()/z->pitch)*z->per;
 size_t end=base+(size_t)z->per*z->visible;
 return old<base?(base+old%z->per<z->count?base+old%z->per:base):old>=end?(end-z->per+old%z->per):old;
}

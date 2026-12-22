/* Shared virtual viewport, in logical pixels. Framebuffer rows, pointer and
 * hit-testing all use the same window. Registration occurs while drawing;
 * counts are never polled in the idle loop. Scrollers do not allocate. */
#include "kinetic_scroll.h"
enum { SC_NONE,SC_DOCK_SUM,SC_DOCK_PEER,SC_DOCK_TX,SC_ALERTS,SC_SETTINGS,
 SC_GALLERY,SC_SAVES,SC_ACCOUNTS,SC_CLOUD,SC_MUSIC_PICK,SC_MUSIC_LIB,
 SC_ROCKOLA,SC_PRIVACY,SC_FILES,SC_NOTES,SC_NOTES_FULL,SC_HISTORY,SC_ISSUES,
 SC_SETTINGS_OTHER,SC_SAVE_LEGACY,SC_RECEIVED,SC_QUEUE,SC_DRIVE,SC_DRIVE_DETAIL,SC_DEVICES,SC_TARGETS,SC_TOTAL };
typedef struct {Rect r;int pitch,per,visible,horiz;size_t count,base;} ScZone;
static ScZone sc_z[SC_TOTAL];static KineticScroll sc_pan;
static int sc_owner,sc_key,sc_style,sc_pointer,sc_paint,sc_diff,sc_extra,sc_hit,sc_output_px;
static size_t sc_hit_first,sc_mapped_base;
static bool sc_dock_target;static int sc_revoked;
static Rect sc_clip={0,0,WIDTH,HEIGHT};
static int sc_scope(const UiView *v);
static int sc_context(const UiView *v);
static int sc_pos(void){return (int)(sc_pan.p+0.5f);}
static size_t sc_index(size_t nominal){return sc_hit?sc_hit_first:nominal;}
/* This is used ONLY for a row-action code delivered by an actual pointer. */
size_t ui_scroll_dock_base(size_t nominal){return sc_dock_target?sc_mapped_base:nominal;}
static size_t sc_open(int kind,Rect viewport,int pitch,int per,int visible,int horiz,size_t count,size_t native){
 ScZone *z=&sc_z[kind];*z=(ScZone){viewport,pitch,per,visible,horiz,count,native};
 sc_paint=0;sc_diff=0;sc_extra=0;
 if(sc_owner!=kind || pitch<=0)return native;
 size_t rows=(count+per-1)/(size_t)per;
 sc_pan.limit=rows>(size_t)visible?(float)(rows-visible)*pitch:0;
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
static void sc_reset(void){if(sc_pointer&&sc_pan.down)sc_revoked=sc_pointer;sc_owner=0;sc_pointer=0;sc_pan=(KineticScroll){0};}
static int sc_gesture_type(int kind){return kind>0 && kind<SC_TOTAL;}
bool ui_scroll_at(const UiView *v,int x,int y){
 int k=sc_scope(v);if(!sc_gesture_type(k))return false;
 const ScZone *z=&sc_z[k];const Rect r=z->r;
 return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h&&z->pitch>0&&z->per>0&&
        (z->count+z->per-1)/(size_t)z->per>(size_t)z->visible;
}
/* Clamp the rendered pointer and the sampled drag to the same orthogonal
 * anchor, without changing raw IR tracking. Releasing restores both axes. */
bool ui_scroll_lock_pointer(int pointer,int *x,int *y){
 if(!sc_owner||sc_pointer!=pointer||!sc_pan.down)return false;
 if(sc_z[sc_owner].horiz)*y=sc_pan.across;else *x=sc_pan.across;return true;
}
static bool sc_press(const UiView *v,int pointer,int x,int y,uint64_t ms){
 int k=sc_scope(v);
 if(!sc_gesture_type(k))return false;
 ScZone *z=&sc_z[k];Rect r=z->r;
 if(x<r.x||y<r.y||x>=r.x+r.w||y>=r.y+r.h||z->pitch<=0)return false;
 size_t rows=(z->count+z->per-1)/(size_t)z->per;
 if(rows<=(size_t)z->visible)return false;
 int ctx=sc_context(v);
 bool same=sc_owner==k&&sc_key==ctx;
 float p=same?sc_pan.p:(float)(z->base/z->per)*z->pitch;
 if(!same)sc_pan=(KineticScroll){0};
 sc_revoked=0;sc_owner=k;sc_key=ctx;sc_pointer=pointer;
 ks_begin(&sc_pan,p,(float)(rows-z->visible)*z->pitch,z->horiz?x:y,z->horiz?y:x,ms);
 sc_output_px=sc_pos();return true;
}
static bool sc_map(const UiView *v,int *x,int *y){
 int k=sc_owner;if(!k||sc_scope(v)!=k||sc_context(v)!=sc_key)return false;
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
 if(sc_pointer!=id || !sc_owner)return false;
 const ScZone *z=&sc_z[sc_owner];return ks_drag(&sc_pan,z->horiz?x:y,z->horiz?y:x,ms);
}
bool ui_scroll_release(int id,uint64_t ms,bool reduce){
 if(sc_revoked==id){sc_revoked=0;return true;}
 if(sc_pointer!=id)return false;sc_pointer=0;
 bool used=ks_release(&sc_pan,ms,reduce);return used;
}
void ui_scroll_abort(int id){if(sc_pointer==id){sc_pointer=0;sc_pan.down=false;sc_pan.v=0;}}
static bool sc_moving(void){return (sc_pan.drag&&sc_pan.down) || (!sc_pan.down&&sc_pan.v!=0);}
static size_t sc_reveal_target(size_t old,const ScZone *z){
 size_t base=(size_t)(sc_pos()/z->pitch)*z->per;
 size_t end=base+(size_t)z->per*z->visible;
 return old<base?(base+old%z->per<z->count?base+old%z->per:base):old>=end?(end-z->per+old%z->per):old;
}

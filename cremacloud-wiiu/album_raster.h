#ifndef CREAM_ALBUM_RASTER_H
#define CREAM_ALBUM_RASTER_H
#include <stdint.h>
#include <stddef.h>
/* The two native gallery frames and the two system-player frames.
 * Kept as generated rasters, not as immutable album/source dimensions. */
enum { ALBUM_FULL=226, ALBUM_NORMAL=154, ALBUM_PLAYER_W=94, ALBUM_PLAYER_H=91,
       ALBUM_REST_W=41, ALBUM_REST_H=29, ALBUM_TOAST=68, ALBUM_MAX_COLUMNS=256 };
typedef struct {unsigned first,last,firstw,lastw,step;} AlbumSpan;
static inline AlbumSpan album_span(unsigned dst,unsigned n,unsigned out){
 if(n>=out){
  unsigned l=dst*n,r=l+n,i=l/out,j=(r-1)/out;
  return (AlbumSpan){i,j,i==j?n:(i+1)*out-l,r-j*out,out};
 }
 /* Centre-aligned bilinear magnification of genuinely small originals. */
 unsigned d=2*out;int v=(int)((2*dst+1)*n)-(int)out;
 if(v<=0)return (AlbumSpan){0,0,d,0,0};
 unsigned i=(unsigned)v/d,t=(unsigned)v%d;
 if(i>=n-1||!t)return (AlbumSpan){i<n?i:n-1,i<n?i:n-1,d,0,0};
 return (AlbumSpan){i,i+1,d-t,t,0};
}
static inline unsigned album_weight(AlbumSpan s,unsigned i){
 return i==s.first?s.firstw:i==s.last?s.lastw:s.step;
}
/* Area filter for reduction; accumulate with coverage-weighted alpha so
 * transparent pixels do not bleed into letters, edges or themed backgrounds.
 * O(source pixels + target pixels), once per surface on the worker. */
static inline void album_raster(const unsigned char *src,unsigned w,unsigned h,
 unsigned bw,unsigned bh,uint32_t *dst,unsigned *dw,unsigned *dh){
 *dw=*dh=0;
 if(!src||!dst||!w||!h||!bw||!bh||bw>ALBUM_MAX_COLUMNS)return;
 unsigned tw=bw,th=(unsigned)((uint64_t)h*bw/w);
 if(th>bh){th=bh;tw=(unsigned)((uint64_t)w*bh/h);}
 if(!tw)tw=1;if(!th)th=1;
 AlbumSpan cols[ALBUM_MAX_COLUMNS];
 for(unsigned x=0;x<tw;x++)cols[x]=album_span(x,w,tw);
 for(unsigned y=0;y<th;y++){
  AlbumSpan ys=album_span(y,h,th);
  for(unsigned x=0;x<tw;x++){
   AlbumSpan xs=cols[x];uint64_t r=0,g=0,b=0,aa=0;unsigned total=0;
   for(unsigned j=ys.first;j<=ys.last;j++){
    unsigned wy=album_weight(ys,j);const unsigned char *p=src+(size_t)4*(j*w+xs.first);
    for(unsigned i=xs.first;i<=xs.last;i++,p+=4){
     unsigned k=wy*album_weight(xs,i),a=k*p[3];total+=k;aa+=a;
     r+=(uint64_t)a*p[0];g+=(uint64_t)a*p[1];b+=(uint64_t)a*p[2];
    }
   }
   dst[y*tw+x]=aa?(uint32_t)((r+aa/2)/aa)<<24|(uint32_t)((g+aa/2)/aa)<<16|
      (uint32_t)((b+aa/2)/aa)<<8|(uint32_t)((aa+total/2)/total):0;
  }
 }
 *dw=tw;*dh=th;
}
static inline uint32_t album_on(uint32_t front,uint32_t back){
 unsigned a=front&255;if(!a)return back;if(a==255)return front;
 unsigned inv=255-a;
 unsigned r=((front>>24)*a+(back>>24)*inv+127)/255;
 unsigned g=(((front>>16)&255)*a+((back>>16)&255)*inv+127)/255;
 unsigned b=(((front>>8)&255)*a+((back>>8)&255)*inv+127)/255;
 return (r<<24)|(g<<16)|(b<<8)|255u;
}
#endif

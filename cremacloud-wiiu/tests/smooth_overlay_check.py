"""Smooth true blur and analytic CPU antialias: pixel/edge/stride regression."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include "smooth_blur.h"
#include "smooth_ring.h"
enum {W=39,H=33,P=43};
uint32_t src[P*H],a[P*H],b[P*H];
int main(void){
    for(int y=0;y<H;++y)for(int x=0;x<P;++x)src[y*P+x]=x<W?0xc86432ff:0x112233ff;
    for(int i=0;i<P*H;++i)a[i]=b[i]=0xdeadbeef;
    cc_blur_pass(src,P,a,P,W,H,0,256);
    cc_blur_pass(a,P,b,P,W,H,0,256);
    cc_blur_pass(b,P,a,P,W,H,1,256);
    cc_blur_pass(a,P,b,P,W,H,1,128);
    for(int y=0;y<H;++y)for(int x=0;x<P;++x)assert(b[y*P+x]==(x<W?0x643219ff:0xdeadbeef));
    /* An isolated hard edge must produce many adjacent values instead of
       three-pixel repeating steps. A one-pixel checker must not ghost. */
    for(int y=0;y<H;++y)for(int x=0;x<W;++x)src[y*P+x]=x<19?0x000000ff:0xffffffff;
    cc_blur_pass(src,P,a,P,W,H,0,256);cc_blur_pass(a,P,b,P,W,H,0,256);
    unsigned distinct=0;
    for(int x=1;x<W;++x){
        assert((b[16*P+x]>>24)>=(b[16*P+x-1]>>24));
        if(b[16*P+x]!=b[16*P+x-1])++distinct;
    }
    assert(distinct>=18);
    for(int y=0;y<H;++y)for(int x=0;x<W;++x)src[y*P+x]=(x+y)%2?0x000000ff:0xffffffff;
    cc_blur_pass(src,P,a,P,W,H,0,256);cc_blur_pass(a,P,b,P,W,H,0,256);
    for(int y=10;y<H-10;++y)for(int x=10;x<W-10;++x){
        unsigned r=b[y*P+x]>>24;assert(r>=126&&r<=129);
    }
    unsigned fringes=0,full=0;
    for(int y=-17;y<=17;++y)for(int x=-17;x<=17;++x){
        unsigned c=cc_ring_coverage(x,y,15,24);assert(c<=255);
        if(c==255)++full;else if(c)++fringes;
        assert(c==cc_ring_coverage(-x,-y,15,24));
    }
    assert(fringes>40&&full>20);
    assert(cc_ring_coverage(0,-15,15,6)==255&&cc_ring_coverage(0,15,15,6)==0);
    assert(cc_ring_coverage(15,0,15,6)>0);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'check.c').write_text(source,encoding='utf8')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print('Full-resolution blur: continuous gradients, checker cancellation, edge/stride guards; ring: antialiased inner/outer fringes and arc coverage.')

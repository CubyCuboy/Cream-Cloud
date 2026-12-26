"""Native scrollbar materials: all palettes, both axes, active grip and opt-out."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text("utf8")
assert "neutral_package_scroll=appearance.neutral_package_scroll" in ui
assert ".neutral_package_scroll=neutral_package_scroll" in ui
assert "if(choice==APPEARANCE_PACKAGE_SCROLL)" in ui
assert "if(contains(appearance_package_scroll,x,y))return APPEARANCE_PACKAGE_SCROLL;" in ui
assert "cc_scroll_plan(material,neutral_package_scroll" in ui
src=r"""
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "appearance_theme.h"
typedef struct {int x,y,w,h;} Rect;
#include "scroll_material.h"
static bool contained(Rect a,Rect b){
    return a.w>0&&a.h>0&&a.x>=b.x&&a.y>=b.y&&a.x+a.w<=b.x+b.w&&a.y+a.h<=b.y+b.h;
}
static bool contains(Rect a,int x,int y){
    return x>=a.x&&x<a.x+a.w&&y>=a.y&&y<a.y+a.h;
}
static uint32_t core(const CcScrollPlan *p,int x,int y){
    uint32_t c=0;
    for(unsigned i=0;i<p->count;i++){
        CcScrollLayer l=p->layers[i];
        if(contains(l.box,x,y)&&l.shape!=CC_SCROLL_DOTS)c=l.color;
    }
    return c;
}
static double light(uint32_t c){
    double value=0;
    const double weights[]={.2126,.7152,.0722};
    for(unsigned i=0;i<3;i++){
        const double x=(double)((c>>(24-i*8))&255)/255.0;
        value+=(x<=.04045?x/12.92:pow((x+.055)/1.055,2.4))*weights[i];
    }
    return value;
}
static double contrast(uint32_t a,uint32_t b){
    double x=light(a),y=light(b);
    return (fmax(x,y)+.05)/(fmin(x,y)+.05);
}
int main(void){
    double min[8]={99,99,99,99,99,99,99,99};
    for(unsigned m=0;m<MATERIAL_COUNT;m++)for(unsigned theme=0;theme<THEME_COUNT;theme++)for(unsigned dark=0;dark<2;dark++){
        const Palette *pal=appearance_material_palette(theme,dark||m==CC_SCROLL_MUSIC,m);
        for(unsigned axis=0;axis<2;axis++)for(unsigned held=0;held<2;held++){
            Rect track=axis?(Rect){50,100,92,5}:(Rect){70,50,5,92};
            Rect thumb=axis?(Rect){75,100-(held?4:0),36,held?13:5}:(Rect){70-(held?4:0),75,held?13:5,36};
            for(unsigned opt=0;opt<2;opt++){
                unsigned style=cc_scroll_style(m,opt!=0);
                assert(style==(((m==CC_SCROLL_PRINT||m==CC_SCROLL_MUSIC)&&opt)?CC_SCROLL_NEUTRAL:m));
                CcScrollPlan plan=cc_scroll_plan(m,opt!=0,pal->surface,pal->outline,pal->primary,pal->text,track,thumb,axis,held);
                assert(plan.count>=2&&plan.count<=CC_SCROLL_LAYERS);
                bool track_base=false,thumb_base=false;
                for(unsigned i=0;i<plan.count;i++){
                    CcScrollLayer l=plan.layers[i];
                    assert(contained(l.box,track)||contained(l.box,thumb));
                    track_base|=l.box.x==track.x&&l.box.y==track.y&&l.box.w==track.w&&l.box.h==track.h;
                    thumb_base|=l.box.x==thumb.x&&l.box.y==thumb.y&&l.box.w==thumb.w&&l.box.h==thumb.h;
                    if(l.shape==CC_SCROLL_STEP){
                        Rect pieces[3];unsigned n=cc_scroll_step(l.box,axis,pieces);
                        assert(n==1||n==3);
                        for(unsigned j=0;j<n;j++)assert(contained(pieces[j],l.box));
                    }
                    if(style==CC_SCROLL_NEUTRAL)assert(abs((int)(l.color>>24)-(int)((l.color>>16)&255))<=20&&abs((int)((l.color>>16)&255)-(int)((l.color>>8)&255))<=20);
                }
                assert(track_base&&thumb_base);
                uint32_t background=core(&plan,axis?track.x+8:track.x+track.w/2,axis?track.y+track.h/2:track.y+8);
                uint32_t foreground=core(&plan,axis?thumb.x+7:thumb.x+thumb.w/2,axis?thumb.y+thumb.h/2:thumb.y+7);
                assert(background&&foreground);
                double ratio=contrast(background,foreground);
                if(ratio<min[style])min[style]=ratio;
            }
        }
    }
    for(unsigned m=0;m<8;m++){printf("rail %u minimum core contrast %.2f\n",m,min[m]);assert(min[m]>=3.0);}
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/"check.c").write_text(src,encoding="utf8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I",str(root),"check.c","-lm","-o",exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Eight scrollbar paint modes: 784 palette/axis/grip/opt-out combinations with bounds and core contrast.")

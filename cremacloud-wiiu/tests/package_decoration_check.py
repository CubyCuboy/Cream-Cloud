"""Actual package choice raster + geometry in both native navigation widths.
The Music sample is marker-backed; no fake rhythm, even for the optional proof."""
from pathlib import Path
import os,re,shutil,subprocess,tempfile,sys
root=Path(__file__).resolve().parents[1];ui=(root/'ui.c').read_text('utf8');setup=(root/'setup_ui.inc').read_text('utf8')
# Reuse the established real native raster harness, not a second mock renderer.
harness=Path(__file__).with_name('scroll_raster_check.py')
scope={'__file__':str(harness)}
exec(harness.read_text('utf8').split('with tempfile.TemporaryDirectory')[0],scope)
code=scope['code'];code=code[:code.index('static uint32_t cream,ink,muted;')+len('static uint32_t cream,ink,muted;')]
code=code.replace('WIDTH=330,HEIGHT=300','WIDTH=854,HEIGHT=300')
code=code.replace('#include "material_clip.h"','#include "material_clip.h"\n#include "appearance_document.h"\n#include "setup_wizard.h"\n#include "setup_layout.h"\n#include "workspace_width.h"')
def cut(s,a,b):
    i=s.index(a);return s[i:s.index(b,i)]
def array(name):
    return re.search(r'static const CcTextId '+name+r'\[[^\]]+\]=\{.*?\};',setup,re.S).group(0)
code+=r'''
static FILE *labels;static unsigned frame,enabled_text,disabled_text,locked_text;
static Rect target;static bool record_text;
enum {WALL_THUMB_W=152,WALL_THUMB_H=80,ICON_CHECK,ICON_SPEAKER};
static void setup_copy(Rect r,int size,uint32_t color,const char *text,bool center){
    if(!record_text)return;
    assert(r.x>=target.x&&r.y>=target.y&&r.x+r.w<=target.x+target.w&&r.y+r.h<=target.y+target.h);
    if(!strcmp(text,cc_text_in(CC_TX_ENABLED_0138,CC_LANG_SPANISH)))++enabled_text;
    if(!strcmp(text,cc_text_in(CC_TX_DISABLED_0348,CC_LANG_SPANISH)))++disabled_text;
    if(!strcmp(text,cc_text_in(CC_TX_MC_LOCKED,CC_LANG_SPANISH)))++locked_text;
    if(labels)fprintf(labels,"%u\t%d\t%d\t%d\t%d\t%d\t%08x\t%d\t%s\n",frame,r.x,r.y,r.w,r.h,size,color,center,text);
}
static void action_icon(int x,int y,int size,unsigned icon,uint32_t c){
    /* Only text/glyph compositing is recorded separately for the proof.
       Native material, screening and markers are actually rasterized. */
    if(labels)fprintf(labels,"%u\t%d\t%d\t%d\t%d\t%d\t%08x\t%d\t%s\n",frame,x,y,18,18,size<3?1:2,c,1,icon==ICON_CHECK?"OK":"♪");
}
'''
code+=cut(ui,'static void wallpaper_blit(Rect r,const uint32_t *src)','static void draw_app_wallpaper(')
code+=r'''
static void draw_wallpaper_sample(Rect r,const Palette*p,unsigned material,unsigned id){
    static uint32_t tmp[WALL_THUMB_W*WALL_THUMB_H];
    wallpaper_raster_level(tmp,r.w,r.h,id,p,(p->base>>24)<128,DECOR_NORMAL);
    (void)material;wallpaper_blit(r,tmp);
}
'''
code+=array('wallpaper_names')+'\n'+array('pattern_names')+'\n'
code+=cut(setup,'static void settings_panel_row(Rect r','static void settings_panel_tile_contents(')
code+=cut(setup,'static void shared_lock_frost(Rect sample)','static void shared_language_tile(')
code+=r'''
static bool disjoint(Rect a,Rect b){return a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;}
static bool inside(Rect a,Rect b){return b.x>=a.x&&b.y>=a.y&&b.x+b.w<=a.x+a.w&&b.y+b.h<=a.y+a.h;}
static void geometry(void){
    for(unsigned m=0;m<MATERIAL_COUNT;m++){
        const bool wl=appearance_wallpaper_locked(m),pl=appearance_patterns_locked(m);
        const Rect wall=app_intensity_card_material(false,m),pat=app_intensity_card_material(true,m);
        assert(wall.h==(wl?PACKAGE_DECOR_ACTIVE_H:APP_LEVEL_H));
        assert(pat.h==(pl?PACKAGE_DECOR_ACTIVE_H:APP_LEVEL_H));
        assert(app_wallpaper_card_material(0,m).y==wall.y+wall.h+SETTINGS_ROW_GAP);
        assert(app_pattern_card_material(0,m).y==pat.y+pat.h+SETTINGS_ROW_GAP);
        assert(app_pattern_heading_for_material(m)==app_wallpaper_card_material(WALLPAPER_COUNT-1,m).y+APP_WALLPAPER_H+SETTINGS_PAD);
        assert(app_profiles_card(m).y==app_pattern_card_material(PANEL_PATTERN_COUNT-1,m).y+APP_PATTERN_H+SETTINGS_PAD);
        assert(app_document_end(m)==app_profiles_card(m).y+APP_PROFILES_H+SETTINGS_PAD);
        assert(appearance_choice_enabled(m,APPEARANCE_WALLPAPER_INTENSITY)==!wl);
        assert(appearance_choice_enabled(m,APPEARANCE_PATTERN_INTENSITY)==!pl);
        for(unsigned wide=0;wide<2;wide++){
            Rect rail=pane_rect(wide,(Rect){180,APP_PACKAGE_SCROLL_TOP,648,APP_PACKAGE_SCROLL_H}),a=app_scroll_title(rail),b=app_scroll_value(rail),sw=app_scroll_switch(rail);
            assert(inside(rail,a)&&inside(rail,b)&&inside(rail,sw)&&disjoint(a,b)&&disjoint(a,sw)&&disjoint(b,sw));
            assert(rail.y+rail.h+SETTINGS_PAD==APP_WALLPAPER_HEADING);
            assert(disjoint(rail,pane_rect(wide,(Rect){180,APP_NAV_TOP,648,APP_NAV_H})));
            for(unsigned k=0;k<2;k++){
                Rect r=k?pat:wall;
                const int pos=app_reveal_material(0,r,m);
                assert(inside((Rect){168,APP_DOC_TOP,672,APP_DOC_HEIGHT},app_display(r,pos)));
            }
        }
        SetupWizard w={.step=SETUP_APPEARANCE};w.prefs.solid=m;
        Rect a=setup_box(&w,SETUP_WALLPAPER_INTENSITY),b=setup_box(&w,SETUP_PATTERN_INTENSITY);
        assert(a.h==(wl?PACKAGE_DECOR_ACTIVE_H:SETUP_DECOR_LEVEL_H));
        assert(b.h==(pl?PACKAGE_DECOR_ACTIVE_H:SETUP_DECOR_LEVEL_H));
        assert(setup_box(&w,SETUP_WALLPAPER_FIRST).y==a.y+a.h+SETTINGS_ROW_GAP);
        assert(setup_box(&w,SETUP_PATTERN_FIRST).y==b.y+b.h+SETTINGS_ROW_GAP);
        assert(setup_box(&w,SETUP_PATTERN_FIRST+PANEL_PATTERN_COUNT-1).y+SETUP_WALLPAPER_H+SETTINGS_PAD-111==setup_document_end(m));
        assert(setup_appearance_enabled(&w,SETUP_WALLPAPER_INTENSITY)==!wl);
        assert(setup_appearance_enabled(&w,SETUP_PATTERN_INTENSITY)==!pl);
        const int count=setup_rows(SETUP_APPEARANCE);
        for(int i=0;i<count;i++)for(int j=0;j<i;j++)assert(disjoint(setup_box(&w,(unsigned)i),setup_box(&w,(unsigned)j)));
    }
}
static void paint(uint32_t p){for(int i=0;i<WIDTH*HEIGHT;i++)canvas[i]=p;}
int main(int argc,char**argv){
    geometry();
    FILE *raw=argc==3?fopen(argv[1],"wb"):NULL;
    labels=argc==3?fopen(argv[2],"wb"):NULL;
    for(frame=0;frame<4;frame++){
        solid_style=frame<2?MATERIAL_SERIGRAFIA:MATERIAL_MUSICA;dark_mode=frame!=0;
        const bool pattern=frame!=2;
        const Palette *p=appearance_material_palette(frame<2?0:2,dark_mode,solid_style);
        const Palette *base=appearance_material_palette(frame<2?0:2,dark_mode,MATERIAL_SOLID);
        accent=p->primary;background=p->base;cream=p->surface;beige=p->panel;border=p->outline;ink=p->text;muted=p->secondary;
        current_pattern=PANEL_PATTERN_WAVES;current_pattern_intensity=DECOR_NORMAL;
        const PackageDecoration owned=appearance_package_decoration(solid_style,pattern);
        assert(owned!=PACKAGE_DECOR_EXTERNAL);
        sc_clip=(Rect){0,0,WIDTH,HEIGHT};paint(background);
        const Rect active={180,6,648,PACKAGE_DECOR_ACTIVE_H};target=active;record_text=true;
        enabled_text=disabled_text=locked_text=0;
        shared_package_decoration(active,p,owned,CC_LANG_SPANISH);
        assert(enabled_text==1&&disabled_text==0&&locked_text==0&&!content_clip.count);
        const Rect sw={active.x+9,active.y+8,170,active.h-16};
        unsigned bg=0,foot=0,inkmarks=0;
        for(int y=sw.y;y<sw.y+sw.h;y++)for(int x=sw.x;x<sw.x+sw.w;x++){
            uint32_t pixel=canvas[y*WIDTH+x];bg+=pixel==CC_MUSIC_BG_MARK;foot+=pixel==CC_MUSIC_FOOT_MARK;
            if(y>=sw.y+sw.h-14&&y<sw.y+sw.h-5&&x>sw.x+17&&x<sw.x+sw.w-17)inkmarks+=pixel!=p->surface;
        }
        if(owned==PACKAGE_DECOR_PRINT_FOOT)assert(inkmarks>0&&!bg&&!foot);
        else if(owned==PACKAGE_DECOR_MUSIC_WALL)assert(bg>10000&&!foot);
        else assert(foot>300&&!bg);
        for(unsigned id=0;id<3;id++){
            Rect tile={180+(int)id*219,active.y+active.h+SETTINGS_ROW_GAP,210,138};
            target=tile;shared_locked_tile(tile,p,base,id+1,pattern,CC_LANG_SPANISH);
            assert(!content_clip.count);
            for(int y=tile.y+9;y<tile.y+9+WALL_THUMB_H;y++)
                for(int x=tile.x+(tile.w-WALL_THUMB_W)/2;x<tile.x+(tile.w+WALL_THUMB_W)/2;x++)
                    assert(cc_music_marker_class(canvas[y*WIDTH+x])==0);
        }
        assert(enabled_text==1&&disabled_text==3&&locked_text==3);
        if(raw)for(unsigned i=0;i<WIDTH*HEIGHT;i++){
            unsigned char rgb[]={canvas[i]>>24,canvas[i]>>16,canvas[i]>>8};fwrite(rgb,1,3,raw);
        }
        /* A partially visible active card cannot paint over the next tile
           or heading, even with screenprint registration shadow. */
        record_text=false;FILE *save=labels;labels=NULL;
        paint(0x123456ff);sc_clip=(Rect){200,27,580,51};
        shared_package_decoration(active,p,owned,CC_LANG_SPANISH);
        for(int y=0;y<HEIGHT;y++)for(int x=0;x<WIDTH;x++)
            if(x<200||x>=780||y<27||y>=78)assert(canvas[y*WIDTH+x]==0x123456ff);
        labels=save;
    }
    if(raw)fclose(raw);if(labels)fclose(labels);
    puts("Package decorations: real selected print/Music marker raster, three locked OFF cards, both navigation widths, dynamic setup spacing and partial viewport clipping passed.");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='cream-package-decor-') as tmp:
    d=Path(tmp);(d/'check.c').write_text(code,'utf8');exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/O2','/utf-8','/experimental:c11atomics','/I'+str(root),'check.c',str(root/'localization.c')] if shutil.which('cl') else ['cc','-std=c11','-O2','-I'+str(root),'check.c',str(root/'localization.c'),'-o',exe,'-lm']
    subprocess.run(cmd,cwd=d,check=True)
    preview=len(sys.argv)==3 and sys.argv[1]=='--preview'
    args=[str(d/exe)]+([str(d/'raster.rgb'),str(d/'labels.tsv')] if preview else [])
    subprocess.run(args,cwd=d,check=True)
    if preview:
        from PIL import Image,ImageDraw,ImageFont
        raw=(d/'raster.rgb').read_bytes();w,h=854,300;assert len(raw)==4*w*h*3
        frames=[Image.frombytes('RGB',(w,h),raw[i*w*h*3:(i+1)*w*h*3]) for i in range(4)]
        fonts=Path(os.environ['WINDIR'])/'Fonts';regular=str(fonts/'segoeui.ttf');bold=str(fonts/'segoeuib.ttf')
        for line in (d/'labels.tsv').read_text('utf8').splitlines():
            i,x,y,bw,bh,size,col,center,label=line.split('\t',8);i,x,y,bw,bh,size,center=map(int,(i,x,y,bw,bh,size,center))
            dr=ImageDraw.Draw(frames[i]);font=ImageFont.truetype(bold if size>1 else regular,17 if size>1 else 13)
            while dr.textlength(label,font=font)>bw and font.size>10:font=ImageFont.truetype(bold if size>1 else regular,font.size-1)
            tw=dr.textlength(label,font=font);box=dr.textbbox((0,0),label,font=font)
            dr.text((x+(bw-tw)/2 if center else x,y+(bh-box[3]+box[1])/2-box[1]),label,font=font,fill='#'+col[:6])
        output=Image.new('RGB',(1352,657),'#19252c');draw=ImageDraw.Draw(output)
        draw.text((14,8),'CreamCloud · Decoración activa y opciones bloqueadas',font=ImageFont.truetype(bold,23),fill='#e9f3f8')
        desc=['Serigrafía · claro','Serigrafía · oscuro','Música · fondo en silencio','Música · barras en silencio']
        for i,fr in enumerate(frames):
            x=13+(i%2)*670;y=70+(i//2)*302
            draw.text((x,y-22),desc[i],font=ImageFont.truetype(regular,15),fill='#b8d4e0')
            output.paste(fr.crop((174,0,835,270)),(x,y))
        output.save(Path(sys.argv[2]))

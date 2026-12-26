/* Reactive rendering uses the native scene pair itself as an exact alpha
 * mask. Decode only uploaded raster rows (including retained scroll bands).
 * No second scene texture or per-spectrum raster/upload. The optional white
 * tint mask follows the same native scene pair and only uploads dirty bands. */
typedef struct {
    SDL_Texture *tv,*pad,*tint_tv,*tint_pad;
    bool ready,tint_attempted;
    CcMusicRow row[HEIGHT];CcMusicMask model;
    unsigned alpha_key,mask_key,serial,geometry_frame,geometry_serial;
    CcMusicBar footer[CC_MUSIC_FOOT_MAX*CC_MUSIC_FOOT_BARS];unsigned footer_count;
    Rect preview;bool preview_interaction;
    const Palette *preview_palette;
} MusicScene;
static MusicScene music_scene[2];
static uint32_t *music_scene_upload,*music_tint_upload;
static bool music_upload_attempted,music_tint_attempted;
static unsigned music_upload_rows;
static unsigned music_measured[AUDIO_SPECTRUM_BARS],music_smoothed[AUDIO_SPECTRUM_BARS];
static unsigned music_pending[AUDIO_SPECTRUM_BARS],music_energy,music_frame_number;
static bool music_pending_ready,music_levels_presented,music_frame_valid;
static OSTime music_pending_tick;
static CcMusicPrefs music_prefs_frame;
static CcMusicLevels music_interpolated;
static CcMusicBar music_bg[CC_MUSIC_BARS];static unsigned music_bg_count;
static SDL_Renderer *music_composing;

static bool music_visual_allowed(const UiView *v){
    /* Scroll, notch, drawer, concentration, and setup/notes overlays never
       turn the background off. Exact native alpha tags decide visibility;
       real video and Rest retain their dedicated existing renderers. */
    return v&&solid_style==CC_MUSIC_STYLE&&!v->resting&&video_status()!=VIDEO_PLAYING;
}
/* Physical-button halo geometry belongs only to a settled set of keycaps.
 * The background/footers deliberately never consult this compatibility guard. */
static bool music_visual_stable(void){
    return !transition_start&&!gpu_notch_started&&!gpu_dock_tab_started&&
       !gpu_dock_exit_started&&!gpu_lan_close_exit_started&&!sc_moving()&&!sc_frame_only;
}
static bool music_visual_sample(unsigned level[AUDIO_SPECTRUM_BARS]){
    memset(level,0,AUDIO_SPECTRUM_BARS*sizeof(*level));
    if((notch_options&NOTCH_REDUCE_MOTION)||!audio_has_tracks()||audio_paused_music()||
       audio_music_silenced()||!audio_music_output_available()||audio_level(0)<=0)return false;
    audio_music_spectrum(level);
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i)if(level[i])return true;
    return false;
}
static void music_frame_begin(OSTime now){
    music_frame_valid=true;music_levels_presented=false;
    if(++music_frame_number==0)++music_frame_number;
    if(solid_style!=CC_MUSIC_STYLE){
        music_pending_ready=false;music_energy=music_bg_count=0;
        memset(music_smoothed,0,sizeof music_smoothed);memset(music_measured,0,sizeof music_measured);return;
    }
    music_prefs_frame=cc_music_clamp(*cc_music_prefs());
    bool active=false;
    if(solid_style==CC_MUSIC_STYLE){
        if(music_pending_ready&&now>=music_pending_tick&&now-music_pending_tick<=OSMillisecondsToTicks(40)){
            memcpy(music_measured,music_pending,sizeof music_measured);
            for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i)active|=music_measured[i]!=0;
            if(!audio_has_tracks()||!audio_music_output_available()||audio_paused_music()||audio_music_silenced()||
               audio_level(0)<=0||(notch_options&NOTCH_REDUCE_MOTION))active=false;
        }else active=music_visual_sample(music_measured);
    }
    music_pending_ready=false;music_energy=0;
    if(!active)memset(music_measured,0,sizeof music_measured);
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i){
        music_smoothed[i]=active?cc_music_smooth(music_smoothed[i],music_measured[i],music_prefs_frame.speed):0;
        music_energy+=music_smoothed[i];
    }
    music_energy/=AUDIO_SPECTRUM_BARS;
    cc_music_levels(&music_interpolated,music_smoothed,AUDIO_SPECTRUM_BARS,&music_prefs_frame);
    music_bg_count=cc_music_background_bars(&music_interpolated,&music_prefs_frame,music_bg);
}
static unsigned music_frame_energy(OSTime now){
    if(!music_frame_valid)music_frame_begin(now);
    return solid_style==CC_MUSIC_STYLE&&!(notch_options&NOTCH_REDUCE_MOTION)?music_energy:0;
}
static uint32_t music_pigment(const Palette *p,unsigned slot){
    static const uint32_t rainbow[]={0xf45e75ff,0xff9b5fff,0xf5d36bff,0x62dfb1ff,0x5ecfddff,0x86a6ffff,0xd783f2ff};
    if(music_prefs_frame.rainbow)return rainbow[slot%CC_MUSIC_TONES];
    switch(slot%4u){case 1:return icon_mix(p->primary,p->success,86);
        case 2:return icon_mix(p->primary,p->secondary,76);
        case 3:return icon_mix(p->primary,p->text,76);default:return p->primary;}
}
static uint32_t music_frame_tint(OSTime now,unsigned slot){
    const unsigned energy=music_frame_energy(now);
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    return icon_mix(music_pigment(p,slot),p->text,energy*72u/100u);
}
static bool music_visual_due(const UiView *v,OSTime now){
    if(!renderer||!music_visual_allowed(v)||now-last_present<OSMillisecondsToTicks(cc_ambient_interval(performance_mode,33)))return false;
    if(!music_pending_ready||now<music_pending_tick||now-music_pending_tick>=OSMillisecondsToTicks(cc_ambient_interval(performance_mode,33))){
        music_pending_ready=true;music_pending_tick=now;music_visual_sample(music_pending);
    }
    /* Don't wake every vsync for true silence. A zero frame still erases
       previously visible bars once; motion elsewhere can render independently. */
    for(unsigned i=0;i<AUDIO_SPECTRUM_BARS;++i)if(music_pending[i])return true;
    return music_levels_presented;
}
static void music_visual_release(SDL_Renderer *out){
    for(unsigned i=0;i<2;++i){
        MusicScene *s=&music_scene[i];
        if(out==renderer){s->tv=s->tint_tv=NULL;}
        else{s->pad=s->tint_pad=NULL;}
        s->ready=false;s->tint_attempted=false;
    }
    music_levels_presented=false;music_frame_valid=false;music_pending_ready=false;
}
static MusicScene *music_find_scene(SDL_Texture *tv,SDL_Texture *pad){
    for(unsigned i=0;i<2;++i)if(music_scene[i].tv==tv&&music_scene[i].pad==pad)return &music_scene[i];
    unsigned slot=music_scene[0].tv==previous_texture&&previous_texture?1:0;
    MusicScene *s=&music_scene[slot];
    if(s->tint_tv)SDL_DestroyTexture(s->tint_tv);if(s->tint_pad)SDL_DestroyTexture(s->tint_pad);
    memset(s,0,sizeof(*s));s->tv=tv;s->pad=pad;return s;
}
static MusicScene *music_source(SDL_Texture *tex){
    for(unsigned i=0;i<2;++i)if(tex&&(music_scene[i].tv==tex||music_scene[i].pad==tex)&&music_scene[i].ready)return &music_scene[i];
    return NULL;
}
static SDL_Texture *music_tint_texture(SDL_Renderer *out){
    if(!out)return NULL;
    SDL_Texture *t=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,WIDTH,HEIGHT);
    if(t){SDL_SetTextureBlendMode(t,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(t,SDL_ScaleModeLinear);}
    return t;
}
static bool music_raw_upload(const SDL_Rect *area,const uint32_t *data){
    bool ok=SDL_UpdateTexture(texture,area,data,WIDTH*4)==0;
    if(pad_texture&&SDL_UpdateTexture(pad_texture,area,data,WIDTH*4)!=0)ok=false;
    return ok;
}
static bool music_scene_upload_part(const SDL_Rect *area,const uint32_t *start){
    MusicScene *s=music_find_scene(texture,pad_texture);
    if(solid_style!=CC_MUSIC_STYLE){
        /* Returning to the other packages releases Music-only GPU masks and
           scratch storage. No reactive resources compete with video there. */
        for(unsigned i=0;i<2;++i){
            MusicScene *old=&music_scene[i];
            if(old->tint_tv)SDL_DestroyTexture(old->tint_tv);
            if(old->tint_pad)SDL_DestroyTexture(old->tint_pad);
            old->tint_tv=old->tint_pad=NULL;old->tint_attempted=false;old->ready=false;
        }
        if(music_scene_upload){free(music_scene_upload);music_scene_upload=NULL;}
        if(music_tint_upload){free(music_tint_upload);music_tint_upload=NULL;}
        music_upload_attempted=music_tint_attempted=false;
        return music_raw_upload(area,start);
    }
    if(capture){s->ready=false;return music_raw_upload(area,start);}
    if(!music_upload_attempted){music_upload_attempted=true;music_scene_upload=malloc(sizeof canvas);}
    if(!music_scene_upload){s->ready=false;return music_raw_upload(area,start);}
    const CcMusicPrefs p=cc_music_clamp(*cc_music_prefs());
    const unsigned alpha_key=p.transparency*101u+p.footer_intensity;
    const unsigned mask_key=(p.reactive_color?p.reactive_intensity:0u)*101u+p.border_glow;
    const bool wants_tint=mask_key!=0;
    if(wants_tint&&!music_tint_attempted){music_tint_attempted=true;music_tint_upload=malloc(sizeof canvas);}
    if(wants_tint&&music_tint_upload&&!s->tint_attempted){
        s->tint_attempted=true;s->tint_tv=music_tint_texture(renderer);s->tint_pad=music_tint_texture(pad_renderer);
        s->ready=false; /* initialize every row of the newly allocated tint */
    }
    /* Every existing upload is a full-width row band. If a future caller
       issues a narrow update, use the exact current scene rather than read
       an uninitialized tag row. Preference changes likewise repaint once. */
    bool full=!area||!s->ready||s->alpha_key!=alpha_key||s->mask_key!=mask_key||
        area->x!=0||area->w!=WIDTH||area->y<0||area->h<1||area->y+area->h>HEIGHT;
    if(full&&area){area=NULL;start=canvas;}
    unsigned y0=area?(unsigned)area->y:0,h=area?(unsigned)area->h:HEIGHT;
    uint32_t *tint=wants_tint&&music_tint_upload&&(s->tint_tv||s->tint_pad)?music_tint_upload:NULL;
    for(unsigned y=0;y<h;++y)
        cc_music_decode_row(start+(size_t)y*WIDTH,music_scene_upload+(size_t)y*WIDTH,
            tint?tint+(size_t)y*WIDTH:NULL,WIDTH,&s->row[y+y0],&p);
    if(!music_raw_upload(area,music_scene_upload)){s->ready=false;return false;}
    if(tint){
        if(s->tint_tv&&SDL_UpdateTexture(s->tint_tv,area,tint,WIDTH*4)!=0){SDL_DestroyTexture(s->tint_tv);s->tint_tv=NULL;}
        if(s->tint_pad&&SDL_UpdateTexture(s->tint_pad,area,tint,WIDTH*4)!=0){SDL_DestroyTexture(s->tint_pad);s->tint_pad=NULL;}
    }
    s->model=cc_music_model(s->row,HEIGHT);
    s->preview=music_preview_box;s->preview_palette=music_preview_palette;s->preview_interaction=music_preview_interaction;
    s->alpha_key=alpha_key;s->mask_key=mask_key;s->ready=true;
    if(++s->serial==0)++s->serial;
    music_upload_rows=h;
    return true;
}
static uint32_t music_bar_color(const Palette *p,unsigned tone,unsigned layer,bool footer){
    const CcMusicPrefs *prefs=&music_prefs_frame;
    static const unsigned strong[]={23,70,157,222},micro[]={22,72,216,232};
    unsigned strength=(footer?micro:strong)[layer<4?layer:2];
    if(layer<2)strength=strength*prefs->glow/100u;
    if(footer)strength=strength*(60u+prefs->footer_intensity*40u/100u)/100u;
    return icon_mix(CC_MUSIC_BLACK,music_pigment(p,tone),strength);
}
static CcMusicBox music_box(const SDL_Rect *r){
    return r?(CcMusicBox){r->x,r->y,r->w,r->h}:(CcMusicBox){0,0,WIDTH,HEIGHT};
}
static CcMusicBox music_clip(SDL_Renderer *out,CcMusicBox box){
    CcMusicBox r={0};if(!cc_music_intersection(box,(CcMusicBox){0,0,WIDTH,HEIGHT},&r))return r;
    if(SDL_RenderIsClipEnabled(out)){
        SDL_Rect q;SDL_RenderGetClipRect(out,&q);CcMusicBox c={0};
        cc_music_intersection(r,music_box(&q),&c);return c;
    }
    return r;
}
static void music_fill(SDL_Renderer *out,CcMusicBox box,uint32_t c,unsigned alpha){
    CcMusicBox r=music_clip(out,box);if(r.w<=0||r.h<=0)return;
    SDL_Rect q={r.x,r.y,r.w,r.h};SDL_SetRenderDrawColor(out,c>>24,c>>16,c>>8,alpha);
    SDL_RenderFillRects(out,&q,1);
}
enum {MUSIC_BATCH=256};
typedef struct {SDL_Rect q[MUSIC_BATCH];unsigned count;} MusicBatch;
static void music_flush(SDL_Renderer *out,MusicBatch *batch){
    if(batch->count){SDL_RenderFillRects(out,batch->q,batch->count);batch->count=0;}
}
static void music_add(SDL_Renderer *out,MusicBatch *batch,CcMusicBox q,CcMusicBox clip){
    CcMusicBox r={0};if(!cc_music_intersection(q,clip,&r))return;
    if(batch->count){
        SDL_Rect *last=&batch->q[batch->count-1];
        if(last->x==r.x&&last->w==r.w&&last->y+last->h==r.y){last->h+=r.h;return;}
    }
    if(batch->count==MUSIC_BATCH)music_flush(out,batch);
    batch->q[batch->count++]=(SDL_Rect){r.x,r.y,r.w,r.h};
}
/* Footer glow is intersected with exact cached marker runs. Transparent
 * background, rounded corners, partially visible scroll cards and overlapping
 * child panes are never accidentally painted as microbars. */
static void music_footer_piece(SDL_Renderer *out,MusicBatch *batch,const MusicScene *scene,
                               CcMusicBox r,CcMusicBox src,CcMusicBox dst,CcMusicBox clip){
    CcMusicBox q={0};if(!cc_music_intersection(r,src,&q))return;
    for(int y=q.y;y<q.y+q.h;++y){
        const CcMusicRow *row=&scene->row[y];
        for(unsigned j=0;j<row->count;++j){
            int left=q.x>row->runs[j].left?q.x:row->runs[j].left;
            int right=q.x+q.w<row->runs[j].right?q.x+q.w:row->runs[j].right;
            if(right>left){CcMusicBox t;
                if(cc_music_transform((CcMusicBox){left,y,right-left,1},src,dst,&t))music_add(out,batch,t,clip);
            }
        }
    }
}
static void music_render_bars(SDL_Renderer *out,const CcMusicBar *bars,unsigned count,const Palette *p,
                              const MusicScene *scene,CcMusicBox src,CcMusicBox dst,CcMusicBox clip,unsigned alpha){
    const bool footer=scene!=NULL;
    if(!footer&&count){
        /* One hardware geometry batch for the shared backdrop, even in
           rainbow mode. A backend which declines geometry gets the bounded
           existing colored rectangle fallback. */
        static SDL_Vertex vertex[CC_MUSIC_BARS*4*4];static int index[CC_MUSIC_BARS*4*6];
        unsigned quads=0;
        for(unsigned layer=0;layer<4;++layer){
            if(layer<2&&!music_prefs_frame.glow)continue;
            for(unsigned tone=0;tone<(music_prefs_frame.rainbow?CC_MUSIC_TONES:4u);++tone)for(unsigned i=0;i<count;++i){
                if(bars[i].tone%(music_prefs_frame.rainbow?CC_MUSIC_TONES:4u)!=tone)continue;
                CcMusicBox q={0},mapped={0};CcMusicBox r=cc_music_glow(bars[i],layer,music_prefs_frame.glow);
                if(!cc_music_transform(r,src,dst,&mapped)||!cc_music_intersection(mapped,clip,&q))continue;
                const uint32_t c=music_bar_color(p,tone,layer,false);
                const SDL_Color col={(Uint8)(c>>24),(Uint8)(c>>16),(Uint8)(c>>8),(Uint8)alpha};
                const float l=q.x,t=q.y,rr=q.x+q.w,b=q.y+q.h;unsigned k=4*quads,j=6*quads;
                vertex[k]=(SDL_Vertex){{l,t},col,{0,0}};
                vertex[k+1]=(SDL_Vertex){{rr,t},col,{0,0}};
                vertex[k+2]=(SDL_Vertex){{l,b},col,{0,0}};
                vertex[k+3]=(SDL_Vertex){{rr,b},col,{0,0}};
                index[j]=k;index[j+1]=k+1;index[j+2]=k+2;index[j+3]=k+2;index[j+4]=k+1;index[j+5]=k+3;++quads;
            }
        }
        if(!quads||SDL_RenderGeometry(out,NULL,vertex,quads*4,index,quads*6)==0)return;
    }
    for(unsigned layer=0;layer<4;++layer){
        if(layer<2&&!music_prefs_frame.glow)continue;
        for(unsigned tone=0;tone<(music_prefs_frame.rainbow?CC_MUSIC_TONES:4u);++tone){
            const uint32_t c=music_bar_color(p,tone,layer,footer);if(!(c>>8))continue;
            SDL_SetRenderDrawColor(out,c>>24,c>>16,c>>8,alpha);MusicBatch batch={0};
            for(unsigned i=0;i<count;++i){
                CcMusicBar b=bars[i];if(b.tone%(music_prefs_frame.rainbow?CC_MUSIC_TONES:4u)!=tone)continue;
                CcMusicBox r=cc_music_glow(b,layer,music_prefs_frame.glow);
                if(r.w<=0||r.h<=0)continue;
                if(footer)music_footer_piece(out,&batch,scene,r,src,dst,clip);
                else {CcMusicBox t;if(cc_music_transform(r,src,dst,&t))music_add(out,&batch,t,clip);}
            }
            music_flush(out,&batch);
        }
    }
}
static void music_restore_background(SDL_Renderer *out,CcMusicBox dst,const Palette *p,bool preview_only){
    CcMusicBox clip=music_clip(out,dst),screen={0,0,WIDTH,HEIGHT};
    if(clip.w<=0||clip.h<=0)return;
    /* Restore from the same physical-origin geometry on each genuinely
       replaced transition slice, never from a shifted page's background. */
    SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_NONE);music_fill(out,clip,CC_MUSIC_BLACK,255);
    if(music_bg_count&&!preview_only)music_render_bars(out,music_bg,music_bg_count,p,NULL,screen,screen,clip,255);
}
static void music_render_preview(SDL_Renderer *out,const MusicScene *s,CcMusicBox src,CcMusicBox dst,CcMusicBox clip,unsigned alpha){
    CcMusicBox view={s->preview.x,s->preview.y,s->preview.w,s->preview.h},visible={0};
    if(!s->preview_palette||!cc_music_transform(view,src,dst,&visible)||!cc_music_intersection(visible,clip,&visible))return;
    /* Reuse the same actual geometry in the live demonstration, scaled to
       its independent viewport. No playback or fake sample is generated. */
    if(alpha==255)music_fill(out,visible,CC_MUSIC_BLACK,255);
    if(music_bg_count){
        CcMusicBox mapped={dst.x+(view.x-src.x)*dst.w/src.w,dst.y+(view.y-src.y)*dst.h/src.h,
            view.w*dst.w/src.w,view.h*dst.h/src.h};
        music_render_bars(out,music_bg,music_bg_count,s->preview_palette,NULL,
            (CcMusicBox){0,0,WIDTH,HEIGHT},mapped,visible,alpha);
    }
    if(s->preview_interaction&&music_energy){
        const CcMusicPrefs *p=&music_prefs_frame;
        const unsigned intensity[]={p->button_enabled?p->button_intensity:0,p->pointer_enabled?p->pointer_intensity:0,
            p->touch_enabled?p->touch_intensity:0,p->trail_enabled?p->trail_intensity:0};
        SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_BLEND);
        for(unsigned i=0;i<4;++i){
            unsigned energy=music_energy*intensity[i]/100u;if(!energy)continue;
            int x=view.x+(int)((2*i+1)*view.w/8),y=view.y+view.h/6,r=3+(int)energy/10;
            const uint32_t color=music_pigment(s->preview_palette,i);
            SDL_SetRenderDrawColor(out,color>>24,color>>16,color>>8,(Uint8)(energy*alpha/115u));
            MusicBatch batch={0};
            if(i==3){
                for(int k=0;k<4;++k){CcMusicBox q;
                    if(cc_music_transform((CcMusicBox){x-8+k*4,y+6-k*3,3,3},src,dst,&q))music_add(out,&batch,q,visible);}
            }else{
                /* Small interaction samples, not synthetic audio: their
                   envelope, intensity and tint follow the actual shared frame. */
                CcMusicBox parts[]={{x-r,y-r,r*2,2},{x-r,y+r-2,r*2,2},{x-r,y-r+2,2,r*2-4},{x+r-2,y-r+2,2,r*2-4}};
                for(unsigned k=0;k<4;++k){CcMusicBox q;
                    if(cc_music_transform(parts[k],src,dst,&q))music_add(out,&batch,q,visible);}
            }
            music_flush(out,&batch);
        }
        SDL_SetRenderDrawBlendMode(out,alpha==255?SDL_BLENDMODE_NONE:SDL_BLENDMODE_BLEND);
    }
}
/* Drop-in copy for real scene textures only. Preserve the original transition
 * alpha and source/destination geometry; exact glass and footer masks are
 * applied as layers behind opaque native foreground content. */
static int music_scene_copy(SDL_Renderer *out,SDL_Texture *tex,const SDL_Rect *from,const SDL_Rect *to){
    MusicScene *s=music_composing==out?music_source(tex):NULL;
    if(!s||!(s->model.background_pixels||s->model.panel_pixels))return SDL_RenderCopy(out,tex,from,to);
    CcMusicBox src=music_box(from),dst=music_box(to),clip=music_clip(out,dst);
    if(clip.w<=0||clip.h<=0)return 0;
    SDL_BlendMode original,draw;Uint8 alpha,original_alpha;
    SDL_GetTextureBlendMode(tex,&original);SDL_GetTextureAlphaMod(tex,&original_alpha);alpha=original_alpha;SDL_GetRenderDrawBlendMode(out,&draw);
    if(original==SDL_BLENDMODE_NONE)alpha=255;
    const bool replace=alpha==255;
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    if(replace)music_restore_background(out,dst,p,s->preview.w>0);
    SDL_SetRenderDrawBlendMode(out,replace?SDL_BLENDMODE_NONE:SDL_BLENDMODE_BLEND);
    music_render_preview(out,s,src,dst,clip,alpha);
    CcMusicBox reactive_clip=clip;
    bool custom=s->preview.w>0;
    if(custom){
        CcMusicBox q={s->preview.x,s->preview.y,s->preview.w,s->preview.h},t={0};
        reactive_clip=(CcMusicBox){0};
        if(cc_music_transform(q,src,dst,&t))cc_music_intersection(t,clip,&reactive_clip);
    }
    SDL_Texture *tint=tex==s->tv?s->tint_tv:s->tint_pad;
    if(tint&&s->mask_key&&music_energy&&reactive_clip.w>0&&reactive_clip.h>0){
        unsigned dominant=0;for(unsigned i=1;i<AUDIO_SPECTRUM_BARS;++i)if(music_smoothed[i]>music_smoothed[dominant])dominant=i;
        uint32_t c=music_pigment(p,dominant);
        SDL_SetTextureColorMod(tint,c>>24,c>>16,c>>8);
        SDL_SetTextureAlphaMod(tint,(Uint8)(music_energy*alpha/135u));
        SDL_Rect old_clip,new_clip={reactive_clip.x,reactive_clip.y,reactive_clip.w,reactive_clip.h};
        const bool was_clipped=SDL_RenderIsClipEnabled(out);
        if(custom){SDL_RenderGetClipRect(out,&old_clip);SDL_RenderSetClipRect(out,&new_clip);}
        SDL_RenderCopy(out,tint,from,to);
        if(custom)SDL_RenderSetClipRect(out,was_clipped?&old_clip:NULL);
    }
    if(s->geometry_frame!=music_frame_number||s->geometry_serial!=s->serial){
        s->geometry_frame=music_frame_number;s->geometry_serial=s->serial;
        s->footer_count=cc_music_footer_bars(&s->model,&music_interpolated,&music_prefs_frame,s->footer);
    }
    if(s->footer_count&&reactive_clip.w>0&&reactive_clip.h>0){
        MusicBatch bed={0};SDL_SetRenderDrawColor(out,0,0,0,alpha);
        for(unsigned i=0;i<s->model.count;++i)music_footer_piece(out,&bed,s,s->model.foot[i],src,dst,reactive_clip);
        music_flush(out,&bed);
        music_render_bars(out,s->footer,s->footer_count,custom?s->preview_palette:p,s,src,dst,reactive_clip,alpha);
    }
    SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);SDL_SetTextureAlphaMod(tex,alpha);
    int result=SDL_RenderCopy(out,tex,from,to);
    SDL_SetTextureAlphaMod(tex,original_alpha);SDL_SetTextureBlendMode(tex,original);SDL_SetRenderDrawBlendMode(out,draw);
    if(result!=0)return SDL_RenderCopy(out,tex,from,to); /* safe original dark scene */
    music_levels_presented|=music_bg_count!=0||s->footer_count!=0||music_energy!=0;
    return result;
}
static void music_composition_begin(SDL_Renderer *out,const UiView *view,OSTime now){
    if(!music_frame_valid)music_frame_begin(now);
    music_composing=music_visual_allowed(view)?out:NULL;
    if(!music_composing)music_levels_presented=false;
}
static void music_composition_end(void){music_composing=NULL;}
static unsigned music_present_flat(SDL_Renderer *out,SDL_Texture *tex,const UiView *view,OSTime now){
    music_composition_begin(out,view,now);
    int ok=music_scene_copy(out,tex,NULL,NULL);music_composition_end();return ok==0?1:0;
}

/* Shared full-canvas modal compositor; owners 1 Concentración, 2 Now Playing.
 * Blur the immutable backdrop once per opening, never on pointer motion. */
static uint32_t *focus_blur_pixels,*focus_card_pixels;
static bool focus_blur_ready;
static unsigned focus_blur_owner;
static int focus_card_w,focus_card_h;
static uint64_t focus_painted_open;static unsigned focus_painted_ease;
static void focus_gpu_reset(void);
static void ui_modal_cached_blur(unsigned owner){
    if(owner!=focus_blur_owner){focus_gpu_reset();focus_blur_owner=owner;focus_blur_ready=false;}
    if(owner)blur_backdrop(&focus_blur_pixels,&focus_blur_ready,112);
    else {free(focus_blur_pixels);focus_blur_pixels=NULL;free(focus_card_pixels);focus_card_pixels=NULL;focus_card_w=focus_card_h=0;focus_painted_open=0;focus_painted_ease=0;}
}
static bool concentration_motion(const UiView *v,uint64_t now){
    const CcFocusModal *m=&v->concentration;
    return m->target.kind&&!ui_notice_reduced_motion()&&
        (m->closing||!cc_focus_interactive(m,now,false)||focus_painted_open!=m->opened||focus_painted_ease<256);
}
static Rect concentration_center(void){CcFocusRect a=cc_focus_center_rect();return (Rect){a.x,a.y,a.w,a.h};}
static Rect concentration_button(const CcFocusModal *m,unsigned index,uint64_t now,bool reduced){
    CcFocusRect a=cc_focus_action_frame(m,index,now,reduced);return (Rect){a.x,a.y,a.w,a.h};
}
static uint32_t concentration_pixel(int x,int y){if(capture){const uint8_t *p=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;return ((uint32_t)p[2]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[0]<<8)|255u;}return canvas[y*WIDTH+x];}
static void concentration_capture(const CcFocusModal *m){
    CcFocusRect r=m->source;focus_card_w=focus_card_h=0;
    if(r.x<0||r.y<0||r.w<=0||r.h<=0||r.x+r.w>WIDTH||r.y+r.h>HEIGHT)return;
    uint32_t *pixels=realloc(focus_card_pixels,(size_t)r.w*r.h*sizeof(uint32_t));if(!pixels)return;
    focus_card_pixels=pixels;focus_card_w=r.w;focus_card_h=r.h;
    for(int y=0;y<r.h;y++)for(int x=0;x<r.w;x++)pixels[y*r.w+x]=concentration_pixel(r.x+x,r.y+y);
}
static void concentration_card_image(Rect dest){
    if(!focus_card_pixels||!focus_card_w||!focus_card_h)return;
    for(int y=0;y<dest.h;++y)for(int x=0;x<dest.w;++x){
        int u=x*focus_card_w/dest.w,v=y*focus_card_h/dest.h;
        uint32_t pixel=focus_card_pixels[v*focus_card_w+u];
        if(!capture&&(unsigned)(dest.x+x)<WIDTH&&(unsigned)(dest.y+y)<HEIGHT)canvas[(dest.y+y)*WIDTH+dest.x+x]=pixel;
        else horizontal(dest.x+x,dest.y+y,1,pixel);
    }
}
static Icon concentration_icon(int action){
    switch(action){case UI_MARK:return ICON_CHECK;case UI_DRIVE_TRASH:case UI_MEDIA_TRASH:case UI_FILES_DELETE:return ICON_TRASH;
        case UI_DRIVE_UPLOAD:case UI_MEDIA_CLOUD:return ICON_CLOUD;case UI_SEND_LAN:case UI_MEDIA_SEND:return ICON_SEND;
        case UI_COPY:case UI_PROFILE_BACKUP:return ICON_COPY;case UI_TEST_LINK:return ICON_MOTION;case UI_DROP_LINK:return ICON_STOP;
        case UI_SAVE_COPY_ACCOUNT:return ICON_COPY_SEND;case UI_DRIVE_RENAME:return ICON_GEAR;case UI_FILES_OPEN:return ICON_FOLDER;default:return ICON_INFO;}
}
static const char *concentration_title(const CcFocusTarget *t){
    if(t->kind==CC_FOCUS_EFFECT)return t->row==1?cc_text(CC_TX_SOUND_BANK_TITLE):effect_action_caption(t->row-2);
    if(t->kind==CC_FOCUS_ORDER)return cc_text(CC_TX_MUSIC_ORDER_TITLE);
    return t->title;
}
static void concentration_heading(const CcFocusTarget *t,Rect center){
    const char *heading=t->kind==CC_FOCUS_EFFECT?cc_text(CC_TX_EFFECTS_CUSTOMIZE):cc_text(CC_TX_FOCUS_TITLE);
    fit_label(center.x,42,center.w,2,accent,heading);
    cloud_wrap(center.x,67,center.w,2,ink,concentration_title(t),2);
}
static void concentration_action_draw(const CcFocusTarget *t,unsigned i,Rect r,bool focused,unsigned reveal){
    const CcFocusAction a=t->actions[i];
    const uint32_t tone=icon_mix(muted,a.enabled?ink:muted,reveal);
    card(r,focused&&a.enabled&&reveal==256?accent:icon_mix(background,border,reveal),
        focused&&a.enabled?icon_mix(background,beige,reveal):icon_mix(background,cream,reveal));
    if(t->kind==CC_FOCUS_EFFECT||t->kind==CC_FOCUS_ORDER){
        const unsigned actual=t->kind==CC_FOCUS_ORDER?(unsigned)audio_music_order():
            t->row==1?audio_effect_bank():audio_effect_choice((SoundCue)(t->row-2));
        action_icon(r.x+13,r.y+17,2,(unsigned)a.command==actual?ICON_CHECK:ICON_SPEAKER,a.enabled?accent:muted);
    }else if(t->kind==CC_FOCUS_GAME){
        const UiSaveAction spec=ui_save_action(t->row,a.command,false);
        save_action_icon(r.x+13,r.y+17,2,spec.glyph,a.enabled?accent:muted);
    }else action_icon(r.x+13,r.y+17,2,concentration_icon(a.command),a.enabled?accent:muted);
    const char *label=t->kind==CC_FOCUS_EFFECT?effect_choice_caption((unsigned)a.label):cc_text((CcTextId)a.label);
    cloud_wrap(r.x+43,r.y+9,r.w-52,2,tone,label,2);
}
static Rect concentration_flight(const CcFocusModal *m,unsigned ease){
    const Rect center=concentration_center();
    Rect target={center.x+9,center.y+9,center.w-18,center.h-18};
    if(focus_card_w&&focus_card_h){
        int w=target.w,h=w*focus_card_h/focus_card_w;if(h>target.h){h=target.h;w=h*focus_card_w/focus_card_h;}
        if(w>0&&h>0)target=(Rect){target.x+(target.w-w)/2,target.y+(target.h-h)/2,w,h};
    }
    const Rect source={m->source.x,m->source.y,m->source.w,m->source.h};
    return (Rect){source.x+(target.x-source.x)*(int)ease/256,source.y+(target.y-source.y)*(int)ease/256,
        source.w+(target.w-source.w)*(int)ease/256,source.h+(target.h-source.h)*(int)ease/256};
}
static void draw_concentration(const UiView *v){
    const CcFocusModal *m=&v->concentration;const CcFocusTarget *t=&m->target;const Rect center=concentration_center();
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());const bool reduced=ui_notice_reduced_motion();
    const unsigned ease=cc_focus_travel(m,now,reduced);focus_painted_open=m->opened;focus_painted_ease=ease;
    if(ease>=156)concentration_heading(t,center);
    const Rect flight=concentration_flight(m,ease);
    if(ease>=220)card(center,accent,cream);
    else if(ease>12)card(flight,icon_mix(border,accent,ease),cream);
    if(focus_card_w&&focus_card_h&&flight.w>0&&flight.h>0)concentration_card_image(flight);
    else if(ease>=220)action_icon(center.x+center.w/2-24,center.y+96,6,ICON_INFO,accent);
    for(unsigned i=0;i<t->count&&i<CC_FOCUS_MAX;i++){
        const unsigned reveal=cc_focus_action_progress(m,i,now,reduced);
        if(reveal<32)continue;
        concentration_action_draw(t,i,concentration_button(m,i,now,reduced),i==m->selected,reveal);
    }
    if(ease>=160){const Rect close={347,414,160,40};shortcut_id(close,CC_TX_B_CLOSE_0204);}
}

/* Texture atlas for the accelerated path. CPU material art is rendered once
 * into black/white samples to retain its real alpha, anti-alias and shadows.
 * Only the immutable blurred base, a bounded atlas, and the source image
 * are uploaded. Every animation frame is native GPU copies/alpha/scale. */
enum { FOCUS_AW=1024,FOCUS_AH=768,FOCUS_AW_ACTION=240,FOCUS_AH_ACTION=76,
       FOCUS_SHELL=18,FOCUS_SHELL_ACTIVE=19,FOCUS_HEADING=20,FOCUS_CLOSE=21,FOCUS_ASSETS=22 };
typedef struct {Rect logical;SDL_Rect atlas;} FocusSprite;
typedef struct {SDL_Renderer *owner;SDL_Texture *atlas,*image;} FocusOutput;
static FocusOutput focus_outputs[2];
static FocusSprite focus_sprites[FOCUS_ASSETS];
static uint64_t focus_gpu_open,focus_gpu_hash,focus_gpu_failed;
static bool focus_gpu_valid;
static void focus_gpu_release_output(SDL_Renderer *out){
    for(unsigned i=0;i<2;i++)if(focus_outputs[i].owner==out){
        SDL_DestroyTexture(focus_outputs[i].atlas);SDL_DestroyTexture(focus_outputs[i].image);
        focus_outputs[i]=(FocusOutput){0};focus_gpu_valid=false;
    }
}
static void focus_gpu_reset(void){
    for(unsigned i=0;i<2;i++)if(focus_outputs[i].owner)focus_gpu_release_output(focus_outputs[i].owner);
    focus_gpu_open=focus_gpu_hash=focus_gpu_failed=0;focus_gpu_valid=false;
}
static Rect focus_sprite_rect(Rect r,int pad){
    r.x-=pad;r.y-=pad;r.w+=2*pad;r.h+=2*pad;
    if(r.x<0){r.w+=r.x;r.x=0;}if(r.y<0){r.h+=r.y;r.y=0;}
    if(r.x+r.w>WIDTH)r.w=WIDTH-r.x;if(r.y+r.h>HEIGHT)r.h=HEIGHT-r.y;return r;
}
static void focus_sprite_draw(const CcFocusTarget *t,unsigned asset){
    Rect center=concentration_center();
    if(asset<18){const unsigned i=asset/2;CcFocusRect q=cc_focus_action_rect(t->count,i);
        concentration_action_draw(t,i,(Rect){q.x,q.y,q.w,q.h},(asset&1)!=0,256);}
    else if(asset==FOCUS_SHELL||asset==FOCUS_SHELL_ACTIVE)card(center,asset==FOCUS_SHELL?border:accent,cream);
    else if(asset==FOCUS_HEADING)concentration_heading(t,center);
    else shortcut_id((Rect){347,414,160,40},CC_TX_B_CLOSE_0204);
}
static uint32_t focus_alpha_pixel(uint32_t black,uint32_t white){
    int delta=0;
    for(unsigned sh=8;sh<=24;sh+=8){int d=(int)((white>>sh)&255)-(int)((black>>sh)&255);delta+=d>0?d:0;}
    unsigned alpha=255u-(unsigned)((delta+1)/3);if(!alpha)return 0;
    uint32_t color=alpha;
    for(unsigned sh=8;sh<=24;sh+=8){unsigned u=(((black>>sh)&255)*255+alpha/2)/alpha;if(u>255)u=255;color|=u<<sh;}
    return color;
}
static bool focus_sample_sprite(const CcFocusTarget *t,unsigned asset,Rect logical,int ax,int ay,uint32_t *atlas,uint32_t *black){
    if(logical.w<=0||logical.h<=0||ax<0||ay<0||ax+logical.w>FOCUS_AW||ay+logical.h>FOCUS_AH||
       (size_t)logical.w*logical.h>380u*302u)return false;
    focus_sprites[asset]=(FocusSprite){logical,{ax,ay,logical.w,logical.h}};
    const Rect old_clip=sc_clip;sc_clip=logical;
    for(unsigned pass=0;pass<2;++pass){
        const uint32_t color=pass?0xffffffffu:0x000000ffu;
        for(int y=0;y<logical.h;y++)for(int x=0;x<logical.w;x++)canvas[(logical.y+y)*WIDTH+logical.x+x]=color;
        focus_sprite_draw(t,asset);
        for(int y=0;y<logical.h;y++)for(int x=0;x<logical.w;x++){
            const uint32_t pixel=canvas[(logical.y+y)*WIDTH+logical.x+x];
            if(!pass)black[y*logical.w+x]=pixel;
            else atlas[(ay+y)*FOCUS_AW+ax+x]=focus_alpha_pixel(black[y*logical.w+x],pixel);
        }
    }
    sc_clip=old_clip;return true;
}
static uint64_t focus_signature(const CcFocusTarget *t){
    uint64_t key=cc_focus_number(cc_focus_hash(0,concentration_title(t)),appearance_rev);
    key=cc_focus_number(cc_focus_number(key,t->kind),t->count);
    for(unsigned i=0;i<t->count;i++){const CcFocusAction *a=&t->actions[i];
        key=cc_focus_number(cc_focus_number(cc_focus_number(key,(unsigned)a->command),(unsigned)a->label),a->enabled);}
    if(t->kind==CC_FOCUS_EFFECT)key=cc_focus_number(key,t->row==1?audio_effect_bank():audio_effect_choice((SoundCue)(t->row-2)));
    else if(t->kind==CC_FOCUS_ORDER)key=cc_focus_number(key,audio_music_order());return key;
}
static bool focus_texture_upload(FocusOutput *o,SDL_Renderer *out,const uint32_t *atlas){
    if(!out)return true;
    if(o->owner!=out){if(o->owner)focus_gpu_release_output(o->owner);o->owner=out;}
    if(!o->atlas)o->atlas=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,FOCUS_AW,FOCUS_AH);
    if(!o->image)o->image=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,focus_card_w,focus_card_h);
    if(!o->atlas||!o->image)return false;
    SDL_SetTextureBlendMode(o->atlas,SDL_BLENDMODE_BLEND);SDL_SetTextureBlendMode(o->image,SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(o->atlas,SDL_ScaleModeLinear);SDL_SetTextureScaleMode(o->image,SDL_ScaleModeLinear);
    return SDL_UpdateTexture(o->atlas,NULL,atlas,FOCUS_AW*4)==0&&
           SDL_UpdateTexture(o->image,NULL,focus_card_pixels,focus_card_w*4)==0;
}
static bool focus_gpu_build(const UiView *v){
    const CcFocusTarget *t=&v->concentration.target;
    if(!focus_blur_pixels||!focus_blur_ready||!focus_card_pixels||!focus_card_w||!focus_card_h)return false;
    uint32_t *atlas=calloc((size_t)FOCUS_AW*FOCUS_AH,4),*black=malloc(380u*302u*4);
    if(!atlas||!black){free(atlas);free(black);return false;}
    bool ok=true;
    for(unsigned i=0;i<t->count&&i<CC_FOCUS_MAX;i++){
        CcFocusRect q=cc_focus_action_rect(t->count,i);Rect r=focus_sprite_rect((Rect){q.x,q.y,q.w,q.h},12);
        for(unsigned selected=0;selected<2;selected++){unsigned n=i*2+selected;
            ok=ok&&focus_sample_sprite(t,n,r,(int)(n%4)*FOCUS_AW_ACTION,(int)(n/4)*FOCUS_AH_ACTION,atlas,black);}
    }
    Rect c=concentration_center();
    ok=ok&&focus_sample_sprite(t,FOCUS_SHELL,focus_sprite_rect(c,12),0,390,atlas,black);
    ok=ok&&focus_sample_sprite(t,FOCUS_SHELL_ACTIVE,focus_sprite_rect(c,12),380,390,atlas,black);
    ok=ok&&focus_sample_sprite(t,FOCUS_HEADING,(Rect){c.x-10,38,c.w+20,63},0,700,atlas,black);
    ok=ok&&focus_sample_sprite(t,FOCUS_CLOSE,focus_sprite_rect((Rect){347,414,160,40},12),400,700,atlas,black);
    memcpy(canvas,focus_blur_pixels,sizeof(canvas));
    if(ok)ok=focus_texture_upload(&focus_outputs[0],renderer,atlas)&&focus_texture_upload(&focus_outputs[1],pad_renderer,atlas)&&
        upload_scene_part(NULL,focus_blur_pixels);
    free(atlas);free(black);
    if(ok){focus_gpu_open=v->concentration.opened;focus_gpu_hash=focus_signature(t);focus_gpu_valid=true;}
    return ok;
}
static void focus_sprite_copy(FocusOutput *o,unsigned n,Rect dest,unsigned alpha){
    if(!o->atlas||!alpha)return;const SDL_Rect src=focus_sprites[n].atlas;
    SDL_Rect dr={dest.x,dest.y,dest.w,dest.h};
    SDL_SetTextureAlphaMod(o->atlas,(Uint8)(alpha>255?255:alpha));SDL_RenderCopy(o->owner,o->atlas,&src,&dr);
}
static void focus_gpu_draw(SDL_Renderer *out,const UiView *v,OSTime now){
    if(!focus_gpu_valid||focus_gpu_open!=v->concentration.opened)return;
    FocusOutput *o=out==renderer?&focus_outputs[0]:&focus_outputs[1];
    if(!o->atlas||!o->image||o->owner!=out)return;
    const CcFocusModal *m=&v->concentration;const uint64_t ms=OSTicksToMilliseconds(now);const bool reduced=ui_notice_reduced_motion();
    const unsigned ease=cc_focus_travel(m,ms,reduced);
    focus_painted_open=m->opened;focus_painted_ease=ease;
    if(ease>=156)focus_sprite_copy(o,FOCUS_HEADING,focus_sprites[FOCUS_HEADING].logical,255);
    const Rect flight=concentration_flight(m,ease);
    if(ease>=220)focus_sprite_copy(o,FOCUS_SHELL_ACTIVE,focus_sprites[FOCUS_SHELL_ACTIVE].logical,255);
    else if(ease>12){
        Rect shell={flight.x-12,flight.y-12,flight.w+24,flight.h+24};
        focus_sprite_copy(o,FOCUS_SHELL,shell,255);
        focus_sprite_copy(o,FOCUS_SHELL_ACTIVE,shell,ease*255/256);
    }
    if(flight.w>0&&flight.h>0)SDL_RenderCopy(out,o->image,NULL,&(SDL_Rect){flight.x,flight.y,flight.w,flight.h});
    for(unsigned i=0;i<m->target.count&&i<CC_FOCUS_MAX;i++){
        unsigned reveal=cc_focus_action_progress(m,i,ms,reduced);if(reveal<32)continue;
        unsigned n=i*2+(i==m->selected);Rect r=focus_sprites[n].logical;
        CcFocusRect endpoint=cc_focus_action_rect(m->target.count,i);Rect frame=concentration_button(m,i,ms,reduced);
        r.x+=frame.x-endpoint.x;
        focus_sprite_copy(o,n,r,reveal*255/256);
    }
    if(ease>=160)focus_sprite_copy(o,FOCUS_CLOSE,focus_sprites[FOCUS_CLOSE].logical,255);
    SDL_SetTextureAlphaMod(o->atlas,255);
}
bool ui_concentration_first_painted(const CcFocusModal *m){return m&&m->target.kind&&focus_painted_open==m->opened;}

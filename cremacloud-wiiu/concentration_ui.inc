/* Shared full-canvas modal compositor; owners 1 Concentración, 2 Now Playing.
 * Blur the immutable backdrop once per opening, never on pointer motion. */
static uint32_t *focus_blur_pixels,*focus_card_pixels;
static bool focus_blur_ready;
static unsigned focus_blur_owner;
static int focus_card_w,focus_card_h;
static uint64_t focus_painted_open;static unsigned focus_painted_ease;
static void ui_modal_cached_blur(unsigned owner){
    if(owner!=focus_blur_owner){focus_blur_owner=owner;focus_blur_ready=false;}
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
        case UI_SAVE_PANEL_PROFILES:return ICON_MII;case UI_DRIVE_RENAME:return ICON_GEAR;case UI_FILES_OPEN:return ICON_FOLDER;default:return ICON_INFO;}
}
static const char *concentration_title(const CcFocusTarget *t){
    if(t->kind==CC_FOCUS_EFFECT)return t->row==1?cc_text(CC_TX_SOUND_BANK_TITLE):effect_action_caption(t->row-2);
    if(t->kind==CC_FOCUS_ORDER)return cc_text(CC_TX_MUSIC_ORDER_TITLE);
    return t->title;
}
static void draw_concentration(const UiView *v){
    const CcFocusModal *m=&v->concentration;const CcFocusTarget *t=&m->target;const Rect center=concentration_center();
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());const bool reduced=ui_notice_reduced_motion();
    const unsigned ease=cc_focus_travel(m,now,reduced);focus_painted_open=m->opened;focus_painted_ease=ease;
    if(ease>=156){
        const char *heading=t->kind==CC_FOCUS_EFFECT?cc_text(CC_TX_EFFECTS_CUSTOMIZE):cc_text(CC_TX_FOCUS_TITLE);
        fit_label(center.x,42,center.w,2,accent,heading);
        cloud_wrap(center.x,67,center.w,2,ink,concentration_title(t),2);
    }
    Rect target={center.x+9,center.y+9,center.w-18,center.h-18};
    if(focus_card_w&&focus_card_h){
        int w=target.w,h=w*focus_card_h/focus_card_w;if(h>target.h){h=target.h;w=h*focus_card_w/focus_card_h;}
        if(w>0&&h>0)target=(Rect){target.x+(target.w-w)/2,target.y+(target.h-h)/2,w,h};
    }
    const Rect source={m->source.x,m->source.y,m->source.w,m->source.h};
    Rect flight={source.x+(target.x-source.x)*(int)ease/256,source.y+(target.y-source.y)*(int)ease/256,
        source.w+(target.w-source.w)*(int)ease/256,source.h+(target.h-source.h)*(int)ease/256};
    /* The original visible item moves as one elevated card. Don't paint an
       unrelated empty central panel behind it while it is in flight. */
    if(ease>=220)card(center,accent,cream);
    else if(ease>12)card(flight,icon_mix(border,accent,ease),cream);
    if(focus_card_w&&focus_card_h&&flight.w>0&&flight.h>0)concentration_card_image(flight);
    else if(ease>=220){action_icon(center.x+center.w/2-24,center.y+96,6,ICON_INFO,accent);}
    for(unsigned i=0;i<t->count&&i<CC_FOCUS_MAX;i++){
        const unsigned reveal=cc_focus_action_progress(m,i,now,reduced);
        if(reveal<32)continue;
        const CcFocusAction a=t->actions[i];Rect r=concentration_button(m,i,now,reduced);const bool focused=i==m->selected;
        const uint32_t tone=icon_mix(muted,a.enabled?ink:muted,reveal);
        card(r,focused&&a.enabled&&reveal==256?accent:icon_mix(background,border,reveal),
            focused&&a.enabled?icon_mix(background,beige,reveal):icon_mix(background,cream,reveal));
        if(t->kind==CC_FOCUS_EFFECT||t->kind==CC_FOCUS_ORDER){
            const unsigned actual=t->kind==CC_FOCUS_ORDER?(unsigned)audio_music_order():
                t->row==1?audio_effect_bank():audio_effect_choice((SoundCue)(t->row-2));
            action_icon(r.x+13,r.y+17,2,(unsigned)a.command==actual?ICON_CHECK:ICON_SPEAKER,a.enabled?accent:muted);
        }else action_icon(r.x+13,r.y+17,2,concentration_icon(a.command),a.enabled?accent:muted);
        const char *label=t->kind==CC_FOCUS_EFFECT?effect_choice_caption((unsigned)a.label):cc_text((CcTextId)a.label);
        cloud_wrap(r.x+43,r.y+9,r.w-52,2,tone,label,2);
    }
    if(ease>=160){const Rect close={347,414,160,40};shortcut_id(close,CC_TX_B_CLOSE_0204);}
}

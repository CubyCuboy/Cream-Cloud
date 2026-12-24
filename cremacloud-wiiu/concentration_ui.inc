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
static bool concentration_motion(const UiView *v,uint64_t now){return v->concentration.target.kind&&!ui_notice_reduced_motion()&&now>=v->concentration.opened&&(now-v->concentration.opened<180||focus_painted_open!=v->concentration.opened||focus_painted_ease<256);}
static Rect concentration_center(void){return (Rect){277,100,300,278};}
static Rect concentration_button(unsigned count,unsigned index){CcFocusRect a=cc_focus_action_rect(count,index);return (Rect){a.x,a.y,a.w,a.h};}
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
static void draw_concentration(const UiView *v){
    const CcFocusModal *m=&v->concentration;const CcFocusTarget *t=&m->target;const Rect center=concentration_center();
    const uint64_t now=OSTicksToMilliseconds(OSGetSystemTime());
    unsigned travel=!ui_notice_reduced_motion()&&now>=m->opened&&now-m->opened<180?(unsigned)(now-m->opened)*256/180:256;
    unsigned ease=256-(256-travel)*(256-travel)/256;focus_painted_open=m->opened;focus_painted_ease=ease;
    const char *heading=t->kind==CC_FOCUS_EFFECT?cc_text(CC_TX_EFFECTS_CUSTOMIZE):cc_text(CC_TX_FOCUS_TITLE);
    card(center,accent,cream);
    fit_label(center.x+13,center.y+12,center.w-26,2,accent,heading);
    if(focus_card_w&&focus_card_h){
        Rect target={center.x+10,center.y+45,center.w-20,center.h-111};
        int w=target.w,h=w*focus_card_h/focus_card_w;if(h>target.h){h=target.h;w=h*focus_card_w/focus_card_h;}
        if(w>0&&h>0){target=(Rect){target.x+(target.w-w)/2,target.y+(target.h-h)/2,w,h};
            Rect source={m->source.x,m->source.y,m->source.w,m->source.h};
            Rect flight={source.x+(target.x-source.x)*(int)ease/256,source.y+(target.y-source.y)*(int)ease/256,
                source.w+(target.w-source.w)*(int)ease/256,source.h+(target.h-source.h)*(int)ease/256};
            concentration_card_image(flight);
        }
    }
    if(t->kind==CC_FOCUS_EFFECT){const char *name=t->row==1?cc_text(CC_TX_SOUND_BANK_TITLE):effect_action_caption(t->row-2);
        cloud_wrap(center.x+14,center.y+center.h-64,center.w-28,2,ink,name,2);
    }else cloud_wrap(center.x+14,center.y+center.h-64,center.w-28,2,ink,t->title,2);
    for(unsigned i=0;i<t->count&&i<CC_FOCUS_MAX;i++){
        const CcFocusAction a=t->actions[i];Rect r=concentration_button(t->count,i);const bool focused=i==m->selected;
        const uint32_t tone=a.enabled?ink:muted;
        card(r,focused&&a.enabled?accent:border,focused&&a.enabled?beige:cream);
        if(t->kind==CC_FOCUS_EFFECT){const unsigned actual=t->row==1?audio_effect_bank():audio_effect_choice((SoundCue)(t->row-2));
            action_icon(r.x+13,r.y+17,2,(unsigned)a.command==actual?ICON_CHECK:ICON_SPEAKER,a.enabled?accent:muted);}
        else action_icon(r.x+13,r.y+17,2,concentration_icon(a.command),a.enabled?accent:muted);
        const char *label=t->kind==CC_FOCUS_EFFECT?effect_choice_caption((unsigned)a.label):cc_text((CcTextId)a.label);
        cloud_wrap(r.x+43,r.y+9,r.w-52,2,tone,label,2);
    }
    const Rect close={347,414,160,40};shortcut_id(close,CC_TX_B_CLOSE_0204);
}

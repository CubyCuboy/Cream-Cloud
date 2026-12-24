/* Independent Now Playing overlay: a small cached card, no full scene upload
 * for its timer or entrance. Transport is always the existing music session. */
static bool np_tile_ready,np_tile_hint;
static unsigned np_tile_rev,np_tile_appearance,np_tile_generation,np_tile_art_rev;
static const uint32_t *np_tile_art;
static unsigned np_tile_aw,np_tile_ah;
static uint32_t np_tile[NP_W*NP_H],np_backup[NP_W*NP_H];
static SDL_Texture *np_textures[2];
static unsigned np_texture_generation[2];
static SDL_Renderer *np_output[2];
static void np_release(SDL_Renderer *out){
    for(unsigned i=0;i<2;i++)if(np_output[i]==out){np_output[i]=NULL;np_textures[i]=NULL;np_texture_generation[i]=0;}
}
static uint64_t np_time(void){return OSTicksToMilliseconds(OSGetSystemTime());}
static bool np_show(const UiView *v,uint64_t now){return !v->now_playing&&!v->concentration.target.kind&&!v->resting&&!v->queue_open&&!v->alerts_modal&&!v->offer_open&&!v->setup.active&&!v->workspace_nav&&!v->delete_dialog&&!v->gallery_full&&!v->online_exporting&&!v->online_plan_stage&&!v->rest_controller_menu&&!v->update_layer&&np_visible(&v->now_music,now);}
static void np_art(Rect r,const uint32_t *art,unsigned w,unsigned h){
    pill(r,8,beige);
    if(!art||!w||!h){action_icon(r.x+(r.w-18)/2,r.y+(r.h-18)/2,2,ICON_SPEAKER,accent);return;}
    unsigned dw=w,dh=h;
    if(dw>(unsigned)r.w){dh=dh*(unsigned)r.w/dw;dw=r.w;}
    if(dh>(unsigned)r.h){dw=dw*(unsigned)r.h/dh;dh=r.h;}
    if(!dw||!dh)return;
    if(dw==w&&dh==h){album_blit(r,art,w,h);return;}
    int ox=r.x+(r.w-(int)dw)/2,oy=r.y+(r.h-(int)dh)/2;
    for(unsigned yy=0;yy<dh;yy++)for(unsigned xx=0;xx<dw;xx++){
        uint32_t p=art[(size_t)(yy*h/dh)*w+xx*w/dw];if(p&255)horizontal(ox+xx,oy+yy,1,album_on(p,beige));
    }
}
static void np_toast_card(int x,int y,const uint32_t *art,unsigned aw,unsigned ah,bool hint){
    pill((Rect){x,y,NP_W,NP_H},8,accent);
    pill((Rect){x+1,y+1,NP_W-2,NP_H-2},7,cream);
    np_art((Rect){x+9,y+9,54,54},art,aw,ah);
    fit_label(x+73,y+13,NP_W-(hint?148:84),2,muted,cc_text(CC_TX_NOW_PLAYING));
    if(hint)fit_label(x+NP_W-61,y+13,52,1,muted,"L + R");
    fit_label(x+73,y+36,NP_W-84,2,ink,audio_current());
}
static void np_cache_toast(const UiView *v){
    unsigned w=0,h=0;const uint32_t *art=audio_music_art(true,&w,&h);
    const bool hint=v->gamepad_control&&!v->wiimote_control;
    if(np_tile_ready&&np_tile_hint==hint&&np_tile_rev==v->now_music.revision&&np_tile_appearance==appearance_rev&&np_tile_art_rev==v->now_music.art_revision&&np_tile_art==art&&np_tile_aw==w&&np_tile_ah==h)return;
    Rect old_clip=sc_clip;CcContentClip old_content=content_clip;
    for(int y=0;y<NP_H;y++){memcpy(np_backup+y*NP_W,canvas+y*WIDTH,NP_W*sizeof(uint32_t));memset(canvas+y*WIDTH,0,NP_W*sizeof(uint32_t));}
    content_clip.count=0;sc_clip=(Rect){0,0,NP_W,NP_H};
    np_toast_card(0,0,art,w,h,hint);
    for(int y=0;y<NP_H;y++){memcpy(np_tile+y*NP_W,canvas+y*WIDTH,NP_W*sizeof(uint32_t));memcpy(canvas+y*WIDTH,np_backup+y*NP_W,NP_W*sizeof(uint32_t));}
    sc_clip=old_clip;content_clip=old_content;
    np_tile_ready=true;np_tile_hint=hint;np_tile_rev=v->now_music.revision;np_tile_appearance=appearance_rev;np_tile_art_rev=v->now_music.art_revision;np_tile_art=art;np_tile_aw=w;np_tile_ah=h;
    if(++np_tile_generation==0)++np_tile_generation;
}
static void np_draw_overlay(SDL_Renderer *out,const UiView *v,OSTime tick){
    uint64_t now=OSTicksToMilliseconds(tick);
    if(!np_show(v,now))return;
    int x=np_toast_x(&v->now_music,now,ui_notice_reduced_motion());
    unsigned e=np_elapsed(now,v->now_music.since),bar=(NP_W-18)*e/NP_TOAST_MS;
    if(!out){
        unsigned w=0,h=0;const uint32_t *art=audio_music_art(true,&w,&h);
        np_toast_card(x,74,art,w,h,v->gamepad_control&&!v->wiimote_control);pill((Rect){x+9,143,NP_W-18,3},1,beige);
        if(bar)pill((Rect){x+9,143,(int)bar,3},1,accent);return;
    }
    np_cache_toast(v);
    unsigned i=out==renderer?0:1;
    if(np_output[i]!=out||!np_textures[i]){
        np_output[i]=out;np_textures[i]=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,NP_W,NP_H);
        np_texture_generation[i]=0;
        if(np_textures[i])SDL_SetTextureBlendMode(np_textures[i],SDL_BLENDMODE_BLEND);
    }
    if(!np_textures[i])return;
    if(np_texture_generation[i]!=np_tile_generation){if(SDL_UpdateTexture(np_textures[i],NULL,np_tile,NP_W*4)!=0)return;np_texture_generation[i]=np_tile_generation;}
    SDL_Rect r={x,74,NP_W,NP_H};SDL_RenderCopy(out,np_textures[i],NULL,&r);
    SDL_Rect rail={x+9,143,NP_W-18,3};
    SDL_SetRenderDrawColor(out,beige>>24,beige>>16,beige>>8,255);SDL_RenderFillRect(out,&rail);
    rail.w=bar;SDL_SetRenderDrawColor(out,accent>>24,accent>>16,accent>>8,255);if(bar)SDL_RenderFillRect(out,&rail);
}
static void np_time_label(char *s,size_t n,uint32_t ms){unsigned sec=ms/1000;snprintf(s,n,"%u:%02u",sec/60,sec%60);}
static void np_slider(Rect r,unsigned pct,bool selected){
    if(selected)pill((Rect){r.x-6,r.y-8,r.w+12,r.h+16},9,beige);
    pill(r,r.h/2,muted);
    if(pct)pill((Rect){r.x,r.y,(int)(r.w*pct/100),r.h},r.h/2,accent);
    pill((Rect){r.x+(int)(r.w*pct/100)-9,r.y+r.h/2-9,18,18},9,accent);
}
static void np_draw_modal(const UiView *v){
    uint64_t now=np_time();NpBox b=np_modal_box(&v->now_music,now,ui_notice_reduced_motion());
    if(np_open_progress(&v->now_music,now,ui_notice_reduced_motion())<1000){
        unsigned w=0,h=0;const uint32_t *art=audio_music_art(true,&w,&h);
        pill((Rect){b.x,b.y,b.w,b.h},10,accent);pill((Rect){b.x+1,b.y+1,b.w-2,b.h-2},9,cream);
        np_art((Rect){b.x+10,b.y+9,54,54},art,w,h);
        fit_label(b.x+74,b.y+19,b.w-90,2,ink,audio_current());return;
    }
    Rect panel={NP_LEFT,NP_TOP,NP_RIGHT-NP_LEFT,NP_BOTTOM-NP_TOP};
    pill(panel,10,accent);pill((Rect){panel.x+1,panel.y+1,panel.w-2,panel.h-2},9,cream);
    fit_label(160,107,438,3,ink,cc_text(CC_TX_NOW_PLAYING));
    unsigned w=0,h=0;const uint32_t *art=audio_music_art(false,&w,&h);
    np_art((Rect){162,143,112,112},art,w,h);
    cloud_wrap(291,148,398,2,ink,audio_current(),2);
    for(unsigned i=0;i<3;i++){
        NpBox btn=np_control(i);Rect r={btn.x,btn.y,btn.w,btn.h};
        pill(r,8,v->now_music.focus==i?accent:beige);uint32_t c=v->now_music.focus==i?cream:ink;
        if(i==1){if(audio_paused_music())action_icon(r.x+r.w/2-9,r.y+r.h/2-9,2,ICON_PLAY,c);else player_pause_glyph(r.x+r.w/2,r.y+r.h/2,c);}
        else player_skip_glyph(r.x+r.w/2,r.y+r.h/2,i==2,c);
    }
    fit_label(162,269,123,2,muted,cc_text(CC_TX_NOW_VOLUME));
    int level=audio_level(0);char pct[16];snprintf(pct,sizeof pct,"%d%%",level);
    fit_label(635,269,62,2,ink,pct);np_slider((Rect){NP_SLIDER_X,279,NP_SLIDER_W,9},(unsigned)level,v->now_music.focus==3);
    uint32_t pos=0,dur=0;
    if(audio_music_timeline(&pos,&dur)&&dur){
        if(v->now_music.drag==2)pos=v->now_music.preview_position;
        if(pos>dur)pos=dur;char a[18],z[18];np_time_label(a,sizeof a,pos);np_time_label(z+1,sizeof z-1,dur-pos);z[0]='-';
        fit_label(162,321,124,2,ink,a);fit_label(635,321,62,2,ink,z);
        np_slider((Rect){NP_SLIDER_X,330,NP_SLIDER_W,9},(unsigned)((uint64_t)pos*100/dur),v->now_music.focus==4);
    }else fit_label(162,321,525,2,muted,cc_text(CC_TX_NOW_LENGTH_UNKNOWN));
    NpBox c=np_close_box();pill((Rect){c.x,c.y,c.w,c.h},8,beige);fit_label(c.x+10,c.y+8,c.w-20,2,ink,cc_text(CC_TX_CLOSE_0279));
}
static int np_touch(const UiView *v,int x,int y){
    uint64_t now=np_time();
    if(v->now_playing){
        if(!np_contains(np_modal_box(&v->now_music,now,ui_notice_reduced_motion()),x,y))return UI_NOW_CLOSE;
        if(np_open_progress(&v->now_music,now,ui_notice_reduced_motion())<1000)return UI_NONE;
        NpBox c=np_close_box();if(contains((Rect){c.x,c.y,c.w,c.h},x,y))return UI_NOW_CLOSE;
        const int ids[]={UI_NOW_PREVIOUS,UI_NOW_PAUSE,UI_NOW_NEXT,UI_NOW_VOLUME,UI_NOW_SEEK};
        for(unsigned i=0;i<5;i++){NpBox r=np_control(i);if(contains((Rect){r.x,r.y,r.w,r.h},x,y))return ids[i];}
        return UI_NONE;
    }
    return np_show(v,now)&&contains((Rect){np_toast_x(&v->now_music,now,ui_notice_reduced_motion()),74,NP_W,NP_H},x,y)?UI_NOW_OPEN:UI_NONE;
}

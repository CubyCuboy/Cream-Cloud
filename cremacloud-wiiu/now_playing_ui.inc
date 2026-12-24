/* Independent Now Playing overlay: material-aware cached toast and focal player.
 * Media identity and transport come from the real audio session, never an
 * invented artist, timeline or new audio. */
static bool np_tile_ready,np_tile_hint;
static unsigned np_tile_rev,np_tile_appearance,np_tile_generation,np_tile_art_rev;
static const uint32_t *np_tile_art;
static unsigned np_tile_aw,np_tile_ah;
static uint32_t np_tile[NP_W*NP_H],np_backup[NP_W*NP_H],np_blur_h[NP_W*NP_H],np_blur[NP_W*NP_H];
static SDL_Texture *np_textures[2];
static unsigned np_texture_generation[2];
static SDL_Renderer *np_output[2];
static void np_release(SDL_Renderer *out){
    for(unsigned i=0;i<2;i++)if(np_output[i]==out){np_output[i]=NULL;np_textures[i]=NULL;np_texture_generation[i]=0;}
}
static uint64_t np_time(void){return OSTicksToMilliseconds(OSGetSystemTime());}
static bool np_show(const UiView *v,uint64_t now){return audio_now_playing_enabled()&&!v->now_playing&&!v->concentration.target.kind&&!v->resting&&!v->queue_open&&!v->alerts_modal&&!v->offer_open&&!v->setup.active&&!v->workspace_nav&&!v->delete_dialog&&!v->gallery_full&&!v->online_exporting&&!v->online_plan_stage&&!v->rest_controller_menu&&!v->rest_sleep_prompt&&!v->alerts_motion_closing&&!v->alerts_motion_drain&&v->transfer.page==TRANSFER_NONE&&!drive_view()->slot_chooser&&!v->update_layer&&np_visible(&v->now_music,now);}
static uint32_t np_pixel(int x,int y){if(capture){uint8_t *q=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;return (uint32_t)q[2]<<24|(uint32_t)q[1]<<16|(uint32_t)q[0]<<8|255u;}return canvas[y*WIDTH+x];}
static int np_bound(int v,int hi){return v<0?0:v>hi?hi:v;}
/* Separable radius-5 region blur, once per toast cache, not during motion.
 * Sample the material's actual resting footprint before painting a tile. */
static void np_blur_region(int left,int top){
    for(int y=0;y<NP_H;++y)for(int x=0;x<NP_W;++x){unsigned r=0,g=0,b=0;
        for(int k=-5;k<=5;++k){uint32_t px=np_pixel(np_bound(left+x+k,WIDTH-1),np_bound(top+y,HEIGHT-1));r+=px>>24;g+=(px>>16)&255;b+=(px>>8)&255;}
        np_blur_h[y*NP_W+x]=(r/11)<<24|(g/11)<<16|(b/11)<<8|255u;
    }
    for(int y=0;y<NP_H;++y)for(int x=0;x<NP_W;++x){unsigned r=0,g=0,b=0;
        for(int k=-5;k<=5;++k){uint32_t px=np_blur_h[np_bound(y+k,NP_H-1)*NP_W+x];r+=px>>24;g+=(px>>16)&255;b+=(px>>8)&255;}
        np_blur[y*NP_W+x]=(r/11)<<24|(g/11)<<16|(b/11)<<8|255u;
    }
}
static void np_surface(Rect panel,const uint32_t *blur){
    if(solid_style!=MATERIAL_AERO){card(panel,border,cream);return;}
    surface_shadow(panel,cream);
    const int radius=material_radius(panel,MATERIAL_AERO,false);
    /* In the modal, owner=2 already restored the cached full-screen blur.
       Blend through that true backdrop rather than repainting it opaque. */
    for(int yy=0;yy<panel.h;++yy){int ey=yy<panel.h-1-yy?yy:panel.h-1-yy;
        const int row=panel.y+yy;if(row<0||row>=HEIGHT)continue;
        for(int xx=0;xx<panel.w;++xx){int col=panel.x+xx;if(col<0||col>=WIDTH||!sc_point(col,row))continue;
            int ex=xx<panel.w-1-xx?xx:panel.w-1-xx;
            unsigned coverage=(ex<radius&&ey<radius)?pill_coverage(radius,ex,ey):16u;
            if(!coverage)continue;
            uint32_t bg=blur?blur[yy*NP_W+xx]:np_pixel(col,row);
            unsigned lum=(unsigned)(panel.h-yy)*64u/(unsigned)(panel.h?panel.h:1);
            uint32_t tint=icon_mix(cream,dark_mode?accent:0xffffffffu,(int)lum);
            unsigned a=(ex<2||ey<2)?220u:dark_mode?192u:204u;
            if(ex<2||ey<2)tint=icon_mix(border,accent,64);
            uint32_t face=over_text(bg,tint,a);
            const uint32_t color=blur?(face&0xffffff00u)|(coverage*255u/16u):over_text(bg,face,coverage*255u/16u);
            if(!capture)canvas[row*WIDTH+col]=color;else horizontal(col,row,1,color);
        }
    }
    material_footer_pattern(panel,current_pattern,accent);
}
static void np_art(Rect r,const uint32_t *art,unsigned w,unsigned h){
    pill(r,8,beige);
    if(!art||!w||!h){
        const int x=r.x+r.w/2,y=r.y+r.h/2;
        pill((Rect){x-13,y+7,16,10},5,accent);pill((Rect){x-1,y-14,4,24},2,accent);pill((Rect){x-1,y-14,13,4},2,accent);return;
    }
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
static void np_toast_card(int x,int y,const uint32_t *art,unsigned aw,unsigned ah,bool hint,const uint32_t *blur){
    np_surface((Rect){x,y,NP_W,NP_H},blur);
    np_art((Rect){x+10,y+11,68,68},art,aw,ah);
    fit_label(x+89,y+12,NP_W-(hint?168:102),1,muted,cc_text(CC_TX_NOW_PLAYING));
    if(hint)fit_label(x+NP_W-70,y+12,58,1,accent,"L + R");
    fit_label(x+89,y+33,NP_W-102,2,ink,audio_music_title());
    const char *artist=audio_music_artist();if(*artist)fit_label(x+89,y+57,NP_W-102,1,muted,artist);
}
static void np_cache_toast(const UiView *v){
    unsigned w=0,h=0;const uint32_t *art=audio_music_art_full(&w,&h);
    const bool hint=v->gamepad_control&&!v->wiimote_control;
    if(np_tile_ready&&np_tile_hint==hint&&np_tile_rev==v->now_music.revision&&np_tile_appearance==appearance_rev&&np_tile_art_rev==v->now_music.art_revision&&np_tile_art==art&&np_tile_aw==w&&np_tile_ah==h)return;
    if(solid_style==MATERIAL_AERO)np_blur_region(854-16-NP_W,NP_TOAST_Y);
    Rect old_clip=sc_clip;CcContentClip old_content=content_clip;
    for(int y=0;y<NP_H;y++){memcpy(np_backup+y*NP_W,canvas+y*WIDTH,NP_W*sizeof(uint32_t));memset(canvas+y*WIDTH,0,NP_W*sizeof(uint32_t));}
    content_clip.count=0;sc_clip=(Rect){0,0,NP_W,NP_H};
    np_toast_card(0,0,art,w,h,hint,solid_style==MATERIAL_AERO?np_blur:NULL);
    for(int y=0;y<NP_H;y++){memcpy(np_tile+y*NP_W,canvas+y*WIDTH,NP_W*sizeof(uint32_t));memcpy(canvas+y*WIDTH,np_backup+y*NP_W,NP_W*sizeof(uint32_t));}
    sc_clip=old_clip;content_clip=old_content;
    np_tile_ready=true;np_tile_hint=hint;np_tile_rev=v->now_music.revision;np_tile_appearance=appearance_rev;np_tile_art_rev=v->now_music.art_revision;np_tile_art=art;np_tile_aw=w;np_tile_ah=h;
    if(++np_tile_generation==0)++np_tile_generation;
}
static void np_draw_overlay(SDL_Renderer *out,const UiView *v,OSTime tick){
    uint64_t now=OSTicksToMilliseconds(tick);
    if(!np_show(v,now))return;
    int x=np_toast_x(&v->now_music,now,ui_notice_reduced_motion());
    unsigned e=np_elapsed(now,v->now_music.since),bar=(NP_W-22)*e/NP_TOAST_MS;
    const int y=NP_TOAST_Y,rail_y=y+NP_H-9;
    if(!out){
        unsigned w=0,h=0;const uint32_t *art=audio_music_art_full(&w,&h);
        np_toast_card(x,y,art,w,h,v->gamepad_control&&!v->wiimote_control,NULL);pill((Rect){x+11,rail_y,NP_W-22,3},1,beige);
        if(bar)pill((Rect){x+11,rail_y,(int)bar,3},1,accent);return;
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
    SDL_Rect r={x,y,NP_W,NP_H};SDL_RenderCopy(out,np_textures[i],NULL,&r);
    SDL_Rect rail={x+11,rail_y,NP_W-22,3};
    SDL_SetRenderDrawColor(out,beige>>24,beige>>16,beige>>8,255);SDL_RenderFillRect(out,&rail);
    rail.w=bar;SDL_SetRenderDrawColor(out,accent>>24,accent>>16,accent>>8,255);if(bar)SDL_RenderFillRect(out,&rail);
}
static void np_time_label(char *s,size_t n,uint32_t ms){unsigned sec=ms/1000;snprintf(s,n,"%u:%02u",sec/60,sec%60);}
static void np_slider(Rect r,unsigned pct,bool selected){draw_audio_slider(r,pct,selected,accent);}
static void np_draw_modal(const UiView *v){
    uint64_t now=np_time();NpBox b=np_modal_box(&v->now_music,now,ui_notice_reduced_motion());
    if(np_open_progress(&v->now_music,now,ui_notice_reduced_motion())<1000){
        unsigned w=0,h=0;const uint32_t *art=audio_music_art_full(&w,&h);
        np_surface((Rect){b.x,b.y,b.w,b.h},NULL);
        np_art((Rect){b.x+10,b.y+10,68,68},art,w,h);
        fit_label(b.x+89,b.y+23,b.w-102,2,ink,audio_music_title());return;
    }
    Rect panel={NP_LEFT,NP_TOP,NP_RIGHT-NP_LEFT,NP_BOTTOM-NP_TOP};np_surface(panel,NULL);
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    fit_label(146,95,420,3,ink,cc_text(CC_TX_NOW_PLAYING));
    material_header_band((Rect){147,125,556,5},p,cream,solid_style);
    unsigned w=0,h=0;const uint32_t *art=audio_music_art_full(&w,&h);
    np_art((Rect){148,139,134,134},art,w,h);
    cloud_wrap(303,139,397,2,ink,audio_music_title(),2);
    const char *artist=audio_music_artist();if(*artist)fit_label(303,178,397,1,muted,artist);
    for(unsigned i=0;i<3;i++){
        NpBox btn=np_control(i);Rect r={btn.x,btn.y,btn.w,btn.h};bool selected=v->now_music.focus==i;
        settings_panel_choice(r,p,selected,i==1&&!audio_paused_music(),true);uint32_t c=selected?accent:ink;
        if(i==1){if(audio_paused_music())action_icon(r.x+r.w/2-9,r.y+r.h/2-9,2,ICON_PLAY,c);else player_pause_glyph(r.x+r.w/2,r.y+r.h/2,c);}
        else player_skip_glyph(r.x+r.w/2,r.y+r.h/2,i==2,c);
    }
    pill((Rect){147,282,556,1},0,border);
    fit_label(149,285,142,2,muted,cc_text(CC_TX_NOW_VOLUME));
    int level=audio_level(0);char pct[16];snprintf(pct,sizeof pct,"%d%%",level);
    fit_label(650,282,52,2,ink,pct);np_slider((Rect){NP_SLIDER_X,285,NP_SLIDER_W,9},(unsigned)level,v->now_music.focus==3);
    uint32_t pos=0,dur=0;
    if(audio_music_timeline(&pos,&dur)&&dur){
        if(v->now_music.drag==2)pos=v->now_music.preview_position;
        if(pos>dur)pos=dur;char a[18],z[18];np_time_label(a,sizeof a,pos);np_time_label(z+1,sizeof z-1,dur-pos);z[0]='-';
        fit_label(149,329,142,2,ink,a);fit_label(650,329,52,2,ink,z);
        np_slider((Rect){NP_SLIDER_X,333,NP_SLIDER_W,9},(unsigned)((uint64_t)pos*100/dur),v->now_music.focus==4);
    }else fit_label(149,329,548,2,muted,cc_text(CC_TX_NOW_LENGTH_UNKNOWN));
    NpBox c=np_close_box();shortcut_id((Rect){c.x,c.y,c.w,c.h},CC_TX_B_BACK_0208);
    fit_label(475,c.y+9,227,1,muted,audio_paused_music()?cc_text(CC_TX_PAUSED_0408):cc_text(CC_TX_PLAYING_0885));
}
static int np_touch(const UiView *v,int x,int y){
    uint64_t now=np_time();
    if(v->now_playing){
        if(!np_contains(np_modal_box(&v->now_music,now,ui_notice_reduced_motion()),x,y))return UI_NOW_CLOSE;
        if(np_open_progress(&v->now_music,now,ui_notice_reduced_motion())<1000)return UI_NONE;
        NpBox c=np_close_box();if(np_contains(c,x,y))return UI_NOW_CLOSE;
        const int ids[]={UI_NOW_PREVIOUS,UI_NOW_PAUSE,UI_NOW_NEXT,UI_NOW_VOLUME,UI_NOW_SEEK};
        for(unsigned i=0;i<5;i++){NpBox r=np_control(i);if(np_contains(r,x,y))return i==4&&!audio_music_timeline(NULL,NULL)?UI_NONE:ids[i];}
        return UI_NONE;
    }
    return np_show(v,now)&&contains((Rect){np_toast_x(&v->now_music,now,ui_notice_reduced_motion()),NP_TOAST_Y,NP_W,NP_H},x,y)?UI_NOW_OPEN:UI_NONE;
}

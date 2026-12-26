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
static NpPaintedToast np_painted;
static Rect np_cpu_dirty;
static unsigned np_blur_revision,np_blur_appearance;
static uint64_t np_blur_since;
enum {NP_MODAL_CACHE_PAD=18,NP_MODAL_CACHE_W=NP_RIGHT-NP_LEFT+2*NP_MODAL_CACHE_PAD,
      NP_MODAL_CACHE_H=NP_BOTTOM-NP_TOP+2*NP_MODAL_CACHE_PAD};
static uint32_t np_modal_surface[NP_MODAL_CACHE_W*NP_MODAL_CACHE_H];
static uint64_t np_modal_surface_open;
static unsigned np_modal_surface_appearance,np_modal_surface_revision,np_modal_surface_art_revision;
static bool np_modal_surface_ready;
static void np_release(SDL_Renderer *out){
    np_painted.painted=false;
    for(unsigned i=0;i<2;i++)if(np_output[i]==out){np_output[i]=NULL;np_textures[i]=NULL;np_texture_generation[i]=0;}
}
static uint64_t np_time(void){return OSTicksToMilliseconds(OSGetSystemTime());}
/* One visibility gate for painting and event routing. Higher-priority sheets
 * (including Cloud account confirmation and restore) remain modal. */
bool ui_now_playing_allowed(const UiView *v){
    const DriveView *d=drive_view();
    return !v->diagnostics.capture&&!v->concentration.target.kind&&!v->resting&&!v->setup.active&&!v->queue_open&&!v->alerts_modal&&!v->offer_open&&
        !v->delete_dialog&&!v->gallery_full&&!v->online_exporting&&!v->workspace_nav&&!rail_motion.px&&
        !v->update_layer&&!ui_update_sheet(v)&&!update_ready_fence()&&v->transfer.page==TRANSFER_NONE&&!v->drive_rename_open&&
        !v->drop_plan&&!v->online_plan_stage&&!v->rest_controller_menu&&!v->lan_ip_open&&!v->file_delete&&!v->music_remove&&!v->cloud_account_confirm&&
        !v->cloud_progress&&!v->notch_demo&&!v->notch_preview_level&&!v->alerts_motion_closing&&!v->alerts_motion_drain&&!v->rest_sleep_prompt&&
        !d->slot_chooser&&!(v->cloud&&(d->restoring||d->restore_finished))&&
        !(v->settings_open&&v->settings_page==UI_EFFECTS_PAGE);
}
static bool np_show(const UiView *v,uint64_t now){
    return audio_now_playing_enabled()&&!v->now_playing&&ui_now_playing_allowed(v)&&np_visible(&v->now_music,now);
}
bool ui_now_playing_toast_at(const UiView *v,int x,int y){
    if(!v||v->now_playing||!ui_now_playing_allowed(v)||!audio_now_playing_enabled())return false;
    if(!np_painted_hit(&np_painted,&v->now_music,x,y))return false;
    /* Populate the ordinary hover geometry from the actual tile too. */
    return contains((Rect){np_painted.box.x,np_painted.box.y,np_painted.box.w,np_painted.box.h},x,y);
}
static uint32_t np_pixel(int x,int y){if(capture){uint8_t *q=capture+(HEIGHT-1-y)*CAPTURE_STRIDE+x*3;return (uint32_t)q[2]<<24|(uint32_t)q[1]<<16|(uint32_t)q[0]<<8|255u;}return canvas[y*WIDTH+x];}
static int np_bound(int v,int hi){return v<0?0:v>hi?hi:v;}
/* Separable radius-5 region blur, once per toast cache, not during motion.
 * Sample the material's actual resting footprint before painting a tile. */
/* Sliding-window separable box filter: each adjacent sample reuses ten
 * of eleven taps on each axis; no repeated eleven-pixel scan per output. */
static void np_accumulate(uint32_t px,int sign,int *r,int *g,int *b){
    *r+=sign*(int)(px>>24);*g+=sign*(int)((px>>16)&255);*b+=sign*(int)((px>>8)&255);
}
static uint32_t np_average(int r,int g,int b){return (uint32_t)(r/11)<<24|(uint32_t)(g/11)<<16|(uint32_t)(b/11)<<8|255u;}
static void np_blur_region(int left,int top){
    for(int y=0;y<NP_H;++y){
        const int row=np_bound(top+y,HEIGHT-1);
        int r=0,g=0,b=0;
        for(int k=-5;k<=5;++k)np_accumulate(np_pixel(np_bound(left+k,WIDTH-1),row),1,&r,&g,&b);
        for(int x=0;x<NP_W;++x){
            np_blur_h[y*NP_W+x]=np_average(r,g,b);
            np_accumulate(np_pixel(np_bound(left+x-5,WIDTH-1),row),-1,&r,&g,&b);
            np_accumulate(np_pixel(np_bound(left+x+6,WIDTH-1),row),1,&r,&g,&b);
        }
    }
    for(int x=0;x<NP_W;++x){
        int r=0,g=0,b=0;
        for(int k=-5;k<=5;++k)np_accumulate(np_blur_h[np_bound(k,NP_H-1)*NP_W+x],1,&r,&g,&b);
        for(int y=0;y<NP_H;++y){
            np_blur[y*NP_W+x]=np_average(r,g,b);
            np_accumulate(np_blur_h[np_bound(y-5,NP_H-1)*NP_W+x],-1,&r,&g,&b);
            np_accumulate(np_blur_h[np_bound(y+6,NP_H-1)*NP_W+x],1,&r,&g,&b);
        }
    }
}
static void np_surface(Rect panel,const uint32_t *blur){
    if(solid_style!=MATERIAL_AERO){card(panel,border,cream);return;}
    /* A detached toast tile is transparent, not the screen's underlay.
       Software shadows composite into an opaque framebuffer and therefore
       must never darken that zeroed tile into a black rectangle. */
    if(!blur)surface_shadow(panel,cream);
    const int radius=material_radius(panel,MATERIAL_AERO,false);
    /* In the modal, owner=2 already restored the cached full-screen blur.
       Blend through that true backdrop rather than repainting it opaque. */
    const uint32_t rim=icon_mix(border,accent,64);
    for(int yy=0;yy<panel.h;++yy){
        const int ey=yy<panel.h-1-yy?yy:panel.h-1-yy,row=panel.y+yy;
        if(row<0||row>=HEIGHT||row<sc_clip.y||row>=sc_clip.y+sc_clip.h)continue;
        int lo=panel.x>sc_clip.x?panel.x:sc_clip.x,hi=panel.x+panel.w<sc_clip.x+sc_clip.w?panel.x+panel.w:sc_clip.x+sc_clip.w;
        if(lo<0)lo=0;if(hi>WIDTH)hi=WIDTH;
        if(lo>=hi||!cc_content_span(&content_clip,row,&lo,&hi))continue;
        /* Gradient and row clipping once per scanline, not per pixel.
         * Most pixels are fully covered interior; only the curved rim
         * needs the second anti-aliasing blend. */
        unsigned lum=(unsigned)(panel.h-yy)*64u/(unsigned)(panel.h?panel.h:1);
        const uint32_t row_tint=icon_mix(cream,dark_mode?accent:0xffffffffu,(int)lum);
        for(int col=lo;col<hi;++col){
            int xx=col-panel.x,ex=xx<panel.w-1-xx?xx:panel.w-1-xx;
            unsigned coverage=(ex<radius&&ey<radius)?pill_coverage(radius,ex,ey):16u;
            if(!blur&&!coverage)continue;
            uint32_t bg=blur?blur[yy*NP_W+xx]:capture?np_pixel(col,row):canvas[row*WIDTH+col];
            bool edge=ex<2||ey<2;
            uint32_t face=over_text(bg,edge?rim:row_tint,edge?220u:dark_mode?192u:204u);
            /* Paint detached glass at full RGB first. Children use the same
               opaque face for blending; one final shape mask supplies
               straight alpha to the compositor instead of multiplying an
               edge against black, or letting the pattern escape the rim. */
            const uint32_t color=blur?face:
                coverage==16u?face:over_text(bg,face,coverage*255u/16u);
            if(!capture)canvas[row*WIDTH+col]=color;else horizontal(col,row,1,color);
        }
    }
    material_footer_pattern(panel,current_pattern,accent);
}
static void np_glass_tile_alpha(uint32_t *tile,int width,int height,int radius)
{
    if(radius>width/2)radius=width/2;
    if(radius>height/2)radius=height/2;
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const int ex=x<width-1-x?x:width-1-x,ey=y<height-1-y?y:height-1-y;
        const unsigned coverage=ex<radius&&ey<radius?pill_coverage(radius,ex,ey):16u;
        uint32_t *pixel=tile+(size_t)y*width+x;
        *pixel=coverage?(*pixel&0xffffff00u)|((coverage*255u+8u)/16u):0;
    }
}
static void np_art(Rect r,const uint32_t *art,unsigned w,unsigned h){
    pill(r,8,beige);
    if(!art||!w||!h){
        if(audio_music_art_pending())return;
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
    unsigned w=0,h=0;const uint32_t *art=audio_music_art_toast(&w,&h);
    const bool hint=v->gamepad_control&&!v->wiimote_control;
    if(np_tile_ready&&np_tile_hint==hint&&np_tile_rev==v->now_music.revision&&np_tile_appearance==appearance_rev&&np_tile_art_rev==v->now_music.art_revision&&np_tile_art==art&&np_tile_aw==w&&np_tile_ah==h)return;
    if(solid_style==MATERIAL_AERO&&(np_blur_revision!=v->now_music.revision||np_blur_since!=v->now_music.since||np_blur_appearance!=appearance_rev)){
        np_blur_region(854-16-NP_W,NP_TOAST_Y);
        np_blur_revision=v->now_music.revision;np_blur_since=v->now_music.since;np_blur_appearance=appearance_rev;
    }
    Rect old_clip=sc_clip;CcContentClip old_content=content_clip;
    for(int y=0;y<NP_H;y++){memcpy(np_backup+y*NP_W,canvas+y*WIDTH,NP_W*sizeof(uint32_t));memset(canvas+y*WIDTH,0,NP_W*sizeof(uint32_t));}
    content_clip.count=0;sc_clip=(Rect){0,0,NP_W,NP_H};
    /* Liquid Glass uses the regular static tint rather than a sampled
       backdrop. Seed straight RGB with its rim so software antialiasing
       cannot blend against the zeroed transparent tile. The final mask
       below owns coverage, as it does for the Aero detached toast. */
    const bool liquid=solid_style==MATERIAL_LIQUID_GLASS;
    const bool old_shadow_skip=material_shadow_skip;
    if(liquid){
        const GlassFaceTones face=appearance_glass_face(cream,beige,dark_mode,current_glass_transparency);
        const uint32_t top=icon_mix(border,0xffffffffu,dark_mode?58:164);
        const uint32_t middle=icon_mix(border,face.middle,dark_mode?48:72);
        const uint32_t bottom=icon_mix(border,face.bottom,dark_mode?27:42);
        for(int y=0;y<NP_H;++y){
            const uint32_t rim=y<NP_H/2?icon_mix(top,middle,(unsigned)y*255u/(NP_H/2)):
                icon_mix(middle,bottom,(unsigned)(y-NP_H/2)*255u/(NP_H-1-NP_H/2));
            horizontal(0,y,NP_W,rim);
        }
        material_shadow_skip=true;
    }
    np_toast_card(0,0,art,w,h,hint,solid_style==MATERIAL_AERO?np_blur:NULL);
    material_shadow_skip=old_shadow_skip;
    for(int y=0;y<NP_H;y++){memcpy(np_tile+y*NP_W,canvas+y*WIDTH,NP_W*sizeof(uint32_t));memcpy(canvas+y*WIDTH,np_backup+y*NP_W,NP_W*sizeof(uint32_t));}
    if(solid_style==MATERIAL_AERO||liquid)np_glass_tile_alpha(np_tile,NP_W,NP_H,
        material_radius((Rect){0,0,NP_W,NP_H},solid_style,false));
    sc_clip=old_clip;content_clip=old_content;
    np_tile_ready=true;np_tile_hint=hint;np_tile_rev=v->now_music.revision;np_tile_appearance=appearance_rev;np_tile_art_rev=v->now_music.art_revision;np_tile_art=art;np_tile_aw=w;np_tile_ah=h;
    if(++np_tile_generation==0)++np_tile_generation;
}
static void np_draw_overlay(SDL_Renderer *out,const UiView *v,OSTime tick){
    uint64_t now=OSTicksToMilliseconds(tick);
    np_painted.painted=false;
    if(!np_show(v,now))return;
    int x=np_toast_x(&v->now_music,now,ui_notice_reduced_motion());
    unsigned e=np_elapsed(now,v->now_music.since),bar=(NP_W-22)*e/NP_TOAST_MS;
    const int y=NP_TOAST_Y,rail_y=y+NP_H-9;
    /* Both renderers and the software fallback share the same static
     * tile. Only the destination and progress grow every animation frame. */
    np_cache_toast(v);
    if(!out){
        if(x>=WIDTH||x+NP_W<=0)return;
        int l=x<0?0:x,r=x+NP_W>WIDTH?WIDTH:x+NP_W;
        np_cpu_dirty=(Rect){l,y,r-l,NP_H};
        for(int row=0;row<NP_H;++row){
            uint32_t *dst=canvas+(y+row)*WIDTH+l;const uint32_t *src=np_tile+row*NP_W+l-x;
            memcpy(np_backup+row*NP_W,dst,(r-l)*sizeof(uint32_t));
            for(int i=0;i<r-l;++i)if(src[i]&255u)dst[i]=album_on(src[i],dst[i]);
        }
        pill((Rect){x+11,rail_y,NP_W-22,3},1,beige);
        if(bar)pill((Rect){x+11,rail_y,(int)bar,3},1,accent);
        music_art_overlay(NULL,v,(Rect){x+10,y+11,68,68},tick);
        np_painted=(NpPaintedToast){{x,y,NP_W,NP_H},v->now_music.revision,v->now_music.since,true};
        return;
    }
    unsigned i=out==renderer?0:1;
    if(np_output[i]!=out||!np_textures[i]){
        np_output[i]=out;np_textures[i]=SDL_CreateTexture(out,SDL_PIXELFORMAT_RGBA8888,SDL_TEXTUREACCESS_STREAMING,NP_W,NP_H);
        np_texture_generation[i]=0;
        if(np_textures[i])SDL_SetTextureBlendMode(np_textures[i],SDL_BLENDMODE_BLEND);
    }
    if(!np_textures[i])return;
    if(np_texture_generation[i]!=np_tile_generation){if(SDL_UpdateTexture(np_textures[i],NULL,np_tile,NP_W*4)!=0)return;np_texture_generation[i]=np_tile_generation;}
    SDL_Rect r={x,y,NP_W,NP_H};if(SDL_RenderCopy(out,np_textures[i],NULL,&r)!=0)return;
    np_painted=(NpPaintedToast){{x,y,NP_W,NP_H},v->now_music.revision,v->now_music.since,true};
    SDL_Rect rail={x+11,rail_y,NP_W-22,3};
    SDL_SetRenderDrawColor(out,beige>>24,beige>>16,beige>>8,255);SDL_RenderFillRect(out,&rail);
    rail.w=bar;SDL_SetRenderDrawColor(out,accent>>24,accent>>16,accent>>8,255);if(bar)SDL_RenderFillRect(out,&rail);
    music_art_overlay(out,v,(Rect){x+10,y+11,68,68},tick);
}
static void np_restore_overlay_cpu(void){
    if(!np_cpu_dirty.w)return;
    for(int row=0;row<np_cpu_dirty.h;++row)
        memcpy(canvas+(np_cpu_dirty.y+row)*WIDTH+np_cpu_dirty.x,np_backup+row*NP_W,np_cpu_dirty.w*sizeof(uint32_t));
    np_cpu_dirty=(Rect){0};
}
static Rect np_rect(NpBox box){return (Rect){box.x,box.y,box.w,box.h};}
static void np_identity(void){
    const Palette *p=appearance_material_palette(current_theme,dark_mode,solid_style);
    fit_label(48,58,690,3,ink,cc_text(CC_TX_NOW_PLAYING));
    material_header_band((Rect){48,88,757,5},p,cream,solid_style);
    unsigned w=0,h=0;const uint32_t *art=audio_music_art_full(&w,&h);
    np_art(np_rect(np_album_box()),art,w,h);
    cloud_wrap(294,139,504,3,ink,audio_music_title(),2);
    const char *artist=audio_music_artist();
    if(*artist)fit_label(294,200,504,2,muted,artist);
}
static void np_settled_surface(const UiView *v,Rect panel){
    /* The true blurred backdrop has already been restored. Cache static
     * identity too, including the real album raster: seek/volume/focus
     * ticks no longer re-blend or resample a 226px picture each frame. */
    if(capture){np_surface(panel,NULL);np_identity();return;}
    const int left=NP_LEFT-NP_MODAL_CACHE_PAD,top=NP_TOP-NP_MODAL_CACHE_PAD;
    if(!np_modal_surface_ready||np_modal_surface_open!=v->now_music.opened||np_modal_surface_appearance!=appearance_rev||
       np_modal_surface_revision!=v->now_music.revision||np_modal_surface_art_revision!=v->now_music.art_revision){
        np_surface(panel,NULL);np_identity();
        for(int y=0;y<NP_MODAL_CACHE_H;++y)memcpy(np_modal_surface+y*NP_MODAL_CACHE_W,canvas+(top+y)*WIDTH+left,NP_MODAL_CACHE_W*sizeof(uint32_t));
        np_modal_surface_open=v->now_music.opened;np_modal_surface_appearance=appearance_rev;
        np_modal_surface_revision=v->now_music.revision;np_modal_surface_art_revision=v->now_music.art_revision;np_modal_surface_ready=true;
    }else for(int y=0;y<NP_MODAL_CACHE_H;++y)memcpy(canvas+(top+y)*WIDTH+left,np_modal_surface+y*NP_MODAL_CACHE_W,NP_MODAL_CACHE_W*sizeof(uint32_t));
}
static void np_time_label(char *s,size_t n,uint32_t ms){unsigned sec=ms/1000;snprintf(s,n,"%u:%02u",sec/60,sec%60);}
static void np_slider(Rect r,unsigned pct,bool selected){draw_audio_slider(r,pct,selected,accent);}
static int np_order_offset(const UiView *v,uint64_t now){
    if(ui_notice_reduced_motion())return 0;
    return rest_order_motion_offset(v->now_music.order_phase,v->now_music.order_since,now);
}
static void np_draw_order(const UiView *v,uint64_t now){
    int dy=np_order_offset(v,now);Rect panel=np_rect(np_order_box(dy));card(panel,accent,cream);
    fit_label(panel.x+17,panel.y+9,panel.w-34,2,ink,cc_text(CC_TX_MUSIC_ORDER_TITLE));
    for(unsigned i=0;i<MUSIC_ORDER_COUNT;++i){
        Rect row=np_rect(np_order_row(i,dy));bool focus=v->now_music.order_selected==i,current=i==(unsigned)audio_music_order();
        card(row,focus?accent:border,focus?beige:background);
        music_order_icon(row.x+23,row.y+18,(MusicOrder)i,focus?accent:ink);
        fit_label(row.x+49,row.y+10,row.w-85,2,ink,music_order_label((MusicOrder)i));
        if(current)action_icon(row.x+row.w-27,row.y+10,2,ICON_CHECK,accent);
    }
    pill((Rect){panel.x+16,panel.y+156,panel.w-32,1},0,border);
    draw_pad_hint_id(panel.x+17,panel.y+166,panel.w-34,CC_TX_A_SELECT_0085,false);
}
static void np_draw_modal(const UiView *v){
    uint64_t now=np_time();NpBox b=np_modal_box(&v->now_music,now,ui_notice_reduced_motion());
    if(np_open_progress(&v->now_music,now,ui_notice_reduced_motion())<1000){
        unsigned w=0,h=0;const uint32_t *art=audio_music_art_toast(&w,&h);
        np_surface(np_rect(b),NULL);
        np_art((Rect){b.x+10,b.y+10,68,68},art,w,h);
        fit_label(b.x+89,b.y+23,b.w-102,2,ink,audio_music_title());return;
    }
    Rect panel={NP_LEFT,NP_TOP,NP_RIGHT-NP_LEFT,NP_BOTTOM-NP_TOP};np_settled_surface(v,panel);
    const bool paused=audio_paused_music(),silent=audio_music_silenced(),loop=audio_loop_music();
    pill((Rect){294,103,246,26},10,icon_mix(cream,accent,35));
    pill((Rect){305,112,7,7},3,paused||silent?muted:accent);
    fit_label(320,108,211,1,ink,silent?cc_text(CC_TX_MUTED_0933):paused?cc_text(CC_TX_PAUSED_0408):cc_text(CC_TX_PLAYING_MUSIC_0888));
    uint32_t pos=0,dur=0;
    if(audio_music_timeline(&pos,&dur)&&dur){
        if(v->now_music.drag==2)pos=v->now_music.preview_position;
        if(pos>dur)pos=dur;
        char a[18],z[18];np_time_label(a,sizeof a,pos);np_time_label(z+1,sizeof z-1,dur-pos);z[0]='-';
        fit_label(294,NP_SEEK_Y-1,103,2,ink,a);fit_label(748,NP_SEEK_Y-1,57,2,ink,z);
        np_slider(np_rect(np_slider_track(NP_SEEK)),(unsigned)((uint64_t)pos*100/dur),v->now_music.focus==NP_SEEK);
    }else fit_label(294,NP_SEEK_Y-1,510,2,muted,cc_text(CC_TX_NOW_LENGTH_UNKNOWN));
    pill((Rect){294,265,510,1},0,border);
    Rect speaker=np_rect(np_control(NP_MUTE));
    const bool speaker_focus=v->now_music.focus==NP_MUTE;
    card(speaker,speaker_focus?accent:border,speaker_focus?beige:cream);
    action_icon(speaker.x+7,speaker.y+(speaker.h-24)/2,3,silent?ICON_SPEAKER_OFF:ICON_SPEAKER,silent?muted:accent);
    fit_label(speaker.x+38,speaker.y+(speaker.h-18)/2,speaker.w-45,2,ink,cc_text(CC_TX_NOW_VOLUME));
    /* Gain is independent of mute; show the stored gain and attenuate its
       rail when silent. Unmuting restores this level without a volume jump. */
    int level=audio_level(0);char pct[16];snprintf(pct,sizeof pct,"%d%%",level);
    fit_label(NP_VOLUME_PCT_X,NP_VOLUME_Y-1,NP_VOLUME_PCT_W,2,ink,pct);
    draw_audio_slider(np_rect(np_slider_track(NP_VOLUME)),(unsigned)level,v->now_music.focus==NP_VOLUME,silent&&v->now_music.focus!=NP_VOLUME?muted:accent);
    pill((Rect){48,337,757,1},0,border);
    const unsigned f=v->now_music.focus;
    draw_player_control(np_rect(np_control(NP_PREV)),PAD_L,NULL,false,f==NP_PREV,true);
    draw_player_control(np_rect(np_control(NP_PLAY)),PAD_X,NULL,false,f==NP_PLAY,true);
    draw_player_control(np_rect(np_control(NP_NEXT)),PAD_R,NULL,false,f==NP_NEXT,true);
    draw_player_control(np_rect(np_control(NP_REPEAT)),PAD_ZR,NULL,loop,f==NP_REPEAT,true);
    player_order_button(np_rect(np_control(NP_ORDER)),v,v->now_music.order_phase!=0,f==NP_ORDER);
    NpBox c=np_close_box();shortcut_id((Rect){c.x,c.y,c.w,c.h},CC_TX_B_BACK_0208);
    draw_pad_hint_id(621,c.y+4,184,CC_TX_A_SELECT_0085,false);
    if(v->now_music.order_phase)np_draw_order(v,now);
}
static int np_touch(const UiView *v,int x,int y){
    uint64_t now=np_time();
    if(v->now_playing){
        if(v->now_music.order_phase){
            if(contains(np_rect(np_control(NP_ORDER)),x,y))return UI_NOW_ORDER;
            if(v->now_music.order_phase==1){
                const int dy=np_order_offset(v,now);
                for(unsigned i=0;i<MUSIC_ORDER_COUNT;++i)if(contains(np_rect(np_order_row(i,dy)),x,y))return UI_NOW_ORDER_ROW0-(int)i;
            }
            return UI_NONE; /* no underlying slider, button or close target */
        }
        if(!np_contains(np_modal_box(&v->now_music,now,ui_notice_reduced_motion()),x,y))return UI_NOW_CLOSE;
        if(np_open_progress(&v->now_music,now,ui_notice_reduced_motion())<1000)return UI_NONE;
        NpBox c=np_close_box();if(contains(np_rect(c),x,y))return UI_NOW_CLOSE;
        const int ids[]={UI_NOW_PREVIOUS,UI_NOW_PAUSE,UI_NOW_NEXT,UI_NOW_VOLUME,UI_NOW_SEEK,UI_NOW_MUTE,UI_NOW_REPEAT,UI_NOW_ORDER};
        unsigned i=np_hit_control(x,y,audio_music_timeline(NULL,NULL));
        if(i<NP_CONTROL_COUNT)return ids[i];
        return UI_NONE;
    }
    return ui_now_playing_toast_at(v,x,y)?UI_NOW_OPEN:UI_NONE;
}

/* A separate, read-only second display. It never calls input handlers,
   changes a selected game, or submits actions from the primary screen. */
static bool asym_gamepad_available=true;
bool ui_asym_gamepad_seen(bool available)
{
    bool changed=asym_gamepad_available!=available;
    asym_gamepad_available=available;
    return changed&&experimental_prefs.enabled&&experimental_prefs.mode!=CC_ASYM_MIRROR;
}
static CcAsymMode asym_route(const UiView *v)
{
    const DriveView *d=drive_view();
    bool blocked=v->settings_open||v->setup.active||v->update_layer||ui_update_sheet(v)||
        update_ready_fence()||v->alerts_modal||v->alerts_motion_since||v->alerts_motion_closing||
        v->alerts_motion_drain||v->queue_open||v->offer_open||v->drop_plan||v->delete_dialog||
        v->now_playing||v->concentration.target.kind||v->resting||v->rest_controller_menu||
        v->rest_sleep_prompt||v->transfer.page!=TRANSFER_NONE||v->online_exporting||v->online_plan_stage||
        v->target||v->workspace_nav||v->save_search||v->save_panel||v->save_detail||v->save_accounts||
        v->account_panel||v->account_games||v->multi||v->media_detail||v->media_info||
        v->media_multi||v->gallery_full||v->lan_detail_open||v->lan_ip_open||v->cloud_inspect||
        v->cloud_account_open||v->cloud_progress||v->upload_prompt_step||v->drive_rename_open;
    bool scope=v->home||v->saved||v->gallery||v->connections_open||
        (v->cloud&&v->cloud_workspace&&!d->busy&&!d->pending&&!d->detail&&!d->slot_source&&
         !d->restoring&&!d->upload_prompt&&!d->transfer);
    return cc_asym_route(experimental_prefs,renderer&&pad_renderer&&asym_gamepad_available,blocked,scope);
}
typedef struct {
    SDL_Texture *texture;
    TTF_Font *font;
    uint32_t color;
    int width,w,h;
    char text[256];
} AsymText;
static AsymText asym_textures[2][16];
static void asym_release_output(SDL_Renderer *out)
{
    AsymText *entries=asym_textures[out==pad_renderer];
    for(unsigned i=0;i<16;i++){
        if(entries[i].texture)SDL_DestroyTexture(entries[i].texture);
        entries[i]=(AsymText){0};
    }
}
static SDL_Color asym_rgba(uint32_t color)
{
    return (SDL_Color){color>>24,(color>>16)&255,(color>>8)&255,color&255};
}
static void asym_fill(SDL_Renderer *out,SDL_Rect r,uint32_t color)
{
    SDL_Color c=asym_rgba(color);
    SDL_SetRenderDrawColor(out,c.r,c.g,c.b,c.a);
    SDL_RenderFillRect(out,&r);
}
static void asym_text(SDL_Renderer *out,unsigned slot,TTF_Font *font,int x,int y,int width,uint32_t color,const char *value)
{
    if(!font||slot>=16||!value)return;
    AsymText *entry=&asym_textures[out==pad_renderer][slot];
    char text[256];font_display_text(font,value,width,text);
    if(!entry->texture||entry->font!=font||entry->width!=width||entry->color!=color||strcmp(entry->text,text)){
        if(entry->texture)SDL_DestroyTexture(entry->texture);
        *entry=(AsymText){.font=font,.width=width,.color=color};
        snprintf(entry->text,sizeof(entry->text),"%s",text);
        SDL_Surface *s=TTF_RenderUTF8_Blended(font,text,asym_rgba(color));
        if(s){entry->texture=SDL_CreateTextureFromSurface(out,s);entry->w=s->w;entry->h=s->h;SDL_FreeSurface(s);}
    }
    if(entry->texture){
        SDL_Rect dst={x,y,entry->w,entry->h};
        SDL_RenderCopy(out,entry->texture,NULL,&dst);
    }
}
static void asym_dashboard(SDL_Renderer *out,const UiView *v,CcAsymMode route)
{
    SDL_Rect old_clip;const bool clip=SDL_RenderIsClipEnabled(out);
    SDL_RenderGetClipRect(out,&old_clip);SDL_RenderSetClipRect(out,NULL);
    SDL_BlendMode old_blend;SDL_GetRenderDrawBlendMode(out,&old_blend);
    SDL_SetRenderDrawBlendMode(out,SDL_BLENDMODE_NONE);
    asym_fill(out,(SDL_Rect){0,0,854,480},background);
    asym_fill(out,(SDL_Rect){0,0,854,5},accent);
    asym_text(out,0,title_font,24,20,600,ink,cc_text(CC_TX_ASYM_STATUS));
    asym_fill(out,(SDL_Rect){675,24,155,30},0xD0F2D8FFu);
    asym_text(out,1,body_font,683,27,139,0x175532FFu,cc_text(CC_TX_EXPERIMENTAL));
    asym_text(out,2,body_font,24,61,806,muted,cc_text(route==CC_ASYM_TV_STATUS?CC_TX_ASYM_TV_STATUS:CC_TX_ASYM_PAD_STATUS));
    asym_fill(out,(SDL_Rect){24,96,187,46},asym_status_tab==0?accent:cream);
    asym_fill(out,(SDL_Rect){218,96,188,46},asym_status_tab==1?accent:cream);
    asym_text(out,3,body_font,37,109,160,asym_status_tab==0?background:ink,cc_text(CC_TX_ASYM_CONTEXT));
    asym_text(out,4,body_font,231,109,160,asym_status_tab==1?background:ink,cc_text(CC_TX_ACTIVITY_0139));
    asym_fill(out,(SDL_Rect){24,158,806,233},border);
    asym_fill(out,(SDL_Rect){26,160,802,229},cream);
    char a[160],b[160],c[160];
    unsigned active=v->queue?(unsigned)v->queue->active:0,pending=v->queue?(unsigned)v->queue->pending:0;
    if(asym_status_tab==0){
        const char *name=cc_text(v->saved?CC_TX_SAVED_GAMES_0481:v->gallery?CC_TX_GALLERY_0471:
            v->connections_open?CC_TX_CONNECTIONS_0297:v->cloud?CC_TX_HOME_DRIVE:CC_TX_HOME_0516);
        asym_text(out,5,body_font,44,176,756,muted,cc_text(CC_TX_ASYM_WORKSPACE));
        asym_text(out,6,title_font,44,207,756,ink,name);
        if(v->saved){
            const SaveItem *game=saves_game(v->game_selected);
            if(game)asym_text(out,7,title_font,44,260,756,accent,game->name);
            snprintf(a,sizeof(a),cc_text(CC_TX_ASYM_SAVES),(unsigned)saves_game_count());
        }else if(v->gallery)snprintf(a,sizeof(a),cc_text(CC_TX_ASYM_MEDIA),(unsigned)media_count());
        else if(v->cloud)snprintf(a,sizeof(a),"%s",cc_text(drive_view()->linked?CC_TX_ASYM_DRIVE_LINK:CC_TX_ASYM_DRIVE_NOT_LINK));
        else snprintf(a,sizeof(a),cc_text(CC_TX_ASYM_CONNECTIONS),(unsigned)v->connection_count);
        asym_text(out,8,body_font,44,330,756,muted,a);
    }else{
        snprintf(a,sizeof(a),cc_text(CC_TX_ASYM_CONNECTIONS),(unsigned)v->connection_count);
        snprintf(b,sizeof(b),cc_text(CC_TX_ASYM_TRANSFERS),active);
        snprintf(c,sizeof(c),cc_text(CC_TX_LAN_DETAIL_PENDING),pending);
        asym_text(out,9,title_font,44,181,756,ink,a);
        asym_text(out,10,title_font,44,244,756,ink,b);
        asym_text(out,11,title_font,44,307,756,ink,c);
    }
    asym_text(out,12,body_font,24,402,806,ink,cc_text(route==CC_ASYM_TV_STATUS?CC_TX_ASYM_TV_NAV:CC_TX_ASYM_PAD_NAV));
    asym_text(out,13,body_font,24,431,806,muted,cc_text(CC_TX_ASYM_LIMIT));
    if(route==CC_ASYM_TV_STATUS&&asym_status_cursor.visible){
        // Dedicated pointer for the informational screen. The actual primary
        // controller pointer remains hidden and never sees this interaction.
        const int x=asym_status_cursor.x,y=asym_status_cursor.y;
        asym_fill(out,(SDL_Rect){x-2,y-12,4,24},ink);
        asym_fill(out,(SDL_Rect){x-12,y-2,24,4},ink);
        asym_fill(out,(SDL_Rect){x-1,y-10,2,20},accent);
        asym_fill(out,(SDL_Rect){x-10,y-1,20,2},accent);
    }
    SDL_SetRenderDrawBlendMode(out,old_blend);SDL_RenderSetClipRect(out,clip?&old_clip:NULL);
}

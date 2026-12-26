#pragma once
/* Design coordinates are the full 854x480 GamePad surface, not the sidebar pane.
   The renderer, pointer and touch all use these exact same hitboxes. */
/* Both contexts render the same document. x/y/w define the available pane. */
enum { CONTROL_DOC_INSET=12 };
static inline Rect control_document_box(unsigned option,int x,int y,int w){
    x+=CONTROL_DOC_INSET;w-=2*CONTROL_DOC_INSET;
    if(option<CONTROL_STYLE_COUNT){int width=(w-28)/3;return (Rect){x+(int)option*(width+14),y+control_document_top(option),width,control_document_height(option)};}
    if(option==CONTROL_TOUCH_OPTION||option==CONTROL_REDUCE_MOTION)
        return (Rect){x,y+control_document_top(option),w,control_document_height(option)};
    int col=0;
    switch(option){
    case CONTROL_TOUCH_TRAIL:break;
    case CONTROL_TOUCH_CLICK:col=1;break;
    case CONTROL_TOUCH_HOLD:break;
    case CONTROL_TOUCH_VIBRATION:col=1;break;
    case CONTROL_POINTER_SIZE:break;
    case CONTROL_POINTER_TRAIL:col=1;break;
    case CONTROL_POINTER_LIGHT:break;
    default:col=1;break;
    }
    int width=(w-14)/2;return (Rect){x+col*(width+14),y+control_document_top(option),width,control_document_height(option)};
}
static inline Rect setup_box(const SetupWizard *w,unsigned i){
    unsigned n=setup_rows(w->step),foot=setup_items(w)-n;
    if(i<n){
        if(w->step==0)return (Rect){27,117+(int)i*83,800,74};
        if(w->step==SETUP_APPEARANCE){
            const int top=111+setup_appearance_top_material(i,w->prefs.solid)-w->appearance_scroll,h=setup_appearance_height_material(i,w->prefs.solid);
            const int x=27+CONTROL_DOC_INSET,wid=780-2*CONTROL_DOC_INSET,col=(wid-16)/3,half=(wid-8)/2;
            if(i<7)return (Rect){x+(int)(i%3)*(col+8),top,col,h};
            if(i<9)return (Rect){x+(int)(i-7)*(half+8),top,half,h};
            if(i==9||i==SETUP_WALLPAPER_INTENSITY||i==SETUP_PATTERN_INTENSITY)return (Rect){x,top,wid,h};
            return (Rect){x+(int)(i<SETUP_WALLPAPER_FIRST?i-10:i<SETUP_PATTERN_FIRST?(i-SETUP_WALLPAPER_FIRST)%3:(i-SETUP_PATTERN_FIRST)%3)*(col+8),top,col,h};
        }
        if(w->step==SETUP_PRIVACY)return (Rect){27,114+(int)i*85,800,78};
        if(w->step==SETUP_CONTROLS)return control_document_box(control_document_order[i],27,111-w->control_scroll,780);
        if(w->step==SETUP_DRIVE){
            if(i==0)return (Rect){27,114,800,66};
            if(i==1)return (Rect){27,189,422,68};
            return (Rect){i==2?459:647,189,i==2?178:180,68};
        }
        if(w->step==SETUP_LAN||w->step==SETUP_NOTIFICATIONS)return (Rect){27,112+(int)i*78,800,71};
        if(w->step==SETUP_REVIEW)return (Rect){27+(int)(i%2)*405,112+(int)(i/2)*64,395,60};
        return (Rect){27,118,800,83};
    }
    if(i==n){
        if(foot==1)return (Rect){27,407,800,58};
        if(foot==2)return (Rect){315,407,512,58};
        return (Rect){503,407,324,58};
    }
    if(foot==2)return (Rect){27,407,276,58};
    if(i==n+1)return (Rect){27,407,181,58};
    return (Rect){220,407,271,58};
}

/* Move inside the actual row/column layout, in document coordinates. The
 * fixed footer is a separate row after the last option, even when content
 * scrolls below its screen Y. Locked decoration previews can receive focus
 * but setup_edit still rejects them. */
static inline unsigned setup_move_focus(const SetupWizard *w,int dx,int dy){
    const unsigned n=setup_rows(w->step),total=setup_items(w);
    unsigned current=w->focus<total?w->focus:0;
    if(!dx&&!dy)return current;
    if(dy)dx=0;
    SetupWizard doc=*w;doc.control_scroll=doc.appearance_scroll=0;
    const Rect a=setup_box(&doc,current);
    const int ax=a.x+a.w/2,ay=a.y+a.h/2;
    if(current>=n && dx)return setup_footer_move(w,current,dx);
    if(current>=n&&dy>=0)return current;
    unsigned best=current,best_score=UINT32_MAX;
    int lowest=0;
    if(current>=n){
        for(unsigned i=0;i<n;++i){
            if(w->step==SETUP_APPEARANCE&&!setup_appearance_focusable(w,i))continue;
            Rect b=setup_box(&doc,i);int by=b.y+b.h/2;if(by>lowest)lowest=by;
        }
    }
    for(unsigned i=0;i<n;++i){
        if(i==current||(w->step==SETUP_APPEARANCE&&!setup_appearance_focusable(w,i)))continue;
        const Rect b=setup_box(&doc,i);
        int x=b.x+b.w/2-ax,y=b.y+b.h/2-ay;
        int absx=x<0?-x:x,absy=y<0?-y:y;
        unsigned score;
        if(current>=n)score=(unsigned)((lowest-b.y-b.h/2)*8+absx);
        else if(dy){if(y*dy<=0)continue;score=(unsigned)(absy*8+absx);}
        else {if(x*dx<=0||absy>10)continue;score=(unsigned)absx;}
        if(score<best_score){best_score=score;best=i;}
    }
    if(best==current&&current<n&&dy>0){
        /* Primary Continue is still one A away on the last visible row;
         * Left/Right then moves across Previous/Exit/Continue. */
        return n;
    }
    return best;
}

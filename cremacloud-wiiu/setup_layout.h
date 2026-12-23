#pragma once
/* Design coordinates are the full 854x480 GamePad surface, not the sidebar pane.
   The renderer, pointer and touch all use these exact same hitboxes. */
static inline Rect setup_box(const SetupWizard *w,unsigned i){
    unsigned n=setup_rows(w->step),foot=setup_items(w)-n;
    if(i<n){
        if(w->step==0)return (Rect){27,117+(int)i*83,800,74};
        if(w->step==3)return (Rect){27,118,800,83};
        return (Rect){27,114+(int)i*64,800,59};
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

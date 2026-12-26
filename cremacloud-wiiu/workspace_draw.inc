static void cloud_top_label(int,int,int,int,uint32_t,const char*);
static void draw_input_sample(Rect,unsigned,unsigned);
static inline void pane_card(Rect r,uint32_t edge,uint32_t fill){card(pane_rect(pane_wide,r),edge,fill);}
static inline void pane_pill(Rect r,int radius,uint32_t color){pill(pane_rect(pane_wide,r),radius,color);}
static inline void pane_glossy_button_state(Rect r,bool focused){glossy_button_state(pane_rect(pane_wide,r),focused);}
static inline void pane_label(int x,int y,int w,int size,uint32_t color,const char * value){label(pane_x(pane_wide,x),y,pane_x(pane_wide,x+w)-pane_x(pane_wide,x),size,color,value);}
static inline void pane_fit_label(int x,int y,int w,int size,uint32_t color,const char * value){fit_label(pane_x(pane_wide,x),y,pane_x(pane_wide,x+w)-pane_x(pane_wide,x),size,color,value);}
static inline void pane_focus_line(Rect r){focus_line(pane_rect(pane_wide,r));}
static inline void pane_action_icon(int x,int y,int scale,Icon icon,uint32_t tone){action_icon(pane_x(pane_wide,x),y,scale,icon,tone);}
static inline void pane_draw_pad_button(int x,int y,PadButton button,PadColors colors){draw_pad_button(pane_x(pane_wide,x),y,button,colors);}
static inline void pane_draw_pad_button_as(int x,int y,PadButton button,PadColors colors,ControllerStyle style){draw_pad_button_as(pane_x(pane_wide,x),y,button,colors,style);}
static inline void pane_draw_direction_caption(int x,int y,int w,PadButton direction,PadButton second,const char * caption,uint32_t color){draw_direction_caption(pane_x(pane_wide,x),y,pane_x(pane_wide,x+w)-pane_x(pane_wide,x),direction,second,caption,color);}
static inline void pane_shortcut_state(Rect r,const char * text,bool focused){shortcut_state(pane_rect(pane_wide,r),text,focused);}
static inline void pane_shortcut_state_id(Rect r,CcTextId id,bool focused){shortcut_state_id(pane_rect(pane_wide,r),id,focused);}
static inline void pane_shortcut(Rect r,const char * text){shortcut(pane_rect(pane_wide,r),text);}
static inline void pane_shortcut_id(Rect r,CcTextId id){shortcut_id(pane_rect(pane_wide,r),id);}
static inline void pane_direction_button(Rect r,bool forward){direction_button(pane_rect(pane_wide,r),forward);}
static inline void pane_skeleton_block(Rect r){skeleton_block(pane_rect(pane_wide,r));}
static inline int pane_cloud_wrap(int x,int y,int w,int size,uint32_t color,const char * text,int max_lines){return cloud_wrap(pane_x(pane_wide,x),y,pane_x(pane_wide,x+w)-pane_x(pane_wide,x),size,color,text,max_lines);}
static inline bool pane_add_motion(Rect r,uint32_t color,MotionKind kind){return add_motion(pane_rect(pane_wide,r),color,kind);}
static inline void pane_progress_bar(Rect r,int percent,uint32_t color){progress_bar(pane_rect(pane_wide,r),percent,color);}
static inline void pane_activity_line(int x,int y,int w){activity_line(pane_x(pane_wide,x),y,pane_x(pane_wide,x+w)-pane_x(pane_wide,x));}
static inline void pane_cloud_top_label(int x,int y,int w,int size,uint32_t color,const char * text){cloud_top_label(pane_x(pane_wide,x),y,pane_x(pane_wide,x+w)-pane_x(pane_wide,x),size,color,text);}
static inline size_t pane_sc_open(int kind,Rect r,int pitch,int per,int visible,int horiz,size_t count,size_t native){return sc_open(kind,pane_rect(pane_wide,r),pitch,per,visible,horiz,count,native);}
static inline void pane_draw_input_sample(Rect r,unsigned option,unsigned value){draw_input_sample(pane_rect(pane_wide,r),option,value);}

#pragma once
#include <stdbool.h>
/* Companion WorkspaceHome.kt elasticNavFrame: leading edge arrives first,
 * trailing edge catches up, both squeeze 8.5% at the soft landing, then
 * relax. Preserve the other axis and allow smooth retarget from any frame. */
typedef struct { float top,bottom; } ElasticRail;
static inline float er_clamp(float t){return t<0?0:t>1?1:t;}
static inline float er_bezier(float t,float p,float q){
    float r=1-t;return 3*r*r*t*p+3*r*t*t*q+t*t*t;
}
/* FastOutSlowInEasing = cubic-bezier(.4,0,.2,1), same as Compose. Eight
 * bisection steps are finer than a native logical pixel on this short rail. */
static inline float er_ease(float t){
    t=er_clamp(t);if(!t||t==1)return t;
    float lo=0,hi=1;
    for(int i=0;i<8;i++){float mid=(lo+hi)*.5f;if(er_bezier(mid,.4f,.2f)<t)lo=mid;else hi=mid;}
    return er_bezier((lo+hi)*.5f,0,1);
}
static inline ElasticRail elastic_rail_frame(ElasticRail from,ElasticRail to,float t){
    t=er_clamp(t);if(!t)return from;if(t==1)return to;
    const bool forward=(to.top+to.bottom)>=(from.top+from.bottom);
    const float head=er_ease(t/.75f),tail=er_ease((t-.14f)/.61f);
    float near=forward?tail:head,far=forward?head:tail;
    ElasticRail frame={from.top+(to.top-from.top)*near,from.bottom+(to.bottom-from.bottom)*far};
    float rest=t-.85f;if(rest<0)rest=-rest;
    const float squeeze=.085f*er_clamp(1-rest/.10f)*(frame.bottom-frame.top);
    frame.top+=squeeze;frame.bottom-=squeeze;
    return frame;
}

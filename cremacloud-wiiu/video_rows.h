#pragma once
/* One persistent helper per video traversal. Works on disjoint complete
 * output rows, never touches the decoder, SDL textures or the presentation
 * queue. Join both halves before advancing/recycling the input DMA surface.
 * Flush/cancel/seek therefore cannot display a partially converted picture. */
typedef struct {
    ClipRgbaPlan plan; pthread_t thread;
    pthread_mutex_t lock; pthread_cond_t wake;
    bool initialized,started,stop,job,native_dma;
    const AVFrame *input; uint32_t *output;
    unsigned stride,split,height;
} ClipRows;
static void *clip_rows_worker(void *opaque)
{
    ClipRows *r=opaque;
#ifdef __WIIU__
    OSSetThreadAffinity(OSGetCurrentThread(),OS_THREAD_ATTRIB_AFFINITY_CPU2);
#endif
    pthread_mutex_lock(&r->lock);
    for(;;){
        while(!r->job&&!r->stop)pthread_cond_wait(&r->wake,&r->lock);
        if(r->stop)break;
        pthread_mutex_unlock(&r->lock);
#ifdef __WIIU__
        if(r->native_dma) {
            /* Also invalidate the helper core's own cache for its input
             * rows. Software-decoded frames are CPU-owned: NEVER invalidate
             * their dirty cache lines. Backend validated NV12 pitch/height. */
            const unsigned y0=r->plan.row[r->split],y1=r->plan.row[r->height-1];
            const unsigned cp=(unsigned)r->input->linesize[1],yp=(unsigned)r->input->linesize[0];
            DCInvalidateRange(r->input->data[0]+(size_t)y0*yp,(y1-y0+1)*yp);
            DCInvalidateRange(r->input->data[1]+(size_t)(y0/2)*cp,(y1/2-y0/2+1)*cp);
        }
#endif
        clip_rgba_rows(&r->plan,r->input,r->output,r->stride,r->split,r->height);
        pthread_mutex_lock(&r->lock);r->job=false;pthread_cond_signal(&r->wake);
    }
    pthread_mutex_unlock(&r->lock);return NULL;
}
static void clip_rows_start(ClipRows *r)
{
    r->initialized=true;
    if(pthread_mutex_init(&r->lock,NULL))return;
    if(pthread_cond_init(&r->wake,NULL)){pthread_mutex_destroy(&r->lock);return;}
    pthread_attr_t attr;
    if(!pthread_attr_init(&attr)){
        if(!pthread_attr_setstacksize(&attr,96*1024))
            r->started=pthread_create(&r->thread,&attr,clip_rows_worker,r)==0;
        pthread_attr_destroy(&attr);
    }
    if(!r->started){pthread_cond_destroy(&r->wake);pthread_mutex_destroy(&r->lock);}
#ifdef __WIIU__
    else OSSetThreadAffinity(OSGetCurrentThread(),OS_THREAD_ATTRIB_AFFINITY_CPU0);
#endif
}
static bool clip_convert_rows(ClipRows *r,const AVFrame *f,uint32_t *dst,unsigned w,unsigned h,unsigned stride,bool native_dma)
{
    if(!clip_prepare_rgba(&r->plan,f,dst,w,h,stride))return false;
    if(w*h>=100000u&&!r->initialized)clip_rows_start(r);
    if(!r->started||w*h<100000u){clip_rgba_rows(&r->plan,f,dst,stride,0,h);return true;}
    unsigned split=h/2u;
    pthread_mutex_lock(&r->lock);
    r->input=f;r->output=dst;r->stride=stride;r->height=h;r->split=split;r->native_dma=native_dma;r->job=true;
    pthread_cond_signal(&r->wake);pthread_mutex_unlock(&r->lock);
    clip_rgba_rows(&r->plan,f,dst,stride,0,split);
    pthread_mutex_lock(&r->lock);
    while(r->job)pthread_cond_wait(&r->wake,&r->lock);
    pthread_mutex_unlock(&r->lock);return true;
}
static void clip_rows_close(ClipRows *r)
{
    if(!r->started)return;
    pthread_mutex_lock(&r->lock);r->stop=true;pthread_cond_signal(&r->wake);pthread_mutex_unlock(&r->lock);
    pthread_join(r->thread,NULL);pthread_cond_destroy(&r->wake);pthread_mutex_destroy(&r->lock);
#ifdef __WIIU__
    OSSetThreadAffinity(OSGetCurrentThread(),OS_THREAD_ATTRIB_AFFINITY_CPU0|OS_THREAD_ATTRIB_AFFINITY_CPU2);
#endif
}

"""Exercise parser, callback bounds and native adapter lifecycle without a console."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
source=(root/'video.c').read_text(encoding='utf8')
assert 'decode_attempt(true)' in source and 'decode_attempt(false)' in source
assert 'CLIP_SEND(packet)' in source and 'CLIP_RECEIVE()' in source
assert 'atomic_compare_exchange_strong(&jump,&expected' in source
assert 'video_seek_absolute' in source
fixture=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <limits.h>
#include <math.h>
#define __WIIU__ 1
#define memalign(alignment,n) malloc(n)
#define AVERROR(n) (-(n))
#define AVERROR_EXTERNAL (-900)
#define AVERROR_INVALIDDATA (-901)
#define AVERROR_EOF (-902)
#define AV_NOPTS_VALUE INT64_MIN
#define AV_PKT_FLAG_KEY 1
#define AV_CODEC_ID_H264 27
#define AV_PROFILE_H264_CONSTRAINED 512
#define AV_FIELD_UNKNOWN 0
#define AV_FIELD_PROGRESSIVE 1
enum AVColorSpace { AVCOL_SPC_UNSPECIFIED=2, AVCOL_SPC_BT709=1 };
enum AVColorRange { AVCOL_RANGE_MPEG=1, AVCOL_RANGE_JPEG=2 };
enum { AV_PIX_FMT_NONE=-1,AV_PIX_FMT_YUV420P,AV_PIX_FMT_YUVJ420P,AV_PIX_FMT_NV12 };
typedef struct {int codec_id,profile,level,width,height,format,field_order,extradata_size,video_delay;
    uint8_t *extradata;enum AVColorSpace color_space;enum AVColorRange color_range;} AVCodecParameters;
typedef struct { int width,height,format,linesize[8];uint8_t *data[8];int64_t pts,best_effort_timestamp;
    enum AVColorSpace colorspace;enum AVColorRange color_range;} AVFrame;
typedef struct {uint8_t *data;int size,flags;int64_t pts,dts;} AVPacket;
static void av_frame_unref(AVFrame *f){memset(f,0,sizeof(*f));}
typedef enum { H264_ERROR_OK=0,H264_ERROR_GENERIC=1 } H264Error;
typedef struct {
    uint8_t video_signal_type_present_flag,video_full_range_flag,colour_description_present_flag,matrix_coefficients;
} H264Vui;
typedef struct {
    void *framebuffer;int32_t width,height,nextLine,cropTop,cropLeft;uint8_t cropEnableFlag;
    double timestamp;unsigned vui_parameters_present_flag;H264Vui *vui_parameters;
} H264DecodeResult;
typedef struct {int32_t frameCount;H264DecodeResult **decodeResults;void *userMemory;} H264DecodeOutput;
typedef void (*Callback)(H264DecodeOutput*);
static Callback callback;
static void *user;
static double stamp;
static unsigned opens,ends,closes,invalidates,flushes,execute_calls;
static int mode;
static void *saved_pixels;static double saved_stamp;
static void DCFlushRange(void *data,uint32_t n){assert(data && n);++flushes;}
static void DCInvalidateRange(void *data,uint32_t n){assert(data && n);++invalidates;}
static int H264DECCheckMemSegmentation(void *p,uint32_t n){return !(p&&n);}
static int H264DECMemoryRequirement(int p,int l,int w,int h,uint32_t *n){assert(p==100&&l==31&&w==640&&h==360);*n=4096;return 0;}
static int H264DECInitParam(int n,void *m){assert(m&&n==4096);return 0;}
static int H264DECSetParam_FPTR_OUTPUT(void *m,Callback f){assert(m&&f);callback=f;return 0;}
static int H264DECSetParam_OUTPUT_PER_FRAME(void *m,uint32_t x){assert(m&&x==1);return 0;}
static int H264DECSetParam_USER_MEMORY(void *m,void **u){assert(m&&u&&*u);user=*u;return 0;}
static int H264DECOpen(void *m){assert(m);++opens;return 0;}
static int H264DECBegin(void *m){assert(m);return 0;}
static int H264DECEnd(void *m){assert(m);++ends;return 0;}
static int H264DECClose(void *m){assert(m);++closes;return 0;}
static int H264DECGetImageSize(const uint8_t *p,int n,int off,int32_t *w,int32_t *h)
{assert(p&&n>0&&!off);*w=640;*h=360;return 0;}
static int H264DECSetBitstream(void *m,uint8_t *p,uint32_t n,double time)
{assert(m&&p&&n);stamp=time;return 0;}
static int H264DECFlush(void *m){assert(m);return 0;}
static int H264DECExecute(void *m,void *pixels)
{
    assert(m&&pixels);++execute_calls;
    if(mode==2)return 0x1000000;
    if(mode==3)return 0xe4; /* delayed/no callback */
    H264DecodeResult frame={.framebuffer=pixels,.width=640,.height=368,.nextLine=768,.timestamp=stamp};
    *(uint8_t *)pixels=(uint8_t)stamp;
    if(mode==6 && !saved_pixels) {saved_pixels=pixels;saved_stamp=stamp;return 0xe4;}
    H264DecodeResult prev=frame;
    H264DecodeResult *p[]={&frame,&prev};
    if(mode==6) {
        assert(saved_pixels!=pixels);prev.framebuffer=saved_pixels;prev.timestamp=saved_stamp;
        saved_pixels=NULL;
    }
    if(mode==1)frame.nextLine=100000;
    if(mode==4)frame.framebuffer=(uint8_t *)pixels+16;
    H264DecodeOutput out={mode==6?2:1,p,user};
    callback(&out);
    return 0xe4;
}
#include "video_native.h"
int main(void)
{
    const uint8_t avcc[]={1,100,0,31,0xff,0xe1,0,2,0x67,0x01,1,0,2,0x68,0x01};
    uint8_t headers[64],buf[256];size_t used,head;unsigned width;
    assert(h264_avcc_headers(avcc,sizeof(avcc),headers,sizeof(headers),&head,&width));
    assert(head==12 && width==4 && headers[4]==0x67 && headers[10]==0x68);
    for(size_t i=0;i<sizeof(avcc);++i)assert(!h264_avcc_headers(avcc,i,headers,sizeof(headers),&head,&width));
    assert(h264_avcc_headers(avcc,sizeof(avcc),headers,sizeof(headers),&head,&width));
    uint8_t packet[]={0,0,0,2,0x65,0x55,0,0,0,1,0x06};
    bool sps,picture;
    assert(h264_avcc_access_unit(packet,sizeof(packet),4,headers,head,true,buf,sizeof(buf),&used,&sps,&picture));
    assert(used==head+sizeof(packet)&&sps&&picture);
    const uint8_t bad_sps[]={0,0,0,2,0x67,0x99};
    assert(!h264_avcc_access_unit(bad_sps,sizeof(bad_sps),4,headers,head,true,buf,sizeof(buf),&used,&sps,&picture));
    const uint8_t matching_sps[]={0,0,0,2,0x67,0x01};
    assert(h264_avcc_access_unit(matching_sps,sizeof(matching_sps),4,headers,head,true,buf,sizeof(buf),&used,&sps,&picture));
    assert(sps&&!picture);
    assert(!h264_avcc_access_unit(packet,sizeof(packet)-1,4,headers,head,true,buf,sizeof(buf),&used,&sps,&picture));
    assert(!h264_avcc_access_unit(packet,sizeof(packet),4,headers,head,true,buf,head,&used,&sps,&picture));
    size_t offset;
    assert(h264_nv12_layout(640,368,768,640,360,768,368,768u*368u*3u/2u,&offset));
    assert(offset==768u*368u);
    assert(!h264_nv12_layout(640,368,INT_MAX,640,360,768,368,768u*368u*3u/2u,&offset));
    assert(!h264_nv12_layout(640,368,768,640,360,768,368,1000,&offset));
    AVCodecParameters params={.codec_id=AV_CODEC_ID_H264,.profile=100,.level=31,.width=640,.height=360,
        .format=AV_PIX_FMT_YUV420P,.field_order=AV_FIELD_PROGRESSIVE,.extradata_size=sizeof(avcc),
        .extradata=(uint8_t *)avcc,.color_space=AVCOL_SPC_BT709,.color_range=AVCOL_RANGE_MPEG};
    AVFrame f={0};
    AVPacket pkt={packet,sizeof(packet),AV_PKT_FLAG_KEY,42,42};
    ClipNative hw={0};
    assert(clip_native_open(&hw,&params,&f));
    assert(clip_native_send(&hw,&pkt)==0);
    assert(clip_native_receive(&hw)==0&&f.pts==42&&f.best_effort_timestamp==42&&f.format==AV_PIX_FMT_NV12);
    assert(f.data[1]==f.data[0]+768u*368u && f.linesize[0]==768);
    assert(clip_native_receive(&hw)==AVERROR(EAGAIN));
    assert(invalidates==0 && flushes==2 && opens==1);
    clip_native_sync_pixels(&hw);assert(invalidates==1);
    assert(clip_native_send(&hw,NULL)==0&&clip_native_receive(&hw)==AVERROR_EOF);
    clip_native_close(&hw);assert(ends==1&&closes==1&&!hw.workspace&&!hw.pixels&&!hw.frame);
    /* A callback during the end/close phase must have no live AVFrame
     * destination even if the decoder invokes the cached callback. */
    H264DecodeOutput late={1,NULL,user};callback(&late);assert(!hw.failed&&!hw.callbacks);
    /* A new seek initializes a distinct DPB state with no stale output. */
    assert(clip_native_open(&hw,&params,&f));
    assert(!hw.callbacks&&!hw.eof&&!hw.no_frame);
    pkt.dts=pkt.pts=500;assert(clip_native_send(&hw,&pkt)==0);
    assert(clip_native_receive(&hw)==0&&f.best_effort_timestamp==500);
    clip_native_close(&hw);
    for(mode=1;mode<=4;++mode) {
        assert(clip_native_open(&hw,&params,&f));
        if(mode==3) {
            for(unsigned i=0;i<CLIP_NATIVE_SLOTS;++i) {
                assert(clip_native_send(&hw,&pkt)==0);
                assert(clip_native_receive(&hw)==AVERROR(EAGAIN));
            }
        }
        assert(clip_native_send(&hw,&pkt)<0);
        clip_native_close(&hw);
    }
    /* Presentation identity test: immediate H.264 packet order with two B
     * pictures between anchors. Exercise DTS and declared-depth modes. */
    params.video_delay=2;
    const int order[]={0,3,1,2,6,4,5,9,7,8};
    for(unsigned missing=0;missing<2;++missing) {
        mode=0;unsigned next=0;
        assert(clip_native_open(&hw,&params,&f));
        for(unsigned i=0;i<10;++i) {
            pkt.pts=order[i];pkt.dts=missing?AV_NOPTS_VALUE:(int)i-2;
            assert(!clip_native_send(&hw,&pkt));
            while(clip_native_receive(&hw)==0) {
                assert(f.pts==next && *f.data[0]==next);++next;
            }
        }
        assert(!clip_native_send(&hw,NULL));
        while(clip_native_receive(&hw)==0) {assert(f.pts==next && *f.data[0]==next);++next;}
        assert(next==10 && hw.allocated<=4 && hw.backward_inputs==3);
        clip_native_close(&hw);
    }
    /* A callback can release multiple previous surfaces in one go, in an
     * order different from submission. No returned surface was overwritten. */
    mode=6;assert(clip_native_open(&hw,&params,&f));
    pkt.pts=pkt.dts=40;assert(!clip_native_send(&hw,&pkt));assert(clip_native_receive(&hw)==AVERROR(EAGAIN));
    pkt.pts=pkt.dts=41;assert(!clip_native_send(&hw,&pkt));
    assert(!clip_native_receive(&hw)&&f.pts==40&&*f.data[0]==40);
    assert(!clip_native_receive(&hw)&&f.pts==41&&*f.data[0]==41);
    assert(clip_native_receive(&hw)==AVERROR(EAGAIN));clip_native_close(&hw);
    mode=3;assert(clip_native_open(&hw,&params,&f));
    assert(!clip_native_send(&hw,&pkt));assert(!clip_native_send(&hw,NULL));
    assert(clip_native_receive(&hw)==AVERROR_INVALIDDATA);clip_native_close(&hw);
    assert(ends==opens&&closes==opens);
    params.profile=110;assert(!clip_native_open(&hw,&params,&f));assert(!hw.workspace);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as temp:
    p=Path(temp);(p/'h264').mkdir();(p/'coreinit').mkdir()
    (p/'h264/decode.h').write_text('');(p/'coreinit/cache.h').write_text('')
    for name in ('video_native.h','video_annexb.h'):shutil.copyfile(root/name,p/name)
    (p/'check.c').write_text(fixture,encoding='ascii')
    exe='check.exe' if os.name=='nt' else 'check'
    cmd=['cl','/nologo','/std:c11','/I.','check.c'] if shutil.which('cl') else ['cc','-std=c11','-I.','check.c','-lm','-o',exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
print('Native H264: bounded avcC, Annex B, callback NV12 geometry, retained buffers, reordered B pictures (with/missing DTS), batched callbacks, EOF and fallback passed (mock WUT).')

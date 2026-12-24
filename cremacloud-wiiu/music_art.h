#ifndef CREAM_MUSIC_ART_H
#define CREAM_MUSIC_ART_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MUSIC_ID3_MAX = 3*1024*1024, MUSIC_IMAGE_MAX = 2*1024*1024, MUSIC_IMAGE_SIDE_MAX = 2048 };
/* Limit decoded RGBA to 9.8 MiB per worker, including very wide covers. */
static bool music_image_dimensions(int w,int h){return w>0 && h>0 && w<=MUSIC_IMAGE_SIDE_MAX && h<=MUSIC_IMAGE_SIDE_MAX && (uint32_t)w*(uint32_t)h<=1600u*1600u;}
typedef struct { const unsigned char *bytes; size_t size; } MusicPicture;

static uint32_t music_id3_be32(const unsigned char *p)
{
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static uint32_t music_id3_le32(const unsigned char *p)
{
    return ((uint32_t)p[3]<<24)|((uint32_t)p[2]<<16)|((uint32_t)p[1]<<8)|p[0];
}
static uint32_t music_id3_synchsafe(const unsigned char *p)
{
    if((p[0]|p[1]|p[2]|p[3])&0x80)return UINT32_MAX;
    return ((uint32_t)p[0]<<21)|((uint32_t)p[1]<<14)|((uint32_t)p[2]<<7)|p[3];
}

static bool music_image_supported(const unsigned char *image,size_t count)
{
    return (count>=3 && image[0]==0xff && image[1]==0xd8 && image[2]==0xff) ||
        (count>=8 && !memcmp(image,"\x89PNG\r\n\x1a\n",8));
}

/* An explicit local, same-track custom cover. Never follow a remote URL or
 * infer a cover from an unrelated folder image. Accept track.ext.cover (the
 * app's persisted sidecar), track.ext.png/jpg, or track.png/jpg/jpeg. */
typedef bool (*MusicPictureConsumer)(MusicPicture picture,void *context);
static bool music_sidecar_visit(const char *track,MusicPictureConsumer consume,void *context){
    static const char *extensions[]={".cover",".png",".jpg",".jpeg"};
    if(!track||!*track||!consume)return false;
    size_t full=strlen(track);if(full>=874)return false;
    const char *dot=strrchr(track,'.'),*slash=strrchr(track,'/'),*back=strrchr(track,'\\');
    if(!slash||(back&&back>slash))slash=back;
    size_t base=dot&&(!slash||dot>slash)?(size_t)(dot-track):full;
    for(unsigned variant=0;variant<2;variant++)for(unsigned ext=variant?1u:0u;ext<4;++ext){
        if(variant&&base==full)continue;
        char path[880];size_t prefix=variant?base:full;
        snprintf(path,sizeof path,"%.*s%s",(int)prefix,track,extensions[ext]);
        FILE *f=fopen(path,"rb");if(!f)continue;
        long len=fseek(f,0,SEEK_END)?-1:ftell(f);
        unsigned char *buf=NULL;
        if(len>=8&&len<=MUSIC_IMAGE_MAX&&!fseek(f,0,SEEK_SET)){
            buf=malloc((size_t)len);
            if(buf&&(fread(buf,1,(size_t)len,f)!=(size_t)len||!music_image_supported(buf,(size_t)len))){free(buf);buf=NULL;}
        }
        fclose(f);
        if(buf){
            bool accepted=consume((MusicPicture){buf,(size_t)len},context);
            free(buf);if(accepted)return true;
        }
    }
    return false;
}

/* Embedded PNG/JPEG only. Never follow the URL form of an APIC frame. */
static MusicPicture music_id3_picture(const unsigned char *p,size_t n)
{
    const MusicPicture none={0};
    if(n<10 || memcmp(p,"ID3",3) || p[3]<2 || p[3]>4)return none;
    const unsigned version=p[3], flags=p[5];
    const uint32_t length=music_id3_synchsafe(p+6);
    if((flags&0x80) || length>n-10 || (version==2 && (flags&0x40)))return none;
    const unsigned char *cur=p+10,*end=cur+length;
    if(version>=3 && (flags&0x40)){
        if(end-cur<4)return none;
        uint32_t skip=version==3?music_id3_be32(cur):music_id3_synchsafe(cur);
        if(skip>length || (version==4 && skip<4))return none;
        if(version==3)skip+=4;
        if(skip>length)return none;
        cur+=skip;
    }
    MusicPicture best={0};
    const size_t header=version==2?6:10;
    while((size_t)(end-cur)>=header && *cur){
        const unsigned char *frame=cur+header;
        const uint32_t size=version==2?((uint32_t)cur[3]<<16)|((uint32_t)cur[4]<<8)|cur[5]:
            version==3?music_id3_be32(cur+4):music_id3_synchsafe(cur+4);
        const bool picture=version==2?!memcmp(cur,"PIC",3):!memcmp(cur,"APIC",4);
        const bool plain=version==2 || (version==3?(cur[9]&0xe0)==0:(cur[9]&0x4f)==0);
        if(size>(size_t)(end-frame))break;
        cur=frame+size;
        if(!picture || !plain || size<6)continue;
        const unsigned encoding=*frame++;
        if(encoding>3)continue;
        if(version==2)frame+=3;
        else {
            const unsigned char *type_end=memchr(frame,0,(size_t)(cur-frame));
            if(!type_end || (type_end-frame==3 && !memcmp(frame,"-->",3)))continue;
            frame=type_end+1;
        }
        if(frame>=cur)continue;
        const unsigned kind=*frame++;
        /* Description is terminated by a byte or a pair, depending on encoding. */
        if(encoding==1 || encoding==2){
            while(cur-frame>=2 && (frame[0] || frame[1]))frame+=2;
            if(cur-frame<2)continue;
            frame+=2;
        }else{
            const unsigned char *description_end=memchr(frame,0,(size_t)(cur-frame));
            if(!description_end)continue;
            frame=description_end+1;
        }
        const size_t image=(size_t)(cur-frame);
        if(image>MUSIC_IMAGE_MAX || !music_image_supported(frame,image))continue;
        if(!best.bytes || kind==3)best=(MusicPicture){frame,image};
        if(kind==3)break;
    }
    return best;
}

static MusicPicture music_flac_picture(FILE *file,unsigned char **storage)
{
    const MusicPicture none={0};
    if(fseek(file,4,SEEK_SET))return none;
    MusicPicture best={0};
    for(unsigned record=0;record<128;++record){
        unsigned char h[4];
        if(fread(h,1,4,file)!=4)break;
        const uint32_t length=((uint32_t)h[1]<<16)|((uint32_t)h[2]<<8)|h[3];
        if((h[0]&127)==6 && length<=MUSIC_IMAGE_MAX+1024u && length>=32){
            unsigned char *body=malloc(length);
            if(!body)break;
            if(fread(body,1,length,file)!=length){free(body);break;}
            const unsigned kind=music_id3_be32(body);
            const uint32_t mime=music_id3_be32(body+4);
            if(mime<=length-12 && !(mime==3 && !memcmp(body+8,"-->",3))){
                const uint32_t description=music_id3_be32(body+8+mime);
                const uint32_t base=12+mime;
                if(description<=length-base && length-base-description>=20){
                    const unsigned char *len=body+base+description+16;
                    const uint32_t bytes=music_id3_be32(len);
                    const unsigned char *data=len+4;
                    if(bytes<=(uint32_t)(body+length-data) && bytes<=MUSIC_IMAGE_MAX &&
                       music_image_supported(data,bytes) && (kind==3 || !*storage)){
                        free(*storage);
                        *storage=body;
                        best=(MusicPicture){data,bytes};
                        if(kind==3)return best;
                        body=NULL;
                    }
                }
            }
            if(body)free(body);
        }else if(fseek(file,(long)length,SEEK_CUR))break;
        if(h[0]&128)break;
    }
    return best;
}

/* Descend only documented cover atoms. Large media payloads are skipped by
 * seek, never read. Stop at a depth and atom count cap, even on malformed input. */
static MusicPicture music_mp4_picture(FILE *file,uint64_t end,unsigned depth,
                                      unsigned *budget,unsigned char **storage)
{
    const MusicPicture none={0};
    while(*budget && depth<7){
        --*budget;
        unsigned char header[16];
        const long offset=ftell(file);
        if(offset<0 || (uint64_t)offset>end || end-(uint64_t)offset<8 ||
           fread(header,1,8,file)!=8)break;
        uint64_t size=music_id3_be32(header);
        unsigned hlen=8;
        if(size==1){
            if(end-(uint64_t)offset<16 || fread(header+8,1,8,file)!=8)break;
            size=((uint64_t)music_id3_be32(header+8)<<32)|music_id3_be32(header+12);
            hlen=16;
        }else if(size==0)size=end-(uint64_t)offset;
        if(size<hlen || size>end-(uint64_t)offset)break;
        const uint64_t next=(uint64_t)offset+size;
        if(depth==5 && !memcmp(header+4,"data",4) && size>=hlen+8u && size<=hlen+8u+MUSIC_IMAGE_MAX){
            const size_t n=(size_t)size-hlen-8;
            if(fseek(file,8,SEEK_CUR))break;
            unsigned char *data=n?malloc(n):NULL;
            if(data && fread(data,1,n,file)==n && music_image_supported(data,n)){
                *storage=data;
                return (MusicPicture){data,n};
            }
            free(data);
        } else {
            static const char containers[5][5]={"moov","udta","meta","ilst","covr"};
            if(depth<5 && !memcmp(header+4,containers[depth],4)){
                if(depth==2 && (size<hlen+4u || fseek(file,4,SEEK_CUR)))break;
                MusicPicture found=music_mp4_picture(file,next,depth+1,budget,storage);
                if(found.bytes)return found;
            }
        }
        if(next>0x7fffffff || fseek(file,(long)next,SEEK_SET))break;
    }
    return none;
}

static int music_b64_digit(unsigned char c)
{
    if(c>='A' && c<='Z')return c-'A';
    if(c>='a' && c<='z')return c-'a'+26;
    if(c>='0' && c<='9')return c-'0'+52;
    return c=='+'?62:c=='/'?63:-1;
}

static unsigned char *music_cover_base64(const unsigned char *text,size_t size,size_t *decoded)
{
    *decoded=0;
    if(!size || size>((MUSIC_IMAGE_MAX+1024u)*4u/3u)+4u)return NULL;
    size_t n=size;
    while(n && text[n-1]=='=')--n;
    const size_t padding=size-n;
    if(padding>2 || n%4==1 || (padding && (size%4 || padding+n%4!=4)))return NULL;
    const size_t need=n/4*3+(n%4?n%4-1:0);
    if(!need || need>MUSIC_IMAGE_MAX+1024u)return NULL;
    unsigned char *data=malloc(need);
    if(!data)return NULL;
    unsigned bits=0,value=0;
    size_t out=0;
    for(size_t i=0;i<n;++i) {
        const int digit=music_b64_digit(text[i]);
        if(digit<0){free(data);return NULL;}
        value=(value<<6)|(unsigned)digit;bits+=6;
        if(bits>=8){bits-=8;data[out++]=(unsigned char)(value>>bits);}
    }
    if(out!=need || (bits && (value&((1u<<bits)-1u)))){free(data);return NULL;}
    *decoded=out;
    return data;
}

static bool music_comment_key(const unsigned char *p,size_t n,const char *key)
{
    const size_t len=strlen(key);
    if(n<=len || p[len]!='=')return false;
    for(size_t i=0;i<len;++i) {
        const unsigned char a=p[i]>='a' && p[i]<='z'?(unsigned char)(p[i]-'a'+'A'):p[i];
        if(a!=(unsigned char)key[i])return false;
    }
    return true;
}

static MusicPicture music_ogg_comments(const unsigned char *data,size_t count,unsigned char **storage)
{
    const MusicPicture none={0};
    if(count>=8 && !memcmp(data,"OpusTags",8)){data+=8;count-=8;}
    else if(count>=7 && data[0]==3 && !memcmp(data+1,"vorbis",6)){data+=7;count-=7;}
    else return none;
    if(count<8)return none;
    const uint32_t vendor=music_id3_le32(data);
    if(vendor>count-8)return none;
    data+=4+vendor;count-=4+vendor;
    const uint32_t comments=music_id3_le32(data);
    data+=4;count-=4;
    MusicPicture fallback={0};
    for(uint32_t i=0;i<comments && i<4096 && count>=4;++i) {
        const uint32_t len=music_id3_le32(data);
        data+=4;count-=4;
        if(len>count)break;
        const bool typed=music_comment_key(data,len,"METADATA_BLOCK_PICTURE");
        if(typed || (!fallback.bytes && music_comment_key(data,len,"COVERART"))) {
            const size_t key=typed?sizeof("METADATA_BLOCK_PICTURE"):sizeof("COVERART");
            size_t n=0;
            unsigned char *decoded=music_cover_base64(data+key,len-key,&n);
            if(decoded) {
                const unsigned char *p=decoded;
                size_t bytes=n;
                unsigned type=0;
                if(typed) {
                    p=NULL;bytes=0;
                    if(n>=32) {
                        const uint32_t mime=music_id3_be32(decoded+4);
                        if(mime<=n-12 && !(mime==3 && !memcmp(decoded+8,"-->",3))) {
                            const uint32_t desc=music_id3_be32(decoded+8+mime);
                            const size_t base=12u+mime;
                            if(desc<=n-base && n-base-desc>=20) {
                                const unsigned char *info=decoded+base+desc;
                                const uint32_t picture_len=music_id3_be32(info+16);
                                if(picture_len<=n-base-desc-20) {
                                    type=music_id3_be32(decoded);p=info+20;bytes=picture_len;
                                }
                            }
                        }
                    }
                }
                if(p && bytes<=MUSIC_IMAGE_MAX && music_image_supported(p,bytes) &&
                   (!fallback.bytes || type==3)) {
                    free(*storage);*storage=decoded;fallback=(MusicPicture){p,bytes};
                    if(type==3)return fallback;
                } else free(decoded);
            }
        }
        data+=len;count-=len;
    }
    return fallback;
}

/* Read just identification and comment packets, including continued pages.
 * Cover metadata is local and bounded; no online image lookups. */
static MusicPicture music_ogg_picture(FILE *file,unsigned char **storage)
{
    const MusicPicture none={0};
    if(fseek(file,0,SEEK_SET))return none;
    uint32_t stream=0;
    unsigned char *packet=NULL;
    size_t used=0,capacity=0;
    unsigned completed=0;
    MusicPicture picture={0};
    for(unsigned page=0;page<48;++page) {
        unsigned char h[27],lace[255];
        if(fread(h,1,sizeof(h),file)!=sizeof(h) || memcmp(h,"OggS",4) || h[4] ||
           fread(lace,1,h[26],file)!=h[26])break;
        const uint32_t serial=music_id3_le32(h+14);
        if(!page) {
            if(!(h[5]&2) || (h[5]&1))break;
            stream=serial;
        }
        if(serial!=stream) {
            unsigned skip=0;
            for(unsigned i=0;i<h[26];++i)skip+=lace[i];
            if(fseek(file,(long)skip,SEEK_CUR))break;
            continue;
        }
        if(!!(h[5]&1)!=!!used)break;
        for(unsigned i=0;i<h[26];++i) {
            const size_t n=lace[i];
            if(n>MUSIC_ID3_MAX-used)goto end;
            if(used+n>capacity) {
                size_t next=capacity?capacity*2:512;
                if(next<used+n)next=used+n;
                if(next>MUSIC_ID3_MAX)next=MUSIC_ID3_MAX;
                unsigned char *allocated=realloc(packet,next);
                if(!allocated)goto end;
                packet=allocated;capacity=next;
            }
            if(n && fread(packet+used,1,n,file)!=n)goto end;
            used+=n;
            if(n==255)continue;
            if(++completed==1) {
                if((used<8 || memcmp(packet,"OpusHead",8)) &&
                   (used<7 || packet[0]!=1 || memcmp(packet+1,"vorbis",6)))goto end;
            } else {
                picture=music_ogg_comments(packet,used,storage);
                goto end;
            }
            used=0;
        }
    }
end:
    free(packet);
    return picture;
}

/* On success, owner must free *storage after consuming the picture. */
static MusicPicture music_picture_file(FILE *file,unsigned char **storage)
{
    const MusicPicture none={0};
    unsigned char header[12]; size_t available=MUSIC_ID3_MAX+10;
    *storage=NULL;
    if(!file || fread(header,1,10,file)!=10)return none;
    if(!memcmp(header,"fLaC",4))return music_flac_picture(file,storage);
    if(!memcmp(header,"OggS",4))return music_ogg_picture(file,storage);
    if(!memcmp(header+4,"ftyp",4)){
        if(fseek(file,0,SEEK_END))return none;
        const long size=ftell(file);
        if(size<8 || fseek(file,0,SEEK_SET))return none;
        unsigned budget=512;
        return music_mp4_picture(file,(uint64_t)size,0,&budget,storage);
    }
    if(!memcmp(header,"RIFF",4)){
        if(fread(header+10,1,2,file)!=2 || memcmp(header+8,"WAVE",4))return none;
        const uint32_t total=music_id3_le32(header+4);
        if(total<4 || total>0x7ffffff7u)return none;
        uint32_t left=total-4u;
        bool found=false;
        for(unsigned i=0;i<128 && left>=8;++i){
            if(fread(header,1,8,file)!=8)return none;
            left-=8;
            uint32_t size=music_id3_le32(header+4);
            if(size>left || size+(size&1u)>left)return none;
            if((!memcmp(header,"id3 ",4)||!memcmp(header,"ID3 ",4)) && size>=10){
                available=size;
                found=fread(header,1,10,file)==10;
                break;
            }
            const uint32_t skip=size+(size&1u);
            if(fseek(file,(long)skip,SEEK_CUR))return none;
            left-=skip;
        }
        if(!found)return none;
    }
    if(memcmp(header,"ID3",3))return none;
    const uint32_t length=music_id3_synchsafe(header+6);
    if(length>MUSIC_ID3_MAX || length>available-10)return none;
    unsigned char *buf=malloc(length+10);
    if(!buf)return none;
    memcpy(buf,header,10);
    if(fread(buf+10,1,length,file)==length){
        MusicPicture pic=music_id3_picture(buf,length+10);
        if(pic.bytes){*storage=buf;return pic;}
    }
    free(buf);
    return none;
}

/* One source precedence for library ingestion, gallery thumbnails and every
 * player. The consumer validates decoded image dimensions and contents; a
 * broken first candidate never masks another authorized same-track cover. */
static bool music_picture_visit(const char *track,MusicPictureConsumer consume,void *context)
{
    if(!track||!*track||!consume)return false;
    FILE *f=fopen(track,"rb");
    if(f){
        unsigned char *storage=NULL;
        const MusicPicture pic=music_picture_file(f,&storage);fclose(f);
        bool accepted=pic.bytes&&consume(pic,context);free(storage);
        if(accepted)return true;
    }
    return music_sidecar_visit(track,consume,context);
}
#endif

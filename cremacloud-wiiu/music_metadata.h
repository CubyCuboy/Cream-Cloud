#pragma once
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include "music_art.h"

/* Real local metadata only. Bounded text, never fabricate artist from filename,
   never read audio samples or follow remote tags/cover links. */
typedef struct { char title[192],artist[192]; } MusicTags;
static inline size_t music_tag_cp(char *out,size_t used,uint32_t cp){
    if(cp<32u || cp==127u || cp>0x10ffffu || (cp>=0xd800&&cp<=0xdfff))return used;
    unsigned count=cp<0x80?1:cp<0x800?2:cp<0x10000?3:4;
    if(used+count>=192u)return used;
    if(count==1)out[used++]=(char)cp;
    else {for(unsigned j=count-1;j>0;--j)out[used+j]=(char)(0x80u|(cp&63u)),cp>>=6;
        out[used]=(char)((count==2?0xc0u:count==3?0xe0u:0xf0u)|cp);used+=count;}
    out[used]=0;return used;
}
static inline void music_tag_text(char out[192],const unsigned char *p,size_t n,unsigned encoding){
    if(out[0]||!p||!n||encoding>3)return;
    size_t used=0;bool le=false;out[0]=0;
    if(encoding==1){if(n<2)return;
        if(p[0]==0xff&&p[1]==0xfe)le=true;
        else if(p[0]!=0xfe||p[1]!=0xff)return;
        p+=2;n-=2;
    }
    for(size_t i=0;i<n&&used<188;){uint32_t cp=p[i++];
        if(encoding==1||encoding==2){if(i>=n)break;cp=le?cp|(uint32_t)p[i]<<8:cp<<8|p[i];++i;
            if(cp>=0xd800u&&cp<=0xdbffu&&i+1<n){uint32_t low=le?p[i]|(uint32_t)p[i+1]<<8:(uint32_t)p[i]<<8|p[i+1];
                if(low>=0xdc00u&&low<=0xdfffu){cp=0x10000u+((cp-0xd800u)<<10)+(low-0xdc00u);i+=2;}}
        }else if(encoding==3&&cp>=0x80){unsigned more;uint32_t min;
            if(cp>=0xc2&&cp<=0xdf){more=1;cp&=31;min=0x80;}
            else if(cp>=0xe0&&cp<=0xef){more=2;cp&=15;min=0x800;}
            else if(cp>=0xf0&&cp<=0xf4){more=3;cp&=7;min=0x10000;}
            else continue;
            if(n-i<more)break;bool ok=true;for(unsigned j=0;j<more;j++){unsigned q=p[i+j];if((q&0xc0)!=0x80){ok=false;break;}cp=(cp<<6)|(q&63u);}
            if(!ok)continue;i+=more;if(cp<min)continue;
        }
        if(!cp)break;if(cp=='\n'||cp=='\r'||cp=='\t')cp=' ';
        if(!used&&cp==' ')continue;
        used=music_tag_cp(out,used,cp);
    }
    while(used&&out[used-1]==' ')out[--used]=0;
}
static inline void music_tags_id3(FILE *f,long at,MusicTags *t){
    unsigned char h[10];if(at<0||fseek(f,at,SEEK_SET)||fread(h,1,10,f)!=10||memcmp(h,"ID3",3)||h[3]<2||h[3]>4||(h[5]&0x80))return;
    unsigned version=h[3];uint32_t bytes=music_id3_synchsafe(h+6);
    if(bytes>MUSIC_ID3_MAX || (version==2&&(h[5]&0x40)))return;
    if(version>2&&(h[5]&0x40)){unsigned char ext[4];if(bytes<4||fread(ext,1,4,f)!=4)return;
        uint32_t n=version==3?music_id3_be32(ext):music_id3_synchsafe(ext);
        if(version==4){if(n<4)return;n-=4;}if(n>bytes-4||fseek(f,(long)n,SEEK_CUR))return;bytes-=n+4;
    }
    const unsigned head=version==2?6:10;
    for(unsigned count=0;count<4096&&bytes>=head&&(!t->title[0]||!t->artist[0]);count++){
        unsigned char b[10];if(fread(b,1,head,f)!=head||!b[0])break;bytes-=head;
        uint32_t n=version==2?((uint32_t)b[3]<<16)|((uint32_t)b[4]<<8)|b[5]:version==3?music_id3_be32(b+4):music_id3_synchsafe(b+4);
        if(n>bytes)break;bytes-=n;
        char *out=(version==2?!memcmp(b,"TT2",3):!memcmp(b,"TIT2",4))?t->title:(version==2?!memcmp(b,"TP1",3):!memcmp(b,"TPE1",4))?t->artist:NULL;
        bool plain=version==2||(version==3?!(b[9]&0xe0):!(b[9]&0x4f));
        if(out&&plain&&n>1&&n<=65536u){unsigned char *text=malloc(n);if(!text)break;
            bool ok=fread(text,1,n,f)==n;if(ok)music_tag_text(out,text+1,n-1,text[0]);free(text);if(!ok)break;
        }else if(fseek(f,(long)n,SEEK_CUR))break;
    }
}
static inline bool music_tag_match(const unsigned char *p,size_t n,const char *name){
    size_t k=strlen(name);if(n<=k||p[k]!='=')return false;
    for(size_t i=0;i<k;i++){unsigned c=p[i];if(c>='a'&&c<='z')c-='a'-'A';if(c!=(unsigned char)name[i])return false;}return true;
}
static inline void music_tags_comments(const unsigned char *p,size_t n,MusicTags *t){
    if(n<8)return;uint32_t vendor=music_id3_le32(p);if(vendor>n-8)return;p+=4+vendor;n-=4+vendor;
    uint32_t count=music_id3_le32(p);p+=4;n-=4;if(count>10000)return;
    for(uint32_t i=0;i<count&&n>=4;i++){uint32_t len=music_id3_le32(p);p+=4;n-=4;if(len>n)break;
        if(music_tag_match(p,len,"TITLE"))music_tag_text(t->title,p+6,len-6,3);
        if(music_tag_match(p,len,"ARTIST"))music_tag_text(t->artist,p+7,len-7,3);
        if(t->title[0]&&t->artist[0])break;p+=len;n-=len;
    }
}
static inline void music_tags_flac(FILE *f,MusicTags *t){
    if(fseek(f,4,SEEK_SET))return;
    for(unsigned i=0;i<128;i++){unsigned char h[4];if(fread(h,1,4,f)!=4)break;uint32_t n=((uint32_t)h[1]<<16)|((uint32_t)h[2]<<8)|h[3];
        if((h[0]&127)==4&&n<=MUSIC_ID3_MAX){unsigned char *b=malloc(n?n:1);if(!b)break;if(fread(b,1,n,f)==n)music_tags_comments(b,n,t);free(b);break;}
        if((h[0]&128)||fseek(f,(long)n,SEEK_CUR))break;
    }
}
static inline void music_tags_ogg(FILE *f,MusicTags *t){
    if(fseek(f,0,SEEK_SET))return;uint32_t serial=0;unsigned completed=0;size_t used=0,cap=0;unsigned char *packet=NULL;
    for(unsigned page=0;page<48;page++){unsigned char h[27],lace[255];
        if(fread(h,1,27,f)!=27||memcmp(h,"OggS",4)||h[4]||fread(lace,1,h[26],f)!=h[26])break;
        const uint32_t stream=music_id3_le32(h+14);if(!page){if(!(h[5]&2)||(h[5]&1))break;serial=stream;}
        if(serial!=stream){unsigned skip=0;for(unsigned i=0;i<h[26];i++)skip+=lace[i];if(fseek(f,(long)skip,SEEK_CUR))break;continue;}
        if(!!(h[5]&1)!=!!used)break;
        for(unsigned i=0;i<h[26];i++){size_t n=lace[i];if(n>MUSIC_ID3_MAX-used)goto done;
            if(used+n>cap){size_t next=cap?cap*2:512;if(next<used+n)next=used+n;if(next>MUSIC_ID3_MAX)next=MUSIC_ID3_MAX;unsigned char *b=realloc(packet,next);if(!b)goto done;packet=b;cap=next;}
            if(n&&fread(packet+used,1,n,f)!=n)goto done;used+=n;if(n==255)continue;
            if(!completed++){if((used<8||memcmp(packet,"OpusHead",8))&&(used<7||packet[0]!=1||memcmp(packet+1,"vorbis",6)))goto done;}
            else {if(used>=8&&!memcmp(packet,"OpusTags",8))music_tags_comments(packet+8,used-8,t);
                else if(used>=7&&packet[0]==3&&!memcmp(packet+1,"vorbis",6))music_tags_comments(packet+7,used-7,t);goto done;}used=0;
        }
    }
done:free(packet);
}
static inline void music_tags_wav(FILE *f,MusicTags *t){
    if(fseek(f,12,SEEK_SET))return;for(unsigned i=0;i<128;i++){unsigned char h[8];if(fread(h,1,8,f)!=8)break;
        uint32_t size=music_id3_le32(h+4);long at=ftell(f);if(at<0||size>(uint32_t)(LONG_MAX-at-1))break;
        if((!memcmp(h,"id3 ",4)||!memcmp(h,"ID3 ",4))&&size>=10)music_tags_id3(f,at,t);
        else if(!memcmp(h,"LIST",4)&&size>=4&&size<=MUSIC_ID3_MAX){unsigned char info[4];if(fread(info,1,4,f)==4&&!memcmp(info,"INFO",4)){
            uint32_t left=size-4;while(left>=8){unsigned char b[8];if(fread(b,1,8,f)!=8)break;left-=8;uint32_t n=music_id3_le32(b+4);if(n>left||n+(n&1u)>left)break;
                char *out=!memcmp(b,"INAM",4)?t->title:!memcmp(b,"IART",4)?t->artist:NULL;
                if(out&&n<=65536){unsigned char *text=malloc(n?n:1);if(!text)break;bool ok=fread(text,1,n,f)==n;if(ok)music_tag_text(out,text,n,0);free(text);if(!ok)break;if((n&1)&&fseek(f,1,SEEK_CUR))break;}
                else if(fseek(f,(long)(n+(n&1u)),SEEK_CUR))break;left-=n+(n&1u);
            }
        }}
        if(t->title[0]&&t->artist[0])break;if(fseek(f,at+(long)size+(size&1u),SEEK_SET))break;
    }
}
/* Bounded iTunes-style text atoms; large media payloads are only sought over. */
static inline void music_tags_mp4(FILE *f,uint64_t end,unsigned depth,unsigned *budget,char *out,MusicTags *t){
    while(*budget&&depth<7){--*budget;unsigned char h[16];long at=ftell(f);
        if(at<0||(uint64_t)at>end||end-(uint64_t)at<8||fread(h,1,8,f)!=8)break;
        uint64_t n=music_id3_be32(h);unsigned header=8;
        if(n==1){if(end-(uint64_t)at<16||fread(h+8,1,8,f)!=8)break;n=((uint64_t)music_id3_be32(h+8)<<32)|music_id3_be32(h+12);header=16;}
        else if(!n)n=end-(uint64_t)at;
        if(n<header||n>end-(uint64_t)at)break;uint64_t next=(uint64_t)at+n;
        if(out&&depth==5&&!memcmp(h+4,"data",4)&&n>=header+8u&&n<=header+8u+65536u){
            unsigned char fmt[8];size_t len=(size_t)n-header-8u;if(fread(fmt,1,8,f)!=8)break;
            if(fmt[1]==0&&fmt[2]==0&&(fmt[3]==1||fmt[3]==2)){unsigned char *text=malloc(len?len:1);if(!text)break;if(fread(text,1,len,f)==len)music_tag_text(out,text,len,fmt[3]==1?3:2);free(text);}
        }else if(depth==4){
            const unsigned char *key=h+4;char *target=(key[0]==0xa9&&!memcmp(key+1,"nam",3))?t->title:(key[0]==0xa9&&!memcmp(key+1,"ART",3))?t->artist:NULL;
            if(target&&!target[0])music_tags_mp4(f,next,depth+1,budget,target,t);
        }else if(depth<4){
            static const char containers[4][5]={"moov","udta","meta","ilst"};
            if(!memcmp(h+4,containers[depth],4)){if(depth==2&&(n<header+4u||fseek(f,4,SEEK_CUR)))break;music_tags_mp4(f,next,depth+1,budget,NULL,t);}
        }
        if(t->title[0]&&t->artist[0])break;if(next>LONG_MAX||fseek(f,(long)next,SEEK_SET))break;
    }
}
static inline MusicTags music_tags_file(FILE *f){
    MusicTags t={0};unsigned char h[12];if(!f||fseek(f,0,SEEK_SET)||fread(h,1,12,f)!=12)return t;
    if(!memcmp(h,"ID3",3))music_tags_id3(f,0,&t);
    else if(!memcmp(h,"fLaC",4))music_tags_flac(f,&t);
    else if(!memcmp(h,"OggS",4))music_tags_ogg(f,&t);
    else if(!memcmp(h,"RIFF",4)&&!memcmp(h+8,"WAVE",4))music_tags_wav(f,&t);
    else if(!memcmp(h+4,"ftyp",4)&&!fseek(f,0,SEEK_END)){long n=ftell(f);unsigned budget=512;if(n>8&&!fseek(f,0,SEEK_SET))music_tags_mp4(f,(uint64_t)n,0,&budget,NULL,&t);}
    return t;
}

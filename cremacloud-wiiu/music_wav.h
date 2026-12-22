#pragma once
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>

typedef struct {long start,end;unsigned rate,channels;} MusicWav;
static unsigned wav_le16(const unsigned char *p) {return p[0]|((unsigned)p[1]<<8);}
static uint32_t wav_le32(const unsigned char *p) {return wav_le16(p)|((uint32_t)wav_le16(p+2)<<16);}
static bool music_wav_open(FILE *file,MusicWav *out)
{
    *out=(MusicWav){0};
    unsigned char head[16];
    if(fseek(file,0,SEEK_END))return false;
    long size=ftell(file);
    if(size<44 || fseek(file,0,SEEK_SET) || fread(head,1,12,file)!=12 ||
        memcmp(head,"RIFF",4) || memcmp(head+8,"WAVE",4))return false;
    long offset=12;
    for(unsigned i=0;i<256 && offset<=size-8;++i) {
        if(fseek(file,offset,SEEK_SET) || fread(head,1,8,file)!=8)return false;
        const uint32_t bytes=wav_le32(head+4);
        if(bytes>(uint64_t)(size-offset-8))return false;
        long start=offset+8;
        if(!memcmp(head,"fmt ",4)) {
            if(bytes<16 || fread(head,1,16,file)!=16)return false;
            unsigned channels=wav_le16(head+2),rate=wav_le32(head+4);
            if(wav_le16(head)!=1 || wav_le16(head+14)!=16 || channels<1 || channels>2 ||
               wav_le16(head+12)!=channels*2 || rate<8000 || rate>96000)return false;
            out->rate=rate;out->channels=channels;
        } else if(!memcmp(head,"data",4) && out->rate) {
            if(bytes<out->channels*2 || bytes%(out->channels*2))return false;
            out->start=start;out->end=start+(long)bytes;
            return fseek(file,start,SEEK_SET)==0;
        }
        if((uint64_t)bytes+(bytes&1)>(uint64_t)(size-start))return false;
        offset=start+(long)bytes+(bytes&1);
    }
    return false;
}

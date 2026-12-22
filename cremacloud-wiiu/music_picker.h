#ifndef CREAM_MUSIC_PICKER_H
#define CREAM_MUSIC_PICKER_H
#include "localization.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef enum { MUSIC_PICK_FOLDER, MUSIC_PICK_MP3, MUSIC_PICK_WAV, MUSIC_PICK_OPUS,
               MUSIC_PICK_OGG, MUSIC_PICK_AAC, MUSIC_PICK_M4A, MUSIC_PICK_FLAC } MusicPickerKind;

static inline bool music_picker_converts(MusicPickerKind kind)
{
    return kind>=MUSIC_PICK_OPUS && kind<=MUSIC_PICK_FLAC;
}
static inline CcTextId music_picker_kind_text(MusicPickerKind kind)
{
    switch(kind){
    case MUSIC_PICK_FOLDER:return CC_TX_FOLDER_0274;
    case MUSIC_PICK_MP3:return CC_TX_MP3_1273;
    case MUSIC_PICK_WAV:return CC_TX_WAV_PCM_1274;
    case MUSIC_PICK_OPUS:return CC_TX_OPUS_TO_WAV_1268;
    case MUSIC_PICK_OGG:return CC_TX_OGG_TO_WAV_1269;
    case MUSIC_PICK_AAC:return CC_TX_AAC_TO_WAV_1270;
    case MUSIC_PICK_M4A:return CC_TX_M4A_TO_WAV_1271;
    case MUSIC_PICK_FLAC:return CC_TX_FLAC_TO_WAV_1272;
    default:return CC_TX_EMPTY;
    }
}

static bool music_picker_component(const char *name)
{
    return *name && name[0]!='.' && !strpbrk(name,"/\\:\r\n");
}
static bool music_picker_path(char *dst,size_t cap,const char *parent,const char *name)
{
    if(!music_picker_component(name) || parent[0]!='/')return false;
    int n=snprintf(dst,cap,"%s%s%s",parent,parent[1]?"/":"",name);
    return n>0 && (size_t)n<cap;
}
static bool music_picker_ascend(char *path)
{
    if(path[0]!='/' || !path[1])return false;
    char *last=strrchr(path,'/');
    if(last==path)path[1]=0;
    else *last=0;
    return true;
}
static const char *music_picker_display_name(const char *name,bool inbox)
{
    if(inbox){
        size_t n=strspn(name,"0123456789abcdefABCDEF");
        if((n==16 || n==64) && name[n]=='_' && name[n+1])return name+n+1;
    }
    return name;
}
#endif

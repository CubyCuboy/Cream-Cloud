#pragma once
/* Legacy library copies may predate persisted cover metadata. Names below
 * only narrow the local received-media search. An image can be reused only
 * after the underlying audio is verified, not from a similar title. */
#include "cream_paths.h"
#include "music_picker.h"
#include "music_wav.h"
#include <sys/stat.h>
#include <errno.h>

static bool album_regular(const char *path,struct stat *st)
{
    return !stat(path,st)&&S_ISREG(st->st_mode)&&st->st_size>0;
}
static bool album_exact_bytes(FILE *a,FILE *b,uint64_t length,const atomic_bool *cancel)
{
    if(length>128u*1024u*1024u||fseek(a,0,SEEK_SET)||fseek(b,0,SEEK_SET))return false;
    unsigned char x[8192],y[8192];
    while(length&&!atomic_load(cancel)){
        size_t n=length<sizeof(x)?(size_t)length:sizeof(x);
        if(fread(x,1,n,a)!=n||fread(y,1,n,b)!=n||memcmp(x,y,n))return false;
        length-=n;
    }
    return !length&&!atomic_load(cancel);
}
static MusicPickerKind album_compressed_kind(const char *name)
{
    const char *ext=strrchr(name,'.');
    if(!ext)return MUSIC_PICK_FOLDER;
    if(!strcasecmp(ext,".opus"))return MUSIC_PICK_OPUS;
    if(!strcasecmp(ext,".ogg")||!strcasecmp(ext,".oga"))return MUSIC_PICK_OGG;
    if(!strcasecmp(ext,".m4a"))return MUSIC_PICK_M4A;
    if(!strcasecmp(ext,".aac"))return MUSIC_PICK_AAC;
    if(!strcasecmp(ext,".flac"))return MUSIC_PICK_FLAC;
    return MUSIC_PICK_FOLDER;
}
static bool album_music_filename(const char *name)
{
    const char *ext=strrchr(name,'.');
    return ext&&(!strcasecmp(ext,".mp3")||!strcasecmp(ext,".wav")||music_picker_converts(album_compressed_kind(name)));
}
static bool album_verified_source(const char *source,const char *track,const atomic_bool *cancel)
{
    struct stat a,b;
    if(atomic_load(cancel)||!album_regular(source,&a)||!album_regular(track,&b))return false;
    FILE *left=fopen(source,"rb"),*right=fopen(track,"rb");
    if(!left||!right){if(left)fclose(left);if(right)fclose(right);return false;}
    bool same=a.st_size==b.st_size&&album_exact_bytes(left,right,(uint64_t)a.st_size,cancel);
#ifdef CREAM_VIDEO_AUDIO
    const char *target_ext=strrchr(track,'.');
    MusicPickerKind kind=album_compressed_kind(source);
    if(!same&&!atomic_load(cancel)&&target_ext&&!strcasecmp(target_ext,".wav")&&music_picker_converts(kind))
        same=music_convert_matches(left,right,kind,cancel);
#endif
    fclose(left);fclose(right);
    /* Reject concurrent file replacement between verification and lookup. */
    struct stat after_a,after_b;
    return same&&!atomic_load(cancel)&&album_regular(source,&after_a)&&album_regular(track,&after_b)&&
        a.st_size==after_a.st_size&&a.st_mtime==after_a.st_mtime&&
        b.st_size==after_b.st_size&&b.st_mtime==after_b.st_mtime;
}
static bool album_same_stem(const char *library,const char *received)
{
    const char *slash=strrchr(library,'/');const char *base=slash?slash+1:library;
    received=music_picker_display_name(received,true);
    const char *a=strrchr(base,'.'),*b=strrchr(received,'.');
    if(!a||!b)return false;
    size_t len=(size_t)(a-base),n=(size_t)(b-received);
    /* First accept the literal name; a known import collision suffix may
     * have been appended, and long imported names may have been truncated. */
    for(unsigned pass=0;pass<2;++pass){
        if((len==n||((len==142||len==145)&&len<n))&&!strncasecmp(base,received,len))return true;
        if(pass||len<5||base[len-1]!=')')break;
        size_t k=len-2;while(k&&base[k]>='0'&&base[k]<='9')--k;
        if(k<1||base[k]!='('||base[k-1]!=' '||len-2==k)break;
        len=k-1;
    }
    return false;
}
static bool album_from_library(const char *path,const char *mount)
{
    char prefix[384];
    int n=snprintf(prefix,sizeof(prefix),"%s" CREAM_CONFIG_DIR "/music/",mount);
    return *mount&&n>0&&(size_t)n<sizeof(prefix)&&!strncmp(path,prefix,(size_t)n)&&
        music_picker_component(path+n);
}

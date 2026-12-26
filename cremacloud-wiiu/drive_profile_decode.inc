/* Reuse this TU's JPEG/PNG-only decoder (no mutable failure strings). Never
 * render or retain the remote compressed file. A center crop without stretch. */
#include "drive_profile_cache.h"
bool drive_profile_decode(const unsigned char *src,size_t bytes,unsigned char out[DP_BYTES],unsigned *native_side){
    *native_side=0;
    static const unsigned char png[]={137,80,78,71,13,10,26,10};
    if(!src || bytes<8 || bytes>DP_INPUT_LIMIT ||
       (memcmp(src,png,8)!=0 && !(src[0]==255&&src[1]==216&&src[2]==255)))return false;
    int w,h,channels;
    if(!stbi_info_from_memory(src,(int)bytes,&w,&h,&channels)||w<1||h<1||w>DP_IMAGE_MAX||h>DP_IMAGE_MAX)return false;
    unsigned char *p=stbi_load_from_memory(src,(int)bytes,&w,&h,&channels,4);
    if(!p)return false;
    const int side=w<h?w:h,ox=(w-side)/2,oy=(h-side)/2;
    /* Crop once in-place, preserve source dimensions below the cache limit,
       and use alpha-aware area filtering only to reduce larger portraits. */
    if(w!=h)for(int y=0;y<side;++y)memmove(p+(size_t)y*side*4,p+((size_t)(oy+y)*w+ox)*4,(size_t)side*4);
    unsigned reduced=(unsigned)side>DP_SIDE?DP_SIDE:(unsigned)side;
    if(side==(int)reduced)memcpy(out,p,(size_t)reduced*reduced*4);
    else cloud_mii_resample(p,(unsigned)side,(unsigned)side,out,reduced,reduced);
    stbi_image_free(p);if(!cloud_mii_visible(out,(size_t)reduced*reduced*4))return false;
    *native_side=reduced;return true;
}

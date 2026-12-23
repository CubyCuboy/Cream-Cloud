/* Reuse this TU's JPEG/PNG-only decoder (no mutable failure strings). Never
 * render or retain the remote compressed file. A center crop without stretch. */
#include "drive_profile_cache.h"
bool drive_profile_decode(const unsigned char *src,size_t bytes,unsigned char out[DP_BYTES]){
    static const unsigned char png[]={137,80,78,71,13,10,26,10};
    if(!src || bytes<8 || bytes>DP_INPUT_LIMIT ||
       (memcmp(src,png,8)!=0 && !(src[0]==255&&src[1]==216&&src[2]==255)))return false;
    int w,h,channels;
    if(!stbi_info_from_memory(src,(int)bytes,&w,&h,&channels)||w<1||h<1||w>DP_IMAGE_MAX||h>DP_IMAGE_MAX)return false;
    unsigned char *p=stbi_load_from_memory(src,(int)bytes,&w,&h,&channels,4);
    if(!p)return false;
    const int side=w<h?w:h,ox=(w-side)/2,oy=(h-side)/2;
    for(int y=0;y<DP_SIDE;++y)for(int x=0;x<DP_SIDE;++x){
        int xx=ox+(2*x+1)*side/(2*DP_SIDE), yy=oy+(2*y+1)*side/(2*DP_SIDE);
        memcpy(out+4*(DP_SIDE*y+x),p+4*(w*yy+xx),4);
    }
    stbi_image_free(p);return true;
}

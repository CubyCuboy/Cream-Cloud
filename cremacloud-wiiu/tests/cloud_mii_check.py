import os, shutil, subprocess, tempfile, hashlib, base64
from pathlib import Path
root=Path(__file__).resolve().parents[1]
source=r'''
#include "cloud_mii.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    uint8_t rgba[CLOUD_MII_BYTES],decoded[CLOUD_MII_BYTES];
    char base[CLOUD_MII_BASE64+1];
    for(unsigned i=0;i<CLOUD_MII_BYTES;++i)rgba[i]=i%4==3?255:i%256;
    assert(cloud_mii_profile("80000001")&&cloud_mii_profile("8ABCDEF1"));
    assert(!cloud_mii_profile("00000001")&&!cloud_mii_profile("8000000Z"));
    assert(cloud_mii_opaque(rgba));
    cloud_mii_base64(rgba,base);
    assert(cloud_mii_decode(base,decoded)&&!memcmp(rgba,decoded,sizeof(rgba)));
    puts(base);
    base[CLOUD_MII_BASE64-2]='A';assert(!cloud_mii_decode(base,decoded));
    cloud_mii_base64(rgba,base);base[CLOUD_MII_BASE64-3]='B';assert(!cloud_mii_decode(base,decoded));
    cloud_mii_base64(rgba,base);base[8]='#';assert(!cloud_mii_decode(base,decoded));
    memset(rgba,0,sizeof(rgba));cloud_mii_base64(rgba,base);
    assert(!cloud_mii_decode(base,decoded));
    // Both canonical padding variants and a no-padding compressed payload.
    uint8_t bytes[7]={1,2,3,4,5,6,7}, round[7]; char encoded[17];
    for(size_t n=1;n<=sizeof(bytes);++n){
        cloud_mii_encode_bytes(bytes,n,encoded);
        assert(cloud_mii_decode_bytes(encoded,round,n)&&!memcmp(bytes,round,n));
        encoded[1]='#';assert(!cloud_mii_decode_bytes(encoded,round,n));
    }
    // Premultiplied area coverage: one red opaque and one invisible blue.
    uint8_t pair[]={255,0,0,255,0,0,255,0},sample[4];
    cloud_mii_resample(pair,2,1,sample,1,1);
    assert(sample[0]==255&&sample[1]==0&&sample[2]==0&&sample[3]==128);
    uint8_t enlarged[4*4*4];
    cloud_mii_resample(pair,2,1,enlarged,4,4);
    assert(enlarged[4]==255&&enlarged[6]==0&&enlarged[7]>0&&enlarged[7]<255);
    // Original 2x1 raster remains 2x2 with transparent padding, not 96px.
    CloudMiiRaster raster={0};
    assert(cloud_mii_make_square(pair,2,1,&raster)&&raster.side==2);
    assert(raster.rgba[0]==255&&raster.rgba[3]==255&&raster.rgba[11]==0);
    // Retain true high-resolution line phase past the old 32-pixel bottleneck.
    uint8_t high[96*96*4],legacy[CLOUD_MII_BYTES],fine[44*44*4],coarse[44*44*4];
    for(size_t i=0;i<96*96;++i){
        uint8_t tone=((i%96)%3==0)?255:0;
        high[i*4]=high[i*4+1]=high[i*4+2]=tone;high[i*4+3]=255;
    }
    cloud_mii_resample(high,96,96,legacy,32,32);
    cloud_mii_resample(high,96,96,fine,44,44);
    cloud_mii_resample(legacy,32,32,coarse,44,44);
    assert(memcmp(fine,coarse,sizeof(fine)));
    CloudMii portraits={0};portraits.valid=true;cloud_mii_prepare(&portraits,high,96);
    assert(sizeof(portraits.tile)==40*40*4&&sizeof(portraits.detail)==44*44*4&&sizeof(portraits.inspect)==76*76*4);
    assert(cloud_mii_picture(&portraits,40)==portraits.tile&&cloud_mii_picture(&portraits,44)==portraits.detail&&cloud_mii_picture(&portraits,76)==portraits.inspect);
    uint8_t larger[76*76*4];cloud_mii_resample(legacy,32,32,larger,76,76);assert(memcmp(larger,portraits.inspect,sizeof(larger)));
}
'''
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp); (tmp/"test.c").write_text(source,encoding="utf8")
    exe=tmp/("check.exe" if os.name=="nt" else "check")
    if shutil.which("cl"):
        cmd=["cl","/nologo","/std:c11","/I"+str(root),"test.c","/Fe:"+str(exe)]
    else:
        cmd=["cc","-std=c11","-I"+str(root),"test.c","-o",str(exe)]
    subprocess.run(cmd,cwd=tmp,check=True)
    output=subprocess.check_output([str(exe)],cwd=tmp,text=True).strip()
    rgba=bytes(255 if i%4==3 else i%256 for i in range(4096))
    assert output==base64.b64encode(rgba).decode()
drive=(root/"drive.c").read_text(encoding="utf8")
ui=(root/"ui.c").read_text(encoding="utf8")
saves=(root/"saves.c").read_text(encoding="utf8")
assert "response.size==bytes&&cloud_record_text_valid" in drive
assert 'cloud_mii_hash(out->rgba,CLOUD_MII_BYTES,expected)&&!strcmp(digest,expected)' in drive
assert 'if(!strcmp(kind,"account")&&console_upload.account)' in drive and 'if(console_upload.count==1)' in drive
assert 'strlen(body)>8192' in drive and 'drive_cloud_mii' in ui
assert 'act_id(slot)==id' in saves
assert 'cloud_mii_prepare(out,high->rgba,high->side)' in drive and 'cloud_mii_prepare(out,out->rgba,CLOUD_MII_SIDE)' in drive
assert 'drive_cloud_mii(i,40)' in ui and 'drive_cloud_mii(i,76)' in ui
assert 'else if(drive_cloud_account_pack(i))action_icon' in ui
print("Native account avatar: strict Base64, source resolution, alpha-aware filtering and hidden marker integration passed.")

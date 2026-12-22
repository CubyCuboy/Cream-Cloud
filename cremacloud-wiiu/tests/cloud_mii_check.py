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
assert 'cloud_mii_hash(out->rgba,expected)&&!strcmp(digest,expected)' in drive
assert 'console_upload.account&&console_upload.count==1' in drive
assert 'strlen(body)>8192' in drive and 'drive_cloud_mii' in ui
assert 'act_id(slot)==id' in saves
print("Native account avatar bounded RGBA, strict Base64 and hidden marker integration passed.")

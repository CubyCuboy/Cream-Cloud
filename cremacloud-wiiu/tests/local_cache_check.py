"""Run the portable Wii U storage / Internet history cache against temporary files."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = r"""
#include "local_cache.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void write(const char *path,const char *text)
{
    FILE *f=fopen(path,"wb");
    assert(f);
    assert(fputs(text,f)>=0);
    assert(fclose(f)==0);
}
int main(void)
{
    const char *path="storage.txt";
    CcStorageSnapshot snap={.total=238040319000,.free=120402522353,.date=1784335300,
                            .categories={0,100000,20000,1020202,9102090,20000001,43925}};
    CcStorageSnapshot read={0};
    assert(!cc_storage_load(path,&read));
    assert(cc_storage_save(path,&snap));
    assert(cc_storage_load(path,&read) && read.date==snap.date && read.total==snap.total && read.free==snap.free);
    assert(!memcmp(read.categories,snap.categories,sizeof(snap.categories)));
    assert(rename(path,"storage.txt.previous")==0);
    write(path,"CC-SD-1 123 612");
    assert(cc_storage_load(path,&read) && read.free==snap.free);
    snap.free=234402522353;
    snap.date++;
    assert(cc_storage_save(path,&snap));
    assert(cc_storage_load(path,&read) && read.date==snap.date && read.free==snap.free);
    snap.categories[1]=snap.total+1;
    assert(!cc_storage_save(path,&snap));
    assert(cc_storage_load(path,&read) && read.categories[1]==100000);

    const unsigned char a[]="Local Home 1", b[]="Other house";
    uint64_t home=cc_network_key(1,1,a,sizeof(a)-1,0xc0a80001,0xffffff00);
    uint64_t other=cc_network_key(1,2,b,sizeof(b)-1,0xc0a80001,0xffffff00);
    assert(home && other && home!=other);
    assert(home==cc_network_key(1,1,a,sizeof(a)-1,0xc0a80001,0xffffff00));
    assert(home!=cc_network_key(1,1,b,sizeof(b)-1,0xc0a80001,0xffffff00));
    assert(home!=cc_network_key(1,2,a,sizeof(a)-1,0xc0a80001,0xffffff00));
    assert(home!=cc_network_key(1,1,a,sizeof(a)-1,0xc0a80101,0xffffff00));
    assert(!cc_network_key(1,0,NULL,0,0,0));
    assert(!cc_network_key(2,0,NULL,0,0xc0a80001,0xffffff00));
    CcSpeedHistory history={0};
    assert(cc_speed_record(&history,(CcSpeedSample){home,1784335300,1,1,19,52400,8100}));
    assert(cc_speed_record(&history,(CcSpeedSample){other,1784335400,1,2,109,34200,2100}));
    assert(cc_speed_record(&history,(CcSpeedSample){home,1784335500,1,1,18,54000,9000}));
    assert(history.count==2 && history.entries[0].key==home && history.entries[1].key==other);
    assert(cc_speed_save("test-speed.txt",&history));
    CcSpeedHistory reload={0};
    assert(cc_speed_load("test-speed.txt",&reload));
    assert(reload.count==2 && reload.entries[0].download_kbps==54000 && reload.entries[1].latency_ms==109);
    assert(rename("test-speed.txt","test-speed.txt.previous")==0);
    write("test-speed.txt","CC-VELOCIDAD-1 3\n1 2");
    assert(cc_speed_load("test-speed.txt",&reload) && reload.count==2);
    assert(!cc_speed_record(&reload,(CcSpeedSample){135,0,1,1,90000,1,1}));
    for (unsigned i=1;i<=50;++i)assert(cc_speed_record(&history,(CcSpeedSample){i,99,1,1,20,30,40}));
    assert(history.count==CC_SPEED_SAVED_MAX);
    assert(history.entries[0].key==50 && history.entries[CC_SPEED_SAVED_MAX-1].key==39);
    assert(cc_speed_save("test-speed.txt",&history));
    assert(cc_speed_load("test-speed.txt",&reload) && reload.count==CC_SPEED_SAVED_MAX);
    puts("Storage and Wi-Fi histories persist, replace and recover correctly.");
    return 0;
}
"""

with tempfile.TemporaryDirectory(prefix="cream-local-cache-") as path:
    tmp = Path(path)
    test = tmp / "test.c"
    test.write_text(source, encoding="utf-8")
    only = str(root / "local_cache.c")
    exe = tmp / ("check.exe" if os.name == "nt" else "check")
    if os.name == "nt" and shutil.which("cl"):
        cmd=["cl", "/nologo", "/std:c11", "/W4", "/utf-8", "/I" + str(root), str(test), only, "/Fe:" + str(exe)]
    else:
        cmd=[os.environ.get("CC","cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(root), str(test), only, "-o", str(exe)]
    subprocess.run(cmd, cwd=tmp, check=True)
    subprocess.run([str(exe)], cwd=tmp, check=True)
    saved = (tmp / "test-speed.txt").read_text(encoding="ascii")
    assert "Local Home" not in saved and "Other house" not in saved and "192.168" not in saved

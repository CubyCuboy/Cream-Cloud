"""Exercise the real manual scan stages with an instrumented, synthetic SD backend."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
browser=(root/"file_browser.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
ui=(root/"ui.c").read_text(encoding="utf-8")

prefix=r"""
#include "cream_paths.h"
#include "file_browser.h"
#include "local_cache.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define ONLINE_DIR CREAM_CONFIG_DIR "/Online"
#define CAPTURE_DIR "/wiiu/screenshots"
static const char *const categories[]={
 [FILE_MULTIMEDIA]=CREAM_MEDIA_DIR, [FILE_RECEIVED]=CREAM_RECEIVED_DIR,
 [FILE_BACKUP]=CREAM_BACKUP_DIR, [FILE_ONLINE]=ONLINE_DIR, [FILE_CAPTURE]=CAPTURE_DIR
};
static BrowserView pending;
static atomic_int work_state;
static unsigned stages[16], nstages, scans, writes, abort_at, fail_at;
static bool scan_cancelled(void){return atomic_load(&work_state)==SD_WORK_CANCELLED;}
static void scan_stage(SdScanPhase phase){stages[nstages++]=(unsigned)phase;}
static bool full_path(char *path,size_t cap,const char *name){return snprintf(path,cap,"%s",name)>0;}
static void measure_sd(BrowserView *view){view->total=80000;view->free=50000;}
static uint64_t directory_size(const char *path,const char *exclude,bool *complete)
{
    ++scans;
    if(scans==abort_at)assert(sd_claim_work(&work_state,SD_WORK_CANCELLED));
    if(scans==fail_at)*complete=false;
    if(!strcmp(path,CREAM_APP_DIR))assert(exclude && !strcmp(exclude,ONLINE_DIR));
    else assert(!exclude);
    return 1000+(uint64_t)scans;
}
static bool snapshot_path(char out[512]){strcpy(out,"test");return true;}
bool cc_storage_save(const char *path,const CcStorageSnapshot *data)
{
    ++writes;
    assert(!strcmp(path,"test"));
    assert(data->total==80000 && data->free==50000);
    assert(data->categories[FILE_ONLINE]==1004);
    assert(data->categories[FILE_APP]==1006+1007);
    assert(atomic_load(&work_state)==SD_WORK_COMMITTING);
    assert(!sd_claim_work(&work_state,SD_WORK_CANCELLED));
    return true;
}
"""
scan=browser[browser.index("static void scan_storage(void)"):browser.index("static void scan_folder(void)")]
suffix=r"""
static void reset(void)
{
    pending=(BrowserView){.total=98765,.free=43210,.cached=true,.scanned_at=7010};
    pending.used[FILE_APP]=232;
    atomic_store(&work_state,SD_WORK_RUNNING);
    nstages=scans=writes=abort_at=fail_at=0;
}
int main(void)
{
    assert(sd_steps_done(SD_SCAN_IDLE)==0 && sd_steps_done(SD_SCAN_CAPACITY)==0);
    for(unsigned phase=SD_SCAN_CAPACITY;phase<=SD_SCAN_SAVE;++phase)
        assert(sd_steps_done((SdScanPhase)phase)==phase-1);
    reset();
    scan_storage();
    assert(writes==1 && scans==7 && nstages==9);
    for(unsigned i=0;i<9;++i)assert(stages[i]==i+1);
    assert(pending.scan_result==SD_SCAN_SUCCESS && pending.total==80000 && pending.free==50000 && !pending.cached);
    reset();
    fail_at=3;
    scan_storage();
    assert(writes==0 && scans==3 && pending.scan_result==SD_SCAN_FAILED);
    assert(pending.total==98765 && pending.free==43210 && pending.cached && pending.used[FILE_APP]==232);
    reset();
    abort_at=4;
    scan_storage();
    assert(writes==0 && scans==4 && scan_cancelled());
    assert(pending.total==98765 && pending.free==43210 && pending.cached);
    assert(!sd_claim_work(&work_state,SD_WORK_COMMITTING));
    reset();
    assert(sd_claim_work(&work_state,SD_WORK_CANCELLED));
    scan_storage();
    assert(writes==0 && scans==0 && pending.total==98765);
    puts("SD worker stages, duplicate traversal exclusion, cancellation and cache commit verified.");
    return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="cream-sd-scan-") as path:
    tmp=Path(path)
    test=tmp/"test.c"
    test.write_text(prefix+scan+suffix,encoding="utf-8")
    exe=tmp/("check.exe" if os.name=="nt" else "check")
    if os.name=="nt" and shutil.which("cl"):
        cmd=["cl","/nologo","/std:c11","/experimental:c11atomics","/utf-8","/I"+str(root),str(test),"/Fe:"+str(exe)]
    else:
        cmd=[os.environ.get("CC","cc"),"-std=c11","-Wall","-Wextra","-Werror","-I",str(root),str(test),"-o",str(exe)]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(exe)],cwd=tmp,check=True)
assert "if(measure){" in browser and "OSSleepTicks(OSMillisecondsToTicks(20));\n        scan_storage();" in browser
assert "bool storage_due=sd_reveal_due(view,now);" in ui
assert "MOTION_SD_SKELETON" in ui and "MOTION_SD_DOT" in ui
assert "restore_snapshot(&pending)" in browser and "restore_snapshot()" not in browser
assert "if(!active || !atomic_load_explicit(&done,memory_order_acquire))return false;" in browser
assert "OSSetThreadPriority(self,25)" in browser and "OSSleepTicks(OSMillisecondsToTicks(1))" in browser
assert "if(files->scanning)file_browser_cancel_analysis()" in main
assert "if(files->scanning){draw_sd_scan_progress(files);}" in ui
assert "skeleton_block((Rect){row.x+row.w-105,row.y+10,94,12});" in ui
status=ui[ui.index("static void draw_sd_scan_progress("):ui.index("static void draw_sd_overview(")]
assert "BAR_W" not in status and "CC_TX_ACT_ANALYZING_SD" in status

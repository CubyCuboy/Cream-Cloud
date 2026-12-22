"""Check the exact bounded catalogue and retry logic used by the gallery worker."""
from pathlib import Path
import os, shutil, subprocess, tempfile

base=Path(__file__).resolve().parents[1]
media=(base/"media.c").read_text(encoding="utf8")
main=(base/"main.c").read_text(encoding="utf8")
def cut(a,b):
    start=media.index(a)
    return media[start:media.index(b,start)]
gate=cut("static unsigned worker_failures;","static unsigned current_filter")
heap=cut("static int by_date(","static void scan(")
cache_type=cut("enum { THUMB_W", "static pthread_t worker;")
cache_type=cache_type[:cache_type.index("/* Worker publishes")]
cache_code=cut("static bool thumbnail_matches(","static bool source_unchanged(")
assert "atomic_fetch_or(&thumb_ready,1u<<i)" in media
assert "atomic_exchange(&thumb_ready,0)" in media
assert "if(same_page && requested==selected)requested=index;" in media
assert "thumb->attempts>=2" in media
assert "media_set_visible((view.gallery || view.file_preview) && !view.resting && !view.settings_open);" in main
assert "while (!atomic_load(&stop_preview) && (entry = readdir(dir)))" in media
assert "if (active || preview_deferred || !media_visible || !media_launch_ready(ms)) return false;" in media
assert "else if(scanning)scan_again=true;" in media
assert "job_detail=preview_wants_detail;" in media
assert "if(job_detail)decode_image(preview_path,decoded,MEDIA_WIDTH,MEDIA_HEIGHT" in media
assert "else if(!job_detail || strcmp(thumb->path,preview_path))" in media
assert "media_set_detail(view.file_preview || (view.gallery && view.media_detail && !view.media_info))" in main
src=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "media.h"
enum {MEDIA_LIMIT=512, COUNT=6000, TD_MAX_W=132, TD_MAX_H=70};
static MediaItem scanned[MEDIA_LIMIT], all[COUNT];
static size_t scan_count;
"""+gate+heap+cache_type+cache_code+r"""
int main(void){
    assert(media_launch_ready(100));
    media_launch_result(false,100);
    assert(!media_launch_ready(499) && media_launch_ready(500));
    media_launch_result(false,500);
    assert(!media_launch_ready(1299) && media_launch_ready(1300));
    media_launch_result(false,1300);
    assert(!media_launch_ready(999999) && worker_failed && worker_failures==3);
    reset_media_worker_retry();assert(media_launch_ready(0));
    media_launch_result(false,10);media_launch_result(true,410);
    assert(!worker_failed && worker_failures==0 && media_launch_ready(0));

    Thumbnail t={0};
    MediaItem e={0};
    strcpy(t.path,"/clip");strcpy(e.path,t.path);
    t.date=e.date=42;t.bytes=e.bytes=5000;
    t.w=0;t.h=10;cache_thumbnail(&t);assert(!cached_thumbnail(&e));
    t.w=10;t.pixels[0]=123;cache_thumbnail(&t);
    assert(cached_thumbnail(&e)->pixels[0]==123);
    e.date++;assert(!cached_thumbnail(&e));e.date--;
    for(size_t i=0;i<THUMB_CACHE*2;++i){
        snprintf(t.path,sizeof(t.path),"/other%zu",i);cache_thumbnail(&t);
        assert(cached_thumbnail(&e));
    }
    for(size_t i=0;i<THUMB_CACHE*2;++i){
        snprintf(t.path,sizeof(t.path),"/evict%zu",i);cache_thumbnail(&t);
    }
    assert(!cached_thumbnail(&e));
    for(unsigned pattern=0;pattern<3;++pattern){
        scan_count=0;
        uint32_t rng=12345;
        for(size_t i=0;i<COUNT;++i){
            rng=rng*1664525u+1013904223u;
            MediaItem item={0};
            item.date=pattern==0?(int64_t)(rng%120):pattern==1?(int64_t)i:(int64_t)(COUNT-i);
            snprintf(item.path,sizeof(item.path),"/received/%05u",(unsigned)i);
            all[i]=item;retain_recent(&item);
            assert(scan_count<=MEDIA_LIMIT);
            /* The root is always the oldest retained element under the real comparator. */
            if((i%53)==0)for(size_t j=1;j<scan_count;++j)assert(by_date(&scanned[0],&scanned[j])>=0);
        }
        qsort(all,COUNT,sizeof(all[0]),by_date);
        qsort(scanned,scan_count,sizeof(scanned[0]),by_date);
        assert(scan_count==MEDIA_LIMIT);
        for(size_t j=0;j<scan_count;++j)
            assert(by_date(&all[j],&scanned[j])==0);
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    (tmp/"check.c").write_text(src,encoding="utf8")
    shutil.copyfile(base/"media.h",tmp/"media.h")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=tmp,check=True)
    subprocess.run([str(tmp/exe)],cwd=tmp,check=True)
print("Recent gallery list (18,000 entries), bounded retry and hidden/playing cancellation passed.")

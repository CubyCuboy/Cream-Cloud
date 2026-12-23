"""Decimal byte display is adaptive, bounded and uses byte notation."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
compiler=shutil.which("cl")

code=r"""
#include <assert.h>
#include <string.h>
#include "display_bytes.h"
static void eq(uint64_t n,const char *expected) {
    char out[32]; cream_display_bytes(out,sizeof out,n); assert(!strcmp(out,expected));
}
int main(void) {
    eq(0,"0 B"); eq(999,"999 B"); eq(1000,"1.0 KB"); eq(1500,"1.5 KB");
    eq(999999,"999.9 KB"); eq(1000000,"1.0 MB");
    eq(1234567890ULL,"1.2 GB"); eq(1000000000000ULL,"1.0 TB");
    eq(UINT64_MAX,"18.4 EB");
    char small[4]; cream_display_bytes(small,sizeof small,1234567);
    assert(small[3]==0);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    shutil.copy(root/"display_bytes.h",p/"display_bytes.h")
    (p/"test.c").write_text(code,encoding="ascii")
    cmd=[compiler,"/nologo","/std:c11","test.c","/Fe:test.exe"] if compiler else ["cc","-std=c11","test.c","-o","test.exe"]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/"test.exe")],cwd=p,check=True)
assert 'cream_display_bytes(out, capacity, bytes)' in (root/"file_browser.c").read_text(encoding="utf8")
print("Adaptive decimal byte units, maximum uint64 and truncated buffer passed")

"""Native scope canonicalization and bounded archive-name lookup; synthetic ZIPs only."""
from pathlib import Path
import tempfile, subprocess, shutil, zipfile
root=Path(__file__).resolve().parents[1]
scan=(root/"lan_slot_scan.inc").read_text("utf8")
scan=scan[:scan.index("static bool slot_zip_scope")]
code=r"""
#include "lan_slot_scope.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
"""+scan+r"""
int main(int argc,char**argv){
    assert(argc==3);CcSlotScope scope={.kind=CC_SLOT_GAME,.title=0x0005000012345678ULL};char text[CC_SLOT_TEXT_CAP];
    assert(cc_slot_add(&scope,0x80000002));assert(cc_slot_add(&scope,0));assert(cc_slot_add(&scope,0x80000002));
    assert(scope.count==2&&cc_lan_slot_text(&scope,text));
    assert(!strcmp(text,"CC_SLOT_V1|G|0005000012345678|0|00000000,80000002"));
    assert(slot_account_zip(argv[1],&scope)&&cc_lan_slot_text(&scope,text));
    assert(!strcmp(text,"CC_SLOT_V1|A|0000000000000000|0|80000002"));
    assert(!slot_account_zip(argv[2],&scope));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/"check.c").write_text(code)
    for name,files in [("valid.zip",["creamcloud-account.json","mlc01/usr/save/system/act/80000002/account.dat"]),("invalid.zip",["creamcloud-account.json","mlc01/usr/save/system/act/80000002/account.dat","otp.bin"])]:
        with zipfile.ZipFile(p/name,"w") as z:
            for f in files:z.writestr(f,"synthetic")
    exe=p/"check.exe"
    if shutil.which("cl"):subprocess.run(["cl","/nologo","/std:c11",f"/I{root}",str(p/"check.c"),f"/Fe{exe}"],cwd=p,check=True)
    else:subprocess.run([shutil.which("cc") or shutil.which("gcc"),"-std=c11","-I",str(root),str(p/"check.c"),"-o",str(exe)],cwd=p,check=True)
    subprocess.run([str(exe),str(p/"valid.zip"),str(p/"invalid.zip")],check=True)
main=(root/"main.c").read_text("utf8");review=(root/"lan_slot_review.inc").read_text("utf8");scan=(root/"lan_slot_scan.inc").read_text("utf8")
assert "begin_lan_slot_review(t)" in main and "t->lan_slot_approved=true;enqueue_save(sd,false)" in main
assert "lan_slot_ready&&t->lan_slot_painted" in main and "slot_review_unchanged(t)" in main
assert "slot_lookup_allowed(&who)" in scan and "slot_read_origin" in scan and "CC_SLOT_SCAN_CAP" in scan
assert "b.count!=a->count" in review and "strcmp(d->name,b->name)" in review
print("Native LAN lookup canonical scope, archive manifest safety, bounded scan, exact reviewed identity/confirmation passed")

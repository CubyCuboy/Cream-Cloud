"""Synthetic ZIP verification and deterministic, bounded chronological history."""
from pathlib import Path
import os, shutil, subprocess, tempfile, zipfile, struct
root=Path(__file__).resolve().parents[1]
backup=(root/"backup.c").read_text(encoding="utf8")
restore=(root/"restore.c").read_text(encoding="utf8")
drive=(root/"drive.c").read_text(encoding="utf8")
main=(root/"main.c").read_text(encoding="utf8")
assert restore.index("backup_verify_game(zip,title,running)") < restore.index("Context *ctx = open_context(&plan);",restore.index("bool restore_apply"))
assert restore.index("keep_previous_backup(mount,ctx,&archive,incident)") < restore.index("save_plan(journal, &ctx->plan)")
assert "save_parent_capture(&origin,action,SAVE_PARENT_CLOUD)" in main and "drive_history_game(origin.title,origin.usb,action==UI_SAVE_REVIEW,game.game)" in main and "drive_show_page(DRIVE_HISTORY)" in drive
assert "inspect_game=v->game" in drive and "view.page==DRIVE_HISTORY" in drive
assert "backup_read_game(path,history_scan_scope.title,&info)" in drive
assert "backup_scope_match(&history_scan_scope,info.title_id,origin_kind)" in drive
assert "view.usb = drive_history_scoped()?view.history_scope.usb:false;" in drive
assert "if(drive_history_scoped())return;" in drive and "history_open_digest" in drive
assert "save_parent_cloud_section(UI_RECEIVED)" not in main
assert "backup_version_insert(history_versions" in drive
assert "scan_history_directory(received_dir,2,false)" in drive
assert "restore_compare(opened_path" in drive
preview=restore[restore.index("bool restore_compare("):restore.index("bool restore_apply(")]
assert "compare_profile" in preview and "save_plan" not in preview and "rename" not in preview and "remove_tree" not in preview

source=r"""
#include "backup.h"
#include "backup_history.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
static bool keep_going(void){return true;}
static bool cancel(void){return false;}
int main(int argc,char **argv){
    assert(argc==6);
    const uint64_t game=0x0005000010190000ULL;
    assert(backup_verify_game(argv[1],game,keep_going));
    assert(backup_verify_game(argv[2],game,keep_going));
    assert(!backup_verify_game(argv[3],game,keep_going));
    assert(!backup_verify_game(argv[1],game,cancel));
    assert(!backup_verify_game(argv[1],game+1,keep_going));
    BackupInfo info={0};assert(!backup_read_game(argv[4],game,&info));
    assert(backup_read_game(argv[5],game,&info)&&info.title_id==game&&info.count==1&&info.game_count==2);
    assert(info.profiles[0].id==0x80000001);
    assert(backup_read_game(argv[5],game+1,&info)&&info.title_id==game+1&&info.profiles[0].id==0x80000002);
    GameBackupScope scope={.title=game,.usb=true,.recovery=true,.generation=4};
    assert(backup_scope_match(&scope,game,BACKUP_ORIGIN_UNKNOWN));
    assert(backup_scope_match(&scope,game,BACKUP_ORIGIN_RECEIVED));
    assert(!backup_scope_match(&scope,game+1,BACKUP_ORIGIN_RECEIVED));
    assert(backup_safety_origin("Antes de restaurar-0005000010190000-USB-abc12.zip",game)==BACKUP_ORIGIN_SAFETY_USB);
    assert(backup_safety_origin("Antes de restaurar-0005000010190000-MLC-abc12.zip",game)==BACKUP_ORIGIN_SAFETY_MLC);
    assert(backup_safety_origin("Antes de restaurar-0005000010190001-USB-abc12.zip",game)==BACKUP_ORIGIN_UNKNOWN);
    assert(!backup_scope_match(&scope,game,BACKUP_ORIGIN_SAFETY_MLC)&&backup_scope_match(&scope,game,BACKUP_ORIGIN_SAFETY_USB));
    scope.usb=false;assert(!backup_scope_match(&scope,game,BACKUP_ORIGIN_SAFETY_USB)&&backup_scope_match(&scope,game,BACKUP_ORIGIN_SAFETY_MLC));
    BackupVersion rows[4]={0};size_t count=0;
    for(int i=0;i<100;++i){
        BackupVersion item={0};item.date=(i*29)%100;
        snprintf(item.path,sizeof(item.path),"archive-%03d",i);
        backup_version_insert(rows,&count,4,&item);
    }
    assert(count==4);
    for(size_t i=0;i<count;++i)assert(rows[i].date==(99-(int)i));
    BackupVersion duplicate=rows[0];backup_version_insert(rows,&count,4,&duplicate);
    assert(count==4 && rows[1].date==98);
    BackupVersion tie={0};strcpy(tie.path,"aaa");tie.date=99;
    backup_version_insert(rows,&count,4,&tie);
    assert(!strcmp(rows[0].path,"aaa")&&rows[1].date==99);
    puts("ZIP payload CRC, cancellation, title isolation, chronology and bounded history passed");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp); src=tmp/"check.c";src.write_text(source,encoding="utf8")
    name="Juego/Perfil/mlc01/usr/save/00050000/10190000/user/80000001/data.dat"
    for file, compression in [("stored.zip",zipfile.ZIP_STORED),("deflated.zip",zipfile.ZIP_DEFLATED)]:
        with zipfile.ZipFile(tmp/file,"w",compression=compression) as z:
            z.writestr(name,b"test data" * 2000)
            z.writestr(name.rsplit("/",1)[0]+"/empty/",b"")
    unrelated=name.replace("10190000","10190001").replace("80000001","80000002")
    with zipfile.ZipFile(tmp/"unrelated.zip","w") as z:z.writestr(unrelated,b"other title")
    with zipfile.ZipFile(tmp/"multi.zip","w") as z:
        z.writestr(name,b"selected title");z.writestr(unrelated,b"other title")
    raw=bytearray((tmp/"stored.zip").read_bytes())
    offset=30+struct.unpack_from("<H",raw,26)[0]+struct.unpack_from("<H",raw,28)[0]
    raw[offset]^=0xff
    (tmp/"corrupt.zip").write_bytes(raw)
    if shutil.which("cl"):
        zdir=Path(os.environ.get("DEVKITPRO",r"C:\devkitPro"))/"portlibs"/"ppc"/"include"
        if not (zdir/"zlib.h").is_file(): zdir=Path(r"C:\devkitPro\portlibs\ppc\include")
        dll=Path(os.environ.get("CREAM_ZLIB_HOST",str(Path(os.environ.get("ProgramFiles",r"C:\Program Files"))/"obs-studio"/"bin"/"64bit"/"zlib.dll")))
        assert dll.is_file(), "Need host zlib.dll (CREAM_ZLIB_HOST)"
        shutil.copy2(dll,tmp/"zlib.dll")
        (tmp/"zlib.def").write_text("LIBRARY zlib.dll\nEXPORTS\n crc32\n inflateInit2_\n inflate\n inflateEnd\n")
        subprocess.run(["lib","/nologo","/def:zlib.def","/machine:x64","/out:zlib.lib"],cwd=tmp,check=True)
        exe=tmp/"check.exe"
        subprocess.run(["cl","/nologo","/std:c11","/utf-8","/D_CRT_SECURE_NO_WARNINGS","/DZ_SOLO",
            "/I"+str(root),"/I"+str(zdir),"check.c",str(root/"backup.c"),"zlib.lib","/Fe:"+str(exe)],cwd=tmp,check=True)
    else:
        exe=tmp/"check"
        subprocess.run(["cc","-std=gnu11","-I"+str(root),"check.c",str(root/"backup.c"),"-lz","-o",str(exe)],cwd=tmp,check=True)
    subprocess.run([str(exe),"stored.zip","deflated.zip","corrupt.zip","unrelated.zip","multi.zip"],cwd=tmp,check=True)

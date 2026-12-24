"""Exercise the native closure tombstone code without touching real LAN/SD."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
lan=(root/"lan.c").read_text("utf8")
main=(root/"main.c").read_text("utf8")
assert "link_job.operation==CONNECT_LINK);" in main
assert "if(received && peer_reports_close(server,response.text))" in lan
assert "if(!deliberate || !json_string(response.text" in lan
assert "record_remote_close(server);*failure" in lan
assert "lan_forget_peer(&remote_close);connection_retire_device" in main
assert "consume_closure(client_address,sender_name,sender_kind,challenge)" in lan
code=r'''
#include "lan_close_session.h"
#include <assert.h>
int main(void) {
    LanClosedSessions sessions={0};
    const uint32_t peer=123, other=55;
    assert(!lan_closed_find(&sessions,peer));
    assert(lan_closed_remember(&sessions,peer,"Phone","android_cemu",100));
    char challenge[64];
    strcpy(challenge,lan_closed_find(&sessions,peer)->challenge);
    /* Duplicate closes and involuntary heartbeat failures don't rotate the receipt. */
    assert(lan_closed_remember(&sessions,peer,"Phone","android_cemu",100000));
    assert(!strcmp(challenge,lan_closed_find(&sessions,peer)->challenge));
    assert(!lan_closed_reopen(&sessions,peer,"Phone","android_cemu",""));
    assert(!lan_closed_reopen(&sessions,peer,"Phone","windows_cemu",challenge));
    assert(!lan_closed_reopen(&sessions,peer,"Other","android_cemu",challenge));
    assert(!lan_closed_reopen(&sessions,other,"Phone","android_cemu",challenge));
    assert(lan_closed_reopen(&sessions,peer,"Phone","android_cemu",challenge));
    assert(!lan_closed_find(&sessions,peer));
    assert(lan_closed_remember(&sessions,peer,"Phone","android_cemu",100001));
    assert(strcmp(challenge,lan_closed_find(&sessions,peer)->challenge));
    assert(!lan_closed_reopen(&sessions,peer,"Phone","android_cemu",challenge));
    assert(!lan_closed_find(&sessions,other));
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/"check.c").write_text(code,"utf8")
    name="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else ["cc","-std=c11","-I",str(root),"check.c","-o",name]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/name)],cwd=p,check=True)
print("Verified native close generation, identity, replay blocking, deliberate connection, and remote close retirement.")

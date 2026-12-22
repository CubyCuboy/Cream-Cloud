"""Host-check network transport/SSID display and UI-only grouping of LAN trust entries."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
lan, ui, main, speed=((root/f).read_text(encoding="utf-8") for f in ("lan.c","ui.c","main.c","speedtest.c"))
def cut(src,a,b):
    i=src.index(a)
    return src[i:src.index(b,i)]
assert f"const char *name=!speed_has_network()?cc_text({tx('Sin conexión')})" in ui
assert "sample->key==active_key" in cut(speed,"bool speed_history_is_current_network","bool speed_move_history")
assert "lan_permission_group_size(index)>1" in main
assert "view.lan_rule_addresses=false;view.settings_selected=view.lan_rule_group" in main
assert "lan_permission_group_peer(view.lan_rule_group,index,&peer)" in main
assert "lan_saved_peer(index,&peer)" not in cut(main,"} else if(view.settings_page==13) {","} else if(view.settings_page==11) {")

source=r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "lan.h"
typedef enum { NET_CONF_INTERFACE_TYPE_ETHERNET,NET_CONF_INTERFACE_TYPE_WIFI } NetConfInterfaceType;
typedef struct { struct { size_t ssidlength; char ssid[32],password[128]; } config; } NetConfWifiConfig;
static bool wired,wireless,available=true;
static unsigned calls;
static int netconf_init(void){return available?0:-1;}
static void netconf_close(void){}
static int netconf_get_assigned_address(NetConfInterfaceType type,uint32_t *out){
    *out=(type==NET_CONF_INTERFACE_TYPE_ETHERNET?wired:wireless)?7u:0u;
    return 0;
}
static int netconf_get_wifi_cfg(NetConfWifiConfig *out){
    ++calls;const char *sample="Mi red Café";
    out->config.ssidlength=strlen(sample);memcpy(out->config.ssid,sample,out->config.ssidlength);
    strcpy(out->config.password,"private test bytes");
    return 0;
}
""" + cut(lan,"static void lan_display_ssid","static void local_network") + cut(
    lan,"typedef struct { char address[16], sender[80]; unsigned rule; } TrustedSender;",
    "static bool save_permission("
) + r"""
int main(void){
    LanNetworkInfo info;
    lan_network_info(&info);
    assert(info.kind==LAN_NETWORK_NONE && !*info.name && !calls);
    wireless=true;lan_network_info(&info);
    assert(info.kind==LAN_NETWORK_WIFI && !strcmp(info.name,"Mi red Café") && calls==1);
    assert(!strcmp(lan_network_transport(info.kind),"Wi-Fi"));
    wired=true;lan_network_info(&info);
    assert(info.kind==LAN_NETWORK_ETHERNET && !*info.name && calls==1);
    assert(!strcmp(lan_network_transport(info.kind),"Ethernet"));
    available=false;lan_network_info(&info);
    assert(info.kind==LAN_NETWORK_NONE && !*info.name && calls==1);
    const unsigned char ugly[]={'T',0xed,0xa0,0x80,'X',0xe2,0x80,0xae,'Y',0x1f,'Z'};
    char display[40];
    lan_display_ssid(display,sizeof(display),ugly,sizeof(ugly));
    assert(!strcmp(display,"T???X?Y?Z"));
    const unsigned char composed[]={'A',0xc3,0xa9};
    lan_display_ssid(display,3,composed,sizeof(composed));assert(!strcmp(display,"A"));
    lan_display_ssid(display,4,composed,sizeof(composed));assert(!strcmp(display,"Aé"));

    assert(lan_permission_groups()==0 && lan_permission_group_size(0)==0);
    saved_trust[0]=(TrustedSender){"192.168.0.10","Nubia",1};
    saved_trust[1]=(TrustedSender){"192.168.0.11","PC",0};
    saved_trust[2]=(TrustedSender){"192.168.0.12","Nubia",2};
    saved_trust[3]=(TrustedSender){"192.168.0.10","Other",0};
    saved_count=4;
    LanServer peer;
    assert(lan_permission_groups()==3 && lan_permission_group_size(0)==2);
    assert(lan_permission_group_size(1)==1 && lan_permission_group_size(2)==1);
    assert(lan_permission_group_peer(0,0,&peer) && !strcmp(peer.host,"192.168.0.10"));
    assert(lan_permission_group_peer(0,1,&peer) && !strcmp(peer.host,"192.168.0.12"));
    assert(!lan_permission_group_peer(0,2,&peer) && !lan_permission_group_peer(3,0,&peer));
    assert(permission_slot("192.168.0.10","Nubia")==0 && permission_slot("192.168.0.12","Nubia")==2);
    assert(permission_slot("192.168.0.10","Other")==3);
    assert(permission_slot("192.168.0.11","Nubia")==saved_count);
    assert(saved_trust[0].rule==1 && saved_trust[2].rule==2);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    folder=Path(d)
    (folder/"check.c").write_text(source,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","/I"+str(root),"check.c"] if shutil.which("cl") else [
        "cc","-std=c11","-I",str(root),"check.c","-o",exe]
    subprocess.run(cmd,cwd=folder,check=True)
    subprocess.run([str(folder/exe)],cwd=folder,check=True)
print("Wi-Fi/SSID, Ethernet and offline names, exact-IP trust and visually grouped Nubia addresses passed.")

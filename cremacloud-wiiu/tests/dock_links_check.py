"""Wii U expanded Equipos: action focus, privacy and real-font label space."""
from pathlib import Path
import math
import os
import shutil
import subprocess
import tempfile
from PIL import ImageFont

root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
header=(root/"ui.h").read_text(encoding="utf-8")

def cut(text,start,end):
    i=text.index(start)
    return text[i:text.index(end,i)]

font_path=Path(os.environ.get("WINDIR","C:/Windows"))/"Fonts"/"segoeui.ttf"
font=ImageFont.truetype(str(font_path) if font_path.exists() else "DejaVuSans.ttf",16)
for caption,badge in [("Probar conexión",24),("Ver IP equipo",0),("Ocultar IP equipo",0),
                      ("Desconectar equipo",24),("Cerrar todas (LAN)",24),("Apagar servidor",0),
                      ("Ocultar IP",33),("IP protegida por privacidad",0)]:
    assert math.ceil(font.getlength(caption))+badge+7+16+14+8<=242,caption

assert "buttons&VPAD_BUTTON_STICK_R)){hit=UI_DOCK_PEER_IP" in main
assert "if(view->dock_show_ip && !view->lan_private_ips)" not in ui
assert "dock_card_action(rect,DOCK_PEER_TEST)" in ui and "dock_card_action(rect,DOCK_PEER_DROP)" in ui
assert "view.dock_close_confirm=view.dock_stop_confirm=true;" in main
assert "if(view.dock_stop_confirm&&view.hosting)" in main and "drop_open(peers_to_close,n,view.dock_stop_confirm,PREVIEW_PEER_LIMIT)" in main
assert "if(contains(dock_link_button((unsigned)i),x,y))return ui_dock_link_action(view,i);" in ui
assert "view.dock_link_focus=ui_dock_link_move(&view,-1,0,0)" in main
assert "view.dock_focus<0 && view.dock_link_focus<0 && (buttons&VPAD_BUTTON_RIGHT)" in main
assert "if(hit==UI_NONE)hit=ui_dock_link_action(&view,view.dock_link_focus);" in main

code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
typedef struct { int x,y,w,h; } Rect;
typedef struct { size_t connection_count; bool lan_private_ips,hosting,notch_demo; } UiView;
enum { UI_NONE,UI_TEST_LINK,UI_DOCK_PEER_IP,UI_DROP_LINK,UI_LAN_SHOW_IP,UI_ALL,UI_STOP };
""" + cut(header,"enum { DOCK_PEER_TEST","};")+"};\n"+cut(ui,"static Rect dock_link_button(","enum { DOCK_DETAIL_PEERS")+cut(ui,"int ui_dock_link_action(","static const Rect dismiss_notice")+r"""
int main(void)
{
    UiView v={.connection_count=3,.hosting=true};
    assert(ui_dock_link_move(&v,-1,0,0)==DOCK_PEER_TEST);
    assert(ui_dock_link_move(&v,DOCK_PEER_TEST,-1,0)==-1); /* Left leaves the first inline action for the device list */
    assert(ui_dock_link_move(&v,DOCK_PEER_TEST,0,-1)==-1);
    assert(ui_dock_link_move(&v,DOCK_PEER_TEST,1,0)==DOCK_PEER_IP);
    assert(ui_dock_link_move(&v,DOCK_PEER_IP,1,0)==DOCK_PEER_DROP);
    assert(ui_dock_link_move(&v,DOCK_PEER_DROP,0,1)==DOCK_SESSION_STOP);
    assert(ui_dock_link_move(&v,DOCK_SESSION_STOP,0,-1)==DOCK_PEER_DROP);
    assert(ui_dock_link_move(&v,DOCK_SESSION_STOP,1,0)==DOCK_SESSION_CLOSE);
    assert(ui_dock_link_move(&v,DOCK_SESSION_CLOSE,-1,0)==DOCK_SESSION_STOP);
    assert(ui_dock_link_action(&v,DOCK_SESSION_CLOSE)==UI_ALL);
    assert(ui_dock_link_action(&v,DOCK_SESSION_STOP)==UI_STOP);
    assert(ui_dock_link_action(&v,DOCK_SESSION_IP)==UI_NONE);
    v.lan_private_ips=true;v.hosting=false;
    assert(ui_dock_link_action(&v,DOCK_SESSION_STOP)==UI_NONE);
    assert(ui_dock_link_action(&v,DOCK_SESSION_IP)==UI_NONE);
    assert(ui_dock_link_action(&v,DOCK_PEER_IP)==UI_NONE);
    assert(ui_dock_link_move(&v,DOCK_PEER_TEST,0,1)==DOCK_SESSION_CLOSE);
    assert(ui_dock_link_move(&v,DOCK_PEER_DROP,0,1)==DOCK_SESSION_CLOSE);
    assert(ui_dock_link_move(&v,DOCK_SESSION_CLOSE,-1,0)==DOCK_SESSION_CLOSE);
    v.connection_count=0;
    assert(ui_dock_link_move(&v,-1,0,0)==-1);
    assert(ui_dock_link_action(&v,DOCK_PEER_TEST)==UI_NONE);
    for(unsigned i=DOCK_SESSION_CLOSE;i<=DOCK_SESSION_STOP;++i){
        Rect r=dock_link_button(i);
        assert(r.x>=36 && r.x+r.w<=818 && r.y>=320 && r.y+r.h<=464);
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    p=Path(td);(p/"check.c").write_text(code,encoding="utf-8")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","/utf-8","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
print("Expanded Equipos: all labels fit, D-pad reaches all enabled actions, IP lock and server confirmation passed.")

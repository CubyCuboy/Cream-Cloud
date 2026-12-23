from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import os, subprocess, shutil, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
logic=ui[ui.index("static bool history_has_send("):ui.index("enum { LAN_MAP_CARDS")]
code=r"""
#include <stdbool.h>
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
typedef enum { TRANSFER_PAUSE,TRANSFER_RESUME,TRANSFER_CANCEL,TRANSFER_PRIORITIZE } TransferControl;
typedef enum { QUEUED,PACKING,UPLOADING,SENT,OFFERED,SEND_REJECTED,SEND_FAILED,SEND_CANCELLED,RECONNECTING } SendState;
typedef struct { unsigned batch;SendState state;bool paused,pause_requested,can_pause,priority,from_previous_session; } SendRow;
typedef struct {size_t count;SendRow rows[16];} QueueView;
typedef struct {bool offer_pending,lan_incoming;int lan_receive_progress;QueueView *queue;unsigned activity_tab;} UiView;
typedef struct {bool detail,transfer,transfer_paused,transfer_pause_requested,transfer_can_pause;unsigned page;size_t count;} DriveView;
enum { DRIVE_RECEIVED=2 };
enum { HISTORY_RECEIVED,HISTORY_SENT,HISTORY_PENDING,HISTORY_TAB_COUNT };
enum { HISTORY_NONE,HISTORY_OFFER,HISTORY_INCOMING,HISTORY_CLOUD,HISTORY_SEND };
static DriveView drive;
static size_t drive_activity_session_count(void){return drive.count;}
static const DriveView *drive_view(void){return &drive;}
typedef struct {bool paused,can_priority,can_pause;} LanReceiveInfo;
static size_t lan_receive_count(void){return 1;}
static bool lan_receive_at(size_t row,LanReceiveInfo *r){*r=(LanReceiveInfo){0};return row==0;}
static bool lan_receive_control_available(TransferControl action){return action==TRANSFER_CANCEL;}
"""+logic+r"""
int main(void) {
    QueueView q={.count=6,.rows={{1,QUEUED,false,false,true,false},{2,SENT},{3,SEND_FAILED},{4,OFFERED},{5,UPLOADING,false,false,true,false},{6,SEND_CANCELLED}}};
    UiView v={.queue=&q,.activity_tab=HISTORY_SENT};
    assert(ui_history_count(&v)==3);
    assert(ui_history_send_index(&v,0)==1&&ui_history_send_index(&v,1)==2&&ui_history_send_index(&v,2)==5);
    v.activity_tab=HISTORY_PENDING;v.offer_pending=true;v.lan_incoming=true;v.lan_receive_progress=52;drive.transfer=true;drive.transfer_can_pause=true;
    assert(ui_history_count(&v)==6);
    assert(ui_history_pending_kind(&v,0)==HISTORY_OFFER);
    assert(ui_history_pending_kind(&v,1)==HISTORY_INCOMING);
    assert(ui_history_pending_kind(&v,2)==HISTORY_CLOUD);
    assert(ui_history_pending_kind(&v,3)==HISTORY_SEND);
    assert(ui_history_pending_kind(&v,6)==HISTORY_NONE);
    assert(ui_history_send_index(&v,0)==q.count&&ui_history_send_index(&v,3)==0&&ui_history_send_index(&v,4)==3&&ui_history_send_index(&v,5)==4);
    assert(!ui_history_control_available(&v,0,TRANSFER_CANCEL));
    assert(ui_history_control_available(&v,1,TRANSFER_CANCEL));
    assert(!ui_history_control_available(&v,1,TRANSFER_PAUSE));
    assert(ui_history_control_available(&v,2,TRANSFER_PAUSE));
    assert(ui_history_control_available(&v,3,TRANSFER_PAUSE));
    q.rows[0].pause_requested=true;
    assert(ui_history_paused(&v,3)&&ui_history_control_available(&v,3,TRANSFER_RESUME));
    assert(!ui_history_control_available(&v,3,TRANSFER_PAUSE));
    assert(ui_history_control_available(&v,3,TRANSFER_PRIORITIZE));
    q.rows[0].priority=true;
    assert(!ui_history_control_available(&v,3,TRANSFER_PRIORITIZE));
    assert(!ui_history_control_available(&v,4,TRANSFER_CANCEL));
    v.activity_tab=HISTORY_RECEIVED;drive.page=DRIVE_RECEIVED;drive.count=3;assert(ui_history_count(&v)==3);
    assert(ui_history_send_index(&v,0)==q.count);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/"activity.c";src.write_text(code)
    exe=Path(d)/("test.exe" if os.name=="nt" else "test")
    if shutil.which("cl"):
        subprocess.run(["cl","/nologo","/TC","/std:c11",str(src),"/Fe:"+str(exe)],cwd=d,check=True)
    else:
        subprocess.run(["cc","-std=c11",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
assert "const char *tabs[]={"+",".join(f"cc_text({tx(k)})" for k in ("Recibidos","Enviados","Pendientes"))+"}" in ui
block=main[main.index("if(view.history && !view.queue_open && !view.settings_open)"):main.index("if(cloud_browser_input(")]
assert "send_queue_control(queue_view.rows[i].batch,queue_view.rows[i].target,action)" in block
assert "lan_receive_key_control(row.key,action)" in block and "drive_transfer_control(action)" in block
assert "VPAD_BUTTON_L" in block and "VPAD_BUTTON_R" in block
assert "view.history && (buttons & VPAD_BUTTON_Y)" not in main
assert "drc?118:58" in ui
print("Activity exclusive tabs, real pending identities/control gating, LR navigation and enlarged GamePad badge passed.")

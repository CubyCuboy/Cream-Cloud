"""Regression tests structured alert actions: actual row identity and safe open."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
main=(root/"main.c").read_text(encoding="utf-8")
media=(root/"media.c").read_text(encoding="utf-8")
drive=(root/"drive.c").read_text(encoding="utf-8")
ui=(root/"ui.c").read_text(encoding="utf-8")
select=main[main.index("static const TransferIssue *issue_at("):main.index("static bool issue_execute(")]
src=r"""
#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
enum { ISSUE_ALL, ISSUE_RECEIVED, ISSUE_SENT, ISSUE_GENERAL, DOCK_ALERTS=3, SOUND_OPEN=1 };
typedef struct { unsigned direction,serial; } TransferIssue;
static struct {
    bool queue_open,issues_open,settings_open,issue_actions,alerts_modal,offer_pending;
    unsigned alerts_cursor,dock_tab,issue_count,issue_filter,alert_selected,issue_selected;
    TransferIssue issues[8],issue_action;
} view;
static void audio_play(int cue){assert(cue==SOUND_OPEN);}
""" + select + r"""
int main(void) {
    view.issues[0]=(TransferIssue){ISSUE_SENT,11};
    view.issues[1]=(TransferIssue){ISSUE_RECEIVED,22};
    view.issues[2]=(TransferIssue){ISSUE_GENERAL,33};
    view.issues[3]=(TransferIssue){ISSUE_RECEIVED,44};
    view.issue_count=4;
    view.issues_open=true;view.issue_filter=ISSUE_RECEIVED;
    assert(issue_at(0)->serial==22&&issue_at(1)->serial==44&&!issue_at(2));
    assert(!issue_open_actions(0,11));assert(!view.issue_actions);
    assert(issue_open_actions(1,44));assert(view.issue_action.serial==44&&view.issue_selected==1);
    view.issues[3].serial=55;assert(view.issue_action.serial==44);
    view.queue_open=true;view.dock_tab=DOCK_ALERTS;
    assert(issue_at(2)->serial==33&&issue_open_actions(1,22)&&view.alert_selected==1);
    view.dock_tab=0;assert(!issue_at(1));
    view.alerts_modal=true;view.offer_pending=true;
    assert(issue_open_actions(2,33) && view.alerts_cursor==3 && view.dock_tab==0);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/"check.c").write_text(src,encoding="ascii")
    exe="check.exe" if os.name=="nt" else "check"
    cmd=["cl","/nologo","/std:c11","check.c"] if shutil.which("cl") else ["cc","-std=c11","check.c","-o",exe]
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/exe)],cwd=p,check=True)
assert "media_receive_event(path,name,origin,channel)" in media
assert "while(media_take_received(NULL,&recent_media))" in main
assert "media_publish_received_backup(stored,name,origin,\"LAN\")" in drive
assert "media_publish_received_backup(stored,filename,origin,\"Google Drive\")" in drive
assert "(uint64_t)st.st_size!=issue.media.bytes" in main
assert "send_queue_retry(issue.retry_batch,issue.retry_target)" in main
assert "issue_open_actions((size_t)row,touch_issue_serial)" in main
assert "issue_open_actions((size_t)ir_issue_row,ir_issue_serial)" in main
assert "view->issue_action.media.path[0]" in ui
print("Filtered alert identity, snapshot safety, long-press and exact retry/open routes passed.")

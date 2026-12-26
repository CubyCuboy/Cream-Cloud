"""Run the native inbox reconciliation using two peers, multiple targets and real stable queue IDs."""
from pathlib import Path
import tempfile,subprocess,shutil,os
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
drive=(root/'drive.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
logic=main[main.index('static bool nc_same_receipt('):main.index('static bool receiver(')]
code=r'''
#include <assert.h>
#include <string.h>
#include "ui.h"
static UiView view;static QueueView q;
static bool same_device(const LanServer *a,const LanServer *b){return a->port==b->port&&!strcmp(a->host,b->host);}
static void remove_transfer_issue(unsigned i){assert(i<view.issue_count);memmove(view.issues+i,view.issues+i+1,(--view.issue_count-i)*sizeof(view.issues[0]));}
'''+logic+r'''
int main(void){
 LanNoticeObject receipt={.peer=1,.sha="abc",.name="f",.sender="P"},other=receipt;
 assert(nc_same_receipt(&receipt,&other));
 other.peer=2;assert(!nc_same_receipt(&receipt,&other));other=receipt;
 strcpy(other.name,"g");assert(!nc_same_receipt(&receipt,&other));other=receipt;
 strcpy(other.sha,"abd");assert(!nc_same_receipt(&receipt,&other));other=receipt;
 strcpy(other.sender,"Q");assert(!nc_same_receipt(&receipt,&other));receipt.sender[0]=0;
 assert(!nc_same_receipt(&receipt,&receipt));
 LanServer pc={.port=9,.name="PC",.type="pc",.host="192.0.2.1"},phone=pc;strcpy(phone.name,"Phone");
 view.issue_count=3;view.issues[0]=(TransferIssue){.notice_kind=NC_LINK,.notice_peer=pc,.serial=6};
 view.issues[1]=(TransferIssue){.notice_kind=NC_INFO,.notice_peer=pc,.serial=7};
 view.issues[2]=(TransferIssue){.notice_kind=NC_LINK,.notice_peer=phone,.serial=8};
 assert(nc_heal_peer(&pc));assert(view.issue_count==2&&view.issues[0].serial==7&&view.issues[1].serial==8);
 assert(!nc_heal_peer(&pc));
 view.issue_count=3;view.issues[0]=(TransferIssue){.notice_kind=NC_OUT,.retry_batch=18,.retry_target=1,.queue_attempt=1};
 view.issues[1]=(TransferIssue){.notice_kind=NC_SEND_FAIL,.retry_batch=7,.retry_target=2,.queue_attempt=1};
 view.issues[2]=(TransferIssue){.notice_kind=NC_SEND_FAIL,.retry_batch=7,.retry_target=3,.queue_attempt=1};
 q.count=2;q.rows[0]=(SendRow){.batch=18,.target=1,.attempts=1,.state=OFFERED};
 q.rows[1]=(SendRow){.batch=7,.target=2,.attempts=2,.state=UPLOADING};
 nc_reconcile_queue(&q);assert(view.issue_count==3); /* retry started, not yet resolved */
 q.rows[0].state=SEND_CANCELLED;q.confirmed_n=1;q.confirmed[0]=(UINT64_C(7)<<32)|2;
 nc_reconcile_queue(&q);assert(view.issue_count==1&&view.issues[0].retry_target==3);
 q.rows[1].target=3;q.rows[1].state=SEND_FAILED;
 nc_reconcile_queue(&q);assert(!view.issue_count); /* superseded attempt is replaced by its new error */
 return 0;
}
'''
# Trace actual producer and application consumption; do not infer closure from "retry started".
assert 'drive_take_resolved_ticket()' in main and 'view.issues[j].drive_ticket==healed' in main
assert 'retrying_ticket=failure_ticket' in drive and 'resolved_ticket=retrying_ticket' in drive
assert 'if(d->state==SENT)view->confirmed' in (root/'send_queue.c').read_text('utf8')
assert 'if(!(mask&(1u<<c)))continue' in ui and 'painted_row_buttons[first+i]&(1u<<c)' in ui and 'sc_open(SC_ALERTS,alerts_clip,ALERT_PITCH,1,ALERT_VIEWS,0,n,alerts_first(at))' in ui and 'Rect bar={810,alerts_clip.y' not in ui
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'c.c').write_text(code,encoding='utf8');win=bool(shutil.which('cl'));exe='c.exe' if os.name=='nt' else 'c'
 subprocess.run(['cl','/nologo','/utf-8','/std:c11','/I'+str(root),'c.c'] if win else ['cc','-std=c11','-I'+str(root),'c.c','-o',exe],cwd=p,check=True)
 subprocess.run([str(p/exe)],cwd=p,check=True)
print('Wii U inbox: scoped recovery, only valid errors, safe outgoing requests and continuous scroll: OK.')

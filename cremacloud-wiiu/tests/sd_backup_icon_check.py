"""SD backup icon uses the real local queue route, not a device-name heuristic."""
from pathlib import Path
import os,subprocess,shutil,tempfile
r=Path(__file__).resolve().parents[1]
u=(r/'ui.c').read_text('utf8');q=(r/'send_queue.c').read_text('utf8');h=(r/'send_queue.h').read_text('utf8')
def cut(s,a,b):i=s.index(a);return s[i:s.index(b,i+len(a))]
assert 'bool from_previous_session,local_copy' in h
assert '.state = d->state,.local_copy=next->local_copy' in q
assert '.local_copy=q->local_copy' in u
assert 'total>local?total-local:0' in u
assert 'i==2?ICON_SD_BACKUP:i==1?ICON_TRAY:ICON_SEND' in u
assert 'if(transfer.local_copy)sd_backup_cue' in u
assert 'if(item.local_copy)sd_backup_cue' in u
assert 'if(sd_backup)sd_backup_cue' in u
assert 'if(row->local_copy)sd_backup_cue' in u
assert 'item.local_copy?"SD":item.cloud' in u
assert 'if(s->local_copy){snprintf(name,100,"%s",cc_text(CC_TX_SD_CARD_1009));host[0]=0;return 0;}' in u
assert 'if(m->kind==MOTION_SD_DOWN)' in u
assert 'if(active&&!(notch_options&NOTCH_REDUCE_MOTION))add_motion(icon,tone,MOTION_SD_DOWN)' in u
# Confirm archive path/commit logic remains exactly the existing local branch.
assert 'bool saved = packed && running() && rename(path, destination) == 0;' in q
assert 'target->progress = saved ? 100 : 0;' in q
# Use the real glyph vector case and snapshot-based active/count helper on host.
src=r"""
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef enum {QUEUED,PACKING,UPLOADING,SENT,OFFERED,SEND_REJECTED,SEND_FAILED,SEND_CANCELLED,RECONNECTING}SendState;
typedef struct{bool local_copy,paused,pause_requested;SendState state;char device[80];}SendRow;
typedef struct{size_t count;SendRow rows[8];}QueueView;
typedef struct{const QueueView *queue;}UiView;
static bool sending(SendState state){return state==PACKING||state==UPLOADING||state==RECONNECTING;}
""" + cut(u,'static bool sd_backup_active(', 'static void sd_backup_cue(') + cut(u,'static bool icon_circle(', 'static bool action_glyph(') + r"""
typedef enum{ICON_SD_BACKUP} Icon;
static bool glyph(Icon icon,float x,float y){
 switch(icon){
""" + cut(u,'    case ICON_SD_BACKUP:', '    case ICON_PHOTO:') + r"""
 default:return false;
 }
}
int main(void){
    QueueView q={.count=6,.rows={{.local_copy=true,.state=PACKING},
         {.local_copy=true,.state=QUEUED},{.local_copy=true,.state=SENT},
         {.local_copy=true,.state=UPLOADING,.paused=true},
         {.state=UPLOADING,.device="Tarjeta SD"},{.state=UPLOADING,.device="Google Drive"}}};
    UiView v={.queue=&q};
    assert(dock_local_backup_count(&v)==3);
    assert(sd_backup_active(&q.rows[0])&&!sd_backup_active(&q.rows[1])&&!sd_backup_active(&q.rows[2]));
    assert(!sd_backup_active(&q.rows[3])&&!sd_backup_active(&q.rows[4])&&!sd_backup_active(&q.rows[5]));
    q.rows[3].paused=false;q.rows[3].pause_requested=true;
    assert(!sd_backup_active(&q.rows[3]));
    /* Distinct silhouette bevel, contact pins, vertical shaft and V arrow.
       The top-right corner should be empty, not a generic floppy/paper plane. */
    assert(glyph(ICON_SD_BACKUP,.18f,.5f)&&glyph(ICON_SD_BACKUP,.71f,.2f));
    assert(glyph(ICON_SD_BACKUP,.31f,.22f)&&glyph(ICON_SD_BACKUP,.43f,.22f));
    assert(glyph(ICON_SD_BACKUP,.5f,.53f)&&glyph(ICON_SD_BACKUP,.5f,.75f));
    assert(glyph(ICON_SD_BACKUP,.39f,.64f)&&glyph(ICON_SD_BACKUP,.61f,.64f));
    assert(!glyph(ICON_SD_BACKUP,.82f,.09f)&&!glyph(ICON_SD_BACKUP,.68f,.42f));
    unsigned ink=0;
    for(int y=0;y<16;y++)for(int x=0;x<16;x++)ink+=glyph(ICON_SD_BACKUP,(x+.5f)/16,(y+.5f)/16);
    assert(ink>60&&ink<170);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(src,'utf8');exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-lm','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)
print("Local-copy route metadata and live SD backup badge/count, distinctive vector card/down arrow and paused/static behaviour passed; LAN and Drive remain separate.")

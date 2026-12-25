"""Exercise actual filtered ordinals, continuation labels and strictly measured folder dates."""
from pathlib import Path
import shutil, tempfile, subprocess, os
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf-8')
saves=(root/'saves.c').read_text(encoding='utf-8')
header=(root/'saves.h').read_text(encoding='utf-8')
filters=ui[ui.index('enum { ACT_ALL,'):ui.index('static bool history_ip_visible(')]
locations=saves[saves.index('static bool save_location_matches('):saves.index('bool saves_search_suggestions(')]
for prefix in ('enum { SAVE_LOCATION_ALL','enum { SAVE_DATE_ALL'):
    locations=next(x for x in header.splitlines() if x.startswith(prefix))+'\n'+locations
code=r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
enum {HISTORY_RECEIVED,HISTORY_SENT,HISTORY_PENDING};
enum {HISTORY_NONE,HISTORY_OFFER,HISTORY_INCOMING,HISTORY_CLOUD,HISTORY_SEND};
enum {QUEUED,PACKING,UPLOADING,RECONNECTING,OFFERED,SENT,SEND_FAILED,SEND_CANCELLED};
typedef unsigned CcTextId;
enum { CC_TX_ACTIVITY_ALL_STATES,CC_TX_ACTIVITY_FILTER_ACTIVE,CC_TX_ACTIVITY_FILTER_WAITING,CC_TX_ACTIVITY_FILTER_PAUSED,CC_TX_ACTIVITY_FILTER_DONE,CC_TX_ACTIVITY_FILTER_ERROR };
typedef struct { unsigned state; bool paused,pause_requested,receiver_failed,can_continue; const char *name; } SendRow;
typedef struct { size_t count; SendRow rows[6]; } QueueView;
typedef struct { QueueView *queue; unsigned activity_tab,activity_state_filter; char activity_device_filter[100]; size_t activity_cursor; } UiView;
static size_t ui_history_count(const UiView *v){return v->queue->count;}
static size_t ui_history_send_index(const UiView *v,size_t raw){return v->activity_tab==HISTORY_RECEIVED?v->queue->count:raw;}
static int ui_history_pending_kind(const UiView *v,size_t raw){return HISTORY_SEND;}
static bool ui_history_paused(const UiView *v,size_t raw){return v->queue->rows[raw].paused;}
static uint64_t history_peer(const UiView *v,size_t raw,char name[100],char ip[16]){snprintf(name,100,"%s",v->queue->rows[raw].name);ip[0]=0;return 0;}
enum {ACP_DEVICE_TYPE_USB=1};
static struct { int device; } titles[3]={{0},{1},{1}};
static unsigned filter_account,filter_date,filter_location;
static uint16_t modified_year[3][13];
'''+filters+locations+r'''
int main(void){
    QueueView queue={.count=5,.rows={{.state=SENT,.name="Phone"},{.state=QUEUED,.paused=true,.can_continue=true,.name="Laptop"},{.state=SEND_FAILED,.name="Phone"},{.state=SEND_FAILED,.can_continue=true,.name="Laptop"},{.state=OFFERED,.receiver_failed=true,.name="PC"}}};
    UiView v={.queue=&queue,.activity_tab=HISTORY_SENT};
    assert(ui_activity_count(&v)==5&&ui_activity_ordinal(&v,3)==3);
    ui_activity_cycle_filter(&v,false);assert(!strcmp(v.activity_device_filter,"Laptop")&&ui_activity_count(&v)==2&&ui_activity_ordinal(&v,1)==3);
    v.activity_state_filter=ACT_ISSUE;assert(ui_activity_count(&v)==1&&ui_activity_ordinal(&v,0)==3&&ui_activity_ordinal(&v,1)==5);
    assert(ui_activity_continue_available(&v,3)&&!ui_activity_continue_available(&v,2)&&!ui_activity_continue_available(&v,5));
    ui_activity_cycle_filter(&v,false);assert(!strcmp(v.activity_device_filter,"PC")&&ui_activity_ordinal(&v,0)==4);
    ui_activity_cycle_filter(&v,false);assert(!strcmp(v.activity_device_filter,"Phone")&&ui_activity_ordinal(&v,0)==2);
    ui_activity_cycle_filter(&v,false);assert(!v.activity_device_filter[0]&&ui_activity_count(&v)==3);
    v.activity_tab=HISTORY_RECEIVED;assert(ui_activity_count(&v)==0&&!ui_activity_continue_available(&v,3));
    v.activity_tab=HISTORY_PENDING;v.activity_state_filter=ACT_PAUSED;assert(ui_activity_count(&v)==1&&ui_activity_ordinal(&v,0)==1);
    assert(activity_state_title(ACT_WAITING)==CC_TX_ACTIVITY_FILTER_WAITING);
    filter_location=SAVE_LOCATION_USB;assert(!save_location_matches(0)&&save_location_matches(1));
    filter_location=SAVE_LOCATION_MLC;assert(save_location_matches(0)&&!save_location_matches(1));
    modified_year[0][0]=2025;modified_year[0][1]=2026;modified_year[1][0]=2027;
    filter_location=SAVE_LOCATION_ALL;filter_date=SAVE_DATE_THIS_YEAR;assert(save_date_matches(0,2026)&&!save_date_matches(1,2026));
    filter_account=1;filter_date=SAVE_DATE_OLDER;assert(save_date_matches(0,2026)&&!save_date_matches(2,2026));
    filter_date=SAVE_DATE_UNKNOWN;assert(save_date_matches(1,2026)&&save_date_matches(2,2026)&&!save_date_matches(0,2026));
    return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/'check.c';src.write_text(code,encoding='utf-8')
    exe=Path(d)/('test.exe' if os.name=='nt' else 'test')
    if shutil.which('cl'):subprocess.run(['cl','/nologo','/std:c11','/utf-8',str(src),'/Fe:'+str(exe)],cwd=d,check=True)
    else:subprocess.run(['cc','-std=c11',str(src),'-o',str(exe)],cwd=d,check=True)
    subprocess.run([str(exe)],check=True)
print('Filtered Activity preserves real ordinals/checkpoint gating, and Guardados location/year filters reject unknown/future dates.')

"""Exercise real queue policy functions with deterministic mock lock/time."""
from pathlib import Path
import os, subprocess, tempfile, shutil
root=Path(__file__).resolve().parents[1]
q=(root/'send_queue.c').read_text(encoding='utf8')
def cut(a,b):
    start=q.index(a)
    return q[start:q.index(b,start)]
source=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
enum { QUEUE_BATCHES=4 };
typedef enum { QUEUED,PACKING,UPLOADING,SENT,OFFERED,SEND_REJECTED,SEND_FAILED,SEND_CANCELLED,RECONNECTING } SendState;
typedef enum {TRANSFER_PAUSE,TRANSFER_RESUME,TRANSFER_CANCEL,TRANSFER_PRIORITIZE} TransferControl;
typedef struct { SendState state;bool paused,pause_requested,can_pause,priority,yielded,interrupted,recovered;long recorded_offset;struct{long offset;}resume;uint64_t rank,ended_at,offset; } Destination;
typedef struct { unsigned id;bool working;size_t count;Destination targets[3]; } Batch;
static void ticket_retire(Batch*b,Destination*d){}
static bool ticket_write(Batch*b,Destination*d,bool a){return true;}
static Batch batches[QUEUE_BATCHES],*active_batch;
static size_t active_target;
static bool stopping;
static unsigned revision;static uint64_t dispatch_sequence;
static int lock,wake;
static uint64_t OSGetSystemTime(void){return 500;}
static void pthread_mutex_lock(int *p){(void)p;}
static void pthread_mutex_unlock(int *p){(void)p;}
static void pthread_cond_broadcast(int *p){(void)p;}
static unsigned wait_count;
static void pthread_cond_wait(int *p,int *l){(void)p;(void)l;
    ++wait_count;
    assert(active_batch->targets[active_target].paused);
    active_batch->targets[active_target].pause_requested=false;
}
""" + cut("static bool unfinished(","static bool running(") + cut("static bool transfer_checkpoint(","static void reconnecting(") + cut("static Batch *next_batch(","static void *worker(") + cut("bool send_queue_control(","void send_queue_load_interrupted(") + r"""
int main(void){
    batches[0]=(Batch){.id=1,.count=2,.targets={{.state=UPLOADING,.offset=524288},{.state=QUEUED}}};
    batches[1]=(Batch){.id=2,.count=1,.targets={{.state=QUEUED}}};
    batches[2]=(Batch){.id=3,.count=1,.targets={{.state=QUEUED}}};
    active_batch=&batches[0];active_target=0;batches[0].working=true;
    /* Neither in-flight cancellation nor a progress-only reordering is used to
       preempt a legacy transport. Only negotiated uploader calls checkpoint. */
    assert(!send_queue_control(1,0,TRANSFER_PAUSE));
    assert(transfer_checkpoint()&&active_batch->targets[0].can_pause);
    assert(send_queue_control(2,0,TRANSFER_PAUSE)); /* selecting Priority unpauses */
    assert(send_queue_control(2,0,TRANSFER_PRIORITIZE));
    assert(!batches[1].targets[0].paused&&!transfer_checkpoint());
    assert(active_batch->targets[0].yielded&&active_batch->targets[0].offset==524288);
    active_batch->targets[0].state=QUEUED;active_batch->working=false;
    assert(next_batch()==&batches[1]);batches[1].targets[0].state=SENT;
    assert(next_batch()==&batches[0]&&batches[0].targets[0].rank>batches[0].targets[1].rank);
    active_batch->targets[0].state=UPLOADING;
    assert(send_queue_control(1,0,TRANSFER_PAUSE)&&!transfer_checkpoint());
    assert(send_queue_control(1,0,TRANSFER_RESUME));
    assert(transfer_checkpoint());
    assert(!send_queue_control(999,0,TRANSFER_CANCEL));
    assert(send_queue_control(1,0,TRANSFER_CANCEL)&&!transfer_checkpoint());
    assert(!send_queue_control(1,0,TRANSFER_RESUME)&&active_batch->targets[0].state==SEND_CANCELLED);
    TransferPreview demo;preview_reset(&demo,1000);unsigned paused=0,dead=0,done=0,priority=0;
    preview_advance(&demo,2000,9,paused,dead,&done);assert(demo.elapsed[0]==8700&&demo.elapsed[1]==0&&demo.elapsed[3]==5400);
    preview_front(&demo,2,dead|done,&paused,&priority);
    assert(preview_order_at(&demo,0,0,dead|done,paused)==2&&preview_order_at(&demo,0,1,dead|done,paused)==0);
    preview_advance(&demo,6000,9,paused,dead,&done);assert(demo.elapsed[2]==4000&&demo.elapsed[0]==8700);
    paused|=4;preview_advance(&demo,6100,9,paused,dead,&done);assert(demo.elapsed[0]==8800&&demo.elapsed[2]==4000);
    preview_front(&demo,2,dead|done,&paused,&priority);assert(!paused);dead|=4;
    preview_advance(&demo,19300,9,paused,dead,&done);assert(done&1);assert(demo.elapsed[0]==preview_duration(0));
    assert(preview_order_at(&demo,0,0,dead|done,paused)==1);
    /* Dashboard freeze suppresses both lanes without losing per-file state
       or fast-forwarding across the paused interval when time resumes. */
    preview_reset(&demo,30000);paused=2;dead=done=0;
    preview_advance(&demo,30100,9,paused,dead,&done);
    uint64_t rx=demo.elapsed[0],tx=demo.elapsed[3];
    preview_advance(&demo,90100,0,paused,dead,&done);
    assert(demo.elapsed[0]==rx && demo.elapsed[3]==tx && !done && paused==2);
    preview_advance(&demo,90180,9,paused,dead,&done);
    assert(demo.elapsed[0]==rx+80 && demo.elapsed[3]==tx+80);
    return 0;
}
"""
source=(root/'transfer_preview.h').read_text(encoding='utf8').replace('#pragma once','')+'\n'+source
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'check.c').write_text(source,encoding='utf8')
    name='check.exe' if os.name=='nt' else 'check'
    args=['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o',name]
    subprocess.run(args,cwd=tmp,check=True)
    subprocess.run([str(p/name)],cwd=tmp,check=True)
print("Actual transfer queue priority, queued pause/resume, safe block pause, cancellation and stale IDs passed.")

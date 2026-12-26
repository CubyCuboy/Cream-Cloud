"""A synthetic SD: two real sessions, opt-in, bounded window, redaction and explicit export."""
import ast, os, shutil, subprocess, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
tree=ast.parse((root/'tests/runtime_health_check.py').read_text(encoding="utf8"))
prefix=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and getattr(n.targets[0],'id','')=='prefix')
src=(root/'runtime_health.c').read_text(encoding='utf8')
for h in ['pthread.h','coreinit/thread.h','coreinit/time.h']:src=src.replace('#include <'+h+'>','')
extra=r"""
#include "debug_packet.h"
int main(int argc,char **argv){
 assert(argc==2);CcDbgEvent e;assert(!cc_dbg_parse("event=1 result=-1 tick=1 token=12",&e));
 assert(!cc_dbg_parse("video-work decode-us=127.0.0.1",&e));assert(!cc_dbg_parse("video-work path=/secret",&e));
 CcDbgSession small={0};for(unsigned i=0;i<CC_DBG_CAP+24;++i){assert(cc_dbg_parse("time=1700000000 event=1 result=-1 tick=8",&e));cc_dbg_add(&small,&e);}
 assert(cc_dbg_n(&small)==CC_DBG_CAP);
 CcDbgSession ordered={0};
 for(unsigned i=1;i<=CC_DBG_CAP+5;++i){e.epoch=i;e.kind=(i%2)?DBG_ERROR:DBG_VIDEO;strcpy(e.detail,"event=1 result=-1");cc_dbg_add(&ordered,&e);}
 CcDbgWindow window;cc_dbg_window_order(&ordered,1,0,0,true,&window);
 assert(window.count==CC_DBG_ROWS&&window.rows[0].epoch==7&&window.rows[1].epoch==9);
 cc_dbg_window_order(&ordered,1,0,0,false,&window);
 assert(window.rows[0].epoch==197&&window.rows[1].epoch==195);
 cc_dbg_window_order(&ordered,1,0,1,true,&window);assert(window.rows[0].epoch==9);
 cc_runtime_init(argv[1]);assert(!cc_debug_verbose());enqueue("event=1 result=-3 tick=99");cc_runtime_shutdown();
 CcDebugView v={.previous=true};assert(cc_debug_view(&v));assert(v.window.total==3 && v.window.unclean);
 v.filter=1;assert(cc_debug_view(&v)&&v.window.total==1);
 assert(strstr(v.window.rows[0].detail,"result=-7"));assert(v.window.rows[0].kind==DBG_ERROR);
 /* Start the worker for the second session; this fixture runs its pump manually. */
 cc_runtime_init(argv[1]);assert(running);unsigned size=0;FILE *f=dbg_session_file(&size);assert(f);fclose(f);
 v=(CcDebugView){.previous=true};assert(cc_debug_view(&v));assert(!v.window.unclean);
 v.filter=1;assert(cc_debug_freeze(&v));assert(v.window.total==1);assert(cc_debug_export(1));dbg_jobs();
 char path[600],name[100],date[11];assert(cc_debug_result(path,sizeof(path),name,sizeof(name))==1);
 assert(cc_dbg_packet(path,name,date));assert(!cc_dbg_packet(path,"../evade",date));
 f=fopen(path,"rb");assert(f);char report[2000];size_t n=fread(report,1,sizeof(report)-1,f);fclose(f);report[n]=0;
 assert(strstr(report,"CreamCloud-Debug/1")&&strstr(report,"records=1")&&strstr(report,"[ERROR] event=1 result=-3"));
 assert(!strstr(report,"secret")&&!strstr(report,".0.0.")&&!strstr(report,"session-end"));
 assert(!cc_debug_export(9));assert(!cc_dbg_name("CCDebug-2024-01-01-010101-7/8.txt",date));
 /* The new console's actual viewer follows live events in both orders,
    anchors a manually scrolled page across new appends, and supplies a
    prefetched fifth record to the shared pixel-scroll renderer. */
 for(unsigned i=0;i<10;++i){char line[96];snprintf(line,sizeof(line),"time=%u event=14 result=1 tick=%u",1700000100+i,i);dbg_observe(0,line);}
 CcDebugView live={.oldest=true,.follow=true,.focus=DBG_UI_CURRENT};assert(cc_debug_view(&live));
 assert(live.offset==cc_debug_max_offset(live.window.total)&&!live.window.has_next);
 assert(live.window.rows[CC_DBG_ROWS-1].epoch==1700000109);
 unsigned end=live.offset;
 cc_debug_manual_offset(&live,end);assert(live.follow); // tapping the end does not pause
 live.focus=DBG_UI_ROW+CC_DBG_ROWS-1;cc_debug_nav(&live,0,-1);assert(live.follow&&live.offset==end);
 cc_debug_manual_offset(&live,end-1);assert(!live.follow&&cc_debug_view(&live));
 CcDbgEvent earlier=live.window.rows[0];
 dbg_observe(0,"time=1700000110 event=14 result=1 tick=10");
 assert(cc_debug_view(&live)&&live.window.rows[0].epoch==earlier.epoch);
 cc_debug_manual_offset(&live,cc_debug_max_offset(live.window.total));
 assert(live.follow&&cc_debug_view(&live)&&live.window.rows[CC_DBG_ROWS-1].epoch==1700000110);
 dbg_observe(0,"time=1700000111 event=14 result=1 tick=11");
 assert(cc_debug_view(&live)&&live.window.rows[CC_DBG_ROWS-1].epoch==1700000111);
 cc_debug_manual_offset(&live,live.offset-1);assert(!live.follow);
 cc_debug_resume(&live);assert(live.follow&&cc_debug_view(&live)&&live.offset==cc_debug_max_offset(live.window.total));

 /* Explicit reverse-order view remains compatible and follows its own edge. */
 live.oldest=false;live.focus=DBG_UI_CURRENT;assert(cc_debug_view(&live));
 assert(live.offset==0&&live.window.count==CC_DBG_ROWS&&live.window.has_next);
 assert(live.window.rows[0].epoch==1700000111&&live.window.next.epoch==1700000107);
 cc_debug_manual_offset(&live,2);assert(!live.follow&&cc_debug_view(&live));
 CcDbgEvent anchor=live.window.rows[0];dbg_observe(0,"time=1700000112 event=14 result=1 tick=12");
 assert(cc_debug_view(&live)&&live.offset==3&&live.window.rows[0].epoch==anchor.epoch);
 live.follow=true;assert(cc_debug_view(&live)&&live.offset==0&&live.window.rows[0].epoch==1700000112);
 live.oldest=true;assert(cc_debug_view(&live)&&live.offset==cc_debug_max_offset(live.window.total));
 assert(live.window.rows[CC_DBG_ROWS-1].epoch==1700000112&&!live.window.has_next);
 /* Controller navigation advances the selected event, then scrolls the
    list rather than opening detail for always the first row. */
 live.oldest=false;live.follow=false;live.offset=0;live.focus=DBG_UI_ROW;assert(cc_debug_view(&live));
 cc_debug_nav(&live,0,1);assert(live.focus==DBG_UI_ROW+1&&live.offset==0);
 cc_debug_nav(&live,0,1);cc_debug_nav(&live,0,1);cc_debug_nav(&live,0,1);
 assert(live.focus==DBG_UI_ROW+CC_DBG_ROWS-1&&live.offset==1&&cc_debug_view(&live));
 cc_debug_nav(&live,0,-1);assert(live.focus==DBG_UI_ROW+CC_DBG_ROWS-2);
 struct tm wall={.tm_year=126,.tm_mon=11,.tm_mday=23,.tm_hour=21,.tm_min=0,.tm_sec=0},local,utc;
 const long long now=1798070400LL; // 2026-12-24 00:00 UTC
 assert(cc_dbg_console_time(now,now,&wall,&local));
 assert(local.tm_year==126&&local.tm_mon==11&&local.tm_mday==23&&local.tm_hour==21);
 assert(cc_dbg_console_time(now-22*3600,now,&wall,&local));
 assert(local.tm_mday==22&&local.tm_hour==23);
 assert(cc_dbg_time((time_t)now,&utc)&&utc.tm_mday==24&&utc.tm_hour==0);
 wall.tm_mday=24;wall.tm_hour=5;wall.tm_min=30;
 assert(cc_dbg_console_time(now+19*3600,now,&wall,&local));
 assert(local.tm_mday==25&&local.tm_hour==0&&local.tm_min==30);
 wall.tm_mday=32;assert(!cc_dbg_console_time(now,now,&wall,&local));
 return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="cc-debug-") as tmp:
 d=Path(tmp);mount=d/'sd';conf=mount/'wiiu/apps/Cream_Cloud/confi';conf.mkdir(parents=True);(mount/'CreamCloud SD').mkdir()
 (conf/'runtime.log').write_text('session-start epoch=1700000000 stale-scratch=0\ntime=1700000002 event=1 result=-7 tick=88\nsecret token=99\ntime=1700000003 event=2 result=1 tick=90\n')
 c=d/'test.c';c.write_text(prefix+src+extra,encoding='utf8')
 exe=d/('check.exe' if os.name=='nt' else 'check')
 cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/I'+str(root),str(c),'/Fe:'+str(exe)] if shutil.which('cl') else [os.getenv('CC','cc'),'-std=gnu11','-I',str(root),str(c),'-o',str(exe)]
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(exe),str(mount)],cwd=d,check=True)
 assert len(list((mount/'CreamCloud SD/Debug').rglob('*.txt')))==1
print("Debug sessions: current/previous, clean vs interrupted, bounded rows, filters, privacy and explicit dated export passed.")


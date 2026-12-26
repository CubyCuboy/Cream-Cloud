from pathlib import Path
import subprocess,tempfile,shutil,os
root=Path(__file__).resolve().parents[1];main=(root/'main.c').read_text('utf8');ui=(root/'ui.c').read_text('utf8')
assert 'ui_settings_root_action((size_t)hit)' in main
assert 'if(proto_settings_order[i]==id)return true;' in ui
assert 'nav_repeat(&gamepad_nav_repeat' in main and 'nav_repeat(&external_nav_repeat[channel]' in main
code=r'''
#include <assert.h>
#include <stdio.h>
#include "navigation_repeat.h"
int main(void){
 NavRepeat r={0};assert(!nav_repeat(&r,4,4,0,true));
 assert(!nav_repeat(&r,4,0,279,true));assert(nav_repeat(&r,4,0,280,true)==4);
 assert(!nav_repeat(&r,4,0,371,true));assert(nav_repeat(&r,4,0,372,true)==4);
 assert(!nav_repeat(&r,4,0,373,true));assert(!nav_repeat(&r,8,8,400,true));
 assert(!nav_repeat(&r,8,0,679,true));assert(nav_repeat(&r,8,0,680,true)==8);
 assert(!nav_repeat(&r,12,0,780,true));assert(!nav_repeat(&r,8,0,781,true));
 assert(!nav_repeat(&r,8,0,2000,false));assert(!nav_repeat(&r,8,0,2001,true));
 assert(!nav_repeat(&r,0,0,2020,true));assert(!nav_repeat(&r,4,0,3000,true));
 puts("One edge, paced hold, reversal, disabled/chord reset and no stale repeats.");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'check.c').write_text(code,'utf8')
 exe='check.exe' if os.name=='nt' else 'check'
 cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'check.c','-o',exe]
 subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe)],cwd=p,check=True)

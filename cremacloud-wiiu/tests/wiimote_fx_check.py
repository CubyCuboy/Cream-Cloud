"""Pointer visuals only: memory bound trail, timestamp-based press and clean release."""
from pathlib import Path
import os,shutil,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text(encoding='utf-8')
assert 'wii_fx_update(&pointer_fx,ir,pointer_ms)' in ui
assert 'pointer_fx_live_presented' in ui
assert 'pointer_motion(out,cursor,now,reduce)' in ui
assert 'pointer_os_ring(screen,work,stride' in ui
assert 'centered_notch_label(empty.x+empty.w/2,empty.x+12,empty.x+empty.w-12' in ui
source=r"""
#include "wiimote_fx.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
  WiiPointerFx fx={0}; WiiPointerCursor c={.visible=true,.x=300,.y=200};
  wii_fx_update(&fx,c,100);
  assert(fx.visible && fx.count==1 && !wii_fx_animating(&fx,100));
  for(int i=1;i<=24;i++) { c.x=300+i*5; wii_fx_update(&fx,c,100+i*16); }
  assert(fx.count==WII_FX_TRAIL && wii_fx_animating(&fx,484));
  wii_fx_update(&fx,c,750);
  assert(fx.count==1 && !wii_fx_animating(&fx,750));
  c.pressed_ms=760;c.held=true;c.clicked=true;
  wii_fx_update(&fx,c,780);
  assert(fx.have_press && fx.pressed_at==760 && wii_fx_scale(&fx,780,false)==89);
  c.clicked=false;wii_fx_update(&fx,c,800);
  assert(fx.pressed_at==760 && wii_fx_animating(&fx,800));
  assert(wii_fx_scale(&fx,800,true)==100);
  wii_fx_update(&fx,c,1800);assert(!wii_fx_animating(&fx,1800));
  c.held=false;wii_fx_update(&fx,c,1810);
  assert(fx.have_release && wii_fx_animating(&fx,1811));
  wii_fx_update(&fx,c,2020);assert(!wii_fx_animating(&fx,2020));
  c.pressed_ms=2050;wii_fx_update(&fx,c,2060);
  assert(fx.pressed_at==2050 && wii_fx_animating(&fx,2060));
  c.x=700; wii_fx_update(&fx,c,2080);assert(fx.count==1);
  c.visible=false;wii_fx_update(&fx,c,2090);
  assert(!fx.visible && !fx.have_press && !fx.count);
  // B-first grab can have NO accepted action press (or a stale last press).
  c=(WiiPointerCursor){.visible=true,.x=40,.y=50};
  wii_fx_update(&fx,c,3000);
  c.grabbing=true;wii_fx_update(&fx,c,3100);
  assert(fx.held && fx.have_press && fx.pressed_at==3100 && !c.clicked && !c.held);
  wii_fx_update(&fx,c,3120);assert(fx.pressed_at==3100);
  assert(fx.points[(fx.next+WII_FX_TRAIL-1)%WII_FX_TRAIL].grip);
  c.grabbing=false;wii_fx_update(&fx,c,3700);assert(fx.have_release && fx.released_at==3700);
  c.held=true;c.pressed_ms=4000;wii_fx_update(&fx,c,4000);
  c.held=false;c.grabbing=true;wii_fx_update(&fx,c,4090);
  assert(fx.held && fx.pressed_at==4000 && !fx.have_release);
  c.grabbing=false;wii_fx_update(&fx,c,4600);
  c.grabbing=true;wii_fx_update(&fx,c,4800);assert(fx.held && fx.pressed_at==4800);
  wii_fx_update(&fx,c,4820);assert(fx.pressed_at==4800 && !fx.have_release);
  puts("Wii Remote pointer: bounded trail, click, sustained press and release.");
  return 0;
}
"""
with tempfile.TemporaryDirectory() as temp:
    folder=Path(temp);(folder/'test.c').write_text(source,encoding='utf-8')
    exe='test.exe' if os.name=='nt' else 'test'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'test.c','/Fe:'+exe] if shutil.which('cl') else ['cc','-std=c11','-I',str(root),'test.c','-o',exe]
    subprocess.run(cmd,cwd=folder,check=True);subprocess.run([str(folder/exe)],cwd=folder,check=True)

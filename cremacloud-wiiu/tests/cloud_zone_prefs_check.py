"""Actual native preference load/store and migration, using disposable SD fixture."""
from pathlib import Path
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
source=(root/'drive_timezone.inc').read_text('utf8')
i=source.index('static bool drive_zone_path(')
functions=source[i:source.index('CloudZoneComparison drive_timezone_comparison(',i)]
code=r"""
#include "cloud_zone.h"
#include "cream_paths.h"
#include <assert.h>
#include <errno.h>
static char mount_path[192];
static CloudZonePreference drive_zone={CC_ZONE_CONSOLE,CC_ZONE_OFF_ZERO};
"""+functions+r"""
int main(int argc,char **argv){
    assert(argc==2&&strlen(argv[1])<sizeof(mount_path));strcpy(mount_path,argv[1]);
    drive_zone_init();assert(drive_timezone().zone==CC_ZONE_CONSOLE&&drive_timezone().offset==CC_ZONE_OFF_ZERO);
    assert(drive_timezone_set((CloudZonePreference){CC_ZONE_SANTIAGO,48}));
    drive_zone=cloud_zone_default();drive_zone_init();assert(drive_timezone().zone==CC_ZONE_SANTIAGO);
    assert(drive_timezone_set((CloudZonePreference){CC_ZONE_FIXED,71}));
    drive_zone=cloud_zone_default();drive_zone_init();assert(drive_timezone().zone==CC_ZONE_FIXED&&drive_timezone().offset==71);
    char path[440],backup[440];assert(drive_zone_path(path,sizeof(path),"")&&drive_zone_path(backup,sizeof(backup),".previous"));
    FILE *f=fopen(backup,"wb");assert(f&&fputs("CCZONE1 10 48\n",f)>=0&&!fclose(f));
    f=fopen(path,"wb");assert(f&&fputs("CCZONE1 999 999\n",f)>=0&&!fclose(f));
    drive_zone_init();assert(drive_timezone().zone==CC_ZONE_LONDON); /* intact previous file */
    assert(!drive_timezone_set((CloudZonePreference){999,48}));assert(drive_timezone().zone==CC_ZONE_LONDON);
    *mount_path=0;assert(!drive_timezone_set((CloudZonePreference){CC_ZONE_UTC,48}));
    assert(drive_timezone().zone==CC_ZONE_UTC);drive_zone_init();assert(drive_timezone().zone==CC_ZONE_CONSOLE);
    puts("Cloud timezone preference: default console, durable region/offset, corrupt config fallback, no-SD session-only and invalid values passed.");
}
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d);(p/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True)
    (p/'check.c').write_text(code,encoding='utf8')
    cmd=(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'check.c'] if shutil.which('cl')
         else ['cc','-std=c11','-I',str(root),'check.c','-o','check'])
    subprocess.run(cmd,cwd=p,check=True)
    subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check')),str(p)],cwd=p,check=True)

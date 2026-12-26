"""Local internal identity is never accepted as a public GitHub tag."""
from pathlib import Path
import os,shutil,subprocess,tempfile
r=Path(__file__).resolve().parents[1]
s=(r/'update.c').read_text('utf-8')
fn=s[s.index('static bool parse_version('):s.index('static const char *json_text(')]
code=r'''
#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include "update.h"
typedef struct { char version[32]; } UpdateOffer;
typedef struct { unsigned part[4]; } Version;
'''+fn+r'''
int main(void){
 Version old,base,installed,newer,public11,public12,public13,public14,public15,rejected;
 assert(parse_version("0.10.0-fix2",&old));
 assert(parse_version("0.10.0-fix3",&base));
 assert(parse_installed_version(&installed));
 assert(parse_version("0.10.0-fix4",&newer));
 assert(parse_version("1.1.0",&public11));
 assert(parse_version("1.2.0",&public12));
 assert(parse_version("1.3.0",&public13));
 assert(parse_version("1.4.0",&public14));
 assert(parse_version("1.5.0",&public15));
 assert(compare_version(newer,public11)<0&&compare_version(public11,public12)<0&&compare_version(public12,public13)<0&&compare_version(public13,public14)<0&&compare_version(public14,public15)<0);
 assert(!parse_version("1.3.0-i1",&rejected));
 assert(compare_version(old,installed)<0);
 assert(!parse_version("0.10.0-fix3-i1",&rejected));
 assert(!parse_version("0.10.0-fix3-i2",&rejected));
 assert(!parse_version("0.10.0-fix3-i3",&rejected));
 assert(!parse_version("0.10.0-fix3-i4",&rejected));
 assert(!parse_version("0.10.0-fix3-i5",&rejected));
 #ifdef CREAM_INTERNAL_BUILD
 assert(compare_version(installed,newer)<0&&compare_version(installed,public11)<0);
 assert(compare_version(base,installed)<0);
 #else
 assert(compare_version(base,installed)<0&&compare_version(newer,installed)<0&&compare_version(public11,installed)<0&&compare_version(public12,installed)<0&&compare_version(public13,installed)<0&&compare_version(public14,installed)<0&&compare_version(public15,installed)==0);
 #endif
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'check.c').write_text(code,'utf-8');out='check.exe' if os.name=='nt' else 'check'
 for internal in (False,True):
  if shutil.which('cl'):
   cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(r)] + (['/DCREAM_INTERNAL_BUILD=1','/DCREAM_UPDATE_PUBLIC_BASE=\"0.10.0-fix3\"'] if internal else [])+['check.c','/Fe:'+out]
  else:
   cmd=['cc','-std=c11','-I',str(r)] + (['-DCREAM_INTERNAL_BUILD=1','-DCREAM_UPDATE_PUBLIC_BASE=\"0.10.0-fix3\"'] if internal else [])+['check.c','-o',out]
  subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/out)],cwd=p,check=True)
print('Internal identity: public base remains rollback, next public fix newer, internal network tags rejected.')

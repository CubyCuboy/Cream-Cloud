"""Read back a synthetic local account ZIP payload; no console or private files."""
from pathlib import Path
import os,subprocess,tempfile,shutil
root=Path(__file__).resolve().parents[1]
source=(root/'archive.c').read_text('utf8')
a=source.index('static bool verify_private_archive(');b=source.index('static bool archive_account_inner(',a)
main=(root/'main.c').read_text('utf8')
assert '!strict_private&&archive_dumpling_root' in source
assert 'if (!strict_private && has_otp' in source
assert 'archive_account_local_verified(out,mount,&account' in main
assert 'online_act_current()' in main and 'view.files_origin=true;view.files_open=false' in main
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#define Z_NULL NULL
static uint32_t crc32(uint32_t crc,const unsigned char *p,unsigned n){
 crc^=0xffffffffu;
 while(n--){crc^=*p++;for(unsigned a=0;a<8;a++)crc=crc&1?(crc>>1)^0xedb88320u:crc>>1;}
 return crc^0xffffffffu;
}
typedef struct{const char *name;uint32_t start,crc,size;bool directory;}Entry;
typedef struct{FILE *zip;Entry *entries;size_t count;unsigned char buffer[8];}Writer;
static bool running=true;
static bool alive(Writer *w){(void)w;return running;}
"""+source[a:b]+r"""
int main(void){
 FILE *f=tmpfile();assert(f);
 unsigned char payload[]="synthetic-data";
 char head[30]={0};fwrite(head,1,sizeof(head),f);fwrite("item",1,4,f);fwrite(payload,1,sizeof(payload)-1,f);
 Entry e={"item",0,crc32(0,payload,sizeof(payload)-1),sizeof(payload)-1,false};
 Writer w={.zip=f,.entries=&e,.count=1};
 long end=ftell(f);assert(verify_private_archive(&w)&&ftell(f)==end);
 assert(fseek(f,34,SEEK_SET)==0);fputc('X',f);assert(fseek(f,end,SEEK_SET)==0);
 assert(!verify_private_archive(&w));e.crc=crc32(0,payload,sizeof(payload)-1);e.size=200;
 assert(fseek(f,end,SEEK_SET)==0);assert(!verify_private_archive(&w));
 running=false;assert(fseek(f,end,SEEK_SET)==0);assert(!verify_private_archive(&w));
 fclose(f);puts("Private active-account export verifies payload CRCs, rejects truncation/cancellation, local only.");
}
"""
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'check.c').write_text(code,'utf8')
 cmd=['cl','/nologo','/std:c11','/utf-8','check.c'] if shutil.which('cl') else ['cc','-std=c11','check.c','-o','check']
 subprocess.run(cmd,cwd=p,check=True)
 subprocess.run([str(p/('check.exe' if os.name=='nt' else 'check'))],cwd=p,check=True)

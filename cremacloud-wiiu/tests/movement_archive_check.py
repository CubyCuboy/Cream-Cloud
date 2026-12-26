"""C disk lifecycle: archive by session boundary, preserve current journal and payload on clear."""
from pathlib import Path
import tempfile, subprocess, shutil, os
root=Path(__file__).resolve().parents[1]
case=r"""
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "movement_archive.h"
static void add(const char *s){FILE*f=fopen(".transferencias.tsv","ab");assert(f);fputs(s,f);fclose(f);}
int main(void){
 FILE *p=fopen("keep.zip","wb");assert(p);fputs("original",p);fclose(p);
 add("101\tEnviado\told.zip\tWii U\tLAN\tPC\t30\t1000\tpc\n");
 add("102\tOfrecido\tpending.zip\tWii U\tLAN\tPC\n");
 add("103\tRecibido\treceived.zip\tNubia\tLAN\tWii U\t55\t1250\n");
 add("103\tErrorEnviado\tcloud.zip\tWii U\tGoogle Drive\tDrive\t0\t0\t\t\t403\n");
 add("103\tErrorRecibido\tfail.zip\tPC\tLAN\tWii U\t0\t0\tpc\t\tTimeout\n");
 movement_begin(".transferencias.tsv");
 add("103\tEnviado\tnew.zip\tWii U\tLAN\tPC\t30\t1240\n");
 assert(movement_open()&&movement_count()==4);
 MovementReceipt m;
 assert(movement_count_filtered(MOVEMENT_ALL,true)==2);
 assert(movement_count_filtered(MOVEMENT_LAN_RECEIVED,false)==2&&movement_count_filtered(MOVEMENT_LAN_RECEIVED,true)==1);
 assert(movement_count_filtered(MOVEMENT_CLOUD_SENT,true)==1&&movement_count_filtered(MOVEMENT_CLOUD_RECEIVED,false)==0);
 assert(movement_read_filtered(MOVEMENT_CLOUD_SENT,true,0,&m)&&m.failed&&m.sent&&!strcmp(m.error,"403"));
 assert(movement_read_filtered(MOVEMENT_LAN_RECEIVED,true,0,&m)&&m.failed&&!m.sent&&!strcmp(m.error,"Timeout"));
 assert(movement_read(2,&m)&&!m.sent&&m.finished==103&&!strcmp(m.name,"received.zip")&&m.elapsed_ms==1250);
 assert(movement_read(3,&m)&&m.sent&&!strcmp(m.destination,"PC"));
 assert(!movement_read(4,&m));
 assert(movement_clear_previous()&&movement_count()==0);
 movement_begin(".transferencias.tsv");assert(movement_open()&&movement_count()==1&&movement_read(0,&m)&&!strcmp(m.name,"new.zip"));
 assert(!rename(".transferencias.tsv",".transferencias.tsv.archive-prev"));
 movement_begin(".transferencias.tsv");assert(movement_open()&&movement_count()==1);
 char data[9]={0};p=fopen("keep.zip","rb");assert(p&&fread(data,1,8,p)==8&&!strcmp(data,"original"));fclose(p);
 return 0;}
"""
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp);(d/'case.c').write_text(case,'utf8');exe=d/('movements.exe' if os.name=='nt' else 'movements')
 cmd=(['cl','/nologo','/std:c11','/utf-8','/I'+str(root),str(d/'case.c'),str(root/'movement_archive.c'),'/Fe:'+str(exe)] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),str(d/'case.c'),str(root/'movement_archive.c'),'-o',str(exe)])
 subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(exe)],cwd=d,check=True)
print("Session boundary, directional LAN/Cloud and error-only receipt filtering, old data and safe clear passed.")

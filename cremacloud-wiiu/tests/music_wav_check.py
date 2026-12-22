"""Exercise streaming BGM WAV validation and classification on the host."""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
audio = (root / "audio.c").read_text(encoding="utf-8")
start = audio.index("bool audio_import(size_t index)")
import_impl = audio[start:audio.index("\nconst char *audio_track", start)]
src = r"""
#include "music_wav.h"
#include <assert.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MAKE_DIR _mkdir
#else
#define MAKE_DIR(name) mkdir(name,0700)
#endif
static size_t choice_count=1;
static char mount_path[]="fixture",choices[1][160]={"Song.wav"},choice_source[1][600]={"fixture/original.wav"};
static void audio_path(char out[440], const char *name) {snprintf(out,440,"%s/%s",mount_path,name);}
static bool music_extension(const char *name,bool *wave) {*wave=strstr(name,".wav")!=NULL;return *wave;}
static bool music_valid(const char *path,bool wave) {
    FILE *file=fopen(path,"rb");if(!file)return false;
    MusicWav m;bool ok=wave && music_wav_open(file,&m);fclose(file);return ok;
}
""" + import_impl + r"""
static void wave(FILE *f,unsigned channels,unsigned bits,unsigned count) {
    unsigned char w[]={'R','I','F','F',40,0,0,0,'W','A','V','E',
      'f','m','t',' ',16,0,0,0,1,0,0,0,0x80,0xbb,0,0,0,0xee,2,0,
      0,0,0,0,'d','a','t','a',0,0,0,0,1,2,3,4};
    w[22]=channels;w[32]=channels*2;w[34]=bits;w[40]=count;
    fwrite(w,1,sizeof(w),f);fflush(f);
}
int main(void) {
    MusicWav m;
    FILE *ok=tmpfile();assert(ok);wave(ok,2,16,4);
    assert(music_wav_open(ok,&m) && m.rate==48000 && m.channels==2 && m.start==44 && m.end==48);
    assert(fgetc(ok)==1 && fgetc(ok)==2);
    fclose(ok);
    FILE *truncated=tmpfile();assert(truncated);wave(truncated,2,16,12);
    assert(!music_wav_open(truncated,&m));fclose(truncated);
    FILE *unsupported=tmpfile();assert(unsupported);wave(unsupported,2,24,4);
    assert(!music_wav_open(unsupported,&m));fclose(unsupported);
    FILE *mono=tmpfile();assert(mono);wave(mono,1,16,4);
    assert(music_wav_open(mono,&m) && m.channels==1);fclose(mono);
    assert(!MAKE_DIR("fixture"));assert(!MAKE_DIR("fixture/music"));
    FILE *source=fopen(choice_source[0],"wb");assert(source);wave(source,2,16,4);fclose(source);
    assert(audio_import(0) && audio_import(0));
    assert(remove(choice_source[0])==0);
    FILE *copy=fopen("fixture/music/Song.wav","rb");assert(copy);
    assert(music_wav_open(copy,&m) && m.end-m.start==4 && fgetc(copy)==1);fclose(copy);
    copy=fopen("fixture/music/Song (2).wav","rb");assert(copy);fclose(copy);
    assert(!audio_import(0));
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    (p / "test.c").write_text(src)
    shutil.copyfile(root / "music_wav.h", p / "music_wav.h")
    name = "test.exe" if os.name == "nt" else "test"
    subprocess.run(["cl", "/nologo", "/std:c11", "test.c"] if shutil.which("cl") else
                   ["cc", "-std=c11", "test.c", "-o", name], cwd=p, check=True)
    subprocess.run([str(p / name)], cwd=p, check=True)
print("Streaming WAV and imported-copy persistence after deleting the source passed.")

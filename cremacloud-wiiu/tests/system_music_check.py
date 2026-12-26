"""Verify every shipped native stream with the very same dr_mp3 decoder used by Wii U."""
import hashlib, json, os, shutil, subprocess, tempfile, wave
from pathlib import Path
root = Path(__file__).resolve().parents[1]
assets = root / "content/system-music"
rows = json.loads((assets / "catalog.json").read_text())
expected = ["saucer-lane-%02d" % i for i in range(1,9)] + ["puzzle-loops-%02d" % i for i in range(1,5)] + ["lobby-time"]
assert [r["id"] for r in rows] == expected and len({r["name"] for r in rows}) == 13
assert {f.stem for f in assets.glob("*.mp3")} == set(expected)
assert sum(p.stat().st_size for p in assets.glob("*.mp3")) < 12*1024*1024
public = "Morning Pour" in (root/"system_music_edition.h").read_text()
assert (root/"content/background.pcm").stat().st_size == (rows[0]["frames"] if public else 1946880)*4
source = r'''#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_SIMD
#include "dr_mp3.h"
#include <assert.h>
#include <string.h>
int main(int argc,char**argv) {
    for(int i=1;i<argc;i+=2) {
        drmp3 d;assert(drmp3_init_file(&d,argv[i],NULL));
        assert(d.sampleRate==24000 && d.channels==2 && d.delayInPCMFrames>0);
        drmp3_uint64 n=0,total=strtoull(argv[i+1],NULL,10),got;
        drmp3_int16 buf[2048],head[256];assert(drmp3_read_pcm_frames_s16(&d,128,head)==128);n=128;
        while((got=drmp3_read_pcm_frames_s16(&d,1024,buf))!=0)n+=got;
        assert(n==total && drmp3_seek_to_pcm_frame(&d,0));
        assert(drmp3_read_pcm_frames_s16(&d,128,buf)==128 && !memcmp(head,buf,sizeof(head)));
        drmp3_uninit(&d);
    }
    return 0;
}
'''
with tempfile.TemporaryDirectory() as temp:
    d=Path(temp);(d/"test.c").write_text(source)
    exe="test.exe" if os.name=="nt" else "test"
    cmd=["cl","/nologo","/O2","/utf-8",f"/I{root}","test.c"] if shutil.which("cl") else ["cc","-O2","-I",str(root),"test.c","-lm","-o",exe]
    subprocess.run(cmd,cwd=d,check=True)
    args=sum(([str(assets/(r["id"]+".mp3")),str(r["frames"])] for r in rows),[])
    subprocess.run([str(d/exe)]+args,check=True)
# Public/standalone native checkout need not contain the separate KMP project.
shared=root.parent/"shared/src/commonMain/composeResources/files/wiiu_audio"
if shared.is_dir():
    actual=hashlib.sha256((shared/"coffee_time.wav").read_bytes()).hexdigest()
    if public: assert actual==hashlib.sha256((shared/"music/saucer-lane-01.wav").read_bytes()).hexdigest()
    else: assert actual=="533a6c4c92d307810bf5cedd59d77d9e646e1000c06d4b6daa5be0c1663c9b8b"
    import array, sys
    with wave.open(str(shared/"coffee_time.wav")) as f:
        coffee=array.array("h");coffee.frombytes(f.readframes(f.getnframes()));coffee.byteswap()
        assert hashlib.sha256(coffee.tobytes()).digest()==hashlib.sha256((root/"content/background.pcm").read_bytes()).digest()
    for row in rows:
        with wave.open(str(shared/"music"/(row["id"]+".wav"))) as f:
            assert (f.getframerate(),f.getnchannels(),f.getsampwidth(),f.getnframes())==(24000,2,2,row["frames"])
print("Default PCM verified against build edition; 13 MP3 tracks: exact sample count and identical first frames after wrap; shared WAV parity where available.")

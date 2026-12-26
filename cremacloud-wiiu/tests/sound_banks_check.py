"""Cross-platform golden check: every shipped WAV matches the Wii U byte range exactly."""
import array,json,pathlib,re,sys,wave
n=pathlib.Path(__file__).resolve().parents[1]; root=n.parent
banks=root/'shared/src/commonMain/composeResources/files/wiiu_audio/banks'
roles='key hover accept back start success error open tab on off search info'.split()
manifest=json.loads((banks/'credits.json').read_text())
blob=(n/'sound_banks.pcm').read_bytes()
offsets=[(int(a),int(b)) for a,b in re.findall(r'\{(\d+)u,(\d+)u\}',(n/'sound_banks_index.inc').read_text())]
cursor=0; idx=0; checks=set()
for bank in ('qvantor','daedal','nsfrl'):
    credit=manifest[bank]; assert credit['license']=='CC0-1.0' and credit['author'] and credit['source'].startswith('https://')
    assert set(credit['files'])==set(roles) and len(credit['archiveSha256'])==64
    assert (banks/bank/'LICENSE.txt').stat().st_size>60
    for role in roles:
        start,frames=offsets[idx];idx+=1;assert start==cursor and 100<frames<3*24000
        with wave.open(str(banks/bank/(role+'.wav'))) as f:
            assert (f.getnchannels(),f.getsampwidth(),f.getframerate(),f.getnframes())==(1,2,24000,frames)
            ar=array.array('h');ar.frombytes(f.readframes(frames))
            if sys.byteorder!='little':ar.byteswap()
            assert max(ar)>20 and min(ar)<-20
            if sys.byteorder=='little':ar.byteswap()
        cursor+=2*frames
        assert ar.tobytes()==blob[start:cursor];checks.add(hash(ar.tobytes()))
assert idx==len(offsets)==39 and cursor==len(blob)<1024*1024 and len(checks)==39
assert len(list((banks.parent).glob('*.wav')))>=25 # Original is still present.
native=(n/'sound_bank_runtime.inc').read_text()
assert 'WPADCanSendStreamData' in native and 'WENCGetEncodeData' in native and 'WPADSetSpeakerVolume' not in native
print('PASS: 39 unique shared effects, 3 attributed and licensed banks, exact PCM equivalence, original bank preserved; remote volume remains app-local.')

# Exercise real preferences and controller routing on a filesystem with FAT-style
# "destination exists" behavior, including a power cut between the replacement renames.
import os,shutil,subprocess,tempfile
fixture=r"""
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdatomic.h>
#include "audio.h"
typedef unsigned char Uint8;
static char mount_path[192]="fixture";
static void audio_path(char path[440],const char *name){snprintf(path,440,"%s",name);}
static unsigned previews;
void audio_play(SoundCue cue){assert(cue==SOUND_ACCEPT);++previews;}
void audio_notice(AudioNotice notice){assert(!"Volume preview must not emit a global notice");}
static int fat_rename(const char *src,const char *dst){
    FILE *exists=fopen(dst,"rb");if(exists){fclose(exists);return -1;}
    return rename(src,dst);
}
#define rename fat_rename
static unsigned SDL_GetTicks(void){return 500;}
#include "sound_bank_runtime.inc"
#undef rename
int main(void){
    assert(!audio_effect_bank() && !audio_remote_speaker_level());
    FILE *old=fopen("effect-bank.cfg","wb");assert(old);fputs("2 2\n",old);fclose(old);
    sound_prefs_load();assert(audio_effect_bank()==2&&audio_remote_speaker_level()==70);
    atomic_store(&effect_bank,0);atomic_store(&remote_gain,0);
    audio_next_effect_bank();audio_next_effect_bank();audio_next_remote_speaker();
    atomic_store(&effect_bank,0);atomic_store(&remote_gain,0);sound_prefs_load();
    assert(audio_effect_bank()==2 && audio_remote_speaker_level()==10 && previews==2);
    assert(audio_effect_choice(SOUND_ACCEPT)==AUDIO_EFFECT_DEFAULT&&audio_cue_bank(SOUND_ACCEPT)==2);
    audio_cycle_effect_choice(SOUND_ACCEPT,1);assert(audio_cue_bank(SOUND_ACCEPT)==0);
    audio_cycle_effect_choice(SOUND_ACCEPT,-1);audio_cycle_effect_choice(SOUND_ACCEPT,-1);
    assert(audio_cue_bank(SOUND_ACCEPT)==AUDIO_BANK_MUTED);
    atomic_store(&effect_override[SOUND_ACCEPT],0);sound_prefs_load();assert(audio_effect_choice(SOUND_ACCEPT)==AUDIO_EFFECT_OFF);
    assert(rename("effect-bank.cfg","effect-bank.cfg.bak")==0);
    atomic_store(&effect_bank,0);atomic_store(&remote_gain,0);sound_prefs_load();
    assert(audio_effect_bank()==2 && audio_remote_speaker_level()==10);
    audio_remote_channel(2);assert(atomic_load(&effect_remote_chan)==2);
    audio_remote_channel(4);assert(atomic_load(&effect_remote_chan)==-1);
    audio_next_effect_bank();audio_next_effect_bank();assert(audio_effect_bank()==0);
    for(unsigned i=0;i<10;++i)audio_next_remote_speaker();
    assert(audio_remote_speaker_level()==100);
    assert(audio_set_remote_speaker_level(0,true)&&audio_remote_speaker_level()==0);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as temp:
    d=pathlib.Path(temp);(d/'sound.c').write_text(fixture,encoding='utf8')
    exe='sound.exe' if os.name=='nt' else 'sound'
    cmd=(['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8',f'/I{n}','sound.c'] if shutil.which('cl')
         else ['cc','-std=c11','-I',str(n),'sound.c','-o',exe])
    subprocess.run(cmd,cwd=d,check=True);subprocess.run([str(d/exe)],cwd=d,check=True)
print('PASS: original/opt-in defaults, two consecutive bank changes, cold restart, interrupted FAT rename recovery, independent volume and valid Wiimote routing.')

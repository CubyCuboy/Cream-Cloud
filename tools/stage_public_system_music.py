"""Make a separate CreamCloud SOURCE checkout safe for public packaging.
Run this script FROM the private checkout against the clean public destination.
No network, Git operations or builds. Never point it at generated package outputs.
"""
from __future__ import annotations
import argparse, array, hashlib, io, os, tempfile, wave, zipfile
from pathlib import Path
HERE=Path(__file__).resolve().parents[1]
def sha(b: bytes) -> str: return hashlib.sha256(b).hexdigest()
# Includes old full-length WAV/PCM, approved loop WAV/PCM and their headerless
# little-endian equivalents. Keep only hashes, never any private samples here.
PRIVATE = {
    "f067a7d36676c3e3904fdef5766ee0cb2d1f36399ac755fba49ce2a1d37002e6",
    "abe5c17b47584d0210d7bdef20b48bc810bbd5f303983be151cb3278237cebb0",
    "533a6c4c92d307810bf5cedd59d77d9e646e1000c06d4b6daa5be0c1663c9b8b",
    "df4aa2376bad1da70c700f0fef6d7cbaeb1e88724cd0c2452220e0fd70c8f97c",
    "b3d799369f5dd61cb94eafcbe4ccb050ed9d1401b14942ddb8132737d18b254a",
    "1b42a7f3d8db8e0b06431a424bd10bd0da2e5bfb6c5d8a7abbb20d9e241fcaa1"
}
KNOWN_SIZES = {23387928,23387884,7787564,7787520}
def candidate(name, size):
    return size in KNOWN_SIZES or (name.lower().endswith(".wav") and 7000000 <= size <= 25000000)
def audit_public(root):
    def inspect(blob, name):
        if sha(blob) in PRIVATE: raise ValueError(f"Unlicensed audio found: {name}")
        if blob.startswith(b"RIFF") and blob[8:12]==b"WAVE":
            try:
                with wave.open(io.BytesIO(blob)) as f:
                    if f.getnframes()*f.getnchannels()*f.getsampwidth() in KNOWN_SIZES:
                        if sha(f.readframes(f.getnframes())) in PRIVATE:
                            raise ValueError(f"Unlicensed WAV with modified metadata: {name}")
            except (wave.Error,EOFError):
                pass
    for folder,dirs,files in os.walk(root):
        # This is a SOURCE release guard. Never copy private build outputs into a release.
        dirs[:]=[d for d in dirs if d not in {".git","build",".artifacts",".gradle",".kotlin",".idea","node_modules","out"} and not (Path(folder)/d).is_symlink()]
        for name in files:
            path=Path(folder)/name
            if path.is_symlink(): raise ValueError(f"Cannot audit linked source file: {path}")
            if candidate(name,path.stat().st_size): inspect(path.read_bytes(),path.relative_to(root))
            if path.suffix.lower() in {".zip",".jar",".apk",".aab",".aar"} and zipfile.is_zipfile(path):
                with zipfile.ZipFile(path) as z:
                    for entry in z.infolist():
                        if not entry.is_dir() and candidate(entry.filename,entry.file_size):
                            inspect(z.read(entry),f"{path.relative_to(root)}!{entry.filename}")

def stage_public(root: Path, check_only: bool) -> None:
    root=root.resolve()
    if not check_only and (root==HERE or root in HERE.parents or HERE in root.parents):
        raise ValueError("Use a SEPARATE source checkout. The local project and its builds remain private.")
    native=root/"cremacloud-wiiu"
    shared=root/"shared/src/commonMain/composeResources/files/wiiu_audio"
    kotlin=root/"shared/src/commonMain/kotlin/com/cremacloud/core"
    if not all((root/name).is_file() for name in ("settings.gradle.kts","cremacloud-wiiu/audio.c")):
        raise ValueError("Not a complete CreamCloud source checkout")
    def dest(path: Path) -> Path:
        if path.resolve()!=path or not path.resolve().is_relative_to(root): raise ValueError("Refusing symlink or external target")
        return path
    wav=dest(shared/"music/saucer-lane-01.wav")
    with wave.open(str(wav)) as f:
        assert (f.getnchannels(),f.getsampwidth(),f.getframerate(),f.getnframes())==(2,2,24000,500870)
        pcm=array.array("h"); pcm.frombytes(f.readframes(f.getnframes()));pcm.byteswap()
    raw=wav.read_bytes()
    if sha(raw)!="76d40729b494ee7eab764f7d3b5bc7100090fb8b77a73df9f11bc193af31b728": raise ValueError("Unexpected CC0 fallback source")
    public_native=b'#pragma once\n#define CREAM_SYSTEM_DEFAULT_NAME "Morning Pour"\n'
    public_kotlin='package com.cremacloud.core\n\ninternal const val systemMusicDefaultName = "Morning Pour · Wii U"\n'.encode()
    replacements={native/"system_music_edition.h":public_native,kotlin/"SystemMusicEdition.kt":public_kotlin,
        shared/"coffee_time.wav":raw,native/"content/background.pcm":pcm.tobytes()}
    for notice in (root/"docs/SYSTEM-MUSIC.md",shared/"music/CREDITS.md",native/"content/system-music/CREDITS.md"):
        notice=dest(notice);lines=notice.read_text(encoding="utf8").splitlines()
        lines=[line for line in lines if not line.startswith("| Coffee Time |")]
        lines=[line.replace("Coffee Time remains lossless on all three.", "The lossless system default is Morning Pour; old selection IDs remain supported.") for line in lines]
        replacements[notice]=("\n".join(lines)+"\n").encode()
    for f,b in replacements.items():
        f=dest(f)
        if check_only:
            if not f.is_file() or f.read_bytes()!=b: raise ValueError(f"Public resource mismatch: {f.relative_to(root)}")
        elif not f.is_file() or f.read_bytes()!=b:
            with tempfile.NamedTemporaryFile(dir=f.parent,delete=False) as tmp:
                tmp.write(b);name=tmp.name
            os.replace(name,f)
    audit_public(root)
    print("Verified public system music: Morning Pour by Sheetwise Studio (CC0). Build fresh packages from this checkout, not the private build directory.")
if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("checkout",type=Path);parser.add_argument("--check",action="store_true")
    options=parser.parse_args();stage_public(options.checkout,options.check)

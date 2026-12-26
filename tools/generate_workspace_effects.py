from pathlib import Path
import math,struct,wave
# Short original UI motifs: two-note ceramic taps and soft notification chimes.
ROOT = Path(__file__).resolve().parents[1] / "shared/src/commonMain/composeResources/files/wiiu_audio"
TRACKS = {
    "notch_open": [(0,392,.13,.55),(.054,587.33,.20,.76),(.101,783.99,.19,.33)],
    "notch_close": [(0,587.33,.13,.47),(.056,392,.19,.70),(.099,293.66,.16,.32)],
    "notice_info": [(0,523.25,.18,.67),(.091,659.25,.24,.54)],
    "notice_success": [(0,440,.19,.53),(.077,554.37,.19,.55),(.155,659.25,.29,.74),(.212,880,.20,.27)],
    "notice_error": [(0,349.23,.16,.72),(.102,277.18,.26,.61)],
    "notice_leave": [(0,440,.16,.37),(.046,329.63,.15,.26)],
    "notice_delete": [(0,698.46,.09,.46),(.036,523.25,.11,.51),(.083,329.63,.13,.42)],
    "notice_clear": [(0,659.25,.10,.49),(.050,493.88,.12,.52),(.100,369.99,.13,.47),(.148,246.94,.14,.35)],
    "control_on": [(0,457,.09,.51),(.032,685,.12,.49)],
    "control_off": [(0,609,.09,.42),(.031,406,.12,.40)],
}
for name, notes in TRACKS.items():
    rate = 24000
    frames = bytearray()
    for i in range(round(max(t + d for t, _, d, _ in notes) * rate)):
        y = 0.
        for start, pitch, duration, volume in notes:
            t = i / rate - start
            if 0 <= t < duration:
                env = min(1.,t/.009) * math.exp(-5*t/duration) * min(1.,(duration-t)/.034)
                phase = 2 * math.pi * pitch * t
                y += volume * env * (.81*math.sin(phase)+.13*math.sin(2*phase)+.06*math.sin(3*phase))
        frames += struct.pack("<h", round(y * 10500))
    with wave.open(str(ROOT / (name+".wav")), "wb") as out:
        out.setparams((1,2,rate,0,"NONE","not compressed"))
        out.writeframes(frames)


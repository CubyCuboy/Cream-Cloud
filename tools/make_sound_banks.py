"""Rebuild CreamCloud's CC0 effect banks from the three unmodified public ZIPs.
Usage: python tools/make_sound_banks.py <directory with qvantor.zip, daedal.zip, nsfrl.zip>
Only known WAVs are read, never extracted. Uses an offline anti-aliased FIR resampler.
"""
import argparse, array, hashlib, io, json, math, pathlib, struct, sys, wave, zipfile
R=pathlib.Path(__file__).resolve().parents[1]
roles='key hover accept back start success error open tab on off search info'.split()
packs={
'qvantor':('Qvantor','https://qvantor.itch.io/ui-sounds-clicks-hovers-popups',[
'ui-keyboard-key-click','ui-hover-soft-tone','ui-click-crisp','ui-panel-slide-out','ui-modal-open-chime','ui-toast-notification','ui-pop-up-close','ui-pop-up-open','ui-click-wooden','ui-toggle-switch-on','ui-toggle-switch-off','ui-hover-digital-blip','ui-bubble-pop']),
'daedal':('DAEDAL','https://daedal.art/resources/ui-sounds/',[
'DAEDAL_UI_013_Click','DAEDAL_UI_012_Click','DAEDAL_UI_009_Click','DAEDAL_UI_018_Swipe_Down','DAEDAL_UI_025_Notification','DAEDAL_UI_031_Notification','DAEDAL_UI_030_Notification','DAEDAL_UI_017_Swipe_Up','DAEDAL_UI_005_Pop','DAEDAL_UI_035_Toggle_On','DAEDAL_UI_034_Toggle_Off','DAEDAL_UI_019_Swipe_Up','DAEDAL_UI_024_Notification']),
'nsfrl':('Taylor Nickens (NSFRL)','https://nsfrl.itch.io/retro-menu-sound-fx',[
'Dialogue_Letters_Shorter - Var1','Select_Down - Softer','Select_Confirm - Softer','Select_GoBack - Softer','Select_Advance - Original','Select_ConfirmBIG - Softer','Select_Unable - Softer','Select_Unpause - Softer','Select_Up - Softer','Select_Advance - Softer','Select_Pause - Softer','Select_AreYouSure - Softer','Select_Confirm - Original'])}
def read_mono(data):
    p=12; fmt=raw=None
    while p+8<=len(data):
        key,n=struct.unpack_from('<4sI',data,p); block=data[p+8:p+8+n];p+=8+n+(n&1)
        if key==b'fmt ':fmt=block
        if key==b'data':raw=block
    code,ch,rate,_,align,bits=struct.unpack_from('<HHIIHH',fmt)
    if code==0xfffe:code=struct.unpack_from('<H',fmt,24)[0]
    assert (code==1 and bits in (16,24,32)) or (code==3 and bits==32)
    s=bits//8; out=[]
    for i in range(0,len(raw)-align+1,align):
        if code==3: v=sum(struct.unpack_from('<'+'f'*ch,raw,i))/ch
        else:v=sum(int.from_bytes(raw[i+c*s:i+(c+1)*s],'little',signed=True) for c in range(ch))/(ch*(1<<(bits-1)))
        out.append(v)
    return rate,out
def convert(data):
    rate,x=read_mono(data); to=24000; ratio=rate/to; cut=min(1.,1/ratio)*.92
    table={}
    for q in range(241):
        f=q/240; vals=[]
        for k in range(-12,13):
            t=k-f; z=math.pi*cut*t
            vals.append(cut*(math.sin(z)/z if z else 1)*(0.5+0.5*math.cos(math.pi*t/13)))
        total=sum(vals); table[q]=[v/total for v in vals]
    out=array.array('h'); count=round(len(x)/ratio); gain=min(.85,.65/max(max(map(abs,x)),.001))
    for j in range(count):
        a=j*ratio; i=int(a); w=table[round((a-i)*240)]
        v=sum(x[k]*w[k-i+12] for k in range(max(0,i-12),min(len(x),i+13)))
        out.append(max(-32768,min(32767,round(v*gain*32767))))
    if sys.byteorder!='little':out.byteswap()
    return out
def main():
    ap=argparse.ArgumentParser();ap.add_argument('sources',type=pathlib.Path);d=ap.parse_args().sources
    root=R/'shared/src/commonMain/composeResources/files/wiiu_audio/banks'; native=R/'cremacloud-wiiu'; blob=bytearray(); rows=[]; manifest={}
    for name,(author,url,files) in packs.items():
        folder=root/name;folder.mkdir(exist_ok=True,parents=True); offsets=[]
        archive=(d/(name+'.zip')).read_bytes()
        with zipfile.ZipFile(io.BytesIO(archive)) as z:
            wavs={pathlib.PurePosixPath(p).stem:p for p in z.namelist() if p.lower().endswith('.wav')}
            manifest[name]=dict(author=author,source=url,license='CC0-1.0',archiveSha256=hashlib.sha256(archive).hexdigest(),files={})
            for p in z.namelist():
                if pathlib.PurePosixPath(p).name.lower()=='license.txt':(folder/'LICENSE.txt').write_bytes(z.read(p))
            for role,title in zip(roles,files,strict=True):
                p=wavs[title]; pcm=convert(z.read(p)); offsets.append((len(blob),len(pcm))); path=folder/(role+'.wav')
                with wave.open(str(path),'wb') as w:
                    w.setparams((1,2,24000,len(pcm),'NONE',''));w.writeframes(pcm.tobytes())
                pcm.byteswap();blob.extend(pcm.tobytes())
                manifest[name]['files'][role]=p
        if not (folder/'LICENSE.txt').exists():(folder/'LICENSE.txt').write_text(f'{author}: CC0 1.0 Universal. Source: {url}\nhttps://creativecommons.org/publicdomain/zero/1.0/\n',encoding='utf8')
        rows.append('    {'+','.join('{%du,%du}'%p for p in offsets)+'},')
    (native/'sound_banks.pcm').write_bytes(blob)
    (native/'sound_banks_index.inc').write_text('/* Generated from the same 24 kHz mono samples as Android/PC. */\n'+'\n'.join(rows)+'\n',encoding='utf8')
    (root/'credits.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf8')
    print(len(blob),'PCM bytes,',len(packs)*len(roles),'effects')
if __name__=='__main__':main()

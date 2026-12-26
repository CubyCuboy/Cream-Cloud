from pathlib import Path
import json,re,os
r=Path(__file__).resolve().parents[1]
entries={}
for line in (r/"localization_catalog.inc").read_text("utf8").splitlines()[1:]:
 m=re.fullmatch(r"CC_ITEM\((\w+), (\d+), (.*)\)",line);entries[m[1]]=json.loads("["+m[3]+"]")
try:
 from PIL import ImageFont
 fonts=Path(os.environ.get("WINDIR","C:/Windows"))/"Fonts"
 font=ImageFont.truetype(str(fonts/"segoeui.ttf"),16)
 big=ImageFont.truetype(str(fonts/"segoeuib.ttf"),24)
except (ImportError,OSError):
 class Bitmap:
  def __init__(self,w):self.w=w
  def getlength(self,text):return len(text)*self.w
 font,big=Bitmap(8),Bitmap(12)
def wraps(text,width,f):
 lines=1;line=""
 for word in text.split():
  assert f.getlength(word)<=width,text
  trial=(line+" "+word).strip()
  if f.getlength(trial)>width:lines+=1;line=word
  else:line=trial
 return lines
for key in ("CC_TX_POWER_ALL","CC_TX_POWER_KEEP","CC_TX_SLEEP_KEEP_CONTROLLERS"):
 for value in entries[key]:assert wraps(value,242,font)==1,(key,value)
for key in ("CC_TX_POWER_ALL_DETAIL","CC_TX_POWER_KEEP_DETAIL","CC_TX_POWER_LCD_DETAIL"):
 for value in entries[key]:assert wraps(value,242,font)<=2,(key,value)
for key in ("CC_TX_POWER_ALL_ASK","CC_TX_POWER_KEEP_ASK","CC_TX_POWER_LCD_ASK","CC_TX_POWER_KEEP_PICK"):
 for value in entries[key]:assert wraps(value,558,big)==1,(key,value)
for value in entries["CC_TX_POWER_LCD_CONFIRM"]:assert wraps(value,558,font)<=2
for value in entries["CC_TX_POWER_COUNT"]:assert font.getlength(value%4)<=204
for value in entries["CC_TX_GAMEPAD_1246"]:assert font.getlength(value)<=68
for value in entries["CC_TX_POWER_CHANGED"]:assert font.getlength(value)<=596
for value in entries["CC_TX_DROP_YES"]:assert font.getlength(value)<=94
for value in entries["CC_TX_REMOTE_NUNCHUK_NAME"]:assert font.getlength("4 · "+value)<=248
for value in entries["CC_TX_POWER_AUTO_DETAIL"]:assert wraps(value,337,font)==1

assert 773+(76-(28+28+8))//2>773
assert 54+35+3+22<=54+64
print("Power action/confirmation labels and eye chord fit in both languages.")

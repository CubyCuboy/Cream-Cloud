"""Generate the original, approved controller silhouette coverage, independent of palette.
No external artwork is read. Run with Pillow, optionally --check for reproducibility.
Geometry is the original CreamCloud design used for private preview 04.
"""
from PIL import Image, ImageDraw
from pathlib import Path
import sys

S=4
INK=255
PAPER=0
class Board:
 def __init__(self,w,h):
  self.im=Image.new("L",(w*S,h*S),0);self.d=ImageDraw.Draw(self.im)
 def box(self,b):return tuple(round(a*S) for a in b)
 def rect(self,b,fill,outline=None,width=1,r=0):
  r=round(r*S)
  if r:self.d.rounded_rectangle(self.box(b),radius=r,fill=fill,outline=outline,width=round(width*S))
  else:self.d.rectangle(self.box(b),fill=fill,outline=outline,width=round(width*S))
 def ell(self,b,fill,outline=None,width=1):self.d.ellipse(self.box(b),fill=fill,outline=outline,width=round(width*S))
 def poly(self,pts,fill):self.d.polygon([(round(x*S),round(y*S)) for x,y in pts],fill)
 def line(self,pts,fill,width=2):self.d.line([(round(x*S),round(y*S)) for x,y in pts],fill,width=max(1,round(width*S)),joint="curve")

def cross(b,x,y,s,fill,outline=None):
 a=s/2;k=s*.18
 pts=[(x-k,y-a),(x+k,y-a),(x+k,y-k),(x+a,y-k),(x+a,y+k),(x+k,y+k),(x+k,y+a),(x-k,y+a),(x-k,y+k),(x-a,y+k),(x-a,y-k),(x-k,y-k)]
 b.poly(pts,fill)
 if outline:b.line(pts+[pts[0]],outline,2)

def radial(b,x,y,r,fill,cut,ring=False):
 b.ell((x-r,y-r,x+r,y+r),cut)
 if ring:b.ell((x-r*.66,y-r*.66,x+r*.66,y+r*.66),fill)

def smooth_closed(pts):
 # Catmull–Rom samples keep shoulders/grips continuous at miniature sizes.
 result=[]; n=len(pts)
 for i in range(n):
  p0,p1,p2,p3=[pts[j%n] for j in (i-1,i,i+1,i+2)]
  for k in range(10):
   t=k/10; t2=t*t; t3=t*t2
   result.append(tuple(.5*((2*p1[d])+(-p0[d]+p2[d])*t+(2*p0[d]-5*p1[d]+4*p2[d]-p3[d])*t2+(-p0[d]+3*p1[d]-3*p2[d]+p3[d])*t3) for d in (0,1)))
 return result


def controller(b,kind,x,y,w=250,h=112,fill=INK,cut=PAPER):
 if kind!='gamepad':
  return physical_controller(b,kind,x,y,w,h,fill,cut)
 scale=min(w/250,h/112);x+=(w-250*scale)/2;y+=(h-112*scale)/2
 u=v=scale
 def P(px,py):return (x+px*u,y+py*v)
 def R(a,c,d,e,f=fill,r=0):b.rect((*P(a,c),*P(d,e)),f,r=r*min(u,v))
 def E(px,py,rx,ry=None,f=cut,ring=False):
  ry=rx if ry is None else ry; b.ell((*P(px-rx,py-ry),*P(px+rx,py+ry)),f)
  if ring:b.ell((*P(px-rx*.65,py-ry*.65),*P(px+rx*.65,py+ry*.65)),fill)
 def D(px,py,s):cross(b,*P(px,py),s*min(u,v),cut)
 def F(px,py,s):
  for dx,dy in ((0,-1),(-1,0),(1,0),(0,1)):E(px+dx*s*1.65,py+dy*s*1.65,s*.72)
 def L(pts,f=cut,wi=2):b.line([P(*p) for p in pts],f,wi*min(u,v))
 def Poly(pts,f=fill):b.poly([P(*p) for p in pts],f)
 if kind=='gamepad':
  R(0,2,250,110,fill,29); R(54,19,196,92,cut,4);R(58,23,192,88,fill,1)
  R(91,8,159,15,cut,3);E(125,11,2.6,2.6,fill);E(26,25,13,13,cut,True);E(224,25,13,13,cut,True)
  D(26,56,24);F(224,57,6);E(125,101,5);E(111,101,2.7);E(139,101,2.7);R(29,96,38,98,cut,1); R(212,96,221,98,cut,1)

def physical_controller(b,kind,x,y,w,h,fill,cut):
 # Every family has an independent, approximately physical aspect ratio.
 # A single isotropic scale fits the complete glyph, including its cable.
 nw,nh={'remote':(38,152),'nunchuk':(99,163),'pro':(180,124),'ps':(184,126),'xbox':(180,119)}[kind]
 horizontal=kind in ('remote','nunchuk'); dw,dh=(nh,nw) if horizontal else (nw,nh)
 # For the two thin remote glyphs use the same visual width as the
 # conventional controller family, not all available space.
 wanted=w
 z=min(wanted/dw,h/dh); ox=x+(w-dw*z)/2; oy=y+(h-dh*z)/2
 def p(a,c):return (ox+c*z,oy+(nw-a)*z) if horizontal else (ox+a*z,oy+c*z)
 def bounds(a,c,d,e):
  u,v=p(a,c);U,V=p(d,e);return min(u,U),min(v,V),max(u,U),max(v,V)
 def shape(pts,sm=True):b.poly([p(*q) for q in (smooth_closed(pts) if sm else pts)],fill)
 def rect(a,c,d,e,f=fill,r=0):b.rect(bounds(a,c,d,e),f,r=r*z)
 def circ(a,c,r,f=cut,ring=False):
  b.ell(bounds(a-r,c-r,a+r,c+r),f)
  if ring:b.ell(bounds(a-r*.68,c-r*.68,a+r*.68,c+r*.68),fill)
 def dpad(a,c,r):cross(b,*p(a,c),r*z,cut)
 def face(a,c,r):
  for da,dc in ((0,-1),(1,0),(0,1),(-1,0)):circ(a+da*r*1.72,c+dc*r*1.72,r*.78)
 def line(pts,f=fill,width=2):b.line([p(*q) for q in pts],f,width*z)
 if kind in ('remote','nunchuk'):
  # Original Wii Remote: 148 x 36 mm class silhouette; narrow front,
  # power, D-pad, A, system buttons, speaker, 1/2 and player LEDs.
  rx=0
  rect(rx+1,0,rx+37,148,fill,7);rect(rx+4,7,rx+10,12,cut,2)
  dpad(rx+19,30,21);circ(rx+19,52,8.2,cut,True)
  rect(rx+5,69,rx+12,72,cut,1.5);circ(rx+19,70.5,4.1);rect(rx+26,68,rx+33,73,cut,1.4)
  for i in range(3):
   for j in range(4):circ(rx+13+j*4,82+i*3,1.0)
  circ(rx+19,103,4.5,cut,True);circ(rx+19,118,4.5,cut,True)
  for dx in (8,15,23,30):rect(rx+dx-1.5,135,rx+dx+1.5,138,cut,0.9)
  if kind=='nunchuk':
   # Nunchuk front is a rounded stick head with tapering handle. C/Z
   # live on its back, so only a small shoulder lip is visible here.
   shape([(a-18,c) for a,c in [(76,34),(88,24),(101,25),(110,33),(113,51),(109,65),(104,79),(103,107),(98,123),(88,130),(80,125),(75,114),(76,96),(73,80),(68,63),(67,49)]])
   circ(72,48,13.8,cut,True);rect(64,30,80,32,cut,1)
   # Smooth cable curve from bottom of both devices rather than a hard elbow.
   a=(19,148); c1=(19,174); c2=(77,167); q=(71,126);pts=[]
   for i in range(41):
    t=i/40;v=1-t;pts.append(tuple(v**3*a[d]+3*v*v*t*c1[d]+3*v*t*t*c2[d]+t**3*q[d] for d in (0,1)))
   line(pts,fill,2.8)
  return
 if kind=='pro':
  # Wii U Pro: relatively high shoulders, top-positioned symmetric sticks,
  # distinct rounded grips and lower, central controls.
  pts=[(4,44),(12,20),(23,8),(41,5),(54,8),(70,16),(110,16),(126,8),(139,5),(157,8),(168,20),(176,44),(179,78),(174,106),(165,120),(154,123),(141,114),(123,92),(114,86),(66,86),(57,92),(39,114),(26,123),(15,120),(6,106),(1,78)]
  shape(pts);rect(27,3,43,8,fill,1.5);rect(137,3,153,8,fill,1.5)
  circ(43,34,12.3,cut,True);circ(137,34,12.3,cut,True);dpad(43,67,24);face(137,65,6.8)
  for a in (76,90,104):circ(a,45,3.1)
  circ(90,60,4.1);circ(90,75,2.5)
 elif kind=='ps':
  # DualSense: two distinct sculpted shoulder lobes, angular centre
  # touchpad, tapered lower plate and flaring rounded grip ends.
  pts=[(7,30),(15,14),(26,7),(40,5),(52,7),(63,15),(121,15),(132,7),(144,5),(158,7),(169,14),(177,30),(182,59),(183,82),(181,103),(173,121),(163,125),(152,121),(144,104),(132,91),(117,85),(67,85),(52,91),(40,104),(32,121),(21,125),(11,121),(3,103),(1,82),(2,59)]
  shape(pts)
  # Touch surface trapezoid flares above, with the characteristic narrow
  # light strip / shell seam drawn as negative space.
  path=[(65,21),(119,21),(120,24),(116,39),(112,43),(72,43),(68,39),(64,24)]
  b.poly([p(*q) for q in path],cut)
  inner=[(67,24),(117,24),(116,27),(113,38),(111,40),(73,40),(71,38),(68,27)]
  b.poly([p(*q) for q in inner],fill)
  line([(60,23),(63,39),(69,46)],cut,1.3);line([(124,23),(121,39),(115,46)],cut,1.3)
  # The lower touchpad and black centre surround are expressed by subtle
  # narrow seams instead of inventing a brand logo or flattening the shell.
  line([(51,56),(53,76),(65,84)],cut,1.5);line([(133,56),(131,76),(119,84)],cut,1.5)
  # Segmented PS D-pad matches the physical four distinct arrow caps.
  for dx,dy in ((0,-8),(8,0),(0,8),(-8,0)):
   rect(40+dx-3.2,43+dy-3.2,40+dx+3.2,43+dy+3.2,cut,1.2)
  face(144,43,6.8);circ(73,65,11.5,cut,True);circ(111,65,11.5,cut,True)
  circ(92,54,3.6);rect(87,72,97,74,cut,1);rect(90,78,94,80,cut,1)
  rect(53,27,56,32,cut,1);rect(128,27,131,32,cut,1)
 else:
  # Xbox Series: asymmetric sticks, broad shoulders and lower circular pad.
  pts=[(6,38),(15,17),(28,6),(47,2),(64,9),(116,9),(133,2),(152,6),(165,17),(174,38),(179,69),(178,94),(169,113),(158,118),(144,111),(127,92),(117,86),(63,86),(53,92),(36,111),(22,118),(11,113),(2,94),(1,69)]
  shape(pts);circ(43,35,13,cut,True);face(137,35,7.4);circ(110,66,12.2,cut,True)
  dpad(64,66,23);circ(90,22,6.3,cut,True)
  circ(77,39,3.5);circ(103,39,3.5);circ(90,52,2.7)



# A real Classic Controller remains a separate silhouette (not a falsely
# depicted Pro Controller when connected). Its classic two lower sticks and
# shoulder lobes are kept independent of configured button aliases.
def classic(b,w,h):
 shape=[(5,35),(14,15),(29,8),(53,8),(72,12),(112,12),(131,8),(155,8),(170,15),(179,35),(181,60),(174,81),(153,90),(31,90),(10,81),(3,60)]
 b.poly(smooth_closed(shape),INK)
 cross(b,38,35,22,PAPER)
 for dx,dy in ((0,-10),(-10,0),(10,0),(0,10)):
  b.ell((146+dx-5,35+dy-5,146+dx+5,35+dy+5),PAPER)
 for x in (70,114):
  b.ell((x-12,61-12,x+12,61+12),PAPER)
  b.ell((x-8,61-8,x+8,61+8),INK)
 for x in (79,92,105):b.ell((x-2,29-2,x+2,29+2),PAPER)

art=[("gamepad",250,112),("remote",152,38),("nunchuk",163,99),("pro",180,124),("ps",184,126),("xbox",180,119),("classic",184,98)]
out=["// Generated by tools/generate_controller_art.py. Own vector artwork only."]
for kind,w,h in art:
 b=Board(w,h)
 if kind=="classic":classic(b,w,h)
 else:controller(b,kind,0,0,w,h)
 im=b.im.resize((w,h),Image.Resampling.BOX)
 # Crop empty margins, but preserve actual physical proportion; paired remote
 # includes the full curved connector. Exact source coverage is area averaged.
 im=im.crop(im.getbbox())
 w,h=im.size
 pixels=im.tobytes()
 packed=[];i=0
 while i<len(pixels):
  n=1
  while i+n<len(pixels) and n<255 and pixels[i+n]==pixels[i]:n+=1
  packed.extend((n,pixels[i]));i+=n
 out.append(f"enum {{ CC_ART_{kind.upper()}_W={w}, CC_ART_{kind.upper()}_H={h} }};")
 out.append(f"static const uint8_t cc_art_{kind}[]={{")
 for i in range(0,len(packed),32):out.append("    "+",".join(map(str,packed[i:i+32]))+",")
 out.append("};")
 print(kind,w,h,len(packed))
target=Path(__file__).resolve().parents[1]/"cremacloud-wiiu/controller_art.inc"
data="\n".join(out)+"\n"
if "--check" in sys.argv:
 assert target.read_text("ascii")==data,"stale controller_art.inc"
else:target.write_text(data,"ascii",newline="\n")

"""Build the themed welcome sprites offline (Pillow). Shapes trace the bundled launcher mark."""
from math import sin, pi
from pathlib import Path
import re
from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / "shared/src/commonMain"
DEST = MAIN / "composeResources/drawable"
REFERENCE = ROOT / "iconos/paquetes/icono-azul.png"
SIZE, SS = 160, 3
COLS, ROWS = 6, 3
FRAMES = COLS * ROWS
PALETTES = {"clasico": "Clasico", "pastel": "Pastel", "neon": "Neon", "verde": "Verde", "cafe": "Cafe"}
N = SIZE * SS

# Artwork coordinates match the reference icon; separate masks let the steam move
# without deforming the shape of the cup, handle, bean or cloud.
CLOUD = [(123,765),(124,689,155,637,201,613),(207,519,292,447,397,472),
         (415,350,514,264,644,264),(785,261,918,382,901,534),
         (1019,538,1110,640,1110,766),(1110,912,1007,1019,873,1019),
         (873,1019,366,1019,366,1019),(234,1019,123,919,123,765)]
CUP = [(372,633),(371,607,418,596,486,596),(555,595,642,593,703,598),
       (769,600,822,600,817,636),(819,725,779,839,710,900),
       (700,908,687,914,674,914),(651,914,545,914,523,914),
       (497,913,482,900,467,886),(405,825,370,731,372,633)]
HANDLE = [(791,666),(854,630,907,645,928,691),(960,759,911,836,822,852),
          (790,858,758,861,726,853),(726,842,737,817,746,806),
          (812,832,870,792,879,748),(892,700,854,679,807,710),(802,700,795,682,791,666)]
BEAN = [(534,837),(482,792,554,693,623,685),(683,675,719,723,693,787),
        (673,838,628,868,583,869),(554,870,547,857,534,837)]
BEAN_SEAM = [(525,839),(527,818,544,803,567,795),(605,781,600,768,629,735),
             (646,715,676,705,693,717),(674,716,650,731,639,750),
             (620,784,603,802,569,812),(546,821,535,835,539,850),(535,846,530,843,525,839)]
STEAM_L = [(558,599),(468,550,497,474,585,425),(630,399,693,378,649,317),
           (696,336,729,391,709,436),(686,486,620,467,579,505),(538,535,531,570,558,599)]
STEAM_R = [(609,623),(549,593,567,553,606,526),(641,501,710,503,735,469),
           (746,454,751,438,749,425),(780,465,777,507,743,532),
           (710,556,668,544,628,561),(600,579,590,601,609,623)]

def mix(a, b, t):
    return tuple(round(x+(y-x)*t) for x,y in zip(a,b))

def smooth(t):
    t=min(1,max(0,t))
    return t*t*(3-2*t)

def inside_path(path, warp=lambda x,y:(x,y), shift=0):
    points=[]
    x,y=path[0]
    points.append(warp(x,y))
    for a,b,c,d,e,f in path[1:]:
        for j in range(1,25):
            t=j/24
            u=1-t
            points.append(warp(u*u*u*x+3*u*u*t*a+3*u*t*t*c+t*t*t*e,
                               u*u*u*y+3*u*u*t*b+3*u*t*t*d+t*t*t*f))
        x,y=e,f
    return [((u-70)*N/1120,(v+shift-125)*N/1120) for u,v in points]

def fill(img, points, hi, lo=None, shine=0):
    mask=Image.new("L",img.size)
    ImageDraw.Draw(mask).polygon(points,fill=255)
    if lo is None:
        layer=Image.new("RGBA",img.size,hi)
    else:
        ymin=min(y for x,y in points)
        ymax=max(y for x,y in points)
        layer=Image.new("RGBA",img.size)
        draw=ImageDraw.Draw(layer)
        for y in range(max(0,int(ymin)),min(N,int(ymax)+2)):
            p=min(1,max(0,(y-ymin)/max(1,ymax-ymin)))
            color=mix(hi,lo,p)
            if shine:
                color=mix(color,(255,255,255),shine*max(0,1-abs(p-.13)*6)**2)
            draw.line((0,y,N,y),fill=(*color,255))
    if len(hi)==4:
        mask=ImageChops.multiply(mask,Image.new("L",img.size,hi[3]))
    layer.putalpha(mask)
    img.alpha_composite(layer)

def steam(img,path,ink,t,start,peak,glass,shift):
    rise=smooth((t-start)/.60)
    drift=smooth((t-.20)/.72)
    apex=min(y for x,y in [path[0]]+[(el[i],el[i+1]) for el in path[1:] for i in (0,2,4)])
    base=path[0][1]
    height=base-apex
    strength=smooth((t-start)/.27)
    def deform(x,y):
        q=max(0,min(1,(base-y)/height))
        offset=q*q*(25*sin(pi*(t*1.23-q*.43)+peak)+24*drift)
        return x+offset, base-(base-y)*(.35+.65*rise)-q*q*22*drift
    points=inside_path(path,deform,shift)
    mask=Image.new("L",img.size)
    ImageDraw.Draw(mask).polygon(points, fill=255)
    top=min(y for x,y in points)
    bottom=max(y for x,y in points)
    fading=Image.new("L",img.size)
    d=ImageDraw.Draw(fading)
    for y in range(max(0,int(top)),min(N,int(bottom)+2)):
        q=min(1,max(0,(y-top)/max(1,bottom-top)))
        alpha=strength*(.84+.16*q)*(1-(1-q)**3*.62*smooth((t-.48)/.52))
        d.line((0,y,N,y),fill=round(255*alpha))
    mask=ImageChops.multiply(mask,fading)
    if glass:
        glow=Image.new("RGBA",img.size,(*ink,0))
        glow.putalpha(mask.filter(ImageFilter.GaussianBlur(2.4*SS)).point(lambda n:n//5))
        img.alpha_composite(glow)
    layer=Image.new("RGBA",img.size,(*ink,0))
    layer.putalpha(mask)
    img.alpha_composite(layer)

def frame(accent,index,glass):
    t=index/(FRAMES-1)
    lift=25*(1-smooth(t/.48))
    img=Image.new("RGBA",(N,N))
    white=mix(accent,(255,255,252),.93)
    blueglass=mix(accent,(237,245,254),.46)
    dark=mix(accent,(14,17,34),.68)
    deeper=mix(accent,(11,10,17),.78)
    cloud=inside_path(CLOUD,shift=lift)
    if glass:
        shadow=Image.new("RGBA",img.size)
        fill(shadow,[(x,y+8*SS) for x,y in cloud],(*dark,120))
        img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(6*SS)))
    fill(img,cloud,white,blueglass if glass else mix(accent,(255,255,255),.79),.28 if glass else 0)
    steam(img,STEAM_L,dark,t,.02,.2,glass,lift)
    steam(img,STEAM_R,dark,t,.14,1.45,glass,lift)
    fill(img,inside_path(HANDLE,shift=lift),dark,deeper,.16 if glass else 0)
    fill(img,inside_path(CUP,shift=lift),dark,deeper if glass else None,.20 if glass else 0)
    rim=[(413,625),(413,610,495,601,602,599),(707,596,784,608,784,622),
         (784,638,694,648,600,647),(490,646,413,640,413,625)]
    fill(img,inside_path(rim,shift=lift),white,blueglass if glass else None)
    fill(img,inside_path(BEAN,shift=lift),white,blueglass if glass else None)
    fill(img,inside_path(BEAN_SEAM,shift=lift),dark)
    return img.resize((SIZE,SIZE),Image.Resampling.LANCZOS)

def main():
    with Image.open(REFERENCE) as ref:
        if ref.width != ref.height or ref.width < 640:
            raise ValueError("Update trace coordinates for a different launcher source")
    theme=(MAIN/"kotlin/com/cremacloud/ui/CremaTheme.kt").read_text(encoding="utf8")
    for name,kotlin_name in PALETTES.items():
        match=re.search(rf"private val WiiU{kotlin_name}Colors = \w+\(\s*primary = Color\(0xFF([0-9A-Fa-f]{{6}})\)",theme)
        if not match:
            raise ValueError(f"Missing primary color for {name}")
        color=tuple(bytes.fromhex(match[1]))
        for style in ("solid","aero"):
            atlas=Image.new("RGBA",(COLS*SIZE,ROWS*SIZE))
            for i in range(FRAMES):
                atlas.paste(frame(color,i,style=="aero"),(i%COLS*SIZE,i//COLS*SIZE))
            atlas.save(DEST/f"welcome_{name}_{style}.png",optimize=True)

if __name__=="__main__":
    main()

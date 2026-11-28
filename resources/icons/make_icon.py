from PIL import Image, ImageDraw, ImageFilter
import sys
S=1024; k=S/256
def sc(*v): return [x*k for x in v]
def grad(w,h,c1,c2):
    g=Image.new('RGBA',(w,h))
    d=ImageDraw.Draw(g)
    for y in range(h):
        t=y/(h-1)
        d.line([(0,y),(w,y)],fill=tuple(int(c1[i]+(c2[i]-c1[i])*t) for i in range(3))+(255,))
    return g
img=Image.new('RGBA',(S,S),(0,0,0,0))
# shadow
sh=Image.new('RGBA',(S,S),(0,0,0,0)); ImageDraw.Draw(sh).rounded_rectangle(sc(18,24,238,244),radius=52*k,fill=(0,0,0,90))
img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(10*k)))
# tile gradient
mask=Image.new('L',(S,S),0); ImageDraw.Draw(mask).rounded_rectangle(sc(16,16,240,240),radius=52*k,fill=255)
tile=grad(S,S,(0x29,0x7b,0xff),(0x5b,0x2e,0xd6))
img.paste(tile,(0,0),mask)
d=ImageDraw.Draw(img)
# gloss on top half
gl=Image.new('RGBA',(S,S),(0,0,0,0)); gd=ImageDraw.Draw(gl)
gd.ellipse(sc(-60,-150,316,120),fill=(255,255,255,26))
img.alpha_composite(Image.composite(gl,Image.new('RGBA',(S,S),(0,0,0,0)),mask))
d=ImageDraw.Draw(img)
# film strip band at top
band=Image.new('RGBA',(S,S),(0,0,0,0)); bd=ImageDraw.Draw(band)
bd.rectangle(sc(0,40,256,64),fill=(10,20,60,110))
for x in range(26,240,22):
    bd.rounded_rectangle(sc(x,46,x+12,58),radius=3*k,fill=(255,255,255,210))
img.alpha_composite(Image.composite(band,Image.new('RGBA',(S,S),(0,0,0,0)),mask))
d=ImageDraw.Draw(img)
# magnifier: handle
d.line(sc(168,186,206,224),fill=(255,190,40,255),width=int(22*k))
d.ellipse(sc(195,213,217,235),fill=(255,190,40,255))
# lens ring + glass
d.ellipse(sc(54,82,186,214),fill=(255,190,40,255))
d.ellipse(sc(66,94,174,202),fill=(255,255,255,255))
# play triangle
d.polygon(sc(103,122, 103,174, 147,148),fill=(0x3d,0x4f,0xe8,255))
out=img.resize((256,256),Image.LANCZOS)
out.save(sys.argv[1]+'.png')
out.save(sys.argv[1]+'.ico',sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])

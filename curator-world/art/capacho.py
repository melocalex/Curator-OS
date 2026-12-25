"""Doormat, authored offline as a PNG: woven straw with a clay-red border."""
from PIL import Image, ImageDraw
import random
random.seed(7); w,h=52,22
im=Image.new("RGBA",(w,h)); px=im.load()
for y in range(h):
    for x in range(w):
        edge=min(x-1,w-2-x,y,h-1-y)
        if x in (0,w-1): 
            if y%3!=2 and 1<y<h-2: px[x,y]=(196,160,104,255)      # fringe
            continue
        if edge==0: c=(74,42,36)
        elif edge<=2: c=(168,70,48) if edge==1 else (138,52,40)
        else:
            weave=(x//2+y)%2
            c=(214,174,112) if weave else (190,148,90)
            if (x+2*y)%11==0: c=(172,130,78)
        n=random.randrange(-6,7); px[x,y]=tuple(max(0,min(255,v+n)) for v in c)+(255,)
d=ImageDraw.Draw(im)
for cx in (w//2,):                                                  # a small woven diamond
    for r,c in ((5,(138,52,40,255)),(3,(226,190,130,255)),(1,(168,70,48,255))):
        d.polygon([(cx-2*r,h//2),(cx,h//2-r),(cx+2*r,h//2),(cx,h//2+r)],fill=c)
im.save("assets/capacho.png")

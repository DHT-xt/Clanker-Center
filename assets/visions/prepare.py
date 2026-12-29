"""Build the two demo skins from the supplied NASA/JPL Visions of the Future posters."""
import os, random, math
from PIL import Image, ImageDraw, ImageFilter, ImageFont
import numpy as np
from pathlib import Path
os.chdir(Path(__file__).resolve().parent)
L=Image.Resampling.LANCZOS

def image(a): return Image.fromarray(np.clip(a,0,255).astype('uint8'))
def rgb(s): return np.array(list(bytes.fromhex(s)),dtype=np.float32)
def smooth(a):
    a=np.clip(a,0,1);return a*a*(3-2*a)
def mix(a,b,v):return a+(b-a)*v[...,None]
def stars(im,n,seed=42):
    r=random.Random(seed);d=ImageDraw.Draw(im,'RGBA');w,h=im.size
    for i in range(n):
        x,y=r.randrange(w),r.randrange(h);alpha=int(23+178*r.random()**4)
        d.ellipse((x,y,x+1,y+1),fill=(212,217,255,alpha))
        if i%44==1:
            for a in range(1,9):
                col=(200,228,255,int(153/a)); d.line((x-a,y,x+a,y),col);d.line((x,y-a*1.3,x,y+a*1.3),col)
    return im

def sky(w,h,jup):
    y,x=np.mgrid[:h,:w].astype('f');y/=h;x/=w
    if not jup:
        a=mix(rgb('050510'),rgb('24244A'),np.exp(-((x-.12)**2+(y-.05)**2)*4))
        a+=np.exp(-((x-.98)**2+(y-.83)**2)*4)[...,None]*[29,28,59]
        for i in range(12):
            t=(x+y*.38+i*.18);a+=((t>1.85)&(t<1.93))[...,None]*(.14+.7*y[...,None])*[5,5,10]
    else:
        t=x+.12*np.cos(y*3+.2)+.06*np.sin(x*6+y*3);a=mix(rgb('0D091D'),rgb('211D34'),1-y)
        for pos,width,c in [(.08,.14,[24,74,70]),(.40,.12,[78,26,92]),(.47,.054,[35,18,62]),(.78,.22,[20,78,88]),(1.02,.07,[94,34,82])]:
            a+=np.exp(-((t-pos)/width)**2)[...,None]*np.array(c)*(.41+.51*(1-y)+.08*np.sin(159*t))[...,None]
        a=mix(a,rgb('170D20'),smooth((y-.58)*2.55)*.72)
        a=mix(a,rgb('0D091D'),(1-smooth(y*6))*.56)
    return stars(image(a),3800)

def banner(p,jup):
    # Anchor the focus at the right and let the left sky extend under the controls.
    W,H=4096,406;y,x=np.mgrid[:H,:W].astype('f');u=(W-x)/2;v=y/H
    if jup:
        t=u+v*70+10*np.sin(v*4+u/130)
        a=mix(rgb('120D28'),rgb('301832'),v)
        for pos,width,c in [(550,170,[53,29,91]),(520,36,[34,13,38]),(372,76,[16,76,93]),(675,80,[37,16,40])]:
            a+=np.exp(-((t-pos)/width)**2)[...,None]*np.array(c)*(.9+.1*np.sin(t*.12))[...,None]
        a=mix(a,rgb('190D22'),smooth((v-.54)*2)*.93)
        # Keep one scale for the balloons; extend the aurora using a second sky crop.
        sx=np.clip(1023-u*2.95,0,1023);sy=535+v*599
        scene=np.asarray(p)[sy.astype(int),sx.astype(int)].astype('f')
        curtain=np.asarray(p)[(103+v*447).astype(int),np.clip(143+(585-u)*2.04,0,1019).astype(int)].astype('f')
        fade=smooth((u-243)/150)*smooth((645-u)/180)*(1-smooth((v-.45)*2))
        a=mix(a,curtain,fade*.74)
        a=mix(a,scene,smooth((347-u)/93))
        return stars(image(a),1100)
    a=mix(rgb('09091C'),rgb('24244A'),v*.56)
    for i in range(9):
        t=u-v*(120+i*20)-i*45
        a+=((t>271)&(t<314))[...,None]*[4,4,9]
    a=mix(a,rgb('010108'),np.exp(-((u-402)/270)**2))
    p2=p.copy();p2.paste(p.crop((0,96,460,191)).transpose(Image.Transpose.FLIP_TOP_BOTTOM),(0,0))
    scene=np.asarray(p2)[(v*550+1).astype(int),np.clip(1023-u*2.71,0,1023).astype(int)].astype('f')
    a=mix(a,scene,smooth((379-u)/70))
    # A procession from the lower half of the poster leads into the planet.
    q=np.asarray(p)[(np.clip(v*400+751,0,1210)).astype(int),np.clip((578-u)*2.21,0,547).astype(int)].astype('f')
    a=mix(a,q,smooth((578-u)/82)*smooth((u-330)/113)*smooth((v-.65)*19))
    out=stars(image(a),1260);d=ImageDraw.Draw(out,'RGBA')
    for radius in [524,533,575]:d.ellipse((W-280-radius,315-radius,W-280+radius,315+radius),outline=(193,193,251,98),width=1)
    for dx,dy,z in [(394,83,8),(389,218,13),(521,137,6),(463,58,4)]:
        x=W-2*dx;d.polygon([(x-z*.55,dy),(x,dy-z),(x+z*.55,dy),(x,dy+z)],fill=(225,227,248,220))
    return out

def headline(jup):
    # Only the word: the app writes the name after it. The crop is fixed, so the word keeps its size and place.
    # A custom narrow, geometric wordmark and a two-colour bevel for the serif variant.
    if not jup:
        mask=Image.new('L',(1900,230));d=ImageDraw.Draw(mask);x=12
        for c in 'WELCOME':
            def line(*pts,w=22): d.line([(x+u,16+v) for u,v in pts],255,w,joint='curve')
            def arc(box,start,end):d.arc((x+box[0],16+box[1],x+box[2],16+box[3]),start,end,255,22)
            if c=='W':line((6,0),(30,169),(63,51),(96,169),(120,0));x+=36
            if c=='M':line((8,172),(8,0),(52,108),(96,0),(96,172));x+=18
            if c in 'ELH':line((10,0),(10,171))
            if c=='H':line((84,0),(84,171));line((12,85),(82,85),w=14)
            if c=='E':line((0,10),(82,10));line((10,86),(65,86),w=15)
            if c in 'EL':line((0,161),(84,161))
            if c=='C':arc((0,0,91,96),180,360);line((10,46),(10,125));arc((0,75,91,171),0,180)
            if c=='O':d.rounded_rectangle((x,16,x+94,187),48,outline=255,width=22)
            if c=='I':line((10,0),(10,171));x-=62
            if c==',':d.polygon([(x,165),(x+26,165),(x+4,207),(x,207)],255);x-=65
            if c==' ':x-=72
            x+=126
        mask=mask.crop((8,6,1734,208));w,h=mask.size;y,x=np.mgrid[:h,:w];v=y/h
        a=mix(rgb('FFFDF2'),rgb('B9BEEA'),v);a+=((v<.51-.09*np.sin(x*.025))[...,None])*13
        out=image(a);out.putalpha(mask);return out.resize((1104,156),L)
    f=ImageFont.truetype('/usr/share/fonts/noto/NotoSerif-Medium.ttf',146)
    mask=Image.new('L',(1850,254));d=ImageDraw.Draw(mask);d.text((14,-6),'Welcome',font=f,fill=255);mask=mask.crop((15,40,1249,174));w,h=mask.size
    out=Image.new('RGBA',(w+20,h+22))
    for x,y,c in [(10,15,'#30102f'),(10,10,'#45b9b0'),(1,6,'#bd477d'),(5,1,'#ffe3ef')]:out.paste(c,(x,y,x+w,y+h),mask)
    return out.resize((1252,180),L)

def badge(p,jup):
    b=p.crop((113,1270,899,1440) if jup else (28,1250,991,1444));a=np.asarray(b).astype('f');
    if jup:alpha=smooth((a.max(2)-40)/65)
    else:alpha=smooth((a[:,:,0]-37)/34)
    out=image(a);out.putalpha(image(alpha*255));return out.resize((640,140),L)

def tint(src,jup,chart=False):
    a=np.asarray(src.convert('RGBA')).astype('f');h,w=a.shape[:2];y,x=np.mgrid[:h,:w]
    if chart:
        b=mix(rgb('F494CE' if jup else '8185CD'),rgb('6FECDC' if jup else 'EAEAFB'),x/w)
        b[a[:,:,0]>195]=rgb('FFF4FD')
    else:
        z=np.mean(a[:,:,:3],axis=2)/255
        b=mix(rgb('261333' if jup else '161534'),rgb('7BE4E1' if jup else 'E4E6FF'),z**.88)
        if jup: b=mix(b,mix(rgb('341334'),rgb('FFADCF'),z**.9),smooth((x/w+y/h)*.75))
    out=image(b);out.putalpha(image(a[:,:,3]));return out

for jup,folder in enumerate(('pso','jupiter')):
    path=Path(folder);path.mkdir(exist_ok=True);p=Image.open('jupiter.png' if jup else 'pso-j318.png')
    skybox=sky(1680,1050,jup);skybox.save(path/'sky.png');skybox.filter(ImageFilter.GaussianBlur(12)).resize((840,525)).save(path/'frost.png')
    banner(p,jup).save(path/'hero.png');badge(p,jup).save(path/'badge.png');headline(jup).save(path/'welcome.png')
    for i in range(3):tint(Image.open('../proj%d.png'%i),jup).save(path/('proj%d.png'%i))
    for i in range(2):tint(Image.open('../glass/trend%d.png'%i),jup,True).save(path/('trend%d.png'%i))

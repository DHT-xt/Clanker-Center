"""Original artwork for the Eclipse skin. Offline only: NumPy and Pillow."""
from pathlib import Path
import os, math, random
import numpy as np
from PIL import Image, ImageFilter, ImageDraw
os.chdir(Path(__file__).parent)
rng=np.random.default_rng(13112)
rand=random.Random(981)

def color(a):return a[...,None]
def stars(w,h,density):
    sky=np.zeros((h,w,3),dtype=np.float32)
    t=np.arange(-18,19);dy,dx=np.meshgrid(t,t);d=dx*dx+dy*dy
    for i in range(int(w*h*density)):
        x,y=rand.randrange(19,w-19),rand.randrange(19,h-19)
        k=rand.random()**5;bright=rand.uniform(.2,.8)+.6*k
        shade=np.array(rand.choice([(164,199,255),(255,242,219),(228,238,255),(196,206,233)]))*bright
        if i%67==0:
            core=np.exp(-d/2.4)+.22*np.exp(-d/62)+.23*(np.exp(-dx**2/56-dy**2/.6)+np.exp(-dy**2/56-dx**2/.6))
        else:core=np.exp(-d/(.45+1.25*k))+.049*np.exp(-d/11)*k
        sky[y-18:y+19,x-18:x+19]+=color(core)*shade
    return sky

def sky():
    st=stars(2160,1440,.00127)
    im=Image.fromarray(np.clip(st,0,255).astype('uint8'));im.save('stars.png')
    # Preserve specular pinpoints even behind smoked edges.
    blur=Image.blend(im.filter(ImageFilter.GaussianBlur(3.1)),im,.22)
    blur.resize((1440,960),Image.Resampling.LANCZOS).save('frost.png')

def black_hole():
    # Right-aligned strip, in logical pixels. Stylized lensing rather than a physics solver.
    z=3;w,h=1230*z,203*z
    xx,yy=np.meshgrid(np.arange(w,dtype=np.float32)/z-(1230-181),np.arange(h,dtype=np.float32)/z-96)
    x=xx*.994-yy*.11;y=yy*.994+xx*.11
    radius=50;d=np.hypot(x,y);phi=np.arctan2(y,x)
    def gauss(a,s):return np.exp(-np.square(a/s))
    def smooth(q):
        u=np.clip(q,0,1);return u*u*(3-2*u)
    def band(a,seed=0):
        # Correlated filaments: stable fine lines, broad turbulent lanes and hot spots.
        n=np.zeros_like(a)
        for factor,weight in [(0.12,.52),(.41,.38),(1.36,.26),(4,.18),(8,.1)]:
            v=np.clip((a+80)*factor,1,5000)
            g=rng.normal(0,1,5002).astype('float32');j=v.astype('int32');f=v-j
            n+=weight*(g[j]*(1-f)+g[j+1]*f)
        return np.exp(np.clip(n,-1.8,1.4))
    sky=stars(w,h,.00081)*.85
    # Deflect the pinpoints near the lens and shade the central region.
    bx=np.clip(np.rint(xx*z*(1-1400/(d*d+50))+w-181*z).astype(int),0,w-1)
    by=np.clip(np.rint(yy*z*(1-1400/(d*d+50))+96*z).astype(int),0,h-1)
    sky=sky[by,bx]*color(smooth((d-50)/40));sky+=color(gauss(d-58,58))*[10,5,4]
    sky+=color(gauss(d-57,20))*[28,12,3]
    # Gravitationally wrapped rear image: high arch and narrow secondary image below.
    for sign in (-1,1):
        q=y*sign
        projected=np.hypot(x*.83,q/(1.025 if sign<0 else .918))
        ridge=projected-53.5
        shape=smooth((q+2)/17)*smooth((ridge+3.5)/5.2)*gauss(ridge,13.2 if sign<0 else 7)
        roll=1+.14*np.sin(phi*8+.31*ridge)+.07*np.cos(43*phi-ridge)
        glitter=band(ridge+.19*np.sin(11*phi)+.12*np.sin(phi*23))
        arc=shape*roll*(.46+glitter*.63)*(1 if sign<0 else .58)
        sky+=color(arc)*[209,97,26]+color(arc**2)*[57,71,57]
    # Foreshortened moving disk with the hot inner edge curving across the foreground.
    strand=y-3-16.4*gauss(x,69)-1.5*np.sin(x/82)
    plane=np.hypot(x,(strand+9)*6.4)
    uv=strand+.46*np.sin(x*.027+strand*.24)+.14*np.sin(x*.055-strand*.6)
    sheer=gauss(x,199); boost=.97-.42*np.tanh(x/55)
    granular=band(uv*3.8+3*np.sin(plane/60)+.18*np.sin(x*.12))
    filaments=.65+np.clip(.32*np.sin(plane*.43+phi*5)+.36*np.sin(plane*1.09+phi*7)+.25*np.sin(plane*2.62),-.5,.9)
    light=gauss(uv,5.8+.014*abs(x))*(.56+.31*granular+.4*filaments)*boost*sheer
    light+=gauss(uv+3,.84)*boost*sheer*.81+gauss(uv-3.9,.51)*sheer*.37
    light+=gauss(uv,16)*gauss(x,151)*.21
    sky+=color(light)*[221,97,28]+color(light**2)*[84,102,81]
    sky+=color(gauss(strand,1.4)*gauss(x,285))*[99,52,16]
    # Feathered foreground occultation. Protect the circular shadow above the band.
    shadow=smooth((d-47.4)/2.2); front=smooth((strand+14.8)/7.8)
    sky*=color(shadow+(1-shadow)*front)
    edge=gauss(d-50,1.1)*1.13+gauss(d-50,3.4)*.29+gauss(d-50.5,.33)*.64
    sky+=color(edge*(.93+.13*np.cos(4*phi))*(.99-.76*smooth((y-6)/15)))*[239,145,67]
    sky+=color(gauss(d-49,1.15)*smooth((y-22)/16))*[160,72,23]
    sky+=color(gauss(xx+66,25)*gauss(strand,14))*[85,59,37]
    sky+=color(gauss(xx+64,118)*gauss(strand,32))*[27,12,6]
    sky+=color(gauss(xx+405,197)*gauss(yy,94))*[0,9,19]
    sky*=color(.20+.80*smooth((xx+850)/370))
    sky*=color(1-.79*smooth((yy-66)/35))
    sky*=color(1+rng.normal(0,.033,xx.shape));sky*=color(1-.95*(1-shadow)*(1-front))
    im=Image.fromarray(np.clip(sky,0,255).astype('uint8'))
    # Extra black overscan keeps the same lens diameter on ultrawide displays.
    strip=Image.new('RGB',(2688*z,h));strip.paste(im,(strip.width-im.width,0));strip.save('horizon.png')

def gear():
    # Twelve involute-inspired teeth, recessed hub, six bolts and a machined C.
    sz=1536;t=(np.arange(sz)+.5)/sz*2-1; x,y=np.meshgrid(t,t);r=np.hypot(x,y);a=np.arctan2(y,x)
    def smooth(v):
        v=np.clip(v,0,1);return v*v*(3-2*v)
    def g(q,w):return np.exp(-np.square(q/w))
    def line(q,w):return 1-smooth(q/w+.5)
    grain=rng.normal(0,.012,r.shape)+.016*np.cos(r*984)+.011*np.sin(r*721)
    steel=np.interp(y,[-1,-.86,-.54,-.26,-.03,.08,.27,.45,.74,.93,1],[.69,.96,.63,1.05,.76,.42,.53,.77,.91,.51,.94])+.11*np.sin(a*4+.3)+grain
    def rgb(q,tint=(223,235,248)):
        return color(q)*tint
    q=np.abs((a*12/(2*np.pi)+.5)%1-.5)
    outer=.821+.156*(1-smooth((q-.146)/.176))-.01*g(q,.11)
    dist=outer-r
    # Use the height gradient to light each chamfer, including the tooth flanks.
    def bevel(mask,w):
        v=smooth(mask/w);dy,dx=np.gradient(v);return -(dx*.61+dy*.81)*w*sz/3
    rim=steel+.57*bevel(dist,.055)+.52*bevel(r-.68,.037)-.32*g(r-.699,.011)
    im=rgb(rim)
    def over(src,alpha):
        nonlocal im
        im=im*color(1-alpha)+src*color(alpha)
    hub=.07+.11*g(r-.57,.4)+.12*g(r-.655,.022)+grain*.58
    over(rgb(hub,(115,144,179)),line(r-.679,.007))
    over(rgb(.45+.38*np.cos(a+2)+grain),g(r-.636,.009))
    over(rgb(.065+grain),g(r-.597,.012))
    for i in range(6):
        phi=i*np.pi/3+np.pi/6;dx=x-.759*np.cos(phi);dy=y-.759*np.sin(phi);dr=np.hypot(dx,dy)
        over(rgb(.12+.7*dy/.058),line(dr-.045,.005));over(rgb(.025+grain),line(dr-.034,.004))
    # Chamfered terminals and an inset counterform, readable at 36 px.
    c=np.minimum(np.minimum(.552-r,r-.302),np.abs(y)-.615*x+.034)
    over(rgb(.014+grain),line(-c-.014,.009))
    face=steel*1.13+.47*bevel(c,.043)+.16*g(y+x*.57+.17,.13)
    over(rgb(face,(228,241,253)),smooth(c/.006))
    # Cyan triangular index points inward through the C's aperture.
    idx=np.minimum(.548-x,np.minimum(x-.20-.015, .126-abs(y)-.34*(.548-x)))
    over(rgb(.88+.26*bevel(idx,.03)-y,(98,205,252)),smooth(idx/.005))
    data=np.dstack([np.clip(im,0,255),255*smooth(dist/.004)])
    icon=Image.fromarray(data.astype('uint8')).resize((768,768),Image.Resampling.LANCZOS);icon.save('clanker.png')
    for k in [38,41,128]:icon.resize((k,k),Image.Resampling.LANCZOS).save('clanker-'+str(k)+'.png')
if __name__=='__main__':sky();black_hole();gear()

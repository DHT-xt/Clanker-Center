"""Offline artwork for the native console. Requires Pillow and NumPy."""
from PIL import Image,ImageDraw,ImageFilter,ImageChops
import numpy as np, math, random, os
from pathlib import Path
os.chdir(Path(__file__).parent)
rng=np.random.default_rng(11235); rand=random.Random(335)
W,H=1760,440
Y,X=np.mgrid[:H,:W].astype('float32');X/=2;Y/=2

def noise(scale,sy=1):
 a=rng.normal(size=(int(H/scale*sy)+1,int(W/scale)+1)).astype('float32')
 return np.asarray(Image.fromarray(a).resize((W,H),Image.Resampling.BICUBIC))
def v(a):return a[:,:,None]
def light(x,y,rx,ry):return np.exp(-((X-x)/rx)**2-((Y-y)/ry)**2)
def sky():
 n=sum(noise(s)*a for s,a in [(135,.52),(82,.25),(38,.22),(14,.16),(5,.1),(2,.06)])
 space=np.zeros((H,W,3),dtype='float32')+[3,9,21];space+=v(light(470,138,330,120))*[1,33,68]
 nebula=np.exp(-((Y-200+X*.20+n*19)/42)**2)*np.exp(-((X-555)/308)**2)
 space+=v(nebula*(.55+n*.54+n**2*.38))*[17,57,102];space+=v(light(565,38,142,75)*(.7+.36*n))*[38,24,57]
 space+=v(light(154,24,180,120))*[11,19,31]
 for i in range(1420):
  x=rand.randrange(W); y=rand.randrange(H); value=rand.random()**3
  space[y,x]+=np.array([174,212,250])*value
  if i%9==0:
   space[max(0,y-1):y+2,max(0,x-1):x+2]+=np.array([131,163,200])*value*.7
 for x,y,mag in [(471,48,1.2),(518,84,.52),(626,22,.48),(414,145,.52),(321,84,.4),(810,104,.6),(225,44,.3),(564,34,.37),(834,31,.86),(753,44,.3)]:
  space+=v(light(x,y,11*mag,11*mag)+light(x,y,1.1*mag,14*mag)+light(x,y,14*mag,.8*mag))*[49,109,173]+v(light(x,y,2*mag,2*mag))*[255,255,255]
 # Planet surface with cloud bands, sunrise and scattered lights on the dark side.
 dx,dy=X-723,Y-168;radius=139;d=np.hypot(dx,dy);z=np.sqrt(np.maximum(0,radius**2-d*d));limb=(d-radius)
 sun=np.clip((-.87*dx-.63*dy-.93*z)/radius,0,1)
 crack=noise(48)+.67*noise(15)+.4*noise(6)+.23*noise(2)
 clouds=np.clip(noise(89,2)+noise(24,2)*.6+noise(8,2)*.35+noise(3,2)*.34-.20,0,2)
 sea=np.array([8,60,111])+v(np.clip(crack,0,1))*[64,50,11]+v(clouds)*[95,105,112]
 planet=[3,10,19]+v(sun**1.12)*sea+v(np.clip(1-z/radius,0,1)**5*sun)*[44,114,167]
 planet+=v((crack>1.0)*(rng.random((H,W))**12)*np.exp(-sun*14)*(clouds<.3))*[233,149,67]
 space=np.where(v(limb<0),planet,space)
 space+=v((np.exp(-abs(limb)/5)+np.exp(-abs(limb)/24)*.42)*(.06+sun))*[36,126,242]
 space+=v(np.exp(-abs(limb)/1.24)*(.12+sun))*[185,220,240]
 x,y=627,67
 space+=v(light(x,y,72,12)*.48+light(x,y,140,.8)*.76+light(x,y,18,18)+light(x,y,4,5)*3)*[176,209,254]
 space+=v(light(x,y,35,2)*.62+light(x,y,2,28)*.39)*[196,230,251]
 space*=v(np.clip((X-35)/260,0,1)*.93+.07);space+=v(np.clip((280-X)/260,0,1))*[5,14,23]
 space*=v(1-.68*np.clip((Y-165)/52,0,1));space+=v(light(308,100,210,120))*[1,8,14]
 space+=v(noise(1)*1.15);space[::5]*=.92
 Image.fromarray(np.clip(space,0,255).astype('uint8')).save('orbit.png')
sky()
# Fine horizontal satin grain.
texture=np.clip(noise(2,1)*3+noise(55,55)*5+128,0,255).astype('uint8'); Image.fromarray(texture).convert('RGB').save('satin.png')
# Machined emblem, recessed inner facets and oxide-blue enamel.
size=252;im=Image.new('RGBA',(size,size));d=ImageDraw.Draw(im)
def poly(points,col):d.polygon([(x*6,y*6) for x,y in points],col)
shape=[(38,10),(22,1),(4,11),(4,31),(22,41),(38,32),(38,23),(22,32),(12,26),(12,16),(22,10),(30,15)]
poly(shape,'#091626');poly([(x,y-1) for x,y in shape],'#e1f8ff');poly([(x,y-.45) for x,y in shape],'#b4deef');poly([(4,11),(8,13),(8,28),(22,36),(22,40),(4,30)],'#4188bc');poly([(22,36),(38,27),(38,31),(22,40)],'#225b8a');poly([(8,13),(22,5),(34,12),(30,14.6),(22,10),(12,16)],'#6fa7cd');poly([(4,10.6),(22,.5),(38,9.6),(34,11.8),(22,5),(8,13)],'#eefbff');poly([(15,19),(28,12),(36,16),(22,24),(15,27)],'#fa9429');poly([(15,19),(28,12),(36,16),(29,16),(15,24)],'#ffe8ae');im.save('emblem.png')

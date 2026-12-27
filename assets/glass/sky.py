"""Deterministic artwork for the native smoked-glass skin. Run offline only."""
from pathlib import Path
import os, random, math as m
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import cairo as c
os.chdir(Path(__file__).parent)
rng=np.random.default_rng(4211); r=random.Random(2357)
W,H=2112,1344
Y,X=np.mgrid[:H,:W].astype('float32');X/=W;Y/=H
def n(scale):
 p=rng.normal(size=(int(H/scale)+2,int(W/scale)+2)).astype('float32')
 return np.array(Image.fromarray(p).resize((W,H),Image.Resampling.BICUBIC))
def f(x,y,dx,dy):return np.exp(-((X-x)/dx)**2-((Y-y)/dy)**2)
space=np.zeros((H,W,3),dtype='float32')+[3,6,16]
def light(field,col): space[:]+=field[:,:,None]*col
noise=sum(n(k)*w for k,w in [(280,.41),(140,.28),(70,.2),(32,.15),(14,.11),(6,.075),(3,.065),(1,.032)])
mist=n(220)*.44+n(83)*.31+n(44)*.21+n(20)*.13+n(7)*.08+n(2)*.05
light(f(-.05,.08,.32,.5),[24,52,105]);light(f(.68,.8,.42,.25),[24,14,54]);light(f(1,.1,.19,.35),[28,49,91]);light(f(.2,1,.3,.26),[3,55,95]);
for x,y,dx,dy,col in [(.05,.51,.25,.35,[0,86,156]),(.63,.68,.23,.26,[54,60,159]),(.99,.68,.27,.3,[106,50,127]),(.8,.01,.25,.21,[26,57,133]),(.05,.98,.3,.2,[35,70,142])]:
 a=f(x,y,dx,dy);light(a*np.clip(.54+mist*.24+noise*.21,0,1.6),col)
axis=Y-(.7+.19*np.sin(6.2*X-1.2)-.06*np.sin(14*X+2))+.07*noise+.03*mist
density=np.clip(.71+noise*1.05+mist*.54,0,3.2)
ribbon=np.exp(-(axis/.11)**2)*density+np.exp(-(axis/.035)**2)*density**1.8*.34
light(ribbon*(1-X)**1.5,[15,83,122]);light(ribbon*X,[81,48,112]);light(f(.61,.67,.16,.12)*density,[13,45,119]);light(f(.9,.93,.12,.1),[7,25,73]);light(f(.4,.1,.41,.12),[0,6,13])
# A thin, luminous planetary horizon along the bottom of the workspace.
dist=np.hypot((X-.44)*1.57,Y-2.22)-1.28
space*=np.where(dist>0,1,.08)[:,:,None]
light((np.exp(-abs(dist)*29)*.65+np.exp(-abs(dist)*358))*np.exp(-((X-.57)/.28)**2),[45,123,232]);light(f(.585,.957,.098,.021),[88,154,235]);light(f(.585,.96,.025,.008),[205,222,242]);
for i in range(7500):
 x=r.randrange(2,W-2);y=r.randrange(2,H-2);br=r.random()**4
 if dist[y,x]<0:continue
 space[y,x]+=br*np.array([204,224,255]);
 if i%5==0:space[y-1:y+2,x-1:x+2]+=br*np.array([122,147,188])*.6
for i in range(98):
 x=r.randrange(24,W-24);y=r.randrange(24,H-24)
 if dist[y,x]<0:continue
 p=space[y-24:y+24,x-24:x+24];a,b=np.mgrid[-24:24,-24:24];z=.4+r.random()*.6
 p[:]+=np.exp(-(a*a+b*b)/45)[:,:,None]*[33*z,56*z,96*z]+np.exp(-(a*a+b*b)/2)[:,:,None]*[210*z,236*z,255*z]
 if i%4==0:p[:]+=(np.exp(-a*a/153-b*b/1.4)+np.exp(-b*b/153-a*a/1.4))[:,:,None]*[113*z,149*z,206*z]
light(n(1)*.98,[1,1,1]);sky=Image.fromarray(np.clip(space,0,255).astype('uint8'));sky.save('sky.png');sky.filter(ImageFilter.GaussianBlur(13)).resize((1056,672),Image.Resampling.LANCZOS).save('haze.png')

def new(w,h,z=4):
 global s,a
 s=c.ImageSurface(c.FORMAT_ARGB32,w*z,h*z);a=c.Context(s);a.scale(z,z);a.set_line_join(c.LINE_JOIN_ROUND);a.set_line_cap(c.LINE_CAP_ROUND)
def save(name):s.write_to_png(name+'.png')
def grad(g,cs):
 for i,color in enumerate(cs):g.add_color_stop_rgba(i/(len(cs)-1),*color)
 a.set_source(g)
def dot(x,y,r):a.arc(x,y,r,0,m.tau);a.fill()
def ellipse(x,y,rx,ry,tilt,stroke):
 a.save();a.translate(x,y);a.rotate(tilt);a.scale(rx,ry);a.arc(0,0,1,0,m.tau);a.restore();a.set_line_width(stroke);a.stroke()
new(64,64)
grad(c.LinearGradient(6,5,55,59),[(.93,1,1,1),(.34,.90,1,1),(.45,.54,1,1),(.88,.67,1,1)])
a.set_line_width(6.8);a.arc(32,32,21,.16,5.43);a.stroke();ellipse(32,32,32,8,-.44,2.6);dot(54,20,4.4)
a.set_source_rgba(.96,1,1,.94);dot(30.5,32.5,3.8);save('orbit-mark')
for n0,values in enumerate([[71,43,56,26,39,21,12],[79,63,66,38,50,15,23]]):
 new(400,110,3);a.move_to(9,values[0]);
 for i in range(1,7):
  x=9+i*63.6;a.curve_to(x-34,values[i-1],x-30,values[i],x,values[i])
 path=a.copy_path();a.line_to(391,109);a.line_to(9,109);a.close_path();grad(c.LinearGradient(0,12,0,108),[(.38,.86,1,.29),(.26,.62,1,.14),(.35,.5,1,0)]);a.fill()
 for width,alpha in [(12,.035),(7,.055),(4,.12),(2.6,1)]:
  a.append_path(path);a.set_line_width(width);grad(c.LinearGradient(0,0,400,0),[(.66,.58,1,alpha),(.4,.76,1,alpha),(.43,1,1,alpha)]);a.stroke()
 for i,y in enumerate(values):
  x=9+i*63.6;a.set_source_rgba(.32,.91,1,.23);dot(x,y,9 if i==6 else 4.9);a.set_source_rgba(.86,.98,1,1);dot(x,y,4 if i==6 else 2.6)
 save('trend'+str(n0))
# Miniature worlds for the two lower sidebar details.
new(180,102,3)
for i in range(82):a.set_source_rgba(.72,.89,1,r.uniform(.25,.94));dot(r.uniform(6,173),r.uniform(5,85),r.uniform(.2,.74))
grad(c.RadialGradient(91,50,0,91,50,49),[(.32,.66,1,.72),(.3,.5,1,.22),(.17,.34,1,0)]);dot(91,50,49)
grad(c.RadialGradient(74,30,1,87,43,34),[(.87,1,1,1),(.4,.8,1,1),(.27,.39,.81,1),(.09,.1,.31,1),(.025,.06,.14,1)]);dot(90,51,29)
for i in range(5):
 grad(c.LinearGradient(46,37,122,77),[(.65,.74,1,.40),(.72,.86,1,.84),(.64,.55,1,.45)]);a.save();a.translate(90,51);a.rotate(-.28);a.scale(55+i*2,10+i*.6);a.arc(0,0,1,-1.05,4.18);a.restore();a.set_line_width(.3+i*.2);a.stroke()
a.set_source_rgba(.89,.93,1,.93);dot(33,60,1.5);dot(148,18,1.3);save('saturn')

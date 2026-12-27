# Shared artwork only. Not required at runtime.
import cairo as c, random, math as m, os
from pathlib import Path
os.chdir(Path(__file__).parent)
r=random.Random(213)
def rgb(s):return tuple(int(s[i:i+2],16)/255 for i in (0,2,4))
def start(w,h,z=2):
 global s,a
 s=c.ImageSurface(c.FORMAT_ARGB32,w*z,h*z);a=c.Context(s);a.scale(z,z); a.set_line_cap(c.LINE_CAP_ROUND);a.set_line_join(c.LINE_JOIN_ROUND)
def save(n):s.write_to_png(n+'.png')
def color(col,alpha=1):a.set_source_rgba(*rgb(col),alpha)
def stops(g,colors):
 for i,v in enumerate(colors):
  col,al=v if isinstance(v,tuple) else (v,1); g.add_color_stop_rgba(i/(len(colors)-1),*rgb(col),al)
 a.set_source(g)
def grad(x,y,X,Y,*cs):stops(c.LinearGradient(x,y,X,Y),cs)
def glow(x,y,r,col,al):stops(c.RadialGradient(x,y,0,x,y,r),[(col,al),(col,0)]);a.paint()
def p(*ps):
 a.move_to(*ps[0]);
 for u in ps[1:]:a.line_to(*u)
def line(*ps,l=1.7):p(*ps);a.set_line_width(l);a.stroke()
def dot(x,y,r):a.arc(x,y,r,0,6.284);a.fill()
def ring(x,y,r):a.arc(x,y,r,0,6.284);a.stroke()
def box(x,y,w,h,k=1.5):
 for i,(u,v) in enumerate([(x+w-k,y+k),(x+w-k,y+h-k),(x+k,y+h-k),(x+k,y+k)]):a.arc(u,v,k,(i-1)*m.pi/2,i*m.pi/2)
 a.close_path();a.stroke()
for name in 'home chat study tasks project book cube arrow next panel search close check spark code clock plus up mic speaker stop trash expand rotate play copy globe eye file folder panel-right download window'.split():
 for suf,tint in [('', 'a0abbc'),('a','66efd2'),('b','0c2628')]:
  start(24,24,3);color(tint);a.set_line_width(1.75)
  if name=='home':
   for x in [3,13.5]:
    for y in [3,13.5]:box(x,y,7.5,7.5)
  if name=='chat':
   a.move_to(8,19);a.line_to(3,21);a.line_to(3,7);a.curve_to(3,4,5,3.5,7,3.5);a.line_to(17,3.5);a.curve_to(20,3.5,21,5,21,8);a.line_to(21,15);a.curve_to(21,18,20,19,17,19);a.close_path();a.stroke(); line((8,9),(16,9));line((8,13),(13,13))
  if name=='study':line((1,9),(12,3.5),(23,9),(12,14.5),(1,9));line((5,11),(5,17),(12,20),(19,17),(19,11));line((22,10),(22,16))
  if name=='tasks':box(3.5,3.5,17,17,4);line((8,12),(11,15),(16,9))
  if name=='project':line((3,18),(3,5),(10,5),(12,8),(21,8),(21,19),(3,19),(3,18));line((3,11),(21,11))
  if name=='book':box(3,4,4,16,1);box(10,4,3.5,16,1);line((16,5),(20.5,19))
  if name=='cube':line((12,2),(21,7),(21,17),(12,22),(3,17),(3,7),(12,2));line((3,7),(12,12),(21,7));line((12,12),(12,22))
  if name=='arrow':line((4,12),(20,12));line((14,6),(20,12),(14,18))
  if name=='next':line((9,6),(15,12),(9,18))
  if name=='panel':box(2,4,20,16,3);line((9,4),(9,20))
  if name=='search':ring(10.5,10.5,7);line((16,16),(21,21))
  if name=='close':line((6,6),(18,18));line((6,18),(18,6))
  if name=='check':line((5,12),(10,17),(19,7),l=2.6)
  if name=='spark':
   for x,y,k in [(10,13,9),(19,5,3)]:
    for i in range(4):a.save();a.translate(x,y);a.rotate(m.pi/2*i);a.move_to(0,k);a.curve_to(1,k*.25,k*.25,1,k,0);a.stroke();a.restore()
  if name=='code':line((7,6),(2,12),(7,18));line((17,6),(22,12),(17,18));line((14,3),(10,21))
  if name=='clock':ring(12,12,9);line((12,6),(12,12),(16,14))
  if name=='plus':line((4,12),(20,12));line((12,4),(12,20))
  if name=='up':line((5,18),(18,5),(8,5));line((18,5),(18,15))
  if name=='mic':box(8.5,2.5,7,12,3.5);a.arc(12,11,7,0,m.pi);a.stroke();line((12,18),(12,22));line((8.5,22),(15.5,22))
  if name=='speaker':
   p((3,9),(7,9),(12,4.5),(12,19.5),(7,15),(3,15),(3,9));a.close_path();a.stroke()
   for k in (4,8):a.arc(12.5,12,k,-.8,.8);a.stroke()
  if name=='stop':box(6,6,12,12,2)
  if name=='trash':line((4,6.5),(20,6.5));line((9,6),(9,3.5),(15,3.5),(15,6));line((6,7),(7,21),(17,21),(18,7));line((10,11),(10,17));line((14,11),(14,17))
  if name=='expand':line((14,4),(20,4),(20,10));line((20,4),(13.5,10.5));line((10,20),(4,20),(4,14));line((4,20),(10.5,13.5))
  if name=='rotate':a.arc(12,12,8,-.4,4.9);a.stroke();line((20.5,4),(20,9.3),(14.8,8.4))
  if name=='copy':box(8,8,12,12,2.5);line((16,8),(16,4),(4,4),(4,16),(8,16))
  if name=='globe':ring(12,12,9);line((3,12),(21,12));a.save();a.translate(12,12);a.scale(.45,1);a.arc(0,0,9,0,6.284);a.restore();a.stroke()
  if name=='panel-right':box(2,4,20,16,3);line((15,4),(15,20))
  if name=='download':line((12,3),(12,15));line((7,10.5),(12,15.5),(17,10.5));line((4,16),(4,20.5),(20,20.5),(20,16))
  if name=='window':box(3,4,18,16,2.5);line((3,9),(21,9));dot(6,6.6,.9);dot(9,6.6,.9)
  if name=='eye':a.move_to(2,12);a.curve_to(6,4.5,18,4.5,22,12);a.curve_to(18,19.5,6,19.5,2,12);a.close_path();a.stroke();ring(12,12,3)
  if name=='file':line((13,3),(5,3),(5,21),(19,21),(19,9),(13,3),(13,9),(19,9));line((9,13),(15,13));line((9,17),(15,17))
  if name=='folder':line((3,18),(3,5),(10,5),(12,8),(21,8),(21,19),(3,19),(3,18))
  if name=='play':p((7,4.5),(19,12),(7,19.5));a.close_path();a.stroke()
  save(name+suf)
start(36,36,3);grad(8,0,28,36,'96ffdf','38d8c4');p((33,8),(20,1),(4,10),(4,26),(20,35),(33,28),(33,21),(20,28),(10,22),(10,14),(20,8),(27,12));a.close_path();a.fill();color('beadff');p((15,16),(24,11),(30,14.5),(21,20),(15,23));a.fill();save('logo')
# Two layers of parametric curves.
start(700,200);glow(465,75,234,'265381',.38);glow(350,106,155,'149783',.24);glow(608,152,150,'6544ae',.27)
for i in range(75,700,36):
 color('a4dccf',min(.06,(i-75)*.0003));line((i,0),(i,200),l=.65)
 for j in range(28,199,36):
  if i==75:grad(80,0,530,0,('91d2d4',0),('91d2d4',.065));line((80,j),(700,j),l=.65)
  if r.random()<.15:color('9ddbdd',.4);line((i-2,j),(i+2,j),l=.8);line((i,j-2),(i,j+2),l=.8)
for i in range(280):
 x=r.uniform(100,697);y=r.uniform(3,197);color('bcfaff',r.uniform(.08,.76));dot(x,y,r.uniform(.25,1.1))
for j in range(2):
 for i in range(64):
  t=i/63;pts=[]
  for x in range(0,703,2):
   y=108+ (42+22*m.sin(x/71))*m.sin(x/57+t*2.7+j*2.3)+22*m.sin(x/99+3*t)+18*m.cos(x/41+2*t)+24*(t-.5)+j*8
   pts.append((x,y))
  alpha=(.15+.63*t**2) if j else (.14+.6*(1-t)**3)
  grad(10,0,700,0,('39c9b7',0),('37d7ba',alpha*.45),('5affe2',alpha),('83c8ff',alpha),('b094ff',alpha),('cdb6ff',alpha*.32));line(*pts,l=.78)
  for _ in range(3):
   x,y=r.choice(pts[90:]);color('cefffa',r.random()*.85);dot(x,y,r.uniform(.3,1.25))
for x,y in [(250,59),(357,120),(585,34),(486,161),(624,114)]:glow(x,y,11,'8bfbff',.32);color('d5faff');dot(x,y,1.6)
save('waves')
for i in range(3):
 start(56,44,3);a.set_line_width(0);box(0,0,56,44,8) if False else None
 for n,(u,v) in enumerate([(48,8),(48,36),(8,36),(8,8)]):a.arc(u,v,8,(n-1)*m.pi/2,n*m.pi/2)
 a.clip();grad(0,0,56,44,*[('4b3d87','b2a1ed'),('0c373f','22847e'),('b5544a','ffb467')][i]);a.paint()
 if i==0:
  color('fce2f8');dot(36,13,7)
  for j,cl in enumerate(['977cc1','625898','373566','201d43']):
   color(cl);p(*[(x,20+6*j+4*m.sin(x/6+j*2)+2*m.sin(x/3)+r.random()*1.7) for x in range(57)],(56,44),(0,44));a.fill()
 if i==1:
  for j in range(4):
   y=8+5*j;color(['a5ffe8','65eaca','36cbb3','14a898'][j]);p((28,y),(45,y+7),(28,y+14),(11,y+7));a.fill();color('074447');line((11,y+7),(28,y+14),(45,y+7),l=1.2)
 if i==2:
  for k in range(25):
   color('fff2c8',.9-k*.025);line(*[(x,8+1.25*k+8*m.sin(x/10+k/13)+4*m.cos(x/7+k/4)) for x in range(57)],l=1)
 save('proj'+str(i))
for n,vals in enumerate([[73,45,57,28,40,18,11],[82,64,69,39,53,16,26]]):
 start(400,110);color('36404e',.63)
 for y in [12,51,90]:line((7,y),(393,y),l=.7)
 a.move_to(8,vals[0]);
 for i in range(1,7):
  x=8+i*64;a.curve_to(x-36,vals[i-1],x-28,vals[i],x,vals[i])
 path=a.copy_path();a.line_to(392,109);a.line_to(8,109);a.close_path();grad(0,10,0,108,('44ebc5',.26),('44ebc5',0));a.fill();a.append_path(path);color('61e5c7');a.set_line_width(2.6);a.stroke()
 for i,y in enumerate(vals):
  x=8+i*64;color('61e5c7',.23);dot(x,y,8 if i==6 else 0);color('68efd0');dot(x,y,4);color('121921');dot(x,y,2 if i!=6 else 0)
 save('chart'+str(n))

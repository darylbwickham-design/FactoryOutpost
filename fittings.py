import unreal as u,math
from pathlib import Path
path=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
src=path.parents[1]/'OvertimeModular/Modules/FactoryOutpost/Tools/build_models.py'
exec(src.read_text().split('if __name__')[0])
DEST='/FactoryOutpost/Models'
def ring(m,x,y,z,r,h,c,d=0,n=32):
 start=len(m.vertices);m.ring(max(.1,d),r,z,z+h,c,n)
 for k in range(start,len(m.vertices)):
  p=m.vertices[k];m.vertices[k]=[p[0]+x,p[1]+y,p[2]]
# Design axes are OutpostLayoutLibrary local cm. Negative X faces away from the Rift.
# The viewer rotates both these meshes and the native frames by 90 degrees into Lance space.
m=Mesh()
B=m.box
def cycle(pts):
 return zip(pts,pts[1:]+pts[:1])
def plane(points,c):
 # Triangular fan for convex sections.
 a=[sum(v)/len(points) for v in zip(*points)]
 for p,q in cycle(points):
  
  # Single triangle
  v,u=[p[i]-a[i] for i in range(3)],[q[i]-a[i] for i in range(3)]
  n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
  l=math.hypot(*n)
  if l<.0001:continue
  k=len(m.vertices)
  m.vertices.extend([a,p,q]);m.normals.extend([[j/l for j in n]]*3)
  t=(COLORS[c]+.5)/16
  m.uv.extend([[t-.012,.2],[t+.012,.2],[t,.72]])
  m.triangles.append([k,k+1,k+2])
def loft(rows,axis=0,seal=True):
 # cross sections wind counter-clockwise in the YZ (or XY) plane
 last=None
 for x,pts,c in rows:
  pts=[(x,y,z) if axis==0 else (y,z,x) for y,z in pts]
  if last:
   for (a,b),(d,e) in zip(cycle(last),cycle(pts)):m.quad([a,d,e,b],c)
  elif seal:plane(pts,c)
  last=pts
 if seal:plane(last[::-1],rows[-1][-1])
def cut(y,z,w,h,t):
 t=min(t,w*.89,h*.89)
 return [(y-w+t,z-h),(y+w-t,z-h),(y+w,z-h+t),(y+w,z+h-t),(y+w-t,z+h),(y-w+t,z+h),(y-w,z+h-t),(y-w,z-h+t)]
def plate(x1,x2,y,z,w,h,t,c,bevel=2,edge='iron'):
 loft([(x1,cut(y,z,w-bevel,h-bevel,t),c),(x1+bevel,cut(y,z,w,h,t),edge),(x2,cut(y,z,w,h,t),c)])
def cap(x,y,z,w,h,c):
 loft([(z,cut(x,y,w,h,18),c),(z+5,cut(x,y,w,h,18),c),(z+8,cut(x,y,w-3,h-3,16),c)],2)
def cham(y,half,low,high,shoulder):
 return [(y-half,low),(y+half,low),(y+half,high-shoulder-24),(y+half-shoulder*.62,high-12),(y+half-shoulder*.62-25,high),(y-half+shoulder*.62+25,high),(y-half+shoulder*.62,high-12),(y-half,high-shoulder-24)]
def surround(y):
 # No material crosses the opening. The exported game's own SM_Input_01 remains visible.
 # Use the mesh's actual front and back extents, -4338.03 to -4199.52.
 loft([(x,cut(y,168,w,h,t),c) for x,w,h,t,c in [
 (-4193,147,139,21,'black'),(-4301,147,139,21,'gun'),(-4311,136,129,22,'iron'),
 (-4311,122,120,23,'gun'),(-4303,111,114,21,'black'),(-4188,111,114,21,'black')]],0,False)
 # Rear fog substitute only. Nothing solid at the throat.
 plate(-4197,-4185,y,167,115,118,22,'black')
 plate(-4318,-4304,y,287,47,16,9,'black',3)
 for j in (-1,0,1):
  B((-4322,y+j*20,287),(4,7,8),'gold')
 for j in [-1,1]:
  for z in (77,251):
   plate(-4314,-4309,y+j*129,z,4,4,2,'nickel',1)
def bank(s):
 y=1150*s
 # Jacks echo the deck's stepped foot / piston / retaining collar.
 for dy in [-414,414]:
  for z,h,rad,c in [(-155,11,93,'black'),(-144,8,88,'iron')]:
   ring(m,-4125,y+dy,z,rad,h,c,0,16)
 # Depth of the original skirt and rail. The central 9 m remain completely open.
 for z,hh,w,c in [(-150,16,640,'black'),(-134,19,655,'iron'),(-115,100,661,'gun'),(-15,12,665,'black'),(-3,9,662,'iron')]:
  loft([(z,cut(-4145,y,204,w,53),c),(z+hh,cut(-4145,y,204,w,53),c)],2)
 for dx in (-400,0,400):
  plate(-4352,-4340,y+dx,-66,182,44,14,'gun',4)
  for side in [-1,1]:
   plate(-4355,-4350,y+dx+side*157,-64,5,5,2,'iron',1)
 for dx in [-600,-200,200,600]:
  plate(-4355,-4330,y+dx,-62,20,57,9,'black',3)
  B((-4356,y+dx,-42),(2,14,3),'orange')
 # A common tapered shell behind each set of native frames.
 loft([(-4190,cham(y,659,2,314,176),'gun'),(-4020,cham(y,659,2,314,176),'gun'),(-3950,cham(y,614,2,251,109),'iron')])
 # Structural lower sill meets the inlet guard at 55.1 cm.
 loft([(5,cut(-4220,y,125,655,36),'iron'),(46,cut(-4220,y,125,655,36),'gun'),(55,cut(-4220,y,117,646,29),'iron')],2)
 for dy in (-400,0,400):
  surround(y+dy)
  cap(-4116,y+dy,314,83,136,'black')
  cap(-4116,y+dy,322,74,127,'gun')
  for a in (-1,1):
   for b in (-1,1):ring(m,-4116+51*a,y+dy+102*b,330,5,2,'iron',0,8)
  for i in range(-3,4):B((-4116+14*i,y+dy,332),(4,71,2),'black')
 # Fill between the ports. The skin breaks at the top service seams.
 for dy in (-200,200):
  plate(-4306,-4184,y+dy,173,57,130,9,'gun',4)
  plate(-4309,-4304,y+dy,164,26,76,9,'black',2)
  for j in range(-4,5):B((-4311,y+dy,164+j*14),(3,21,3),'iron')
 # Sloping end fairings follow the V22 chamfers down to the deck rim.
 for a in [-1,1]:
  def cheek(o):
   q=[(545,7),(658,7),(658,114),(568,282),(545,294)]
   pts=[(y+a*(v-o),z) for v,z in q]
   return pts if a==1 else pts[::-1]
  loft([(-4309,cheek(8),'gun'),(-4299,cheek(0),'iron'),(-4165,cheek(0),'gun')])
 # A continuous folded lip on the housing, with a narrow safety stripe.
 for z,h,c,t in [(299,15,'black',0),(314,7,'orange',2),(321,5,'iron',0)]:
  path=[(-659,116+z-299),(-563,z-16),(-535,z-2),(535,z-2),(563,z-16),(659,116+z-299)]
  for (u,v),(w,q) in zip(path,path[1:]):
   loft([ (x,[(y+u,v),(y+w,q),(y+w,q+h),(y+u,v+h)],c) for x in (-4311-t,-4190)])
 # Sealed service backs facing the deck. Recessed panel per input, no second terminal.
 for dy in (-400,0,400):
  plate(-3952,-3942,y+dy,133,146,90,17,'black',2)
  plate(-3944,-3938,y+dy,133,137,83,15,'gun',2)
  # Retained service hatches use the same edge breaks as the V22 equipment pads.
  B((-3934,y+dy,193),(4,46,4),'orange')
  for a in [-1,1]:
   for b in [-1,1]:
    B((-3935,y+dy+a*115,133+b*60),(3,8,8),'black')
    B((-3930,y+dy+a*115,133+b*60),(2,4,4),'nickel')
   B((-3934,y+dy+a*90,131),(4,3,58),'iron')
  B((-3933,y+dy,91),(5,55,9),'black')
  B((-3928,y+dy,96),(3,48,3),'iron')
  for j in range(3):B((-3935,y+dy,137+j*12),(4,62,2),'iron')
 # Span back to the deck *under* its handrail, stopping before the two jack rows.
 for a in (-1,1):
  inner=a*s<0 and s<0
  end=-3804 if inner else -3530
  start=-4020
  yc=y+a*303
  loft([(-110,cut((start+end)/2,yc,(end-start)/2,288,21),'gun'),(-28,cut((start+end)/2,yc,(end-start)/2,288,21),'gun'),(-16,cut((start+end)/2,yc,(end-start)/2,288,21),'iron')],2)
  for j in range(4):
   cap((start+end)/2,yc+(j-1.5)*140,-16,(end-start)/2-9,67,'gun')
  # Underhung girders enter the deck below the rear rail.
  for n in [-1,1]:
   B((-3718,yc+n*155,-87),(314,21,40),'iron')

def save(name):
 global m,B
 u.log('FIT '+name+' '+str(m.finish('SM_V22'+name)))
 m=Mesh();B=m.box
for s in [-1,1]:
 bank(s)
 save('Left' if s<0 else 'Right')
surround(0)
B((-4100,0,153),(90,149,161),'gun')
B((-4200,0,-42),(151,156,97),'iron')
B((-3780,0,-61),(255,96,38),'gun')
save('Single')
# Separate crew alcove and integral floor returns. Main aisle and terminal stay untouched.
B((0,0,155),(8,137,155),'gun')
B((0,0,312),(11,140,4),'orange')
for t in [-1,1]:
 B((0,t*131,155),(13,7,157),'iron')
 B((t*10,0,160),(2,114,132),'iron')
 B((t*13,0,254),(2,75,4),'ice')
save('Privacy')
# Top of landing deck = 203.55 above skeleton pivot. Rail shoe undersides at 402.
for z,r,h,c in [(109,521,42,'gun'),(151,540,14,'iron'),(165,541,7,'orange'),(172,540,24,'gun'),(196,536,7.55,'iron')]:
 loft([(z,cut(0,979,r,416,95),c),(z+h,cut(0,979,r,416,95),c)],2)
for side in [-1,1]:
 for j in range(6):B((side*490,746+89*j,205),(8,33,1.6),'gold')
 B((side*410,682,390),(103,205,12),'iron')
 B((side*410,682,374),(96,198,5),'orange')
 B((side*410,682,358),(102,204,11),'gun')
 for i in [-1,1]:
  B((side*410,682+142*i,273),(59,42,75),'gun')
  B((side*410,682+142*i,325),(66,49,10),'iron')
 for j in [738,1250]:
  x=side*362
  for z,r,h,c in [(-883,126,52,'black'),(-831,110,26,'iron'),(-805,97,14,'orange'),(-791,71,796,'gun'),(5,104,27,'iron'),(32,96,84,'gun')]:
   ring(m,x,j,z,r,h,c,0,16)
  for k in range(4):
   ring(m,x,j,-683+180*k,79,14,'iron',0,16)
  B((x+side*71,j,-357),(4,13,301),'orange')
 # Horizontal ties between the supports, with inspection lights along the outside.
 B((side*362,994,-193),(50,270,39),'iron')
 B((side*530,981,141),(13,124,15),'black')
 B((side*544,981,141),(3,97,5),'ice')

for y in [738,1250]:B((0,y,-195),(365,42,39),'gun')
save('Cradle')

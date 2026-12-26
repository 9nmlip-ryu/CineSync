"""Make the coastline of the network globe from land-50m.json of world-atlas
(Natural Earth, public domain; the notice of world-atlas is in desktop/ui/Land.js).

  python tools/land-mask.py land-50m.json desktop/ui/land.mask

One bit per cell of 0.2 degrees, from the south pole up and from 180 W to the east,
high bit first, packed the way qUncompress reads it."""
import json,math,struct,sys,zlib

STEP=.2
ROWS,COLS=round(180/STEP),round(360/STEP)
atlas=json.load(open(sys.argv[1],encoding="utf-8"))
(sx,sy),(tx,ty)=atlas["transform"]["scale"],atlas["transform"]["translate"]
arcs=[]
for arc in atlas["arcs"]:
    x=y=0;line=[]
    for dx,dy in arc:
        x+=dx;y+=dy;line.append((x*sx+tx,y*sy+ty))
    arcs.append(line)
grid=[bytearray(COLS) for _ in range(ROWS)]
def fill(ring):
    line=[]
    for n in ring:
        part=arcs[n] if n>=0 else arcs[~n][::-1]
        line+=part[1:] if line else part
    # The atlas joins what 180 degrees cuts apart, so follow the ring on across it.
    at=line[0][0];path=[line[0]]
    for (x0,_),(x1,y) in zip(line,line[1:]):
        at+=(x1-x0+180)%360-180;path.append((at,y))
    if abs(path[-1][0]-path[0][0])>180:     # all the way round: Antarctica, closed at the pole
        path+=[(path[-1][0],-90.001),(path[0][0],-90.001),path[0]]
    cuts={}
    for (x0,y0),(x1,y1) in zip(path,path[1:]):
        low,high=sorted((y0,y1))
        for row in range(max(0,int((low+90)/STEP)-1),min(ROWS,int((high+90)/STEP)+2)):
            lat=-90+(row+.5)*STEP
            if low<=lat<high:cuts.setdefault(row,[]).append(x0+(lat-y0)*(x1-x0)/(y1-y0))
    for row,xs in cuts.items():
        xs.sort();assert len(xs)%2==0
        for a,b in zip(xs[::2],xs[1::2]):
            for col in range(math.ceil((a+180)/STEP-.5),math.ceil((b+180)/STEP-.5)):grid[row][col%COLS]^=1
for shape in atlas["objects"]["land"]["geometries"]:
    for polygon in shape["arcs"] if shape["type"]=="MultiPolygon" else [shape["arcs"]]:
        for ring in polygon:fill(ring)
bits=bytearray((ROWS*COLS+7)//8)
for n,land in enumerate(b"".join(grid)):
    if land:bits[n>>3]|=128>>(n&7)
packed=struct.pack(">I",len(bits))+zlib.compress(bytes(bits),9)
open(sys.argv[2],"wb").write(packed)
print("land cells",sum(map(sum,grid)),"packed",len(packed))

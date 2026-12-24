"""Screen candidate equipment volumes at stored rig keys. Requires NumPy."""
from pathlib import Path
import json, struct
import numpy as np

ROOT=Path(__file__).resolve().parents[3]
RIG=ROOT/"tmp/RigCheck/Extracted/Lance.bin"
def main():
    with RIG.open("rb") as f:
        assert struct.unpack("<IIII",f.read(16))==(0x52494634,30,4767,953)
        f.seek(324)
        low=np.full((4767,3),1e8)
        high=-low.copy()
        deck=None
        for i in range(953):
            n,m,z=struct.unpack("<III",f.read(12))
            v=np.fromfile(f,"<f",n*8).reshape(-1,8)
            indices=np.fromfile(f,"<I",m).reshape(-1,3)
            if i<513:
                slots=v[:,6].astype(int)
                np.minimum.at(low,slots,v[:,:3])
                np.maximum.at(high,slots,v[:,:3])
            if i==250: deck=v[:,[1,0,2]][indices]
        tracks=[np.fromfile(f,"<f",struct.unpack("<I",f.read(4))[0]*14).reshape(-1,14) for _ in range(4767)]
    zones={"benchAlcove":(1740,2220,680,980,16,360),
           "boxAlcove":(2245,2415,680,810,16,120)}
    hits={key:[] for key in zones}
    for i in range(4326):
        if high[i,0]<low[i,0] or i==250:continue
        t=tracks[i];t=t[t[:,13]<99900]
        matrix=t[:,1:13].reshape(-1,3,4)[:,[1,0,2],:]
        centre=matrix[:,:,:3]@((high[i]+low[i])/2)+matrix[:,:,3]
        radius=abs(matrix[:,:,:3])@((high[i]-low[i])/2)
        a,b=centre-radius,centre+radius
        for key,(x,X,y,Y,z,Z) in zones.items():
            overlap=(b[:,0]>x)&(a[:,0]<X)&(b[:,1]>y)&(a[:,1]<Y)&(b[:,2]>z)&(a[:,2]<Z)
            if overlap.any():hits[key].append(i)
    a,b=deck.min(1),deck.max(1)
    result={}
    for key,(x,X,y,Y,z,Z) in zones.items():
        overlaps=(b[:,0]>x)&(a[:,0]<X)&(b[:,1]>y)&(a[:,1]<Y)&(b[:,2]>z)&(a[:,2]<Z)
        result[key]={"trackBounds":hits[key],"deckTriangleBounds":int(overlaps.sum())}
    dest=Path(__file__).resolve().parents[1]/"Evidence/alcove-screen.json"
    dest.write_text(json.dumps(result,indent=2))
    print(json.dumps(result))
if __name__=="__main__":main()

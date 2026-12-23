# the bike seen from its right side: which part is in front at each point, at 8 points a unit. Written for tracing the HUD's icon
import bpy, sys, numpy as np
sys.path.insert(0,'C:/path/to/Documents/FO4Mods/Motorcycle/tools/nifsplit'); from to_scene import model
from surfaces import PARTS
A=sys.argv[sys.argv.index('--')+1:]; Z=8; Y0,Y1,H0,H1=-104,104,-4,104; W,H=(Y1-Y0)*Z,(H1-H0)*Z
depth=np.full((H,W),-1e9,np.float32); who=np.full((H,W),-1,np.int8); alone=np.zeros((6,H,W),bool)
for s in model(A[0],{}):
    if s['name'] not in PARTS: continue
    p=PARTS[s['name']]; V=np.array(s['verts'],np.float32); F=np.array(s['faces'],int); Q=np.stack([(V[:,1]-Y0)*Z,(V[:,2]-H0)*Z,V[:,0]],1)
    for t in Q[F]:
        x0,y0=np.maximum(np.floor(t[:,:2].min(0)).astype(int),0); x1,y1=np.minimum(np.ceil(t[:,:2].max(0)).astype(int)+1,[W,H])
        if x1<=x0 or y1<=y0: continue
        X,Y=np.meshgrid(np.arange(x0,x1)+.5,np.arange(y0,y1)+.5); a,b,c=t; d=(b[0]-a[0])*(c[1]-a[1])-(c[0]-a[0])*(b[1]-a[1])
        if abs(d)<1e-6: continue
        u=((X-a[0])*(c[1]-a[1])-(c[0]-a[0])*(Y-a[1]))/d; v=((b[0]-a[0])*(Y-a[1])-(X-a[0])*(b[1]-a[1]))/d; i=(u>=-.02)&(v>=-.02)&(u+v<=1.02)
        z=a[2]+u*(b[2]-a[2])+v*(c[2]-a[2]); D=depth[y0:y1,x0:x1]; w=who[y0:y1,x0:x1]; n=i&(z>D); D[n]=z[n]; w[n]=p; alone[p,y0:y1,x0:x1]|=i
np.savez_compressed(A[1]+'/side.npz',who=who,alone=alone)
C=np.array([[0,0,0],[1,.8,.3],[.9,.9,.9],[.9,.4,.2],[.4,.7,1],[.5,1,.5],[.6,.6,.6]],np.float32); P=np.zeros((H//2*2,W//2,4),np.float32); P[...,3]=1
P[H//2:,:,:3]=C[who[::2,::2]+1][:H//2,:W//2]; o=bpy.data.images.new('o',W//2,H//2*2); o.colorspace_settings.name='Non-Color'
for k in range(6): a=alone[k,::8,::8]; h,w=a.shape; P[(k//3)*h:(k//3)*h+h,(k%3)*w:(k%3)*w+w,:3]=a[...,None]*C[k+1]
o.pixels.foreach_set(P.ravel()); o.filepath_raw=A[1]+'/side.png'; o.file_format='PNG'; o.save(); print('ok',[int((who==k).sum()) for k in range(6)])

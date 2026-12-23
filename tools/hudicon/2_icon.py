"""Build 155: the HUD's picture of the bike, traced from its side view (1_side.py's side.npz): five parts, each a few outlines in the HUD's own units.
blender -b --factory-startup -P 2_icon.py -- FOLDER OUT.inc   (FOLDER/side.npz in, FOLDER/icon.png out: how it looks, 1 unit = 1.5 and 8 pixels)"""
import bpy, sys, numpy as np
A=sys.argv[sys.argv.index('--')+1:]; D=np.load(A[0]+'/side.npz'); alone=D['alone'].astype(bool)[:,:, ::1]; Z=8; WIDE=92.0      # units of the HUD for the bike's length
H,W=alone.shape[1:]; panels,trim,engine,frame,fork,wheels=alone; panels=panels|trim
Y,X=np.mgrid[0:H,0:W].astype(np.float32)
def grow(m,r):                                   # by r points, round
    F=np.fft.rfft2(m.astype(np.float32),(H+2*r+2,W+2*r+2)); y,x=np.mgrid[-r:r+1,-r:r+1]; K=(x*x+y*y<=r*r).astype(np.float32); G=np.fft.irfft2(F*np.fft.rfft2(K,(H+2*r+2,W+2*r+2)),(H+2*r+2,W+2*r+2)); return G[r:r+H,r:r+W]>.5
shrink=lambda m,r: ~grow(~m,r)
smooth=lambda m,r: shrink(grow(grow(shrink(m,r),r),r),r)
# the wheels as whole circles with an open middle: under the real fenders little of them shows
ys,xs=np.nonzero(wheels); mid=(xs.min()+xs.max())/2; disc=np.zeros((H,W),bool); ring=disc.copy()
for side in (xs<mid,xs>=mid):
    cx=(xs[side].min()+xs[side].max())/2; cy=(ys[side].min()+ys[side].max())/2; R=(xs[side].max()-xs[side].min())/2; r=np.hypot(X-cx,Y-cy); disc|=r<=R*1.0; ring|=(r<=R*.94)&(r>=R*.42); print('wheel at %.0f %.0f, radius %.0f'%(cx,cy,R))
GAP=int(round(2.6*Z))                                # between two parts, in model units times Z
fork=grow(fork,int(.9*Z)); fork=smooth(fork,4)
frame=grow(frame,int(.5*Z)); frame=smooth(frame,4)&~grow(disc,GAP)
P={}
P['fork']=fork
P['wheels']=ring&~grow(fork,GAP)
block=smooth(engine,6)&~grow(fork,GAP)&~grow(disc,GAP); b=np.argwhere(block); block&=Y<=(45+4)*Z        # the engine's block; its two small pieces up in the tank are left out
P['engine']=block                                # before the frame's tubes in front of it, or the two run together at this size
P['frame']=grow(frame,int(.9*Z))&~grow(fork,GAP)&~grow(block,GAP)&~grow(disc,GAP)
P['panels']=smooth(panels,8)&~grow(disc,GAP)&~grow(fork,GAP)&~grow(P['engine']|P['frame'],GAP)
def pieces(m,least):                             # drop crumbs: flood fill by label spreading on a coarse copy
    lab=np.zeros((H,W),np.int32); n=0; todo=m.copy(); out=np.zeros_like(m)
    while todo.any():
        s=np.argwhere(todo)[0]; cur=np.zeros_like(m); cur[tuple(s)]=True
        while True:
            g=cur.copy()
            for ax in (0,1):                     # spread along whole runs, so it ends quickly
                for rev in (False,True):
                    a=g[::-1] if rev and ax==0 else g[:,::-1] if rev else g; b=m[::-1] if rev and ax==0 else m[:,::-1] if rev else m; a=a if ax==0 else a.T; b=b if ax==0 else b.T
                    c=np.zeros(a.shape[1],bool)
                    for i in range(a.shape[0]): c=(c|a[i])&b[i]; a[i]|=c
            if (g==cur).all(): break
            cur=g
        if cur.sum()>=least: out|=cur
        todo&=~cur
    return out
from math import hypot
def outlines(m):                                 # along the points' edges, then rounded and thinned
    m=np.pad(m,1); E={}
    for (y,x) in np.argwhere(m&~np.roll(m,1,0)): E.setdefault((x,y),[]).append((x+1,y))
    for (y,x) in np.argwhere(m&~np.roll(m,-1,0)): E.setdefault((x+1,y+1),[]).append((x,y+1))
    for (y,x) in np.argwhere(m&~np.roll(m,1,1)): E.setdefault((x,y+1),[]).append((x,y))
    for (y,x) in np.argwhere(m&~np.roll(m,-1,1)): E.setdefault((x+1,y),[]).append((x+1,y+1))
    L=[]
    while E:
        a=next(iter(E)); l=[a]
        while True:
            b=E[l[-1]].pop(); 
            if not E[l[-1]]: del E[l[-1]]
            if b==a: break
            l.append(b)
        L.append(np.array(l,np.float32)-1)
    return L
def round_(p,k=9):
    n=len(p); return sum(np.roll(p,i,0) for i in range(-k,k+1))/(2*k+1) if n>4*k else p
def thin(p,tol):
    def dp(a,b):
        if b<=a+1: return []
        q=p[a+1:b]; d=p[b]-p[a]; L=hypot(*d) or 1e-6; e=np.abs(d[0]*(q[:,1]-p[a][1])-d[1]*(q[:,0]-p[a][0]))/L; i=int(e.argmax()); return dp(a,a+1+i)+[a+1+i]+dp(a+1+i,b) if e[i]>tol else []
    far=int(np.hypot(*(p-p[0]).T).argmax()); p=np.vstack([p,p[:1]]); k=[0]+dp(0,far)+[far]+dp(far,len(p)-1); return p[k]
sys.setrecursionlimit(10000); ORDER=['panels','engine','frame','fork','wheels']; whole=np.logical_or.reduce([P[k] for k in ORDER]); ys,xs=np.nonzero(whole); U=(xs.max()-xs.min()+1)/WIDE; x0,y0=xs.min(),ys.max(); print('1 HUD unit is %.1f points; size %.1f x %.1f'%(U,WIDE,(ys.max()-ys.min()+1)/U))
T={}
for k in ORDER:
    m=pieces(P[k],int(5*U*U)); T[k]=[]
    for p in outlines(m):
        area=abs(np.dot(p[:,0],np.roll(p[:,1],1))-np.dot(p[:,1],np.roll(p[:,0],1)))/2
        if area<1.5*U*U: continue
        q=thin(round_(p),.16*U); T[k].append([((x-x0)/U,(y0-y)/U) for x,y in q])
    print(k,[len(q) for q in T[k]])
with open(A[1],'w',newline='\n') as o:
    o.write('// Made by tools\\hudicon\\2_icon.py from the bike\'s side view. In tenths of the HUD\'s units, from the picture\'s upper left corner; an outline ends where it began.\n')
    for k in ORDER:
        for i,q in enumerate(T[k]): o.write('constexpr std::int16_t k%s%d[][2]{ %s };\n'%(k.capitalize(),i,', '.join('{%d,%d}'%(round(x*10),round(y*10)) for x,y in q)))
    for k in ORDER: o.write('constexpr std::span<const std::int16_t[2]> k%s[]{ %s };\n'%(k.capitalize(),', '.join('k%s%d'%(k.capitalize(),i) for i in range(len(T[k])))))
# the look: drawn from the outlines as the HUD will, at 1.5 pixels a unit (1080p) and at 8
def draw(state,s,pad):
    ss=4; w,h=int((WIDE+2*pad)*s),int(((ys.max()-ys.min()+1)/U+2*pad)*s); a=np.zeros((h*ss,w*ss),np.float32); yy,xx=np.mgrid[0:h*ss,0:w*ss]; yy=(yy+.5)/ss/s-pad; xx=(xx+.5)/ss/s-pad
    for k in ORDER:
        fill,line=state[k]; ins=np.zeros(a.shape,bool); near=np.full(a.shape,9e9,np.float32)
        for q in T[k]:
            for (x1,y1),(x2,y2) in zip(q,q[1:]+q[:1]):
                if (x1,y1)==(x2,y2): continue
                c=((y1>yy)!=(y2>yy))&(xx<(x2-x1)*(yy-y1)/((y2-y1) or 1e-9)+x1); ins^=c
                t=np.clip(((xx-x1)*(x2-x1)+(yy-y1)*(y2-y1))/((x2-x1)**2+(y2-y1)**2),0,1); near=np.minimum(near,np.hypot(xx-x1-t*(x2-x1),yy-y1-t*(y2-y1)))
        a=np.maximum(a,np.maximum(ins*fill,(near<=.45)*line))
    return a.reshape(h,ss,w,ss).mean((1,3))
good,half,low,broken=(1,1),(.35,.9),(.12,.9),(0,.9); S=[dict.fromkeys(ORDER,good),{**dict.fromkeys(ORDER,good),'engine':half,'wheels':half},{**dict.fromkeys(ORDER,good),'panels':broken,'fork':half},dict.fromkeys(ORDER,half),dict.fromkeys(ORDER,broken)]
C=np.array([1,1,.7],np.float32); big=[draw(s,8,2) for s in S[:4]]; small=[draw(s,1.5,4) for s in S]; bh,bw=big[0].shape; sh,sw=small[0].shape; G=np.zeros((2*bh+sh,2*bw,3),np.float32)+np.array([.16,.17,.14])
for i,b in enumerate(big): y,x=(i//2)*bh,(i%2)*bw; G[y:y+bh,x:x+bw]+=b[...,None]*(C-G[y:y+bh,x:x+bw])
for i,b in enumerate(small): x=20+i*(sw+40); G[2*bh:,x:x+sw]+=b[...,None]*(C-G[2*bh:,x:x+sw])
o=bpy.data.images.new('o',G.shape[1],G.shape[0]); o.colorspace_settings.name='Non-Color'; o.pixels.foreach_set(np.dstack([G,np.ones(G.shape[:2],np.float32)])[::-1].astype(np.float32).ravel()); o.filepath_raw=A[0]+'/icon.png'; o.file_format='PNG'; o.save(); print('done')

import sys,struct; sys.path.insert(0, 'C:/path/to/Documents/FO4Mods/Motorcycle/tools/nifsplit'); import nif
def parse(b):
    h=b.index(bytes.fromhex('57e0e057')); d=b[h:]; off=0x40+max(0,struct.unpack_from('<h',d,0x3e)[0]); n=struct.unpack_from('<i',d,0x14)[0]; S=[]
    for i in range(n): S.append((d[off:off+19].split(b'\0')[0].decode(),)+struct.unpack_from('<7I',d,off+20)); off+=64
    cls=next(s for s in S if 'class' in s[0]); dat=next(s for s in S if 'data' in s[0]); D=dat[1]
    loc={a:c for a,c in (struct.unpack_from('<ii',d,p) for p in range(D+dat[2],D+dat[3]-7,8)) if a>=0}
    glo={a:c for a,s,c in (struct.unpack_from('<iii',d,p) for p in range(D+dat[3],D+dat[4]-11,12)) if a>=0}
    vir={a:d[cls[1]+c:cls[1]+c+60].split(b'\0')[0].decode() for a,s,c in (struct.unpack_from('<iii',d,p) for p in range(D+dat[4],D+dat[5]-11,12)) if a>=0}
    return h,D,dat,d,loc,glo,vir
if __name__=='__main__':
    ref=None
    for k in range(13):
        n=nif.Nif(sys.argv[1]+'/RobotDebris%02d.nif'%k); b=bytes(next(x for t,x in n.blocks if t=='bhkPhysicsSystem')); h,D,dat,d,loc,glo,vir=parse(b)
        data=d[D:D+dat[2]]
        if k==0:
            print('h',h,'D',D,dat); print(sorted(vir.items())); print('local',sorted(loc.items())); print('global',sorted(glo.items())); ref=data; R=b
            for o in range(0,len(data),16): print('%4x  %s   %s'%(o,data[o:o+16].hex(' ',4),' '.join('%.4g'%x for x in struct.unpack_from('<4f',data,o))))
        else: print(k,len(data),'differs at',sorted({o&~3 for o in range(len(data)) if data[o]!=ref[o]}), 'outside', sum(x!=y for x,y in zip(b[:h+D],R[:h+D])), [t for t,x in n.blocks if x is None])
        for t,x in n.blocks:
            if t in('bhkNPCollisionObject','BSXFlags'): print('   ',t,bytes(x).hex(' ',4))

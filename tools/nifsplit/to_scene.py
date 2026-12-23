"""Any vanilla model as plain data plus its colour textures, to look at in Blender. python -I to_scene.py out_folder a.nif [b.nif ...]
Writes out_folder/<name>.json (shapes: name, verts, uvs, faces, texture) and the textures as .dds. The archives are only read."""
import sys, os, struct, json, re, glob, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nif import Nif, av_parse
DATA = r'C:/Program Files (x86)/Steam/steamapps/common/Fallout 4/Data'
mv = lambda A, v: [sum(A[i][j] * v[j] for j in range(3)) for i in range(3)]
mul = lambda A, B: [[sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
def index(pat, kind):
    """{archive path: (file, record)} of every archive matching pat"""
    D = {}
    for ba in sorted(glob.glob(DATA + '/' + pat)):
        f = open(ba, 'rb'); magic, ver, k, count, no = struct.unpack('<4sI4sIQ', f.read(24))
        if k != kind: continue
        f.read({2: 8, 3: 12}.get(ver, 0)); R = []
        for _ in range(count):
            if kind == b'GNRL': R.append(struct.unpack('<I4sIIQIII', f.read(36)))
            else:
                h = struct.unpack('<I4sIBBHHHBBBB', f.read(24)); R.append((h, [struct.unpack('<QIIHHI', f.read(24)) for _ in range(h[4])]))
        f.seek(no)
        for r in R: (n,) = struct.unpack('<H', f.read(2)); D[f.read(n).decode('utf-8', 'replace').replace('/', '\\').lower()] = (f, r)
    return D
def chunk(f, off, packed, size): f.seek(off); b = f.read(packed or size); return zlib.decompress(b) if packed else b
def dds(f, r):
    h, C = r; hgt, wid, mips, fmt = h[6], h[7], h[8], h[9]; body = b''.join(chunk(f, c[0], c[1], c[2]) for c in C)
    return b'DDS ' + struct.pack('<7I44x', 124, 0x1007 | 0x20000, hgt, wid, 0, 0, mips) + struct.pack('<2I4s5I', 32, 4, b'DX10', 0, 0, 0, 0, 0) + struct.pack('<5I', 0x401008, 0, 0, 0, 0) + struct.pack('<5I', fmt, 3, 0, 1, 0) + body
def model(path, mats):
    n = Nif(path); S = []
    def tex(sh):
        if sh < 0 or n.blocks[sh][0] != 'BSLightingShaderProperty': return None
        b = n.blocks[sh][1]; i = struct.unpack_from('<i', b, 0)[0]; nm = n.strings[i] if 0 <= i < len(n.strings) else ''
        if nm.lower().endswith('.bgsm'):
            k = nm.lower().replace('/', '\\'); k = k if k.startswith('materials\\') else 'materials\\' + k
            if k in mats:
                f, r = mats[k]; m = re.search(rb'[\x20-\x7e]+?\.dds', chunk(f, r[4], r[5], r[6]), re.I)
                if m: return m[0].decode().replace('/', '\\')
        t = struct.unpack_from('<i', b, 40)[0]
        if 0 <= t < len(n.blocks) and n.blocks[t][0] == 'BSShaderTextureSet':
            m = re.search(rb'[\x20-\x7e]+?\.dds', bytes(n.blocks[t][1]), re.I); return m[0].decode().replace('/', '\\') if m else None
    def walk(i, R, t, s, hid):
        if i < 0: return
        ty, b = n.blocks[i]
        if ty not in ('NiNode', 'BSFadeNode', 'BSTriShape', 'BSSubIndexTriShape', 'BSLeafAnimNode', 'BSMultiBoundNode', 'NiSwitchNode', 'BSOrderedNode', 'BSMeshLODTriShape', 'BSValueNode'): return
        o = av_parse(b); r = o['r']; L = [list(r[k * 3:k * 3 + 3]) for k in range(3)]   # the rows as they are (rotation_order.py)
        t2 = [t[k] + s * x for k, x in enumerate(mv(R, o['t']))]; R2 = mul(R, L); s2 = s * o['s']; nm = n.strings[o['name']] if o['name'] >= 0 else ''
        if 'Node' in ty:
            p = o['end']; c = struct.unpack_from('<I', b, p)[0]
            for k in struct.unpack_from('<%di' % c, b, p + 4): walk(k, R2, t2, s2, hid or o['flags'] & 1)
            return
        p = o['end'] + 16; skin, sh, _ = struct.unpack_from('<iii', b, p); p += 12; desc, nt, nv, ds = struct.unpack_from('<QIHI', b, p); p += 18; vs = (desc & 15) * 4; fl = desc >> 44; uo = ((desc >> 8) & 15) * 4
        if not ds or not nt: return
        V = [struct.unpack_from('<3f' if fl & 0x400 else '<3e', b, p + k * vs) for k in range(nv)]
        if skin >= 0: V = [list(v) for v in V]
        else: V = [[t2[k] + s2 * x for k, x in enumerate(mv(R2, v))] for v in V]
        U = [struct.unpack_from('<2e', b, p + k * vs + uo) for k in range(nv)] if fl & 2 else None
        S.append(dict(name=nm, verts=V, uvs=U, faces=[struct.unpack_from('<3H', b, p + nv * vs + 6 * k) for k in range(nt)], tex=tex(sh), skinned=skin >= 0, hidden=bool(hid or o['flags'] & 1)))
    for r in n.roots: walk(r, [[1, 0, 0], [0, 1, 0], [0, 0, 1]], [0, 0, 0], 1, 0)
    return S
if __name__ == '__main__':
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); mats = {k: v for p in ('Fallout4 - Materials.ba2', 'DLC* - Main.ba2') for k, v in index(p, b'GNRL').items() if k.startswith('materials')}
    T = {}; [T.update(index(p, b'DX10')) for p in ('Fallout4 - Textures*.ba2', 'DLC* - Textures.ba2')]
    for a in sys.argv[2:]:
        S = model(a, mats); nm = os.path.splitext(os.path.basename(a))[0]
        for s in S:
            k = (s['tex'] or '').lower(); k = k if not k or k.startswith('textures\\') else 'textures\\' + k; f = None
            if k in T:
                f = os.path.basename(k.replace('\\', '/')); open(os.path.join(out, f), 'wb').write(dds(*T[k]))
            lo = [min(v[i] for v in s['verts']) for i in range(3)]; hi = [max(v[i] for v in s['verts']) for i in range(3)]
            print('%-34s %-34s v%5d t%5d size %s at %s %s%s | %s%s' % (nm[-34:], s['name'][:34], len(s['verts']), len(s['faces']), ['%.1f' % (hi[i] - lo[i]) for i in range(3)], ['%.1f' % ((hi[i] + lo[i]) / 2) for i in range(3)], 'skinned ' if s['skinned'] else '', 'hidden' if s['hidden'] else '', s['tex'], '' if f else ' (texture not found)')); s['tex'] = f
        json.dump(S, open(os.path.join(out, nm + '.json'), 'w'))

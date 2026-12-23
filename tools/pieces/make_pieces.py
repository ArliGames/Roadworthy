r"""The pieces that fly off a part when it breaks (build 71):
  blender -b --factory-startup -P tools\pieces\make_pieces.py -- ROBOTS OUT [SEED]
ROBOTS: a folder with the game's RobotDebris00-12.nif (Meshes\Effects\RobotDebris). OUT gets Meshes\Roadworthy\Pieces\*.nif, Pieces.inc
(for src\) and pieces.json (for look.py). Two kinds:
  Panel00-..  cut out of the bike's own panels (tank, rear fender, front fender), 4 mm thick, in the wrecked look (MC_Wreck.BGSM)
  Metal00-12  the robot parts as they are, except for their collision layer
All have the robot parts' physics: one box as big as the mesh, 5 kg. Their layer is changed from 20 (large debris: stops people, cameras and
the bike, see NearSolids in Driver.cpp) to 19 (small debris: falls on the ground, walls and large things only).
Each piece starts where it was cut out, moved outward until it is clear of the solid shapes of the parked bike."""
import bpy, bmesh, sys, os, math, json, random, struct
import numpy as np
from mathutils.bvhtree import BVHTree
from mathutils import Vector, Matrix
HERE = 'C:/path/to/Documents/FO4Mods/Motorcycle/tools/'
sys.path[:0] = [HERE + 'nifsplit', HERE + 'pieces']
import nif, hk
BIKE = 'C:/Program Files (x86)/Steam/steamapps/common/Fallout 4/Data/Meshes/Roadworthy/Motorcycle_Dirty_Split.nif'
A = sys.argv[sys.argv.index('--') + 1:]; ROBOTS, OUT = A[0], A[1]; rnd = random.Random(int(A[2]) if len(A) > 2 else 3)
K = 69.99125                     # game units in a Havok metre
THICK = .45; SMALL_DEBRIS = 19; FAR = 14   # no piece starts further than this from its place
LOW = 14                         # nor lower than this above the ground
PANELS = [('MC_BodyPanels', 7), ('MC_ForkLowerPanels', 3)]
# part, shape, robot parts
METAL = [('kEngine', 'MC_BodyEngine', (11, 8, 6, 9, 1, 0)), ('kFrame', 'MC_BodyFrame', (12, 5, 3, 2)), ('kFork', 'MC_ForkShape', (10, 5)), ('kFork', 'MC_ForkLowerShape', (7, 2)),
         ('kWheels', 'MC_FrontWheelShape', (9, 7, 3)), ('kWheels', 'MC_RearWheelShape', (8, 1, 4))]

# ---- the bike
B = nif.Nif(BIKE); SH = {}
def walk(i, at):
    t, b = B.blocks[i]
    if t not in ('NiNode', 'BSFadeNode', 'BSTriShape'): return
    o = nif.av_parse(b); at = at + np.array(o['t'])
    if t == 'BSTriShape': s = nif.shape_parse(b); s['root'] = at; SH[B.strings[o['name']]] = s; return
    for c in nif.node_parse(b)['children']:
        if c >= 0 and B.strings[o['name']] != 'MC_Core': walk(c, at)
walk(B.roots[0], np.zeros(3))
un = lambda b: [x / 255 * 2 - 1 for x in b]
def unpack(v):
    n, t = un(v[12:16]), un(v[16:20]); p = struct.unpack_from('<4e2e', v); return p[:3], p[4:6], n[:3], t[:3], (p[3], n[3], t[3])
pk = lambda x: max(0, min(255, round((x * .5 + .5) * 255)))
def pack(p, uv, n, t, b): return struct.pack('<4e2e', *p, b[0], *uv) + bytes([*map(pk, n), pk(b[1]), *map(pk, t), pk(b[2])])
def tangents(P, U, N, F):
    """the tangent along u and the bitangent along v, as in the game's meshes (checked below on the bike's own)"""
    T = np.zeros((len(P), 3)); Bt = np.zeros((len(P), 3))
    for f in F:
        a, b, c = f; e1, e2 = P[b] - P[a], P[c] - P[a]; d1, d2 = U[b] - U[a], U[c] - U[a]; r = d1[0] * d2[1] - d2[0] * d1[1]
        if abs(r) < 1e-12: continue
        t = (e1 * d2[1] - e2 * d1[1]) / r; s = (e2 * d1[0] - e1 * d2[0]) / r
        for k in f: T[k] += t / (np.linalg.norm(t) + 1e-12); Bt[k] += s / (np.linalg.norm(s) + 1e-12)
    for k in range(len(P)):
        n = N[k]
        for X in (T, Bt):
            X[k] -= n * np.dot(n, X[k]); l = np.linalg.norm(X[k])
            X[k] = X[k] / l if l > 1e-6 else 0
        if not T[k].any(): T[k] = np.cross(Bt[k], n) if Bt[k].any() else np.cross(n, [0, 0, 1] if abs(n[2]) < .9 else [1, 0, 0]); T[k] /= np.linalg.norm(T[k])
        if not Bt[k].any(): Bt[k] = np.cross(n, T[k])
    return T, Bt
for nm, _ in PANELS:
    s = SH[nm]; V = [unpack(v) for v in s['verts']]; P, U, N, T, Bi = (np.array([v[i] for v in V], float) for i in range(5)); t, b = tangents(P, U, N, s['tris'])
    print('%s: tangents against the bike\'s own: %.3f %.3f (swapped %.3f %.3f); 1 = the same' % (nm, np.median((t * T).sum(1)), np.median((b * Bi).sum(1)), np.median((t * Bi).sum(1)), np.median((b * T).sum(1))))
    SWAP = np.median((t * T).sum(1)) < .5; SIGN = (np.sign(np.median((t * (Bi if SWAP else T)).sum(1))), np.sign(np.median((b * (T if SWAP else Bi)).sum(1))))
def mesh(nm):
    s = SH[nm]; V = [unpack(v) for v in s['verts']]; me = bpy.data.meshes.new(nm); me.from_pydata([v[0] for v in V], [], s['tris']); u = me.uv_layers.new()
    for l in me.loops: u.data[l.index].uv = V[l.vertex_index][1]   # the nif's own uv, kept as it is
    return me

# ---- the solid shapes of the parked bike, in the bike's space
n = B; b = bytes(next(x for t, x in n.blocks if t == 'bhkPhysicsSystem')); h, D, dat, d, loc, glo, vir = hk.parse(b); q = d[D:]; SOLID = []
f = lambda o, c: np.array(struct.unpack_from('<%df' % c, q, o))
for a, c in glo.items():
    if vir.get(c) in ('hknpCapsuleShape', 'hknpConvexPolytopeShape') and a >= 0x50 and a - 0x50 > 496:
        m = f(a - 0x50, 16); sc = f(a - 0x10, 3); r = f(c + 0x14, 1)[0] * K
        if abs(sc - 1).max() > .5 or not .9 < np.linalg.norm(m[:3]) < 1.1: continue
        cnt, ro = struct.unpack_from('<HH', q, c + 0x30); W = [f(c + 0x30 + ro + 16 * i, 3) for i in range(cnt)] if 'Poly' in vir[c] else [f(c + 0x50 + 16 * i, 3) for i in range(2)]
        W = np.array([(m[0:3] * v[0] * sc[0] + m[4:7] * v[1] * sc[1] + m[8:11] * v[2] * sc[2] + m[12:15]) * K for v in W])
        if 'Poly' in vir[c]:
            bm = bmesh.new(); [bm.verts.new(v) for v in W]; bmesh.ops.convex_hull(bm, input=bm.verts[:]); mid = Vector(W.mean(0)); PL = []
            for fc in bm.faces: fc.normal_update(); nn = fc.normal * (1 if fc.normal.dot(fc.calc_center_median() - mid) > 0 else -1); PL.append((*nn, nn.dot(fc.verts[0].co)))
            SOLID.append(('poly', np.array(PL), r)); bm.free()
        else: SOLID.append(('caps', W, r))
print('solid shapes of the bike:', [s[0] for s in SOLID])
def clear(X):
    """how far the nearest of these points is outside the bike's solid shapes"""
    X = np.asarray(X); o = 1e9
    for k, W, r in SOLID:
        if k == 'poly': o = min(o, (X @ W[:, :3].T - W[:, 3]).max(1).min() - r)
        else: e = W[1] - W[0]; t = np.clip((X - W[0]) @ e / max(e @ e, 1e-9), 0, 1); o = min(o, np.linalg.norm(X - W[0] - t[:, None] * e, axis=1).min() - r)
    return o
GRID = np.array([(x, y, z) for x in (-1, -.5, 0, .5, 1) for y in (-1, -.5, 0, .5, 1) for z in (-1, 0, 1)]) / 2
def push_out(at, R, size, way, root):
    """moved along way until the piece's box is clear of the parked bike. R: columns = the piece's axes in the bike"""
    for k in range(200):
        c = at + way * k * .25
        X = (GRID * size) @ R.T + c + root
        if X[:, 2].min() < LOW: return None, 999
        if clear(X) > .3: return c, k * .25
    return None, 999
TREE = [BVHTree.FromPolygons([tuple(np.array(unpack(v)[0]) + s['root']) for v in s['verts']], s['tris']) for k, s in SH.items()]
def outside(c, n, root, wide=True):
    """whether this spot is seen from outside: nothing of the bike in front of it"""
    c = Vector(np.array(c) + root)
    return all(t.ray_cast(c + n * .3, (n + Vector(d) * .25).normalized(), 150)[0] is None for d in ((0, 0, 0), (1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0))[:5 if wide else 1] for t in TREE)

# ---- files
def physics(size):
    """the physics of RobotDebris03 (same for all thirteen but for these numbers) with a box of this size; game units in, metres inside"""
    R = nif.Nif(ROBOTS + '/RobotDebris03.nif'); b = bytearray(next(x for t, x in R.blocks if t == 'bhkPhysicsSystem')); h, D, *_ = hk.parse(bytes(b)); o = h + D
    H = np.array(size) / 2 / K; r = float(H.min() / 2); c = H - r; put = lambda a, *v: struct.pack_into('<%df' % len(v), b, o + a, *v)
    V = 8 * H.prod(); I = np.array([H[1]**2 + H[2]**2, H[0]**2 + H[2]**2, H[0]**2 + H[1]**2]) / 2  # for 1 kg, the way the game's exporter has it (a box's own would be / 3)
    put(0x118, 5 / V); put(0x130, *(1 / (5 * I))); put(0x140, 0, 0, 0); put(0x204, r)
    for k in range(8):
        old = struct.unpack_from('<3f', b, o + 0x240 + 16 * k); put(0x240 + 16 * k, *[math.copysign(x, y) for x, y in zip(c, old)])
    for k in range(6):
        pn = struct.unpack_from('<3f', b, o + 0x2C0 + 16 * k); put(0x2CC + 16 * k, -float(np.abs(np.array(pn)) @ c))
    m = V * I; e = 0x2500  # packed: the number's upper half times a power of two whose upper half is the fourth
    E = struct.unpack('<f', struct.pack('<I', e << 16))[0]
    while (m / E / 65536).max() > 32000: e += 0x80; E *= 2
    while (m / E / 65536).max() < 16000: e -= 0x80; E /= 2
    struct.pack_into('<3hH', b, o + 0x3B8, *[int(round(x / E / 65536)) for x in m], e); put(0x3C8, V, V)
    return small_debris(b)
def small_debris(b):
    b = bytearray(b); h, D, *_ = hk.parse(bytes(b)); assert struct.unpack_from('<I', b, h + D + 0x194)[0] == 20; struct.pack_into('<I', b, h + D + 0x194, SMALL_DEBRIS); return b
def write(path, N):
    os.makedirs(os.path.dirname(path), exist_ok=True); open(path, 'wb').write(N.write())
def panel_nif(path, V, F, size):
    N = nif.Nif(ROBOTS + '/RobotDebris03.nif'); s = nif.shape_parse(next(x for t, x in N.blocks if t == 'BSTriShape')); src = SH['MC_BodyPanels']
    s.update(desc=src['desc'], vsize=src['vsize'], verts=V, tris=F, sphere=(0, 0, 0, float(max(np.linalg.norm(struct.unpack_from('<3e', v)) for v in V))))
    sh = bytearray(B.blocks[src['shader']][1]); tx = struct.unpack_from('<i', B.blocks[src['shader']][1], 4)[0]
    T = {t: i for i, (t, _) in enumerate(N.blocks)}; N.blocks[T['BSTriShape']][1] = nif.shape_pack(s); N.blocks[T['bhkPhysicsSystem']][1] = physics(size)
    # the shader: the bike panels' own, with the wrecked look's material file as its name; its texture list is only the stand-in if that file is missing
    own = N.blocks[T['BSLightingShaderProperty']][1]; off = [o for o in range(0, len(sh) - 3, 4) if struct.unpack_from('<i', sh, o)[0] == TEXSET]; assert len(off) == 1 and B.strings[tx].lower().endswith('.bgsm'), (off, B.strings[tx])
    struct.pack_into('<i', sh, 4, N.string_index('Materials\\Roadworthy\\MC_Wreck.BGSM')); struct.pack_into('<i', sh, off[0], T['BSShaderTextureSet'])
    N.blocks[T['BSLightingShaderProperty']][1] = sh; N.blocks[T['BSShaderTextureSet']][1] = bytearray(B.blocks[TEXSET][1])
    nm = os.path.basename(path)[:-4]; N.strings = [x.replace('RobotDebris03', nm) for x in N.strings]; write(path, N)
shd = B.blocks[SH['MC_BodyPanels']['shader']][1]; TEXSET = next(i for i, (t, _) in enumerate(B.blocks) if t == 'BSShaderTextureSet' and any(struct.unpack_from('<i', shd, o)[0] == i for o in range(8, len(shd) - 3, 4)))

TABLE = []; PREVIEW = []; FOLDER = OUT + '/Meshes/Roadworthy/Pieces/'
NODE = {'MC_ForkShape': 'MC_Fork', 'MC_ForkLowerShape': 'MC_ForkLower', 'MC_ForkLowerPanels': 'MC_ForkLower', 'MC_FrontWheelShape': 'MC_ForkLower'}  # what moves but doesn't spin
def row(part, file, shape, at, R, way):
    node = NODE.get(shape, 'MC_Body'); TABLE.append((part, file, node, at + SH[shape]['root'] - (SH[{'MC_Fork': 'MC_ForkShape', 'MC_ForkLower': 'MC_ForkLowerShape'}[node]]['root'] if node != 'MC_Body' else 0), R, way))

# ---- pieces of the panels
def shard(me, taken, root, side):
    bm0 = bmesh.new(); bm0.from_mesh(me); bmesh.ops.remove_doubles(bm0, verts=bm0.verts[:], dist=.01); bm0.faces.ensure_lookup_table()
    big = [f for f in bm0.faces if f.calc_area() > 3 and outside(f.calc_center_median(), f.normal, root)]
    for tries in range(4000):
        f = rnd.choice(big); c = f.calc_center_median()
        if c.x * side < 2 or c.z + root[2] < LOW + 4: continue
        nrm = f.normal.copy(); r = rnd.uniform(5, 10)
        if any((c - t).length < gap for t, gap in taken): continue
        bm = bm0.copy(); t1 = nrm.orthogonal().normalized(); t2 = nrm.cross(t1); ang = rnd.uniform(0, 6.28); m = rnd.choice([5, 6, 7])
        for j in range(m):
            ang += 6.283 / m * rnd.uniform(.75, 1.25); dr = (t1 * math.cos(ang) + t2 * math.sin(ang) + nrm * rnd.uniform(-.25, .25)).normalized()
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=c + dr * r * rnd.uniform(.6, 1.15), plane_no=dr, clear_outer=True)
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=c - nrm * 5, plane_no=-nrm, clear_outer=True)
        bmesh.ops.delete(bm, geom=[x for x in bm.faces if x.normal.dot(nrm) < .15 or x.calc_area() < 1e-4], context='FACES')
        if not bm.faces: bm.free(); continue
        seen = set(); st = [min(bm.faces, key=lambda x: (x.calc_center_median() - c).length)]
        while st:
            x = st.pop()
            if x in seen: continue
            seen.add(x); st += [y for e in x.edges for y in e.link_faces]
        bmesh.ops.delete(bm, geom=[x for x in bm.faces if x not in seen], context='FACES'); ar = sum(x.calc_area() for x in bm.faces)
        if ar < r * r * 1.3 or len(bm.faces) < 4 or len(bm.faces) > 60 or any(len(e.link_faces) > 2 for e in bm.edges): bm.free(); continue
        R = nrm.rotation_difference(Vector((0, 0, 1))).to_matrix()
        bmesh.ops.transform(bm, matrix=R.to_4x4() @ Matrix.Translation(-c), verts=bm.verts[:]); bmesh.ops.triangulate(bm, faces=bm.faces[:])
        # turned about its own normal until its box is smallest
        P = np.array([v.co for v in bm.verts]); best = min(np.linspace(0, math.pi / 2, 46), key=lambda a: np.prod(np.ptp(P[:, :2] @ np.array([[math.cos(a), -math.sin(a)], [math.sin(a), math.cos(a)]]), axis=0)))
        Z = Matrix.Rotation(-best, 3, 'Z'); Z = Z if np.prod(np.ptp(np.array([(Z @ v.co)[:2] for v in bm.verts]), axis=0)) <= np.prod(np.ptp(np.array([(Z.transposed() @ v.co)[:2] for v in bm.verts]), axis=0)) else Z.transposed()
        bmesh.ops.transform(bm, matrix=Z.to_4x4(), verts=bm.verts[:]); o = bpy.data.meshes.new('s'); bm.to_mesh(o); bm.free(); bm0.free(); taken.append((c, r * 1.6)); return o, c, nrm, (Z @ R), r
    raise SystemExit('no more room')
no = 0
for shape, count in PANELS:
    me = mesh(shape); taken = []
    left = count
    while left:
        m, c, nrm, R, r = shard(me, taken, SH[shape]['root'], 1 if no % 2 else -1); ob = bpy.data.objects.new('s', m); bpy.context.scene.collection.objects.link(ob)
        md = ob.modifiers.new('s', 'SOLIDIFY'); md.thickness = THICK; md.offset = -1; e = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); e.shade_smooth() if hasattr(e, 'shade_smooth') else None
        e.set_sharp_from_angle(angle=math.radians(42)); e.calc_loop_triangles(); uv = e.uv_layers[0].data; X = np.array([v.co for v in e.vertices]); mid = (X.min(0) + X.max(0)) / 2; size = np.ptp(X, axis=0)
        key = {}; P = []; U = []; N = []; F = []
        for t in e.loop_triangles:
            g = []
            for l in t.loops:
                v = e.loops[l].vertex_index; nn = np.array(e.corner_normals[l].vector); k = (v, *[round(x, 4) for x in uv[l].uv], *[round(x, 2) for x in nn])
                if k not in key: key[k] = len(P); P.append(X[v] - mid); U.append(np.array(uv[l].uv)); N.append(nn / np.linalg.norm(nn))
                g.append(key[k])
            if len(set(g)) == 3: F.append(tuple(g))
        P, U, N = map(np.array, (P, U, N)); T, Bt = tangents(P, U, N, F); T, Bt = T * SIGN[0], Bt * SIGN[1]
        if SWAP: T, Bt = Bt, T
        M = np.array(R.transposed()); at = np.array(c) + M @ mid; way = np.array(nrm); at2, far = push_out(at, M, size, way, SH[shape]['root'])
        if far > FAR: taken.pop(); continue
        left -= 1; V = [pack(P[k], U[k], N[k], T[k], Bt[k]) for k in range(len(P))]; name = 'Panel%02d' % no; no += 1; panel_nif(FOLDER + name + '.nif', V, F, size)
        row('kPanels', name, shape, at2, M, way); PREVIEW.append(dict(name=name, kind='panel', verts=P.tolist(), uvs=U.tolist(), faces=F, at=(at2 + SH[shape]['root']).tolist(), rot=M.tolist(), way=way.tolist(), size=size.tolist()))
        print('%s from %-18s %2d corners %3d faces, %4.1f x %4.1f x %3.1f, at %s, moved out %.1f' % (name, shape, len(V), len(F), *size, np.round(at2 + SH[shape]['root']), far))

# ---- robot parts: from faces seen from outside, spread over the part
def spots(shape, count):
    me = mesh(shape); bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table(); C = []
    for x in bm.faces:
        c, nn = x.calc_center_median(), x.normal
        if x.calc_area() > .3 and nn.z > -.5 and abs(nn.x) > .35 and outside(c, nn, SH[shape]['root'], False) and push_out(np.array(c), np.eye(3), np.full(3, 11.), np.array(nn), SH[shape]['root'])[1] <= FAR: C.append((np.array(c), np.array(nn)))
    if not C:  # the rear wheel: the fender, the frame and the exhaust are in front of it everywhere. Beside its hub, left and right in turn
        return [(np.array([s * 8., 14 * math.cos(a), 8 + 6 * math.sin(a)]), np.array([s * 1., 0, 0])) for s, a in ((-1, .5), (1, 2.6), (-1, 4.))]
    rnd.shuffle(C); got = [C[0]]
    while len(got) < count:
        side = -1 if got[-1][0][0] > 0 else 1; got.append(max((x for x in C if x[0][0] * side > 0), key=lambda x: min(np.linalg.norm(x[0] - y[0]) for y in got)))
    return got
for k in range(13):
    N = nif.Nif(ROBOTS + '/RobotDebris%02d.nif' % k)
    for bl in N.blocks:
        if bl[0] == 'bhkPhysicsSystem': bl[1] = small_debris(bl[1])
    write(FOLDER + 'Metal%02d.nif' % k, N)
for part, shape, which in METAL:
    for k, (c, nn) in zip(which, spots(shape, len(which))):
        s = nif.shape_parse(next(x for t, x in nif.Nif(ROBOTS + '/RobotDebris%02d.nif' % k).blocks if t == 'BSTriShape')); P = np.array([struct.unpack_from('<3e', v) for v in s['verts']]); size = np.ptp(P, axis=0)
        M = np.array(Matrix.Rotation(rnd.uniform(0, 6.28), 3, Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))).normalized())); at, far = push_out(c, M, size, nn, SH[shape]['root'])
        row(part, 'Metal%02d' % k, shape, at, M, nn); uv = [struct.unpack_from('<2e', v, 8) for v in s['verts']]
        PREVIEW.append(dict(name='Metal%02d' % k, kind='metal', verts=P.tolist(), uvs=uv, faces=s['tris'], at=(at + SH[shape]['root']).tolist(), rot=M.tolist(), way=nn.tolist(), size=size.tolist(), part=part))
        print('Metal%02d %-8s from %-18s at %s, moved out %.1f' % (k, part, shape, np.round(at + SH[shape]['root']), far))
num = lambda v, p: ', '.join('%.*ff' % (p, x + 0.0) for x in v)
with open(OUT + '/Pieces.inc', 'w', newline='\r\n') as o:
    o.write('// made by tools\\pieces\\make_pieces.py: part, model, the node it hangs on, where it starts from that node (game units), how it is turned (rows), the way out\n')
    for part, file, shape, at, R, way in TABLE:
        o.write('{ BikeLook::%s, "Roadworthy\\\\Pieces\\\\%s.nif", "%s", { %s }, { %s }, { %s } },\n' % (part, file, shape, num(at, 2), num(np.asarray(R).ravel(), 4), num(way, 3)))
json.dump(PREVIEW, open(OUT + '/pieces.json', 'w'))

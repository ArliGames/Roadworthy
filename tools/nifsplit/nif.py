"""Minimal FO4 (20.2.0.7, BSVER 130) NIF reader/writer: keeps blocks as raw bytes."""
import struct

class Nif:
    def __init__(self, path=None):
        if path:
            self.read(open(path, 'rb').read())

    def read(self, d):
        p = d.index(b'\n') + 1
        self.headerLine = d[:p]
        self.ver, self.endian, self.user, nb = struct.unpack_from('<IBII', d, p); p += 13
        self.bsver = struct.unpack_from('<I', d, p)[0]; p += 4
        self.exportInfo = []
        for _ in range(4):
            l = d[p]; self.exportInfo.append(d[p + 1:p + 1 + l]); p += 1 + l
        nt = struct.unpack_from('<H', d, p)[0]; p += 2
        types = []
        for _ in range(nt):
            l = struct.unpack_from('<I', d, p)[0]; p += 4; types.append(d[p:p + l].decode('latin1')); p += l
        idx = struct.unpack_from('<%dH' % nb, d, p); p += 2 * nb
        sizes = struct.unpack_from('<%dI' % nb, d, p); p += 4 * nb
        ns, self.maxStr = struct.unpack_from('<II', d, p); p += 8
        self.strings = []
        for _ in range(ns):
            l = struct.unpack_from('<I', d, p)[0]; p += 4; self.strings.append(d[p:p + l].decode('latin1')); p += l
        ng = struct.unpack_from('<I', d, p)[0]; p += 4
        self.groups = list(struct.unpack_from('<%dI' % ng, d, p)); p += 4 * ng
        self.blocks = []  # [type, bytearray]
        for b in range(nb):
            self.blocks.append([types[idx[b]], bytearray(d[p:p + sizes[b]])]); p += sizes[b]
        nr = struct.unpack_from('<I', d, p)[0]; p += 4
        self.roots = list(struct.unpack_from('<%dI' % nr, d, p)); p += 4 * nr
        assert p == len(d), (p, len(d))

    def string_index(self, s):
        if s not in self.strings:
            self.strings.append(s)
        return self.strings.index(s)

    def write(self):
        out = bytearray(self.headerLine)
        out += struct.pack('<IBII', self.ver, self.endian, self.user, len(self.blocks))
        out += struct.pack('<I', self.bsver)
        for s in self.exportInfo:
            out += bytes([len(s)]) + s
        types = []
        for t, _ in self.blocks:
            if t not in types:
                types.append(t)
        out += struct.pack('<H', len(types))
        for t in types:
            b = t.encode('latin1'); out += struct.pack('<I', len(b)) + b
        out += struct.pack('<%dH' % len(self.blocks), *[types.index(t) for t, _ in self.blocks])
        out += struct.pack('<%dI' % len(self.blocks), *[len(b) for _, b in self.blocks])
        out += struct.pack('<II', len(self.strings), max([len(s) for s in self.strings] + [0]))
        for s in self.strings:
            b = s.encode('latin1'); out += struct.pack('<I', len(b)) + b
        out += struct.pack('<I', len(self.groups)) + struct.pack('<%dI' % len(self.groups), *self.groups)
        for _, b in self.blocks:
            out += b
        out += struct.pack('<I', len(self.roots)) + struct.pack('<%dI' % len(self.roots), *self.roots)
        return bytes(out)

# ---- NiAVObject prefix (name, extra data, controller, flags, transform, collision) ----
def av_parse(b):
    o = {}
    o['name'], ne = struct.unpack_from('<iI', b, 0); p = 8
    o['extra'] = list(struct.unpack_from('<%di' % ne, b, p)); p += 4 * ne
    o['controller'], o['flags'] = struct.unpack_from('<iI', b, p); p += 8
    o['t'] = struct.unpack_from('<3f', b, p); p += 12
    o['r'] = struct.unpack_from('<9f', b, p); p += 36
    o['s'] = struct.unpack_from('<f', b, p)[0]; p += 4
    o['collision'] = struct.unpack_from('<i', b, p)[0]; p += 4
    o['end'] = p
    return o

def av_pack(o):
    b = struct.pack('<iI', o['name'], len(o['extra'])) + struct.pack('<%di' % len(o['extra']), *o['extra'])
    b += struct.pack('<iI', o['controller'], o['flags'])
    b += struct.pack('<3f', *o['t']) + struct.pack('<9f', *o['r']) + struct.pack('<f', o['s'])
    b += struct.pack('<i', o['collision'])
    return b

def node_parse(b):
    o = av_parse(b); p = o['end']
    nc = struct.unpack_from('<I', b, p)[0]; p += 4
    o['children'] = list(struct.unpack_from('<%di' % nc, b, p)); p += 4 * nc
    assert p == len(b), (p, len(b))  # FO4 (BSVER 130): no effects list
    return o

def node_pack(o):
    b = av_pack(o)
    b += struct.pack('<I', len(o['children'])) + struct.pack('<%di' % len(o['children']), *o['children'])
    return bytearray(b)

def shape_parse(b):
    o = av_parse(b); p = o['end']
    o['sphere'] = struct.unpack_from('<4f', b, p); p += 16
    o['skin'], o['shader'], o['alpha'] = struct.unpack_from('<iii', b, p); p += 12
    o['desc'] = struct.unpack_from('<Q', b, p)[0]; p += 8
    ntri = struct.unpack_from('<I', b, p)[0]; p += 4
    nv = struct.unpack_from('<H', b, p)[0]; p += 2
    dsz = struct.unpack_from('<I', b, p)[0]; p += 4
    vsize = (o['desc'] & 0xF) * 4
    o['vsize'] = vsize
    o['verts'] = [bytes(b[p + i * vsize:p + (i + 1) * vsize]) for i in range(nv)]; p += nv * vsize
    o['tris'] = [struct.unpack_from('<3H', b, p + i * 6) for i in range(ntri)]; p += ntri * 6
    assert dsz == nv * vsize + ntri * 6, (dsz, nv, vsize, ntri)
    assert p == len(b), (p, len(b))
    return o

def shape_pack(o):
    b = av_pack(o)
    b += struct.pack('<4f', *o['sphere']) + struct.pack('<iii', o['skin'], o['shader'], o['alpha'])
    b += struct.pack('<Q', o['desc'])
    b += struct.pack('<IHI', len(o['tris']), len(o['verts']), len(o['verts']) * o['vsize'] + len(o['tris']) * 6)
    for v in o['verts']:
        b += v
    for t in o['tris']:
        b += struct.pack('<3H', *t)
    return bytearray(b)

def vpos(v):   # half-precision position (vertex flag 'full precision' off)
    return struct.unpack_from('<3e', v, 0)

def vset(v, x, y, z):
    return struct.pack('<3e', x, y, z) + v[6:]

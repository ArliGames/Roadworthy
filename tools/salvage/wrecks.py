r"""The world's motorcycles that are scenery (STAT 0017935A, Motorcycle01_Static), from the game's own files: their references' numbers, for src\Wrecks.inc (build 249).
The game merges such scenery and keeps it out of its areas' lists of what is in them; by its number it can still be asked where it is.
  python -I tools\salvage\wrecks.py            (reads the game's Data folder; a second)"""
import os, struct, sys, zlib
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')); DATA = r'C:\Program Files (x86)\Steam\steamapps\common\Fallout 4\Data'
BASE = {0x0017935A: 'scenery', 0x00188D4C: 'movable'}; out = []
for f in ('Fallout4.esm', 'DLCCoast.esm', 'DLCNukaWorld.esm'):
    d = open(os.path.join(DATA, f), 'rb').read(); found = {'scenery': [], 'movable': []}
    size = struct.unpack_from('<I', d, 4)[0]; masters = d[24:24 + size].count(b'MAST')
    def walk(o, e):
        while o < e:
            t = d[o:o + 4]; s, fl, fid = struct.unpack_from('<III', d, o + 4)
            if t == b'GRUP':
                if o + s > e or s < 24: raise SystemExit('bad group at %X' % o)
                if struct.unpack_from('<I', d, o + 12)[0] or d[o + 8:o + 12] in (b'CELL', b'WRLD'): walk(o + 24, o + s)
                o += s; continue
            if t == b'REFR' and not fl & 0x20:
                b = zlib.decompress(d[o + 28:o + 24 + s]) if fl & 0x40000 else d[o + 24:o + 24 + s]; i = b.find(b'NAME\4\0')
                base = struct.unpack_from('<I', b, i + 6)[0] if i >= 0 else 0  # the base game's records have the same number in an add-on: it is its first master
                if base in BASE: found[BASE[base]].append((fid, bool(fl & 0x800)))
            o += 24 + s
    walk(24 + size, len(d))
    own = [(i & 0xFFFFFF, off) for i, off in found['scenery'] if i >> 24 == masters]; print(f, 'scenery', len(found['scenery']), 'its own', len(own), 'off at first', sum(x for _, x in own), 'movable', len(found['movable']))
    out.append((f, sorted(i for i, _ in own)))
with open(os.path.join(ROOT, 'src', 'Wrecks.inc'), 'w', newline='\n') as o:
    o.write('// made by tools\\salvage\\wrecks.py: the motorcycles among the scenery of the game and its add-ons (references to STAT 0017935A), by the file they are in\n')
    for f, ids in out:
        o.write('{ "%s", {\n' % f)
        for i in range(0, len(ids), 12): o.write('\t' + ' '.join('0x%06X,' % x for x in ids[i:i + 12]) + '\n')
        o.write('} },\n')

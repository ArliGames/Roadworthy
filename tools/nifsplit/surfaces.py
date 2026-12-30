"""The bike's surfaces by part, for src\\BikeShape.cpp: python -I surfaces.py <bike.nif> <out.inc>
Build 224: the triangles of the fenders and what goes with them (add_fenders.py) come last in their part, so that BikeShape.cpp can leave them out when a fender is off.
Corners in 1/64 of the model's own units (game units from the middle of the bike on the ground; y- = front), then the triangles."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from to_scene import model
PARTS = {'MC_BodyPanels': 0, 'MC_ForkLowerPanels': 0, 'MC_BodyTrim': 1, 'MC_ForkLowerTrim': 1, 'MC_BodyEngine': 2, 'MC_BodyFrame': 3, 'MC_ForkShape': 4, 'MC_ForkLowerShape': 4,
         'MC_FrontWheelShape': 5, 'MC_RearWheelShape': 5,
         'MC_RearFender': 0, 'MC_FrontLampMount': 4, 'MC_StandShape': 3}                       # BikeLook::Part; the shapes as in Driver.cpp's kShapes
FENDER = {'MC_RearFender': 0, 'MC_ForkLowerPanels': 1, 'MC_ForkLowerTrim': 1, 'MC_FrontLampMount': 1}      # Fenders::Which
if __name__ == "__main__":
    corner = {}; tris = [[] for _ in range(6)]; last = {}; seen = set()
    for s in model(sys.argv[1], {}):
        if s['name'] not in PARTS: continue
        seen.add(s['name'])
        at = [corner.setdefault(tuple(round(x * 64) for x in v), len(corner)) for v in s['verts']]
        got = [t for t in (tuple(at[i] for i in f) for f in s['faces']) if len(set(t)) == 3]
        if s['name'] in FENDER: last.setdefault((PARTS[s['name']], FENDER[s['name']]), []).extend(got)
        else: tris[PARTS[s['name']]] += got
    ranges = []
    for (part, which), got in sorted(last.items()): ranges.append((part, len(tris[part]), len(got), which)); tris[part] += got
    assert seen == set(PARTS), set(PARTS) - seen
    assert all(abs(x) < 32768 for v in corner for x in v) and len(corner) < 65536
    def rows(o, items, n):
        items = list(items)
        for i in range(0, len(items), n): o.write(' '.join('{%d,%d,%d},' % t for t in items[i:i + n]) + '\n')
    with open(sys.argv[2], 'w', newline='\n') as o:
        o.write("// Made by tools\\nifsplit\\surfaces.py from the bike's mesh.\nconstexpr std::int16_t kCorners[][3]{\n"); rows(o, corner, 14)
        o.write('};\nconstexpr std::uint16_t kTriangles[][3]{  // part after part\n'); rows(o, (t for p in tris for t in p), 14)
        o.write('};\nconstexpr std::uint16_t kCounts[]{ %s };  // triangles of each part\n' % ', '.join(str(len(p)) for p in tris))
        o.write('struct FenderPart { std::size_t part, first, count, which; };  // which of a part\'s triangles are a fender\'s\nconstexpr FenderPart kFenderParts[]{ %s };\n' % ', '.join('{ %d, %d, %d, %d }' % x for x in ranges))
    print(len(corner), 'corners,', [len(p) for p in tris], 'triangles')

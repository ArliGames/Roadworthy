"""FO4 skeleton rest pose from skeleton.nif (NiNode locals). Convention: stored rotation rows = parent axes in
child coordinates is tested by 'mode'."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'nifsplit'))
from nif import Nif, node_parse

def mul(A, B): return [[sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
def T(A): return [[A[j][i] for j in range(3)] for i in range(3)]
def mv(A, v): return tuple(sum(A[i][j] * v[j] for j in range(3)) for i in range(3))

def load(path, mode):
    n = Nif(path)
    nodes = {i: node_parse(b) for i, (t, b) in enumerate(n.blocks) if t in ('NiNode', 'BSFadeNode')}
    par = {c: i for i, o in nodes.items() for c in o['children'] if c in nodes}
    bones = {}
    def world(i):
        o = nodes[i]
        R = [list(o['r'][0:3]), list(o['r'][3:6]), list(o['r'][6:9])]
        if mode == 1: R = T(R)
        if i not in par:
            return R, tuple(o['t'])
        pR, pt = world(par[i])
        return mul(pR, R), tuple(pt[k] + v for k, v in enumerate(mv(pR, o['t'])))
    for i, o in nodes.items():
        R, t = world(i)
        bones[n.strings[o['name']]] = dict(parent=n.strings[nodes[par[i]]['name']] if i in par else None, R=R, t=t,
                                           localT=tuple(o['t']), localR=[list(o['r'][0:3]), list(o['r'][3:6]), list(o['r'][6:9])])
    return bones

if __name__ == '__main__':
    for mode in (0, 1):
        b = load(sys.argv[1], mode)
        print('mode', mode, {k: tuple(round(x, 1) for x in b[k]['t']) for k in ('Pelvis', 'Chest', 'Neck', 'LLeg_Foot', 'LArm_Hand', 'RArm_Hand')})

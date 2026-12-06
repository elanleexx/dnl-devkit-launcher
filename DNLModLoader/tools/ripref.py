"""Funciones que usan una dirección global ([rip+disp32]). Uso: python -I ripref.py <exe> 0xRVA [0xRVA...]"""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
g = PE(sys.argv[1]); tg = {int(a, 16) for a in sys.argv[2:]}
t = next(x for x in g.secs if x[0] == '.text'); T = g.b[t[3]:t[3] + t[4]]; seen = set()
for i in range(len(T) - 4):
    d, = struct.unpack_from('<i', T, i)
    for ln in (4, 5, 8):
        if t[1] + i + ln + d in tg:
            f = g.func_at(t[1] + i)
            if f and (f, t[1] + i + ln + d) not in seen:
                seen.add((f, t[1] + i + ln + d)); print('%X usa %X en %X (función %X-%X)' % (f[0], t[1] + i + ln + d, t[1] + i, f[0], f[1]))

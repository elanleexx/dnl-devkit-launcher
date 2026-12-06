"""Busca en el juego pares de tablas virtuales (base, derivada) cuyas primeras diferencias (sin contar la entrada 0, el destructor)
siguen un patrón de huecos relativo dado (del editor). Las tablas están pegadas unas a otras en .rdata (sin RTTI), así que se prueba
cada posición. Solo lectura. Uso: python -I find_vt_pattern.py <exe> <huecos relativos, p.ej. 0,12> <mín. primer hueco> <máx.>"""
import sys, struct, collections
sys.path.insert(0, '.')
from map_server import PE
def stream(path):
    g = PE(path); t = next(x for x in g.secs if x[0] == '.text'); rd = next(x for x in g.secs if x[0] == '.rdata')
    R = g.b[rd[3]:rd[3] + rd[4]]; lo, hi = g.base + t[1], g.base + t[1] + t[2]
    n = len(R) // 8; Q = struct.unpack_from('<%dQ' % n, R, 0)
    return g, rd, Q, [lo <= q < hi for q in Q]
def main(path, rel, dmin, dmax):
    g, rd, Q, isT = stream(path)
    groups = collections.defaultdict(list)
    for i in range(1, len(Q) - 4):
        if all(isT[i:i + 4]) and all(isT[i + 70:i + 73]): groups[Q[i + 1:i + 4] + Q[i + 70:i + 73]].append(i)
    W = dmax + rel[-1] + 1; seen = 0
    for k, cs in groups.items():
        if len(cs) < 2 or len(cs) > 3000: continue
        for a in cs:
            for b in cs:
                if a == b: continue
                d = []
                for j in range(1, W):
                    if not (isT[a + j] and isT[b + j]): d = None; break
                    if Q[a + j] != Q[b + j]:
                        d.append(j)
                        if len(d) > len(rel): break
                if not d or len(d) != len(rel) or not (dmin <= d[0] <= dmax): continue
                if [x - d[0] for x in d] == rel:
                    seen += 1
                    print('base %X derivada %X huecos %s' % (rd[1] + 8 * a, rd[1] + 8 * b, d), flush=True)
    print('pares', seen)
if __name__ == '__main__':
    main(sys.argv[1], [int(x) for x in sys.argv[2].split(',')], int(sys.argv[3]), int(sys.argv[4]))

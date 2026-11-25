"""Compara un Blueprint del DevKit con el original del juego: funciones (tamaño y bytecode decodificado), valores por defecto
del CDO (etiquetas y bytes de cada valor) y objetos de grafo presentes. Uso: python bp_compare.py <paquete> ..."""
import os, sys, struct
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP, pkg_patch as PP, kismet_decode as KD
DEV = P.DEV

def norm(e):   # árbol decodificado sin offsets ni índices de paquete (comparable entre paquetes)
    if isinstance(e, tuple):
        if e and e[0] == 'obj': return ('obj', e[2][1] if e[2] else None)
        return tuple(norm(x) for x in e if not isinstance(x, int) or True)
    if isinstance(e, list): return [norm(x) for x in e]
    return e

def info(pkg, root):
    p = CP.Pkg(pkg, root); s, ex = PP.exports(p.b)
    fns = {}; cdo = {}; graphs = []
    for e in ex:
        if e['cls'] == 'Function':
            d = p.b[e['off']:e['off'] + e['size']]
            try:
                st, inf = KD.decode_function(d, p.names, lambda v: (lambda r: r)(safe(p, v)))
                fns[e['name']] = [norm(x) for _, x in st if x[0] not in ('Jump', 'PushExecutionFlow', 'SkipOffsetConst')]
            except Exception as ex2: fns[e['name']] = 'ERR ' + str(ex2)
        if e['name'].startswith('Default__'):
            t, _ = p.tags(e['off'], e['size'])
            for n, ty, extra, sz, ai, vo in t:
                v = p.b[vo:vo + sz] if ty not in ('ObjectProperty', 'ClassProperty') else ('obj', (safe(p, struct.unpack_from('<i', p.b, vo)[0]) or (None, None))[1])
                cdo[(n, ai)] = (ty, v if ty != 'BoolProperty' else extra)
        if e['cls'] in ('EdGraph',) or e['cls'].startswith('K2Node'): graphs.append((e['cls'], e['name']))
    return fns, cdo, graphs

def safe(p, v):
    try: return p.obj_ref(v)
    except Exception: return None

if __name__ == '__main__':
    for pkg in sys.argv[1:]:
        gf, gc, gg = info(pkg, CP.GAME); df, dc, dg = info(pkg, DEV)
        print('==', pkg.split('/')[-1])
        print('   funciones juego:', sorted(gf), '| devkit:', sorted(df))
        for k in sorted(set(gf) | set(df)):
            if gf.get(k) != df.get(k): print('   función distinta:', k, '\n      juego :', str(gf.get(k))[:300], '\n      devkit:', str(df.get(k))[:300])
        diff = [k for k in set(gc) | set(dc) if gc.get(k) != dc.get(k)]
        print('   valores por defecto: %d en el juego, %d en el devkit, distintos: %d' % (len(gc), len(dc), len(diff)))
        for k in diff[:8]: print('      ', k, str(gc.get(k))[:80], '->', str(dc.get(k))[:80])
        print('   grafos devkit:', dg[:10])

"""Decodifica todas las funciones de los Blueprints de TheShard (paquetes cocinados del juego) y mide:
cuántas se decodifican con el tamaño exacto (disco y memoria), opcodes usados y fallos.
Salida: Staging\\ShardPipeline\\kismet_survey.txt"""
import os, sys, collections, traceback
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
import pkg_patch as PP
import kismet_decode as KD
from concurrent.futures import ThreadPoolExecutor
ST = P.ST

def walk(e, ops):
    if isinstance(e, tuple) and e and isinstance(e[0], str):
        if e[0] != 'obj': ops[e[0]] += 1
        for a in e[1:]: walk(a, ops)
    elif isinstance(e, list):
        for a in e: walk(a, ops)

def safe_ref(p, v):
    try: return p.obj_ref(v)
    except Exception: return ('?', v)

def one(pkg):
    res = []
    try:
        p = CP.Pkg(pkg)
        s, ex = PP.exports(p.b)
        for e in ex:
            if e['cls'] != 'Function': continue
            d = p.b[e['off']:e['off'] + e['size']]
            try:
                stmts, info = KD.decode_function(d, p.names, lambda v: safe_ref(p, v))
                ops = collections.Counter(); walk([st for _, st in stmts], ops)
                res.append((pkg, e['name'], info['ok'], info['mem'], ops, None))
            except Exception as ex2:
                res.append((pkg, e['name'], False, 0, collections.Counter(), str(ex2)))
    except Exception as ex1:
        res.append((pkg, '*', False, 0, collections.Counter(), 'paquete: ' + str(ex1)))
    return res

if __name__ == '__main__':
    bps = [l.split('\t')[0] for l in open(os.path.join(ST, 'bp_list.tsv'), encoding='utf-8') if l.strip()]
    with ThreadPoolExecutor(8) as ex: allres = [r for rs in ex.map(one, bps) for r in rs]
    ok = sum(1 for r in allres if r[2]); ops = collections.Counter(); errs = collections.Counter()
    for r in allres:
        ops.update(r[4])
        if r[5]: errs[r[5].split(' en ')[0]] += 1
    with open(os.path.join(ST, 'kismet_survey.txt'), 'w', encoding='utf-8') as f:
        for r in allres: f.write('%s\t%s\t%s\t%d\t%s\n' % (r[0], r[1], 'OK' if r[2] else 'MAL', r[3], r[5] or ''))
    print('funciones:', len(allres), '| decodificadas con tamaño exacto:', ok)
    print('errores:', errs.most_common(10))
    print('opcodes:', ops.most_common(60))

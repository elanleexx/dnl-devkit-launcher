"""Comprueba que los Blueprints blanqueados conservan su código: compara, función por función, el tamaño de cada export
Function del paquete del DevKit con el del juego (el bytecode va dentro del export).
Uso: python bp_bytecode_check.py <lista de paquetes o ficheros> [--list-bp-in <manifest>]"""
import os, sys, struct
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pkg_patch as PP
from concurrent.futures import ThreadPoolExecutor
GAME = P.GAME
DEV = P.DEV

def fns(f):
    b = open(f, 'rb').read(); s, ex = PP.exports(b)
    return {e['name']: e['size'] for e in ex if e['cls'] == 'Function'}

def to_pkg(s):
    s = s.strip()
    return os.path.relpath(s, DEV).rsplit('.', 1)[0].replace(os.sep, '/') if ':' in s else s

def check(p):
    rel = p.replace('/', os.sep) + '.uasset'
    try: g = fns(os.path.join(GAME, rel)); d = fns(os.path.join(DEV, rel))
    except Exception as e: return p, None, str(e)
    if not g: return p, True, 'sin funciones'
    bad = [k for k in set(g) | set(d) if g.get(k) != d.get(k)]
    return p, not bad, bad[:4]

if __name__ == '__main__':
    pk = sorted({to_pkg(l) for l in open(sys.argv[1], encoding='utf-8-sig') if l.strip()})
    with ThreadPoolExecutor(8) as ex: res = list(ex.map(check, pk))
    withfn = [r for r in res if r[2] != 'sin funciones' and r[1] is not None]
    ok = [r for r in withfn if r[1]]; bad = [r for r in withfn if not r[1]]
    print('paquetes:', len(res), '| con funciones:', len(withfn), '| código idéntico al juego:', len(ok), '| distinto:', len(bad))
    for p, _, b in bad[:20]: print('   ', p, b)

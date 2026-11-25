"""Cierre de dependencias de uno o varios Blueprints de TheShard: paquetes /Game/ que faltan en el DevKit (o que son de TheShard
y aún están sin blanquear), con su clase. Uso: python bp_deps.py <paquete> ...  -> imprime y escribe Staging\\ShardPipeline\\bp_deps.tsv"""
import os, sys, collections
import dnlpaths as P
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import particle_inventory as PI
import material_inventory as MI

ST = P.ST
DEV = MI.DEV

def is_cooked(pkg):
    import struct
    f = os.path.join(DEV, pkg.replace('/', os.sep) + '.uasset')
    if not os.path.exists(f): f = f[:-7] + '.umap'
    if not os.path.exists(f): return None
    b = open(f, 'rb').read(400); o = PS.after_custom_versions(b) + 4
    sl, = struct.unpack_from('<i', b, o); o += 4 + (sl if sl > 0 else -2 * sl)
    return bool(struct.unpack_from('<I', b, o)[0] & 0x80000000)

def closure(roots):
    todo = list(roots); seen = set(); need = {}
    while todo:
        pkg = todo.pop()
        if pkg in seen: continue
        seen.add(pkg)
        if not MI.exists_game(pkg) and not os.path.exists(os.path.join(MI.GAME, pkg.replace('/', os.sep) + '.umap')): need[pkg] = 'NO_EN_EL_JUEGO'; continue
        st = is_cooked(pkg)
        if st is False and not pkg.startswith('TheShard/'): continue        # original del DevKit: se usa tal cual
        isgame = MI.exists_game(pkg) or os.path.exists(os.path.join(MI.GAME, pkg.replace('/', os.sep) + '.umap'))
        names, imps = PI.header(pkg) if isgame else (None, None)
        if names is None: continue
        cls = None
        for cp_, _, cn, _, outer, on, onum in imps:
            if outer < 0:
                ocp, _, ocn, _, oouter, oon, oonum = imps[-outer - 1]
                if names[ocn] == 'Package' and oouter == 0:
                    path = names[oon] if oonum == 0 else '%s_%d' % (names[oon], oonum - 1)
                    if path.startswith('/Game/'):
                        p = path[6:]
                        if p not in seen: todo.append(p)
        need[pkg] = 'falta' if st is None else ('cocinado' if st else 'editor')
    return need

if __name__ == '__main__':
    need = closure(sys.argv[1:])
    c = collections.Counter(v for v in need.values())
    print(dict(c))
    with open(os.path.join(ST, 'bp_deps.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for p, v in sorted(need.items()): f.write('%s\t%s\n' % (p, v))
    for p, v in sorted(need.items()):
        if v in ('falta', 'NO_EN_EL_JUEGO'): print(' ', v, p)

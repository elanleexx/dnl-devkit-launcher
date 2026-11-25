"""Inventario de sistemas de partículas de TheShard (juego final) para «blanquearlos» como los materiales.
Candidatos: paquetes de TheShard que importan la clase ParticleSystem; se confirma la clase del asset principal con UModel.
Dependencias: se sigue el cierre de imports de primer nivel (materiales, mallas, texturas, vector fields, otros sistemas...)
y se anota qué falta en el DevKit.
Salidas (Staging\\ShardPipeline): particle_list.tsv (paquete \t clase), particle_missing.tsv (clase \t paquete \t ¿en el juego?)"""
import os, sys, glob, struct, collections
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
import material_inventory as MI
from concurrent.futures import ThreadPoolExecutor

GAME = CP.GAME; OUT = MI.OUT
LAUNDERABLE = MI.MATCLS | MI.DATACLS | {'ParticleSystem'}

def header(pkg):
    f = os.path.join(GAME, pkg.replace('/', os.sep) + '.uasset')
    if not os.path.exists(f): f = f[:-7] + '.umap'                      # mapas
    b = open(f, 'rb').read()
    o = PS.after_custom_versions(b) + 4
    sl, = struct.unpack_from('<i', b, o); o += 4; o += sl if sl > 0 else -2 * sl
    o += 4
    nc, noff, ec, eoff, ic, ioff = struct.unpack_from('<iiiiii', b, o)
    names = []; q = noff
    for _ in range(nc):
        sl, = struct.unpack_from('<i', b, q); q += 4
        if sl > 0: names.append(b[q:q + sl - 1].decode('latin1')); q += sl
        else: names.append(b[q:q - sl * 2 - 2].decode('utf-16le')); q += -sl * 2
    imps = [struct.unpack_from('<iiiiiii', b, ioff + 28 * k) for k in range(ic)]
    return names, imps

def imports_class(pkg, cls):
    names, imps = header(pkg)
    return any(names[cn] == 'Class' and names[on] == cls for _, _, cn, _, _, on, _ in imps)

if __name__ == '__main__':
    allpk = [os.path.relpath(f, GAME)[:-7].replace(os.sep, '/') for f in glob.glob(os.path.join(GAME, 'TheShard', '**', '*.uasset'), recursive=True)]
    with ThreadPoolExecutor(8) as ex:
        cands = [p for p, ok in zip(allpk, ex.map(lambda p: imports_class(p, 'ParticleSystem'), allpk)) if ok]
    with ThreadPoolExecutor(8) as ex:
        cls = dict(zip(cands, ex.map(lambda p: MI.main_class(p), cands)))
    systems = sorted(p for p, c in cls.items() if c == 'ParticleSystem')
    print('paquetes TheShard:', len(allpk), '| candidatos:', len(cands), '| ParticleSystem:', len(systems))
    # cierre de dependencias
    todo = list(systems); seen = set(); launder = {}; missing = {}
    while todo:
        pkg = todo.pop()
        if pkg in seen: continue
        seen.add(pkg)
        if not MI.exists_game(pkg): missing[pkg] = ('?', False); continue
        for c, path, on in MI.imports_of(pkg):
            if path.split('/')[-1] != on: continue
            if c in LAUNDERABLE:
                if not MI.exists_dev(path) or path.startswith('TheShard/'):
                    if path not in launder: todo.append(path)
            elif not MI.exists_dev(path): missing[path] = (c, MI.exists_game(path))
        launder[pkg] = True
    rows = []
    def klass(p): return cls.get(p) or MI.main_class(p)
    with ThreadPoolExecutor(8) as ex:
        pk = sorted(launder); rows = list(zip(pk, ex.map(klass, pk)))
    with open(os.path.join(OUT, 'particle_list.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for p, c in rows: f.write('%s\t%s\n' % (p, c))
    with open(os.path.join(OUT, 'particle_missing.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for p, (c, g) in sorted(missing.items()): f.write('%s\t%s\t%s\n' % (c, p, 'si' if g else 'no'))
    print('a blanquear:', len(rows), dict(collections.Counter(c for _, c in rows)))
    print('ya blanqueados antes (están en el DevKit como paquete de editor):', sum(1 for p, _ in rows if MI.exists_dev(p)))
    print('faltan en el DevKit (no blanqueables):', dict(collections.Counter(c for c, _ in missing.values())))

"""Inventario de materiales de TheShard para «blanquear» (paquete cocinado -> paquete de editor) y asignar a las mallas.
Salidas en Staging\\ShardPipeline:
  launder_list.tsv   paquetes de material/instancia/función a copiar del juego y re-guardar (los que el DevKit no tiene)
  missing_tex.tsv    texturas referenciadas que no están ni en el DevKit ni importadas (se exportarán con UModel)
  mesh_materials.tsv  malla -> lista de materiales por ranura (leída de los paquetes cocinados del juego)
"""
import os, sys, glob, struct, collections, re
import dnlpaths as P
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP

GAME = CP.GAME
DEV = P.DEV
OUT = P.ST
MATCLS = {'Material', 'MaterialInstanceConstant', 'MaterialFunction'}
DATACLS = {'MaterialParameterCollection', 'PhysicalMaterial'}          # datos que usan los materiales; se blanquean igual

def exists_dev(pkg): return os.path.exists(os.path.join(DEV, pkg.replace('/', os.sep) + '.uasset'))
def exists_game(pkg): return os.path.exists(os.path.join(GAME, pkg.replace('/', os.sep) + '.uasset'))

def imports_of(pkg):
    """[(clase, ruta_paquete, nombre_objeto)] de los imports de primer nivel (objetos cuyo outer es un paquete)."""
    p = CP.Pkg.__new__(CP.Pkg)
    f = os.path.join(GAME, pkg.replace('/', os.sep) + '.uasset'); b = open(f, 'rb').read()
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
    nm = lambda i, n: names[i] if n == 0 else '%s_%d' % (names[i], n - 1)    # el número de FName forma parte del nombre
    res = []
    for cp_, _, cn, _, outer, on, onum in imps:
        if outer < 0:
            ocp, _, ocn, _, oouter, oon, oonum = imps[-outer - 1]
            if names[ocn] == 'Package' and oouter == 0:
                path = nm(oon, oonum)
                if path.startswith('/Game/'): res.append((names[cn], path[6:], nm(on, onum)))
    return res

def main_class(pkg):
    """Clase del asset principal: el import de clase que usan los exports con el nombre del paquete (vía UModel -list)."""
    p = CP.Pkg(pkg)
    nm = pkg.split('/')[-1]
    for e in p.exports:
        if e[4] == nm: return e[3]
    return p.exports[0][3] if p.exports else None

if __name__ == '__main__':
    shard_mats = sorted({os.path.relpath(f, P.EXT)[:-4].replace(os.sep, '/') for f in glob.glob((P.EXT + r'\TheShard\**\*.mat'), recursive=True)})
    # también los materiales de las ranuras de las mallas (efectos y materiales nuevos de 2019 que UModel no extrajo como .mat)
    mm = os.path.join(OUT, 'mesh_materials.tsv')
    if os.path.exists(mm):
        for l in open(mm, encoding='utf-8'):
            for s in l.rstrip('\n').split('\t')[2].split('|'):
                if s != '-': shard_mats.append(s.split('.')[0][len('/Game/'):])
    todo = list(shard_mats); seen = set(); launder = {}; missing_tex = set(); missing_other = collections.Counter()
    while todo:
        pkg = todo.pop()
        if pkg in seen: continue
        seen.add(pkg)
        if not exists_game(pkg): missing_other['no está en el juego: ' + pkg] += 1; continue
        if exists_dev(pkg) and not pkg.startswith('TheShard/'): continue          # ya en el DevKit (juego base): no se toca
        cls = None
        for c, path, on in imports_of(pkg):
            if path.split('/')[-1] != on and c not in MATCLS and c not in DATACLS and not c.startswith('Texture'): continue
            if c in MATCLS or c in DATACLS:
                if not exists_dev(path) or path.startswith('TheShard/'): todo.append(path)
            elif c.startswith('Texture'):
                if not exists_dev(path): missing_tex.add((c, path))
        launder[pkg] = None
    # clase real de cada paquete a blanquear
    rows = []
    for pkg in sorted(launder):
        try: cls = main_class(pkg)
        except Exception as e: cls = 'ERROR'
        rows.append((pkg, cls))
    with open(os.path.join(OUT, 'launder_list.tsv'), 'w', encoding='utf-8') as f:
        for pkg, cls in rows: f.write('%s\t%s\n' % (pkg, cls))
    with open(os.path.join(OUT, 'missing_tex.tsv'), 'w', encoding='utf-8') as f:
        for c, path in sorted(missing_tex): f.write('%s\t%s\n' % (c, path))
    c = collections.Counter(cls for _, cls in rows)
    print('paquetes a blanquear:', len(rows), dict(c))
    print('fuera de TheShard:', sum(1 for p, _ in rows if not p.startswith('TheShard/')))
    print('texturas que faltan en el DevKit:', len(missing_tex), sorted(missing_tex)[:8])
    print('otros:', dict(missing_other))

"""Comprueba que el blanqueo no perdió referencias: para cada paquete blanqueado compara los paquetes /Game/ que importa
el original cocinado del juego con los que importa la versión de editor guardada en el DevKit. Si al blanquear faltaba una
dependencia, el guardado la deja a None y desaparece del import. Salida: lista de paquetes con referencias perdidas."""
import os, sys, struct
import dnlpaths as P
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from concurrent.futures import ThreadPoolExecutor

GAME = P.GAME
DEV = P.DEV
ST = P.ST

def game_pkgs(root, pkg):
    f = os.path.join(root, pkg.replace('/', os.sep) + '.uasset')
    if not os.path.exists(f): f = f[:-7] + '.umap'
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
    out = set()
    for k in range(ic):
        cp, _, cn, _, outer, on, onum = struct.unpack_from('<iiiiiii', b, ioff + 28 * k)
        n = names[on] if onum == 0 else '%s_%d' % (names[on], onum - 1)
        if names[cn] == 'Package' and outer == 0 and n.startswith('/Game/'): out.add(n.lower())
    return out

def one(pkg):
    try:
        g = game_pkgs(GAME, pkg); d = game_pkgs(DEV, pkg)
        return pkg, sorted(g - d)
    except Exception as ex: return pkg, ['ERROR %s' % ex]

if __name__ == '__main__':
    pk = set()
    for fn in ('launder_list.tsv', 'particle_list.tsv'):
        for l in open(os.path.join(ST, fn), encoding='utf-8'):
            if l.strip(): pk.add(l.split('\t')[0].strip())
    for l in open(os.path.join(ST, 'particle_missing.tsv'), encoding='utf-8'):
        f = l.rstrip('\n').split('\t')
        if f[0] == 'VectorFieldStatic': pk.add(f[1])
    bad = []
    with ThreadPoolExecutor(8) as ex:
        for pkg, lost in ex.map(one, sorted(pk)):
            if lost: bad.append((pkg, lost))
    with open(os.path.join(ST, 'dropped_refs.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for pkg, lost in bad: f.write('%s\t%s\n' % (pkg, '|'.join(lost)))
    print('paquetes comprobados:', len(pk), '| con referencias perdidas:', len(bad))
    for pkg, lost in bad[:30]: print(' ', pkg, '->', lost)

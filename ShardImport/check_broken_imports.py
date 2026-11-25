"""Busca imports rotos en paquetes de editor: objetos importados sin paquete exterior (outer 0) que no son un Package.
Pasa cuando al guardar se referenciaba un objeto temporal (p. ej. la función vieja de un Blueprint padre que el editor
recompiló y movió al paquete transitorio). Uso: python check_broken_imports.py <lista de ficheros/paquetes> """
import os, sys, struct
import dnlpaths as P
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS
from concurrent.futures import ThreadPoolExecutor
DEV = P.DEV

def broken(f):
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
    bad = []
    for k in range(ic):
        cp, _, cn, _, outer, on, onum = struct.unpack_from('<iiiiiii', b, ioff + 28 * k)
        if outer == 0 and names[cn] != 'Package': bad.append('%s %s' % (names[cn], names[on] if onum == 0 else '%s_%d' % (names[on], onum - 1)))
    return bad

def to_file(s):
    s = s.strip()
    if ':' in s: return s
    for e in ('.uasset', '.umap'):
        f = os.path.join(DEV, s.replace('/', os.sep) + e)
        if os.path.exists(f): return f
    return None

if __name__ == '__main__':
    files = sorted({to_file(l) for l in open(sys.argv[1], encoding='utf-8-sig') if l.strip()} - {None})
    with ThreadPoolExecutor(8) as ex: res = list(zip(files, ex.map(broken, files)))
    bad = [(f, b) for f, b in res if b]
    print('paquetes:', len(files), '| con imports rotos:', len(bad))
    for f, b in bad[:30]: print('  ', os.path.relpath(f, DEV), b[:3])

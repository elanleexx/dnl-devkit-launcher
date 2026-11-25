"""Lista de Blueprints ORIGINALES del DevKit (con grafos) que no deben regenerarse/recompilarse al cargar porque Blueprints de
Shard blanqueados dependen de sus funciones exactas: antepasados (cadena de ParentClass en el juego final) y Blueprints cuyas
funciones o clases importan los paquetes blanqueados. Si el editor los regenera, sus funciones viejas pasan al paquete
transitorio y los hijos blanqueados quedarían apuntando a ellas (y, al guardarlos, con referencias rotas).
Salida: Tools\\BlueprintGuard\\plugin\\Config\\ProtectedBlueprints.txt (rutas /Game/... de paquete, una por línea)"""
import os, sys, struct, glob
import dnlpaths as P
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_broken_imports as CB
import pkg_patch as PP
import bp_deps as BD
from concurrent.futures import ThreadPoolExecutor
ST = P.ST
DEV = P.DEV
OUT = P.PROTECTED_OUT

def bp_imports(f):
    """Paquetes /Game/ de los que el paquete importa una clase generada de Blueprint o una función de ella."""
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
    def pkg_of(k):
        while imps[k][4] < 0: k = -imps[k][4] - 1
        return names[imps[k][5]]
    out = set()
    for k, (cp, _, cn, _, outer, on, onum) in enumerate(imps):
        if names[cn] in ('BlueprintGeneratedClass', 'AnimBlueprintGeneratedClass', 'WidgetBlueprintGeneratedClass', 'Function'):
            p = pkg_of(k)
            if p.startswith('/Game/'): out.add(p)
    return out

def has_graph(f):
    """Blueprint convertido (con grafos de editor) o paquete blanqueado sin ellos."""
    try:
        s, ex = PP.exports(open(f, 'rb').read()); return any(e['cls'] == 'EdGraph' for e in ex)
    except Exception: return False

if __name__ == '__main__':
    files = []
    for m in glob.glob(os.path.join(ST, 'manifest_*.txt')):
        files += [l.strip() for l in open(m, encoding='utf-8') if l.strip()]
    files = sorted({f for f in files if os.path.exists(f)})
    with ThreadPoolExecutor(8) as ex: sets = list(ex.map(bp_imports, files)); graphs = list(ex.map(has_graph, files))
    deps = {f.lower(): s for f, s in zip(files, sets)}
    conv = {f.lower() for f, g in zip(files, graphs) if g}
    def file_of(p):
        rel = p[len('/Game/'):].replace('/', os.sep)
        for ext in ('.uasset', '.umap'):
            f = os.path.join(DEV, rel + ext)
            if f.lower() in deps: return f.lower()
        return None
    # cierre: lo que usan los paquetes blanqueados SIN grafos (que no pueden recompilarse) y, si es un Blueprint de Shard ya
    # convertido, también lo que usa él (su código compilado apunta a esas funciones y clases)
    refs = set(); seen = set(); todo = [f.lower() for f, g in zip(files, graphs) if not g]
    while todo:
        f = todo.pop()
        for p in deps.get(f, ()):
            if p in refs: continue
            refs.add(p); q = file_of(p)
            if q and q in conv and q not in seen: seen.add(q); todo.append(q)
    chain = [l.split('\t')[0] for l in open(os.path.join(ST, 'base_parent_chain.tsv'), encoding='utf-8') if l.strip()]
    cand = {('/Game/' + p) for p in chain} | refs
    prot = []; nconv = 0
    for p in sorted(cand):
        q = file_of(p)
        if q is not None:                                                   # blanqueado por nosotros
            if q in conv: prot.append(p); nconv += 1                        # convertido: necesita protección
            continue                                                        # sin grafos: lo protege el propio guardián
        rel = p[len('/Game/'):]
        if BD.is_cooked(rel) is not False: continue                        # no existe o sigue cocinado
        prot.append(p)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, 'w', encoding='utf-8', newline='\n').write('\n'.join(prot) + '\n')
    print('paquetes blanqueados:', len(files), '| sin grafos:', len(files) - len(conv), '| candidatos:', len(cand),
          '| protegidos:', len(prot), '(convertidos de Shard: %d, originales del DevKit: %d)' % (nconv, len(prot) - nconv))

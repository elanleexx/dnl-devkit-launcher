"""Mapa de esqueletos de TheShard (desde los .props.txt que exporta UModel): qué malla y qué animaciones usan cada esqueleto."""
import glob, os, re, collections, json, sys
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = (P.EXT + r'\TheShard')
RX = re.compile(r"\s*Skeleton = Skeleton'([^']+)'")

def skel_of(props):
    try:
        for l in open(props, encoding='utf-8-sig', errors='replace'):
            m = RX.match(l)
            if m: return m.group(1).split('.')[0]
    except FileNotFoundError:
        return None

def mesh_file(rel):
    """Fichero real (.psk o .pskx) de una malla esquelética de TheShard."""
    for ext in ('.psk', '.pskx'):
        f = os.path.join(ROOT, rel.replace('/', os.sep) + ext)
        if os.path.exists(f): return f
    return None

def build():
    meshes = {}
    import find_skeletal_pskx as FSP          # UModel usa .pskx también para mallas esqueléticas grandes
    for f in glob.glob(os.path.join(ROOT, '**', '*.psk'), recursive=True) + FSP.skeletal_pskx():
        rel = os.path.relpath(f, ROOT).rsplit('.', 1)[0].replace(os.sep, '/')
        meshes[rel] = skel_of(f.rsplit('.', 1)[0] + '.props.txt')
    anims = {}
    for f in glob.glob(os.path.join(ROOT, '**', '*.psa'), recursive=True):
        rel = os.path.relpath(f, ROOT)[:-4].replace(os.sep, '/')
        anims[rel] = skel_of(f[:-4] + '.props.txt')
    return meshes, anims

if __name__ == '__main__':
    meshes, anims = build()
    by = collections.defaultdict(list)
    for m, s in meshes.items(): by[s].append(m)
    print('mallas:', len(meshes), '| esqueletos distintos:', len(by), '| sin esqueleto en props:', len(by.get(None, [])))
    mism = [(m, s) for m, s in meshes.items() if s and s != 'TheShard/' + m + '_Skeleton']
    print('mallas cuyo esqueleto NO es <malla>_Skeleton:', len(mism))
    for m, s in mism[:15]: print('  ', m, '->', s)
    an = collections.Counter(s for s in anims.values() if s)
    print('animaciones:', len(anims), 'sin esqueleto:', sum(1 for s in anims.values() if not s), '| esqueletos usados:', len(an))
    no_mesh = [s for s in an if s not in by]
    print('esqueletos de animaciones sin malla extraida:', len(no_mesh), no_mesh[:8])

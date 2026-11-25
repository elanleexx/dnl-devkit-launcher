"""Inventario de Blueprints y mapas de TheShard en el juego final.
Blueprint = paquete que contiene una clase generada (exporta un objeto de clase *BlueprintGeneratedClass).
Salida: Staging\\ShardPipeline\\bp_list.tsv (paquete \t clase_generada \t clase_padre) y map_list.tsv (mapa \t tamaño)."""
import os, sys, glob, struct, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import particle_inventory as PI
from concurrent.futures import ThreadPoolExecutor

GAME = PI.GAME; ST = P.ST
GEN = ('BlueprintGeneratedClass', 'AnimBlueprintGeneratedClass', 'WidgetBlueprintGeneratedClass')

def kind(pkg):
    names, imps = PI.header(pkg)
    for _, _, cn, _, _, on, _ in imps:
        if names[cn] == 'Class' and names[on] in GEN: return names[on]
    return None

if __name__ == '__main__':
    root = os.path.join(GAME, 'TheShard')
    allpk = [os.path.relpath(f, GAME)[:-7].replace(os.sep, '/') for f in glob.glob(os.path.join(root, '**', '*.uasset'), recursive=True)]
    with ThreadPoolExecutor(8) as ex: ks = list(ex.map(kind, allpk))
    bps = [(p, k) for p, k in zip(allpk, ks) if k]
    with open(os.path.join(ST, 'bp_list.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for p, k in sorted(bps): f.write('%s\t%s\n' % (p, k))
    maps = sorted(glob.glob(os.path.join(root, '**', '*.umap'), recursive=True), key=os.path.getsize, reverse=True)
    with open(os.path.join(ST, 'map_list.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for m in maps: f.write('%s\t%d\n' % (os.path.relpath(m, GAME)[:-5].replace(os.sep, '/'), os.path.getsize(m)))
    print('paquetes TheShard:', len(allpk))
    print('Blueprints:', len(bps), dict(collections.Counter(k for _, k in bps)))
    print('por carpeta:', collections.Counter('/'.join(p.split('/')[:3]) for p, _ in bps).most_common(12))
    print('mapas:', len(maps), '| total %.1f MB' % (sum(os.path.getsize(m) for m in maps) / 1e6))
    for m in maps[:15]: print('  %8.1f MB  %s' % (os.path.getsize(m) / 1e6, os.path.relpath(m, GAME)))

"""Segunda pasada del blanqueo: paquetes que perdieron referencias (su dependencia no estaba lista al blanquearlos) y cuya
dependencia ya existe, o existirá tras las importaciones de este lote, se restauran desde el juego (con los parches binarios)
y se vuelven a blanquear.
Uso: python fix_dropped.py <lote> <lista_paquetes.txt (rutas de fichero o paquetes)> [jobs_import.tsv ...]
Salida: Staging\\ShardPipeline\\jobs_<lote>.tsv  (primero las importaciones, luego los re-blanqueos)"""
import os, sys
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_dropped_refs as C
import launder_set as LS

ST = P.ST
DEV = LS.MI.DEV; GAME = LS.MI.GAME

def to_pkg(s):
    s = s.strip()
    if ':' in s: s = os.path.relpath(s, DEV).rsplit('.', 1)[0].replace(os.sep, '/')
    return s

if __name__ == '__main__':
    lote, lst, imports = sys.argv[1], sys.argv[2], sys.argv[3:]
    pk = sorted({to_pkg(l) for l in open(lst, encoding='utf-8') if l.strip()})
    imp_lines = []; will_exist = set()
    for f in imports:
        for l in open(f, encoding='utf-8'):
            if l.strip(): imp_lines.append(l.rstrip('\n')); will_exist.add(l.split('\t')[2].lower())
    def exists(target):   # "/game/ruta/paquete" en minúsculas
        if target in will_exist: return True
        rel = target[len('/game/'):]
        for root, dirs, files in [(None, None, None)]: pass
        return any(os.path.exists(os.path.join(DEV, rel.replace('/', os.sep) + e)) for e in ('.uasset', '.umap'))
    redo = []; still = []
    for p in pk:
        _, lost = C.one(p)
        if not lost: continue
        if all(exists(t) for t in lost): redo.append(p)
        else: still.append((p, [t for t in lost if not exists(t)]))
    lines = list(imp_lines)
    for p in redo:
        e = LS.ext_of(p)
        LS.patched_copy(os.path.join(GAME, p.replace('/', os.sep) + e), os.path.join(DEV, p.replace('/', os.sep) + e))
        cls, name = LS.main_asset(p)
        lines.append('launder\t-\t/Game/%s\t%s' % (p, name))
    with open(os.path.join(ST, 'jobs_%s.tsv' % lote), 'w', encoding='utf-8', newline='\n') as f: f.write('\n'.join(lines) + '\n')
    print('importaciones:', len(imp_lines), '| re-blanqueos:', len(redo), '| siguen sin resolver:', len(still))
    for p, l in still[:10]: print('  ', p, l[:3])

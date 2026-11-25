"""Prepara el blanqueo de materiales de TheShard y la asignación a mallas.
  1. Copia cada paquete de launder_list.tsv del juego a Content del DevKit, solo si allí no hay ya un fichero (nunca sobrescribe).
  2. jobs_launder.tsv: funciones de material, luego materiales, luego instancias (los padres antes que los hijos, en lo posible).
  3. jobs_meshmat.tsv: una línea por malla con sus ranuras (de mesh_materials.tsv)."""
import os, shutil, collections
import dnlpaths as P

GAME = P.GAME
DEV = P.DEV
ST = P.ST
ORDER = {'MaterialFunction': 0, 'Material': 1, 'MaterialInstanceConstant': 2}

rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(ST, 'launder_list.tsv'), encoding='utf-8') if l.strip()]
rows.sort(key=lambda r: (ORDER.get(r[1], 9), r[0]))
st = collections.Counter()
with open(os.path.join(ST, 'jobs_launder.tsv'), 'w', encoding='utf-8') as f:
    for pkg, cls in rows:
        src = os.path.join(GAME, pkg.replace('/', os.sep) + '.uasset')
        dst = os.path.join(DEV, pkg.replace('/', os.sep) + '.uasset')
        if not os.path.exists(dst):
            os.makedirs(os.path.dirname(dst), exist_ok=True); shutil.copy2(src, dst); st['copiados'] += 1
        else: st['ya en el DevKit (no se toca el fichero)'] += 1
        f.write('launder\t-\t/Game/%s\t%s\n' % (pkg, pkg.split('/')[-1]))

n = 0
with open(os.path.join(ST, 'jobs_meshmat.tsv'), 'w', encoding='utf-8') as f:
    for l in open(os.path.join(ST, 'mesh_materials.tsv'), encoding='utf-8'):
        pkg, cls, slots = l.rstrip('\n').split('\t')
        if all(s == '-' for s in slots.split('|')): continue
        f.write('meshmat\t-\t%s\t%s\t%s\n' % (pkg, pkg.split('/')[-1], slots)); n += 1
print(dict(st), '| trabajos launder:', len(rows), '| trabajos meshmat:', n)

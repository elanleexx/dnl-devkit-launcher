"""Prepara el blanqueo de un conjunto de paquetes y su cierre de dependencias (Blueprints, montajes, cues, mapas...).
  - copia a Content los paquetes cocinados que faltan (nunca sobrescribe) y anota cada copia en un manifiesto;
  - los tipos que no se pueden blanquear (AnimSequence, SoundWave, texturas, mallas: sin datos de origen) no se copian;
  - escribe los trabajos «launder» en un orden que carga antes lo que otros usan.
Uso: python launder_set.py <nombre_lote> <paquete> ...   -> Staging\\ShardPipeline\\jobs_<lote>.tsv, manifest_<lote>.txt"""
import os, sys, shutil, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import material_inventory as MI
import bp_deps as BD
from concurrent.futures import ThreadPoolExecutor

ST = P.ST
NOT_LAUNDERABLE = {'AnimSequence', 'SoundWave', 'Texture2D', 'TextureCube', 'StaticMesh', 'SkeletalMesh', 'Skeleton'}
ORDER = ['MaterialParameterCollection', 'PhysicalMaterial', 'MaterialFunction', 'Material', 'MaterialInstanceConstant',
         'VectorFieldStatic', 'ParticleSystem', 'PhysicsAsset', 'SoundCue', 'AnimMontage', 'BlendSpace', 'AimOffsetBlendSpace',
         'BlendSpace1D', 'AimOffsetBlendSpace1D', 'BlackboardData', 'BehaviorTree', 'AnimBlueprint', 'Blueprint']

import pkg_patch as PP
# clases que el editor (402) lee con más bytes que los que escribió el juego cocinado (401): bytes a insertar al final del export
PATCH_RULES = {'SoundCue': 4, 'SoundNode*': 4}   # USoundCue::SoundCueGraph, USoundNode::GraphNode
def needs_patch(cls): return cls == 'SoundCue' or cls.startswith('SoundNode')

def patched_copy(src, dst):
    b = open(src, 'rb').read()
    b2, n = PP.insert_at_export_end(b, needs_patch, 4)
    with open(dst, 'wb') as f: f.write(b2)
    return n

def ext_of(pkg):
    return '.umap' if os.path.exists(os.path.join(MI.GAME, pkg.replace('/', os.sep) + '.umap')) else '.uasset'

def main_asset(pkg):
    """(clase, nombre del objeto a guardar) del asset principal."""
    import cooked_props as CP
    p = CP.Pkg(pkg); nm = pkg.split('/')[-1]
    if ext_of(pkg) == '.umap':                       # en un mapa se guarda a través del World
        for e in p.exports:
            if e[3] == 'World': return 'World', e[4]
    for e in p.exports:
        if e[4].lower() == nm.lower(): return e[3], e[4]
    return (p.exports[0][3], p.exports[0][4]) if p.exports else (None, None)

if __name__ == '__main__':
    lote, roots = sys.argv[1], []
    for a in sys.argv[2:]:      # @fichero: un paquete por línea
        roots += [l.strip() for l in open(a[1:], encoding='utf-8-sig') if l.strip()] if a.startswith('@') else [a]
    need = BD.closure(roots)
    todo = [p for p, v in need.items() if v in ('falta', 'cocinado')]
    with ThreadPoolExecutor(8) as ex: info = dict(zip(todo, ex.map(main_asset, todo)))
    rows = [(p, c, n) for p, (c, n) in info.items() if c and c not in NOT_LAUNDERABLE]
    skipped = collections.Counter(c for p, (c, n) in info.items() if not c or c in NOT_LAUNDERABLE)
    rows.sort(key=lambda r: (ORDER.index(r[1]) if r[1] in ORDER else len(ORDER) + (1 if r[1] == 'World' else 0), r[0]))
    man = open(os.path.join(ST, 'manifest_%s.txt' % lote), 'a', encoding='utf-8', newline='\n')
    st = collections.Counter()
    with open(os.path.join(ST, 'jobs_%s.tsv' % lote), 'w', encoding='utf-8', newline='\n') as f:
        for p, c, n in rows:
            e = ext_of(p)
            dst = os.path.join(MI.DEV, p.replace('/', os.sep) + e)
            if not os.path.exists(dst):
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                if patched_copy(os.path.join(MI.GAME, p.replace('/', os.sep) + e), dst): st['parcheados'] += 1
                man.write(dst + '\n'); st['copiados'] += 1
            f.write('launder\t-\t/Game/%s\t%s\n' % (p, n))
    man.close()
    print('lote', lote, '| a blanquear:', len(rows), dict(collections.Counter(c for _, c, _ in rows)))
    print('copiados:', st['copiados'], '(parcheados %d)' % st['parcheados'], '| no blanqueables (se quedan sin copiar):', dict(skipped))
    print('no están en el juego:', [p for p, v in need.items() if v == 'NO_EN_EL_JUEGO'][:10])

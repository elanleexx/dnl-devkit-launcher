"""Prepara partículas + cubemaps:
  - copia a Content los paquetes cocinados de particle_list.tsv y los vector fields que faltan (nunca sobrescribe);
  - exporta con UModel (-png) las texturas que faltan (particle_missing.tsv);
  - jobs_particles.tsv: cubemaps, texturas, y blanqueo en orden de dependencias
    (colecciones/materiales físicos, funciones, materiales, instancias, vector fields, sistemas de partículas).
Uso: python make_particle_jobs.py [N]   (N = solo los N primeros sistemas de partículas, para una prueba)"""
import os, sys, shutil, subprocess, collections
import dnlpaths as P

GAME = P.GAME
DEV = P.DEV
ST = P.ST
UMODEL = P.UMODEL
ORDER = ['MaterialParameterCollection', 'PhysicalMaterial', 'MaterialFunction', 'Material', 'MaterialInstanceConstant', 'VectorFieldStatic', 'ParticleSystem']
CUBES = [('TheShard/Environment/cubemap/CaveMap_Interior_Cube', '1:0'),       # sin etiquetas en el juego: SRGB, TC_Default
         ('TheShard/Environment/Water/Textures/Underwater_Cube', '0:6')]      # SRGB=0, TC_HDR (=6 en esta versión)

limit = int(sys.argv[1]) if len(sys.argv) > 1 else None
rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(ST, 'particle_list.tsv'), encoding='utf-8') if l.strip()]
missing = [l.rstrip('\n').split('\t') for l in open(os.path.join(ST, 'particle_missing.tsv'), encoding='utf-8') if l.strip()]
rows += [[p, c] for c, p, g in missing if c == 'VectorFieldStatic' and g == 'si']
if limit is not None:
    ps = [r for r in rows if r[1] == 'ParticleSystem'][:limit]
    rows = [r for r in rows if r[1] != 'ParticleSystem'] + ps
rows.sort(key=lambda r: (ORDER.index(r[1]) if r[1] in ORDER else 99, r[0]))
st = collections.Counter(); lines = []
for pkg, cls in CUBES:
    dds = os.path.join(ST, 'cubemaps', pkg.replace('/', os.sep) + '.dds')
    lines.append('cube\t%s\t/Game/%s\t%s\t%s' % (dds, pkg, pkg.split('/')[-1], cls))
tex = os.path.join(ST, 'tex_extra')
for c, p, g in missing:
    if c != 'Texture2D' or g != 'si': continue
    subprocess.run([UMODEL, '-path=' + GAME, '-game=ue4.5', '-export', '-png', '-out=' + tex, p], capture_output=True)
    f = os.path.join(tex, p.replace('/', os.sep) + '.png')
    if os.path.exists(f): lines.append('tex\t%s\t/Game/%s\t%s' % (f, p, p.split('/')[-1]))
    else: print('sin png:', p)
for pkg, cls in rows:
    dst = os.path.join(DEV, pkg.replace('/', os.sep) + '.uasset')
    if not os.path.exists(dst):
        os.makedirs(os.path.dirname(dst), exist_ok=True); shutil.copy2(os.path.join(GAME, pkg.replace('/', os.sep) + '.uasset'), dst); st['copiados ' + cls] += 1
    lines.append('launder\t-\t/Game/%s\t%s' % (pkg, pkg.split('/')[-1]))
with open(os.path.join(ST, 'jobs_particles.tsv'), 'w', encoding='utf-8', newline='\n') as f: f.write('\n'.join(lines) + '\n')
print(dict(st), '| trabajos:', len(lines), dict(collections.Counter(l.split('\t')[0] for l in lines)))

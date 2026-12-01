"""Trabajos del editor que rehacen el terreno de mapas con su propio Landscape (cuevas e interiores de TheShard). Sin esto sus texturas de
alturas y pesos quedaban vacías («Texture2D ... contains no miplevels») y el editor se cerraba al dibujar el nivel completo TheShard
(fallo del 1-dic-2026). Hace para cada mapa lo mismo que la lista de landscape_TheShard (paso D10):
  landtex / landheight  -> de Staging\\LandscapeExtract\\<mapa>_jobs.tsv (landscape_prep.py; antes: launcher_prep land_png y landscape_info)
  landcol               -> un trabajo por LandscapeHeightfieldCollisionComponent, (CollisionSizeQuads + 1)^2 alturas (del mapa cocinado)
  preload               -> los mismos que precedían a ese mapa en jobs_maps_final_pre.tsv (criaturas que el mapa referencia)
  launder               -> el mapa (el paso lo restaura del juego antes: «restaurar»)
Uso: python make_land_jobs.py <jobs_maps_final_pre.tsv> <mapa> [<mapa> ...]  -> Staging\\ShardPipeline\\jobs_land_caves.tsv"""
import os, sys, struct
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
from landscape_prep import object_paths

X = P.STG + r'\LandscapeExtract'

def preloads_before(rows, mappkg):
    for i, r in enumerate(rows):
        if len(r) > 2 and r[0] == 'launder' and r[2] == mappkg:
            # los mapas que iban en grupo (launder seguidos) comparten las precargas del principio del grupo
            k = i - 1
            while k >= 0 and rows[k][0] == 'launder': k -= 1
            out = []
            while k >= 0 and rows[k][0] == 'preload': out.insert(0, '\t'.join(rows[k])); k -= 1
            return out
    return []

def main():
    pre = [l.rstrip('\r\n').split('\t') for l in open(sys.argv[1], encoding='utf-8-sig') if l.strip() and not l.startswith('#')]
    jobs = []; summary = []
    for m in sys.argv[2:]:
        mappkg = 'TheShard/Maps/' + m
        lt = [l.rstrip('\r\n') for l in open(os.path.join(X, m + '_jobs.tsv'), encoding='utf-8') if l.strip()]
        paths = object_paths(mappkg)
        p = CP.Pkg(mappkg); cols = []
        for e in p.exports:
            if e[3] != 'LandscapeHeightfieldCollisionComponent': continue
            tags, _ = p.tags(e[1], e[2]); q = None
            for t in tags:
                if t[0] == 'CollisionSizeQuads': q = struct.unpack_from('<i', p.b, t[5])[0]
            if q is None or e[4] not in paths: raise SystemExit('%s: sin CollisionSizeQuads o ruta para %s' % (m, e[4]))
            cols.append('landcol\t-\t%s\t%s\t%d' % (paths[e[4]][1], e[4], (q + 1) ** 2))
        pl = preloads_before(pre, '/Game/' + mappkg)
        jobs += lt + cols + pl + ['launder\t-\t/Game/%s\t%s' % (mappkg, m)]
        summary.append('%s: %d texturas, %d alturas, %d colisiones, %d precargas' % (
            m, sum(1 for l in lt if l.startswith('landtex')), sum(1 for l in lt if l.startswith('landheight')), len(cols), len(pl)))
    os.makedirs(P.ST, exist_ok=True)
    out = os.path.join(P.ST, 'jobs_land_caves.tsv')
    open(out, 'w', encoding='utf-8', newline='\n').write('\n'.join(jobs) + '\n')
    print('\n'.join(summary)); print('trabajos: %d -> %s' % (len(jobs), out))

if __name__ == '__main__': main()

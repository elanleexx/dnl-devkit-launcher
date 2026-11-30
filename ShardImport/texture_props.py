"""Ajustes reales de cada textura importada, leídos de su paquete cocinado (solo las propiedades distintas del valor por defecto
se guardan cocinadas). Se aplican después con el trabajo «texprops» de DNLShardImport, poniendo a su valor por defecto las que
el juego no trae (las que nuestro importador pudo haber cambiado: SRGB, CompressionSettings, detección automática de normales).
Salida: Staging\\ShardPipeline\\jobs_texprops.tsv   texprops - /Game/ruta Nombre  Prop=valor;Prop=valor..."""
import os, sys, struct, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
from concurrent.futures import ThreadPoolExecutor

ST = P.ST
# valores por defecto de UTexture/UTexture2D en 4.5 para lo que el importador pudo tocar
DEFAULTS = {'SRGB': '1', 'CompressionSettings': 'TC_Default', 'LODGroup': 'TEXTUREGROUP_World', 'CompressionNoAlpha': '0'}
SKIP = {'ImportedSize', 'AssetImportData', 'SourceFilePath', 'SourceFileTimestamp', 'LightingGuid', 'PlatformData', 'AssetUserData'}

def tex_jobs(extra=()):
    """Trabajos 'tex' de las listas de Staging y de las que se pasen como argumento (el launcher pasa las que trae en lists\\:
    jobs_round2.tsv y jobs_data.tsv no se generan en Staging en una instalación nueva)."""
    out = {}
    for p in [os.path.join(ST, fn) for fn in ('jobs_all.tsv', 'jobs_data.tsv', 'jobs_round2.tsv', 'jobs_particles.tsv')] + list(extra):
        if not os.path.exists(p): continue
        for l in open(p, encoding='utf-8'):
            f = l.rstrip('\r\n').split('\t')
            if len(f) >= 4 and f[0] == 'tex': out[f[2]] = f[3]
    return out

def props(pkgpath, asset):
    p = CP.Pkg(pkgpath[len('/Game/'):])
    e = [x for x in p.exports if x[4] == asset and x[3].startswith('Texture')]
    if not e: return None
    tags, _ = p.tags(e[0][1], e[0][2]); res = {}
    for n, ty, extra, sz, ai, vo in tags:
        if n in SKIP: continue
        if ty == 'BoolProperty': res[n] = str(int(extra))
        elif ty == 'ByteProperty' and extra not in (None, 'None'): res[n] = p.fname_at(vo).split('::')[-1]
        elif ty == 'ByteProperty': res[n] = str(p.b[vo])
        elif ty == 'IntProperty': res[n] = 'i%d' % struct.unpack_from('<i', p.b, vo)[0]
        elif ty == 'FloatProperty': res[n] = 'f%r' % struct.unpack_from('<f', p.b, vo)[0]
        else: res['?' + n] = ty
    return res

if __name__ == '__main__':
    jobs = tex_jobs(sys.argv[1:])
    print('texturas con trabajo tex:', len(jobs))
    def one(kv):
        try: return kv, props(*kv)
        except Exception as ex: return kv, 'ERR %s' % ex
    rows = []; seen = collections.Counter(); bad = 0
    with ThreadPoolExecutor(8) as ex:
        for (pkg, asset), r in ex.map(one, sorted(jobs.items())):
            if not isinstance(r, dict): bad += 1; continue
            for k, v in r.items(): seen[(k, v if k in ('CompressionSettings', 'LODGroup', 'SRGB', 'Filter', 'MipGenSettings') else '*')] += 1
            full = dict(DEFAULTS); full.update({k: v for k, v in r.items() if not k.startswith('?')})
            rows.append((pkg, asset, full))
    with open(os.path.join(ST, 'jobs_texprops.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for pkg, asset, full in rows: f.write('texprops\t-\t%s\t%s\t%s\n' % (pkg, asset, ';'.join('%s=%s' % kv for kv in sorted(full.items()))))
    print('texturas:', len(rows), 'sin leer:', bad)
    for (k, v), n in sorted(seen.items(), key=lambda x: -x[1]): print('  %5d  %s = %s' % (n, k, v))

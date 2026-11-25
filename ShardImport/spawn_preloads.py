"""Para cada mapa: clases de monstruo referenciadas (referencia blanda) por sus SnMonsterSpawnPoint (MonsterReferenceAsset).
El código nativo del punto de aparición carga esa clase durante la carga del mapa y usa la malla del monstruo para su vista
previa antes de que termine de cargarse (LODModels vacío -> fallo). Precargarlas antes del mapa lo evita.
Uso: python spawn_preloads.py <jobs_mapas.tsv> <salida.tsv>   (inserta 'preload' antes de cada 'launder' de mapa)"""
import os, sys, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP

def monster_refs(mappkg):
    p = CP.Pkg(mappkg); out = []
    for e in p.exports:
        if e[3] != 'SnMonsterSpawnPoint': continue
        t, _ = p.tags(e[1], e[2])
        for n, ty, ex, sz, ai, vo in t:
            if n == 'MonsterReferenceAsset':
                sl, = struct.unpack_from('<i', p.b, vo)
                s = p.b[vo + 4:vo + 4 + sl - 1].decode('latin1') if sl > 0 else p.b[vo + 4:vo + 4 - 2 * sl - 2].decode('utf-16le')
                if s and s not in out: out.append(s)
    return out

if __name__ == '__main__':
    jobs = [l.rstrip('\n') for l in open(sys.argv[1], encoding='utf-8-sig') if l.strip()]
    out = []; total = 0
    for j in jobs:
        f = j.split('\t')
        if f[0] in ('launder', 'resave') and '/Maps/' in f[2]:
            for s in monster_refs(f[2][len('/Game/'):]):
                pkg, obj = s.split('.', 1); out.append('preload\t-\t%s\t%s' % (pkg, obj)); total += 1
        out.append(j)
    open(sys.argv[2], 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')
    print('precargas añadidas:', total)

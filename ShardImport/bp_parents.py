"""Clase padre de cada Blueprint de TheShard (leída del objeto Blueprint cocinado): nativa (/Script/...), otro Blueprint de
TheShard, o un Blueprint del juego base que el DevKit 2018 ya tiene (y que en el editor se regenera desde sus grafos).
Salida: Staging\\ShardPipeline\\bp_parents.tsv (paquete \t tipo \t padre)"""
import os, sys, struct, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
import material_inventory as MI
from concurrent.futures import ThreadPoolExecutor
ST = P.ST

def parent(pkg):
    p = CP.Pkg(pkg); nm = pkg.split('/')[-1]
    for e in p.exports:
        if e[3] in ('Blueprint', 'AnimBlueprint', 'WidgetBlueprint') and e[4] == nm:
            t, _ = p.tags(e[1], e[2])
            for n, ty, ex, sz, ai, vo in t:
                if n == 'ParentClass':
                    r = p.obj_ref(struct.unpack_from('<i', p.b, vo)[0])
                    return r[1] if r else None
    return None

if __name__ == '__main__':
    bps = [l.split('\t')[0] for l in open(os.path.join(ST, 'bp_list.tsv'), encoding='utf-8') if l.strip()]
    with ThreadPoolExecutor(8) as ex: par = dict(zip(bps, ex.map(lambda b: (lambda: parent(b))() if True else None, bps)))
    rows = []; kinds = collections.Counter(); base = collections.Counter()
    for b, pc in par.items():
        if not pc: k = '?'
        elif pc.startswith('/Script/'): k = 'nativo'
        elif pc.startswith('/Game/TheShard/'): k = 'TheShard'
        else:
            pk = pc.split('.')[0][len('/Game/'):]
            k = 'base_en_devkit' if MI.exists_dev(pk) else 'base_falta'
            base[pc.split('.')[0]] += 1
        kinds[k] += 1; rows.append((b, k, pc or '-'))
    with open(os.path.join(ST, 'bp_parents.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for r in sorted(rows): f.write('%s\t%s\t%s\n' % r)
    print(dict(kinds))
    print('padres del juego base (más usados):')
    for pc, n in base.most_common(25): print('  %4d  %s' % (n, pc))
    print('padres base distintos:', len(base))

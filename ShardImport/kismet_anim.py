"""Blueprints de animación hijos de Shard: no tienen grafo de animación propio, solo sustituyen las animaciones de los nodos de su padre.
En el juego cocinado eso queda en el CDO (AnimGraphNode_<Tipo>_<GUID del nodo>); en el editor se guarda en UAnimBlueprint::ParentAssetOverrides.
Este script reconstruye esa lista y escribe la especificación y el trabajo bpprep de cada hijo.
Uso: python kismet_anim.py [nombre ...]   -> graphspec\\anim__*.tsv y jobs_anim_children.tsv"""
import os, sys, re, struct
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kismet_graph as KG, prop_values as PV

ST = P.ST


def guid_text(hex32):
    vals = [struct.unpack('<i', struct.pack('<I', int(hex32[i:i + 8], 16)))[0] for i in range(0, 32, 8)]
    return '(A=%d,B=%d,C=%d,D=%d)' % tuple(vals)


def overrides(bp):
    """[(GUID del nodo del padre, ruta del asset)] a partir de los valores del CDO."""
    c = [e for e in bp.ex if e['name'].startswith('Default__')][0]
    v, _ = PV.tagged(bp.p, c['off'], c['size']); out = []
    for (name, ai), x in v.items():
        m = re.match(r'^AnimGraphNode_\w+_([0-9A-F]{32})$', name)
        if not m: continue
        d = {k[0]: val for k, val in x[2].items()}
        extra = set(d) - {'Sequence', 'BlendSpace'}
        if extra: raise KG.Unsupported('%s: campos no reconocidos %s' % (name, sorted(extra)))
        asset = d.get('Sequence') or d.get('BlendSpace')
        if asset and asset[1]: out.append((m.group(1), asset[1]))
    return out


def is_child(bp):
    return not any(o == bp.name and n.startswith('AnimGraphNode_') for (o, n) in bp.props)


if __name__ == '__main__':
    want = set(sys.argv[1:]); jobs = []
    for l in open(os.path.join(ST, 'bp_classes.tsv'), encoding='utf-8'):
        c = l.rstrip('\n').split('\t')
        if c[1] != 'anim' or (want and c[0].split('/')[-1] not in want): continue
        bp = KG.BP(c[0])
        if not is_child(bp): continue
        ov = overrides(bp)
        text = '(' + ','.join('(NewAsset=%s,ParentNodeGuid=%s)' % (a, guid_text(g)) for g, a in ov) + ')'
        spec = os.path.join(ST, 'graphspec', 'anim__' + c[0].replace('/', '__') + '.tsv')
        with open(spec, 'w', encoding='utf-8', newline='\n') as f:
            f.write('G\tuber\tuber\n')
            if ov: f.write('T\tParentAssetOverrides\t%s\n' % text)
        jobs.append((c[0], spec, len(ov)))
    # los hijos de Medusa_Anim_BP esperan a que su padre tenga grafos
    with open(os.path.join(ST, 'jobs_anim_children.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for p, spec, n in jobs:
            f.write('bpprep\tspec:%s\t/Game/%s\t%s\t\n' % (spec, p, p.split('/')[-1]))
    print('hijos:', len(jobs), '| sustituciones:', sum(j[2] for j in jobs))

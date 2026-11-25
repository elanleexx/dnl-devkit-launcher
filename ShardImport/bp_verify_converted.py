"""Verifica los Blueprints convertidos (con grafos) contra el original del juego:
  - funciones: mismo bytecode decodificado (sin las marcas de depuración Tracepoint/WireTracepoint del editor; se admite que
    el editor añada una UserConstructionScript vacía o escriba distinto un ubergraph vacío);
  - valores por defecto del CDO: comparación semántica (prop_values), ignorando ArrowComponent (referencia nativa explícita).
Uso: python bp_verify_converted.py <jobs_bpprep*.tsv> ...  -> Staging\\ShardPipeline\\bp_verify.tsv"""
import os, sys, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP, prop_values as PV, pkg_patch as PP, bp_compare as BC
from concurrent.futures import ThreadPoolExecutor
DEV = P.DEV; ST = P.ST
DBG = {('Tracepoint',), ('WireTracepoint',)}
EMPTY_UBER = [('ComputedJump', ('LocalVariable', ('obj', 'EntryPoint'))), ('Return', ('Nothing',)), ('EndOfScript',)]
IGNORE = {'/ArrowComponent', '/SpriteComponent'}          # componentes solo de editor (el cocinado los quita)
BK = (P.STG + r'\bpprep_backup_all')   # versión blanqueada antes de convertir

def cdo(pkg, root):
    p = CP.Pkg(pkg, root); s, ex = PP.exports(p.b)
    e = [x for x in ex if x['name'].startswith('Default__')]
    if not e: return None
    v, _ = PV.tagged(p, e[0]['off'], e[0]['size']); return v

def check(pkg):
    try:
        b = open(os.path.join(DEV, pkg.replace('/', os.sep) + '.uasset'), 'rb').read(); s, ex = PP.exports(b)
        if not any(e['cls'] == 'EdGraph' for e in ex): return pkg, 'sin_convertir', ''
        gf, _, _ = BC.info(pkg, CP.GAME); df, _, _ = BC.info(pkg, DEV)
        strip = lambda f: [x for x in f if not any(x == y for y in DBG)] if isinstance(f, list) else f
        fbad = []
        for k in set(gf) | set(df):
            g, d = strip(gf.get(k)), strip(df.get(k))
            if g == d: continue
            if k == 'UserConstructionScript' and g in (None, [], [('Return', ('Nothing',)), ('EndOfScript',)]) and d in ([('PopExecutionFlow',), ('Return', ('Nothing',)), ('EndOfScript',)],): continue
            if k.startswith('ExecuteUbergraph') and g in ([], [('Return', ('Nothing',)), ('EndOfScript',)]) and d == EMPTY_UBER: continue
            if k.startswith('ExecuteUbergraph') and g is None and d in (None, EMPTY_UBER): continue
            if g in (None, []) and d == [('Return', ('Nothing',)), ('EndOfScript',)]: continue   # vacía en ambos (el juego la guarda sin bytes)
            fbad.append(k)
        g = cdo(pkg, CP.GAME) or {}
        vd = [x[0] for x in PV.diff(g, cdo(pkg, DEV) or {}) if x[0] not in IGNORE]
        # diferencias que ya tenía la versión blanqueada (clases nativas del DevKit de 2018 distintas de las del juego final)
        bk = os.path.join(BK, pkg.replace('/', os.sep) + '.uasset')
        old = set(x[0] for x in PV.diff(g, cdo(pkg, BK) or {})) if os.path.exists(bk) else set()
        new = [x for x in vd if x not in old]
        if fbad or new: return pkg, 'distinto', 'funciones: %s | valores: %s' % (fbad, new[:5])
        if vd: return pkg, 'ok_heredado', 'como la versión blanqueada: %s' % vd[:5]
        return pkg, 'ok', ''
    except Exception as e:
        return pkg, 'error', str(e)[:120]

if __name__ == '__main__':
    pk = []
    for f in sys.argv[1:]:
        pk += [l.split('\t')[2][6:] for l in open(f, encoding='utf-8-sig') if l.strip()]
    with ThreadPoolExecutor(8) as ex: res = list(ex.map(check, sorted(set(pk))))
    with open(os.path.join(ST, 'bp_verify.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for r in res: f.write('%s\t%s\t%s\n' % r)
    c = collections.Counter(r[1] for r in res); print(dict(c))
    for r in res:
        if r[1] in ('distinto', 'error'): print('  ', r[1], r[0].split('/')[-1], r[2][:200])

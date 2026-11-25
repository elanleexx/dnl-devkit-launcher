"""Cadena de antepasados (en el juego final) de los Blueprints del juego base que hacen de padre de Blueprints de TheShard.
Cuenta cuántos Blueprints originales del DevKit habría que sustituir por su versión 2019 blanqueada para que ningún antepasado
de un Blueprint de Shard se regenere al cargar. Compara además 2018 (DevKit) y 2019 (juego): propiedades y funciones propias.
Salida: Staging\\ShardPipeline\\base_parent_chain.tsv"""
import os, sys, struct, re, subprocess, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
import bp_parents as BPP
from concurrent.futures import ThreadPoolExecutor
ST = P.ST
DEV = P.DEV
UMODEL = CP.UMODEL

def members(pkg, root):
    """(propiedades, funciones) propias de la clase generada, según la lista de exports (UModel)."""
    out = subprocess.run([UMODEL, '-path=' + root, '-game=ue4.5', '-list', pkg], capture_output=True).stdout.decode('utf-8', 'replace')
    props, funcs = set(), set()
    for l in out.splitlines():
        m = re.match(r'\s*\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(\S+)\s+(\S+)', l)
        if not m: continue
        c, n = m.groups()
        if c == 'Function': funcs.add(n)
        elif c.endswith('Property'): props.add(n)
    return props, funcs

if __name__ == '__main__':
    rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(ST, 'bp_parents.tsv'), encoding='utf-8')]
    todo = sorted({r[2].split('.')[0][len('/Game/'):] for r in rows if r[1] == 'base_en_devkit'})
    chain = {}; seen = set()
    while todo:
        p = todo.pop()
        if p in seen: continue
        seen.add(p)
        try: par = BPP.parent(p)
        except Exception as e: par = 'ERR'
        chain[p] = par or '-'
        if par and par.startswith('/Game/'): todo.append(par.split('.')[0][len('/Game/'):])
    def cmp(p):
        try:
            g = members(p, CP.GAME); d = members(p, DEV)
            return p, len(g[0] - d[0]), len(d[0] - g[0]), len(g[1] - d[1]), len(d[1] - g[1])
        except Exception: return p, -1, -1, -1, -1
    with ThreadPoolExecutor(8) as ex: diffs = {r[0]: r[1:] for r in ex.map(cmp, sorted(chain))}
    with open(os.path.join(ST, 'base_parent_chain.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for p in sorted(chain): f.write('%s\t%s\t%s\n' % (p, chain[p], '\t'.join(map(str, diffs[p]))))
    same = sum(1 for d in diffs.values() if d == (0, 0, 0, 0))
    print('Blueprints base en la cadena:', len(chain), '| iguales 2018/2019 en propiedades y funciones propias:', same)
    print('distintos (props +2019/-2019, funciones +2019/-2019):')
    for p, d in sorted(diffs.items(), key=lambda kv: -sum(abs(x) for x in kv[1]))[:20]:
        if d != (0, 0, 0, 0): print('  ', d, p)

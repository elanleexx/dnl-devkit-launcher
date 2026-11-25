"""Cuánta lógica (bytecode) tienen los Blueprints de TheShard: suma del tamaño de las exportaciones Function de cada paquete.
Los Blueprints «solo datos» (valores por defecto y componentes) tienen como mucho un ExecuteUbergraph vacío.
Salida: Staging\\ShardPipeline\\bp_code_size.tsv (paquete \t clase \t nº funciones \t bytes de funciones)"""
import os, sys, re, subprocess, collections
import dnlpaths as P
from concurrent.futures import ThreadPoolExecutor
UMODEL = P.UMODEL
GAME = P.GAME
ST = P.ST

def one(row):
    pkg, kind = row
    out = subprocess.run([UMODEL, '-path=' + GAME, '-game=ue4.5', '-list', pkg], capture_output=True).stdout.decode('utf-8', 'replace')
    n = 0; size = 0
    for l in out.splitlines():
        m = re.match(r'\s*\d+\s+[0-9A-F]+\s+([0-9A-F]+)\s+Function\s+(\S+)', l)
        if m: n += 1; size += int(m.group(1), 16)
    return pkg, kind, n, size

if __name__ == '__main__':
    rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(ST, 'bp_list.tsv'), encoding='utf-8') if l.strip()]
    with ThreadPoolExecutor(8) as ex: res = list(ex.map(one, rows))
    with open(os.path.join(ST, 'bp_code_size.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for r in res: f.write('%s\t%s\t%d\t%d\n' % r)
    buckets = collections.Counter()
    for _, _, n, s in res:
        buckets['0 funciones' if n == 0 else '<= 100 B (vacío)' if s <= 100 else '<= 2 KB' if s <= 2048 else '<= 20 KB' if s <= 20480 else '> 20 KB'] += 1
    print('Blueprints:', len(res), '| funciones:', sum(r[2] for r in res), '| bytes de funciones: %.1f MB' % (sum(r[3] for r in res) / 1e6))
    for k in ('0 funciones', '<= 100 B (vacío)', '<= 2 KB', '<= 20 KB', '> 20 KB'): print('  %-18s %d' % (k, buckets[k]))
    for r in sorted(res, key=lambda r: -r[3])[:12]: print('  %7d B  %3d fn  %s' % (r[3], r[2], r[0]))

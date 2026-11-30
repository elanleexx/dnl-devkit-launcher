"""Busca en la receta scripts que leen ficheros de trabajo (.tsv/.json/.txt) que ningún paso anterior escribe y que el paquete no
incluye (lists\\): en una instalación nueva no existirían (así fallaron C1 y antes F2). Heurística por nombres de fichero; solo lee.
Uso: python -I audit_inputs.py"""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
SH = os.path.join(os.path.dirname(HERE), 'ShardImport')
recipe = json.load(open(os.path.join(HERE, 'recipe.json'), encoding='utf-8'))
shipped = set(os.listdir(os.path.join(HERE, 'lists')))
NAME = re.compile(r"([\w\-]+\.(?:tsv|json|txt|jsonl))")

def io_of(script, seen=None):
    """(leídos, escritos) por nombre de fichero, siguiendo imports de módulos locales"""
    seen = seen or set()
    if script in seen or not os.path.exists(os.path.join(SH, script)): return set(), set()
    seen.add(script)
    src = open(os.path.join(SH, script), encoding='utf-8', errors='replace').read()
    reads, writes = set(), set()
    for line in src.splitlines():
        s = line.split('#')[0]
        for n in NAME.findall(s):
            if re.search(r"['\"]w['\"]|'a'|\"a\"|write|OUT\s*=|_OUT\s*=|out\s*=", s): writes.add(n)
            else: reads.add(n)
    # constantes de salida: NOMBRE = ... 'x.tsv' y luego open(NOMBRE, 'w')
    for var, n in re.findall(r"^(\w+)\s*=.*?([\w\-]+\.(?:tsv|json|txt|jsonl))", src, re.M):
        if re.search(r"open\(\s*%s\s*,\s*['\"][wa]" % var, src): writes.add(n); reads.discard(n)
    for mod in re.findall(r"^\s*(?:import|from)\s+(\w+)", src, re.M):
        r2, w2 = io_of(mod + '.py', seen); reads |= r2; writes |= w2
    return reads, writes

produced = set(); report = []
for st in recipe['steps']:
    scripts = st.get('script') or []
    if isinstance(scripts, str): scripts = [scripts]
    for sc in scripts:
        name = sc.split()[0]
        if not name.endswith('.py'): continue
        r, w = io_of(name)
        args = set(NAME.findall(sc))
        missing = sorted(x for x in r - w - produced - shipped - args if not x.startswith('_'))
        if missing: report.append('%s %s: lee %s' % (st['id'], name, ', '.join(missing)))
        produced |= w
    for k in ('lista', 'salida'):
        for v in (st.get(k) if isinstance(st.get(k), list) else [st.get(k)]):
            if v: produced |= set(NAME.findall(v.split(' (')[0])) if st.get('tipo') != 'python' or k == 'salida' else set()
print('\n'.join(report) if report else 'sin lecturas sin origen')

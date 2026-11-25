"""Copia a lists\\ las listas que la receta toma de {LISTS}, cambiando las rutas de este equipo por tokens ({WORK}, {DEVKIT},
{GAME_ROOT}, {TOOLS}). Solo contienen nombres de paquetes y rutas: nada del contenido de Snail. Uso: python make_lists.py"""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'ShardImport'))
import dnlpaths as P

recipe = json.load(open(os.path.join(HERE, 'recipe.json'), encoding='utf-8'))
roots = [(P.TOOLS, '{TOOLS}'), (P.GAME_ROOT, '{GAME_ROOT}'), (P.DEVKIT, '{DEVKIT}'), (P.WORK, '{WORK}')]   # TOOLS antes que WORK
names = set()
for s in recipe['steps']:
    for field in ('lista', 'script', 'entrada'):
        v = s.get(field); v = v if isinstance(v, list) else ([v] if v else [])
        for t in v: names.update(re.findall(r'\{LISTS\}\\([\w.]+)', t))
out = os.path.join(HERE, 'lists'); os.makedirs(out, exist_ok=True)
made = missing = 0
for n in sorted(names):
    if n in ('extract_list.tsv', 'animgraph_bps.txt'): continue   # escritas directamente en lists\
    src = os.path.join(P.ST, n)
    if not os.path.exists(src): print('FALTA', src); missing += 1; continue
    t = open(src, encoding='utf-8-sig').read()
    for r, k in roots:
        t = re.sub(re.escape(r), lambda m: k, t, flags=re.IGNORECASE)
    open(os.path.join(out, n), 'w', encoding='utf-8', newline='\n').write(t)
    made += 1
left = [n for n in os.listdir(out) if re.search(r'[A-Za-z]:\\', open(os.path.join(out, n), encoding='utf-8').read())]
print('listas copiadas: %d, faltan: %d; con rutas absolutas sin token: %s' % (made, missing, left or 'ninguna'))

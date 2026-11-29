"""Comprueba la receta sin ejecutar nada: que el JSON es válido, que existen los scripts y las listas que nombra, y que todas
las rutas absolutas de esas listas caen dentro de las carpetas que el launcher sustituye por tokens. Solo lectura.
Uso: python validate_recipe.py [recipe.json]"""
import json, os, re, sys, collections
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'ShardImport'))
import dnlpaths as P

recipe = json.load(open(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'recipe.json'), encoding='utf-8'))
roots = {'{GAME_ROOT}': P.GAME_ROOT, '{DEVKIT}': P.DEVKIT, '{WORK}': P.WORK, '{TOOLS}': P.TOOLS}
LISTS_SRC = P.ST                                   # de dónde salen hoy las listas que el paquete incluirá

LISTS_DIR = os.path.join(HERE, 'lists')                    # las que se escriben directamente en lists\

def expand(s):
    for k, v in roots.items(): s = s.replace(k, v)
    if '{LISTS}' in s:
        own = s.replace('{LISTS}', LISTS_DIR)
        return own if os.path.exists(own) else s.replace('{LISTS}', LISTS_SRC)
    return s

def as_list(x): return x if isinstance(x, list) else ([x] if x else [])

problems = []; lists_seen = []; scripts_seen = set()
def ctrl(o, path=''):                       # una sola barra antes de b/t/n/f/r en el JSON se lee como caracter de control y rompe la ruta
    if isinstance(o, dict): [ctrl(v, path + '/' + k) for k, v in o.items()]
    elif isinstance(o, list): [ctrl(v, path + '[%d]' % i) for i, v in enumerate(o)]
    elif isinstance(o, str) and re.search('[' + chr(0) + '-' + chr(31) + ']', o): problems.append('%s: caracter de control %r' % (path, o))
ctrl(recipe)
conf = collections.Counter(s['confianza'] for s in recipe['steps'])
for s in recipe['steps']:
    for sc in as_list(s.get('script')):
        name = sc.split()[0]
        if name.endswith(('.py', '.ps1')):
            scripts_seen.add(name)
            if not os.path.exists(os.path.join(P.SHARD_TOOLS, name)) and s['confianza'] != 'por_escribir':
                problems.append('%s: no existe el script %s' % (s['id'], name))
        for tok in re.findall(r'@?\{LISTS\}\\[\w.]+', sc):
            lists_seen.append((s['id'], tok.lstrip('@')))
    for li in as_list(s.get('lista')):
        path = li.split(' (')[0]
        if '<' in path: continue                    # listas por nombre (animgraph_<Nombre>)
        lists_seen.append((s['id'], path))

missing = []; foreign = collections.Counter(); total_rows = 0
known = [v for v in roots.values()]
for sid, li in lists_seen:
    p = expand(li)
    if not os.path.exists(p):
        # las generadas en {WORK} pueden faltar si se regeneran; las de {LISTS} tienen que existir para incluirlas
        if li.startswith('{LISTS}'): missing.append('%s: falta %s' % (sid, p))
        continue
    for line in open(p, encoding='utf-8', errors='replace'):
        total_rows += 1
        for m in re.findall(r'[A-Za-z]:\\[^\t\n|]*', line):
            if not any(m.lower().startswith(k.lower()) for k in known): foreign[m.split('\\')[0] + '\\' + m.split('\\')[1]] += 1

print('pasos: %d  (%s)' % (len(recipe['steps']), ', '.join('%s %d' % kv for kv in conf.items())))
print('scripts nombrados: %d' % len(scripts_seen))
print('listas nombradas: %d, filas leídas: %d' % (len(lists_seen), total_rows))
for x in problems + missing: print('PROBLEMA', x)
if foreign: print('rutas fuera de las carpetas con token:', dict(foreign.most_common(10)))
else: print('todas las rutas de las listas se pueden sustituir por tokens')

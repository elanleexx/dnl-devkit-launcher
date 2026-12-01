"""Prueba sin ejecutar ningún paso: pasa cada script de la receta por run_python con carpetas CON ESPACIOS y comprueba que cada
argumento con ruta llega entero (un solo argumento que existe como ruta absoluta o empieza por @). Usa un script falso que solo
imprime sys.argv. Uso: python -I test_args_spaces.py"""
import json, os, sys, tempfile, types, shutil
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import devkit_update as DU

tmp = tempfile.mkdtemp(prefix='dnl args ')
work = os.path.join(tmp, 'DNL DevKit'); devkit = os.path.join(tmp, 'Program Files', 'Epic Games', 'DarkandLightEditor')
shard = os.path.join(tmp, 'tool kit', 'ShardImport'); lists = os.path.join(tmp, 'tool kit', 'lists')
for d in (work, devkit, shard, lists): os.makedirs(d, exist_ok=True)
recipe = json.load(open(os.path.join(HERE, 'recipe.json'), encoding='utf-8'))
scripts = set()
for s in recipe['steps']:
    for sc in (s.get('script') if isinstance(s.get('script'), list) else [s.get('script')] if s.get('script') else []):
        if sc.split()[0].endswith('.py'): scripts.add(sc.split()[0])
scripts.add('launcher_prep.py')
for n in scripts: open(os.path.join(shard, n), 'w').write('import sys, json; print("ARGV" + json.dumps(sys.argv[1:]))\n')

class Ctx: pass
ctx = Ctx()
ctx.game_root = os.path.join(tmp, 'Steam Library', 'Dark and Light', 'DNL'); ctx.devkit = devkit; ctx.work = work
ctx.tools = os.path.join(tmp, 'tool kit'); ctx.lists = lists; ctx.shard = shard; ctx.python = sys.executable
ctx.logdir = os.path.join(work, 'DNLUpdate', 'logs'); ctx.blender = 'blender.exe'; ctx.st = os.path.join(work, 'Staging', 'ShardPipeline')
ctx.tok = types.MethodType(DU.Ctx.tok, ctx) if hasattr(DU, 'Ctx') else None
if ctx.tok is None:
    cls = next(v for v in vars(DU).values() if isinstance(v, type) and hasattr(v, 'tok'))
    ctx.tok = types.MethodType(cls.tok, ctx); ctx.env = types.MethodType(cls.env, ctx)
else: ctx.env = types.MethodType(DU.Ctx.env, ctx)

captured = []
def fake_run_proc(c, args, logname, env=None, cwd=None):
    import subprocess
    out = subprocess.run(args, capture_output=True, text=True, env=env, cwd=cwd).stdout
    for l in out.splitlines():
        if l.startswith('ARGV'): captured.append(json.loads(l[4:]))
    return 0
DU.run_proc = fake_run_proc
bad = 0; n = 0
specs = []
for s in recipe['steps']:
    for sc in (s.get('script') if isinstance(s.get('script'), list) else [s.get('script')] if s.get('script') else []):
        if sc.split()[0].endswith('.py'): specs.append((s['id'], sc))
specs.append(('prep', 'launcher_prep.py copy_cooked "%s"' % os.path.join(ctx.st, 'jobs x.tsv')))
for sid, sc in specs:
    captured.clear(); DU.run_python(ctx, {'id': sid}, sc); n += 1
    args = captured[0] if captured else None
    want = len(sc.split()) - 1 if '"' not in sc else 2
    ok = args is not None and len(args) == want and all(('{' not in a) for a in args)
    for a in (args or []):
        p = a.lstrip('@')
        if (os.sep in p or ':' in p) and not os.path.isabs(p): ok = False
    if not ok: bad += 1; print('MAL', sid, sc, '->', args)
print('specs probados: %d, mal: %d' % (n, bad))
shutil.rmtree(tmp, ignore_errors=True)

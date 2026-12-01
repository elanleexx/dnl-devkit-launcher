"""Ejecutor de la receta del launcher del DevKit (recipe.json). Lo usa la ventana del launcher; también funciona solo.

Uso:
  devkit_update.py check   --config <config.json>          comprobar requisitos
  devkit_update.py plan    --config <config.json>          pasos y su estado
  devkit_update.py run     --config <config.json> [--until ID] [--only ID] [--dry-run]
  devkit_update.py undo    --config <config.json>          devolver el DevKit a como estaba
config.json: {"game_root": ..., "devkit": ..., "work": ..., "tools": ..., "blender": ..., "python": ...}

Seguridad:
  - Antes del primer cambio se guarda una instantánea (ruta, tamaño, fecha) de los ficheros de Game\\Config, Game\\Plugins y
    Game\\Content del DevKit: <devkit>\\DNLUpdate\\snapshot.json. Deshacer borra lo que no estaba y restaura las copias.
  - Antes de cada paso se copian a <devkit>\\DNLUpdate\\backup los originales que ese paso puede cambiar: ficheros .ini,
    plugins que ya existan y los paquetes /Game/... que nombran sus listas de trabajos (si existen en la instantánea).
  - Tras cada paso se comprueba que ningún otro original ha cambiado; si alguno cambió, se avisa en el registro.
Salida: líneas de texto y, para la ventana, líneas «@@{json}» con el progreso."""
import json, os, shlex, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))

def emit(**kw): print('@@' + json.dumps(kw, ensure_ascii=False), flush=True)
def say(msg): print(msg, flush=True)
EN = os.environ.get('DNL_LANG', '').lower().startswith('en')      # idioma que eligió el usuario en el launcher
def L(es, en): return en if EN else es
def title(step): return step.get('titulo_en', step['titulo']) if EN else step['titulo']

class Ctx:
    def __init__(self, cfg_path):
        c = json.load(open(cfg_path, encoding='utf-8'))
        self.game_root = c['game_root']; self.devkit = c['devkit']; self.work = c['work']
        self.tools = c.get('tools') or os.path.dirname(HERE); self.blender = c.get('blender', '')
        self.python = c.get('python') or os.path.join(self.tools, 'third_party', 'python', 'python-3.13.14-embed-amd64', 'python.exe')
        self.lists = c.get('lists') or os.path.join(HERE, 'lists')
        self.recipe = json.load(open(c.get('recipe') or os.path.join(HERE, 'recipe.json'), encoding='utf-8'))
        self.upd = os.path.join(self.devkit, 'DNLUpdate'); self.backup = os.path.join(self.upd, 'backup')
        self.state_file = os.path.join(self.work, 'DNLUpdate', 'state.json'); self.logdir = os.path.join(self.work, 'DNLUpdate', 'logs')
        self.st = os.path.join(self.work, 'Staging', 'ShardPipeline')
        self.shard = os.path.join(self.tools, 'ShardImport')

    def tok(self, s):
        for k, v in (('{GAME_ROOT}', self.game_root), ('{DEVKIT}', self.devkit), ('{WORK}', self.work), ('{TOOLS}', self.tools), ('{LISTS}', self.lists)):
            s = s.replace(k, v)
        return s

    def env(self, extra=None):
        e = dict(os.environ)
        e.update({'DNL_GAME_ROOT': self.game_root, 'DNL_DEVKIT': self.devkit, 'DNL_WORK': self.work, 'DNL_TOOLS': self.tools,
                  'DNL_BLENDER': self.blender, 'PYTHONIOENCODING': 'utf-8'})
        for k, v in (extra or {}).items(): e[k] = self.tok(v)
        return e

    def load_state(self):
        try: return json.load(open(self.state_file, encoding='utf-8'))
        except (OSError, ValueError): return {'done': [], 'history': []}

    def save_state(self, s):
        os.makedirs(os.path.dirname(self.state_file), exist_ok=True)
        tmp = self.state_file + '.tmp'; json.dump(s, open(tmp, 'w', encoding='utf-8'), indent=1, ensure_ascii=False); os.replace(tmp, self.state_file)

def as_list(x): return x if isinstance(x, list) else ([x] if x else [])

# ---------------- instantánea, copias y deshacer ----------------
WATCH = [('Game', 'Config'), ('Game', 'Plugins'), ('Game', 'Content')]

def scan(ctx):
    out = {}
    for parts in WATCH:
        root = os.path.join(ctx.devkit, *parts)
        for d, _, fs in os.walk(root):
            for f in fs:
                p = os.path.join(d, f); st = os.stat(p)
                out[os.path.relpath(p, ctx.devkit)] = [st.st_size, int(st.st_mtime)]
    return out

def ensure_snapshot(ctx):
    snap = os.path.join(ctx.upd, 'snapshot.json')
    if os.path.exists(snap): return json.load(open(snap, encoding='utf-8'))
    say(L('guardando la instantánea de los ficheros originales del DevKit...', 'saving a snapshot of the original DevKit files...'))
    os.makedirs(ctx.upd, exist_ok=True)
    s = scan(ctx); json.dump(s, open(snap, 'w', encoding='utf-8')); say(L('instantánea: %d ficheros', 'snapshot: %d files') % len(s))
    return s

def backup_file(ctx, rel):
    src = os.path.join(ctx.devkit, rel); dst = os.path.join(ctx.backup, rel)
    if os.path.exists(dst) or not os.path.exists(src): return False
    os.makedirs(os.path.dirname(dst), exist_ok=True); shutil.copy2(src, dst); return True

def game_paths_in_list(path):
    out = []
    try:
        for line in open(path, encoding='utf-8-sig'):
            cols = line.rstrip('\n').split('\t')
            if len(cols) >= 3 and cols[2].startswith('/Game/'): out.append(cols[2][len('/Game/'):])
    except OSError: pass
    return out

def protect_step(ctx, step, snap, lists):
    n = 0
    for f in as_list(step.get('fichero')):
        rel = os.path.relpath(ctx.tok(f), ctx.devkit); n += backup_file(ctx, rel)
    if step.get('tipo') == 'plugin':
        dst = ctx.tok(step['destino'])
        if os.path.isdir(dst):
            for d, _, fs in os.walk(dst):
                for f in fs: n += backup_file(ctx, os.path.relpath(os.path.join(d, f), ctx.devkit))
    pkgs = [p.lstrip('/') for p in as_list(step.get('originales'))]
    for li in lists: pkgs += game_paths_in_list(li)
    for g in pkgs:
        g = g[len('Game/'):] if g.startswith('Game/') else g
        for ext in ('.uasset', '.umap'):
            rel = os.path.join('Game', 'Content', g.replace('/', os.sep) + ext)
            if rel in snap: n += backup_file(ctx, rel)
    if n: say(L('  copia de %d originales que este paso puede cambiar', '  backed up %d originals this step may change') % n)

def check_originals(ctx, snap):
    changed = []
    for rel, (size, mt) in snap.items():
        p = os.path.join(ctx.devkit, rel)
        if not os.path.exists(p): changed.append(('borrado', rel)); continue
        st = os.stat(p)
        if st.st_size != size or int(st.st_mtime) != mt:
            if not os.path.exists(os.path.join(ctx.backup, rel)): changed.append(('cambiado sin copia', rel))
    for kind, rel in changed[:20]: say(L('  AVISO original %s: %s', '  WARNING original %s: %s') % (kind, rel))
    return changed

def undo(ctx):
    snap_p = os.path.join(ctx.upd, 'snapshot.json')
    if not os.path.exists(snap_p): say(L('no hay nada que deshacer (no hay instantánea)', 'nothing to undo (no snapshot)')); return 0
    snap = json.load(open(snap_p, encoding='utf-8')); now = scan(ctx); removed = restored = 0
    for rel in now:
        if rel not in snap: os.remove(os.path.join(ctx.devkit, rel)); removed += 1
    for d, _, fs in os.walk(ctx.backup):
        for f in fs:
            b = os.path.join(d, f); rel = os.path.relpath(b, ctx.backup); dst = os.path.join(ctx.devkit, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True); shutil.copy2(b, dst); restored += 1
    for parts in WATCH:                                          # carpetas vacías que quedaron
        root = os.path.join(ctx.devkit, *parts)
        for d, ds, fs in sorted(os.walk(root), key=lambda t: -len(t[0])):
            if d != root and not os.listdir(d): os.rmdir(d)
    say(L('deshecho: %d ficheros añadidos borrados, %d originales restaurados', 'undone: %d added files deleted, %d originals restored') % (removed, restored))
    left = [r for r in check_originals(ctx, snap)]
    st = ctx.load_state(); st['done'] = []; st['history'].append({'undo': time.strftime('%Y-%m-%d %H:%M:%S')}); ctx.save_state(st)
    return 0 if not left else 1

# ---------------- ejecución de pasos ----------------
def run_proc(ctx, args, logname, env=None, cwd=None):
    os.makedirs(ctx.logdir, exist_ok=True)
    log = os.path.join(ctx.logdir, logname)
    with open(log, 'a', encoding='utf-8') as lf:
        lf.write('\n=== %s %s\n' % (time.strftime('%Y-%m-%d %H:%M:%S'), ' '.join(args))); lf.flush()
        p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, cwd=cwd)
        for raw in p.stdout:
            line = raw.decode('utf-8', 'replace').rstrip()
            lf.write(line + '\n'); lf.flush()
            if line: print('    ' + line[:300], flush=True)
        p.wait()
    return p.returncode

def run_python(ctx, step, spec):
    # Primero se separan los argumentos y DESPUÉS se sustituyen los tokens: si la carpeta de trabajo tiene espacios
    # ("...\DNL DevKit\..."), una ruta con {WORK} tiene que seguir siendo un solo argumento (así falló E1 en la 0.2.4).
    parts = shlex.split(spec, posix=False)
    script = os.path.join(ctx.shard, parts[0]); args = [ctx.tok(a.strip('"')) for a in parts[1:]]
    code = 'import sys,runpy; d=%r; sys.path.insert(0,d); s=%r; sys.argv=[s]+sys.argv[1:]; runpy.run_path(s, run_name="__main__")' % (ctx.shard, script)
    rc = run_proc(ctx, [ctx.python, '-c', code] + args, step['id'] + '.log', ctx.env(step.get('entorno')), ctx.shard)
    if rc != 0: raise RuntimeError('%s terminó con código %d' % (parts[0], rc))

def materialize(ctx, li):
    """Las listas incluidas en el paquete llevan tokens: se copian a Staging con las rutas del usuario."""
    src = ctx.tok(li)
    if not li.startswith('{LISTS}'): return src
    os.makedirs(ctx.st, exist_ok=True); dst = os.path.join(ctx.st, os.path.basename(src))
    open(dst, 'w', encoding='utf-8', newline='\n').write(ctx.tok(open(src, encoding='utf-8-sig').read()))
    return dst

def last_import_summary(ctx):
    try: lines = open(os.path.join(ctx.st, 'import_progress.txt'), encoding='utf-8-sig').read().splitlines()
    except OSError: return ''
    for l in reversed(lines):
        if 'pasada' in l or 'ABORTADO' in l: return l
    return ''

def prep_list(ctx, step, path):
    """Antes de importar una lista: exporta los PNG que falten de sus trabajos 'tex' y copia del juego los paquetes cocinados de
    sus trabajos 'launder' (sobrescribiendo si el paso o la lista son de «restaurar»: segundas pasadas)."""
    kinds = set()
    for line in open(path, encoding='utf-8-sig'):
        k = line.split('\t', 1)[0].strip()
        if k: kinds.add(k)
    if 'tex' in kinds: run_python(ctx, step, 'launcher_prep.py missing_png "%s"' % path)
    if 'launder' in kinds:
        restore = step.get('restaurar') or os.path.basename(path) in as_list(step.get('restaurar_listas'))
        run_python(ctx, step, 'launcher_prep.py %s "%s"' % ('restore_cooked' if restore else 'copy_cooked', path))

def run_editor(ctx, step, path):
    if any(n.lower() in ('ue4editor.exe', 'ue4editor-cmd.exe') for n in tasklist()):
        raise RuntimeError(L('el editor del DevKit está abierto: ciérralo y vuelve a empezar', 'the DevKit editor is open: close it and start again'))
    prep_list(ctx, step, path)
    args = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(ctx.shard, 'run_import.ps1'), '-Jobs', path]
    if step.get('modo') == 'cmd': args.append('-Cmd')
    rc = run_proc(ctx, args, step['id'] + '.log', ctx.env(step.get('entorno')), ctx.shard)
    s = last_import_summary(ctx); say(L('  resultado: ', '  result: ') + (s or L('(sin resumen)', '(no summary)')))
    if rc != 0 or 'ABORTADO' in s: raise RuntimeError(L('la importación no terminó (código %d)', 'the import did not finish (code %d)') % rc)

def tasklist():
    try:
        out = subprocess.run(['tasklist', '/fo', 'csv', '/nh'], capture_output=True, text=True).stdout
        return [l.split('","')[0].strip('"') for l in out.splitlines() if l]
    except OSError: return []

def run_ini(ctx, step):
    f = ctx.tok(step['fichero']); txt = open(f, encoding='utf-8-sig', errors='replace').read(); nl = '\r\n' if '\r\n' in txt else '\n'
    lines = txt.splitlines(); a = step['accion']
    if a['tipo'] == 'comentar':
        lines = [(';[DNL update] original: ' + l) if l.strip() == a['linea'] else l for l in lines]
    elif a['tipo'] == 'poner':
        sec = '[%s]' % a['seccion']; key = a['clave']; val = a['valor']
        if sec not in [l.strip() for l in lines]: lines += ['', sec, '%s=%s' % (key, val)]
        else:
            i = [l.strip() for l in lines].index(sec); j = i + 1; done = False
            while j < len(lines) and not lines[j].strip().startswith('['):
                if lines[j].split('=')[0].strip() == key: lines[j] = '%s=%s' % (key, val); done = True
                j += 1
            if not done: lines.insert(i + 1, '%s=%s' % (key, val))
    open(f, 'w', encoding='utf-8', newline='').write(nl.join(lines) + nl)

def run_plugin(ctx, step):
    src = ctx.tok(step['origen']); dst = ctx.tok(step['destino'])
    if not os.path.isdir(src): raise RuntimeError('no existe el plugin de origen: ' + src)
    shutil.copytree(src, dst, dirs_exist_ok=True)

def step_lists(ctx, step):
    return [materialize(ctx, li.split(' (')[0]) for li in as_list(step.get('lista')) if '<' not in li]

def executable(step):
    texts = [s for s in as_list(step.get('script')) + as_list(step.get('lista')) if isinstance(s, str)]
    return step.get('tipo') != 'programa' and not any('<' in t for t in texts)

def do_step(ctx, step, snap, dry):
    t = step['tipo']; lists = step_lists(ctx, step) if not dry else []
    if dry: say('  (en seco) %s' % t); return
    protect_step(ctx, step, snap, lists)
    for f in as_list(step.get('borrar_antes')):
        p = ctx.tok(f)
        if os.path.exists(p): os.remove(p); say('  borrado ' + p)
    if t == 'ini': run_ini(ctx, step)
    elif t == 'plugin': run_plugin(ctx, step)
    elif t in ('python', 'python+editor'):
        for spec in as_list(step.get('script')): run_python(ctx, step, spec)
        lists = step_lists(ctx, step)                           # pueden haberse generado ahora
        if t == 'python+editor':
            for li in lists: protect_step(ctx, {'tipo': 'editor'}, snap, [li]); run_editor(ctx, step, li)
    elif t == 'editor':
        for li in lists: run_editor(ctx, step, li)
    elif t == 'powershell':
        rc = run_proc(ctx, ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(ctx.shard, step['script'])], step['id'] + '.log', ctx.env(), ctx.shard)
        if rc: raise RuntimeError('código %d' % rc)
    else: raise RuntimeError('tipo de paso desconocido: ' + t)
    check_originals(ctx, snap)

def cmd_run(ctx, until=None, only=None, dry=False):
    st = ctx.load_state(); snap = {} if dry else ensure_snapshot(ctx)
    if st.get('current'):
        say(L('continuando: el paso %s se interrumpió el %s; se repite, pero lo que ya hizo dentro del paso no se vuelve a hacer',
              'resuming: step %s was interrupted on %s; it runs again, but what it already did inside the step is not redone')
            % (st['current']['step'], st['current']['since']))
    if st['done']: say(L('progreso guardado: %d pasos hechos (%s)', 'saved progress: %d steps done (%s)') % (len(st['done']), ', '.join(st['done'])))
    for step in ctx.recipe['steps']:
        sid = step['id']
        if only and sid != only: continue
        if sid in st['done'] and not only: continue
        if step.get('tipo') == 'programa': continue
        if not executable(step):
            emit(step=sid, status='pendiente'); say(L('PARADA en %s (%s): el paso aún no está definido para ejecutarse solo (%s)', 'STOPPED at %s (%s): the step is not defined to run on its own yet (%s)') % (sid, title(step), step.get('confianza')))
            return 2
        emit(step=sid, status='en_curso', titulo=step['titulo'], titulo_en=step.get('titulo_en', '')); say('== %s %s' % (sid, title(step))); t0 = time.time()
        st['current'] = {'step': sid, 'since': time.strftime('%Y-%m-%d %H:%M:%S')}; ctx.save_state(st)   # progreso guardado
        try: do_step(ctx, step, snap, dry)
        except Exception as e:
            emit(step=sid, status='error', error=str(e)); say(L('ERROR en %s: %s', 'ERROR in %s: %s') % (sid, e))
            st['history'].append({'step': sid, 'error': str(e), 'at': time.strftime('%Y-%m-%d %H:%M:%S')}); ctx.save_state(st)
            return 1
        if not dry:
            st.pop('current', None)
            st['done'].append(sid); st['history'].append({'step': sid, 'ok': True, 'min': round((time.time() - t0) / 60, 1), 'at': time.strftime('%Y-%m-%d %H:%M:%S')}); ctx.save_state(st)
        emit(step=sid, status='hecho', real='%.1f' % ((time.time() - t0) / 60)); say(L('   hecho en %.1f min', '   done in %.1f min') % ((time.time() - t0) / 60))
        if until and sid == until: break
    say(L('FIN', 'END')); return 0

def cmd_plan(ctx):
    st = ctx.load_state(); done = set(st['done']); real = {}
    for h in st.get('history', []):                              # duración real de cada paso hecho (para ajustar la estimación)
        if h.get('ok') and 'min' in h: real[h['step']] = h['min']
        if 'undo' in h: real = {}
    for s in ctx.recipe['steps']:
        state = 'hecho' if s['id'] in done else ('desde el launcher' if s.get('tipo') == 'programa' else ('listo' if executable(s) else 'pendiente de definir'))
        emit(step=s['id'], status=state, titulo=s['titulo'], titulo_en=s.get('titulo_en', ''), fase=s['fase'], confianza=s.get('confianza'), min=str(s.get('minutos', 0)),
             real=str(real[s['id']]) if s['id'] in done and s['id'] in real else '')
        say('%-4s %-24s %-22s %s' % (s['id'], state, s.get('confianza', ''), title(s)))
    return 0

def free_gb(path):
    d = path
    while d and not os.path.exists(d): d = os.path.dirname(d)
    return shutil.disk_usage(d).free / 2**30 if d else 0

def cmd_check(ctx):
    ok = True
    def res(name, good, detail):
        nonlocal ok; ok &= bool(good); emit(check=name, ok=bool(good), detail=detail); say('%-28s %s  %s' % (name, 'OK' if good else L('FALTA', 'MISSING'), detail))
    exe = os.path.join(ctx.game_root, 'Binaries', 'Win64', 'DNL.exe'); ts = None
    if os.path.exists(exe):
        b = open(exe, 'rb').read(4096); pe = int.from_bytes(b[0x3C:0x40], 'little'); ts = int.from_bytes(b[pe + 8:pe + 12], 'little')
    res(L('Juego final (DNL.exe)', 'Final game (DNL.exe)'), ts == 0x5DC9271D, exe if ts is None else L('marca %08X', 'stamp %08X') % ts)
    res(L('Contenido de TheShard', 'TheShard content'), os.path.isdir(os.path.join(ctx.game_root, 'Content', 'TheShard')), os.path.join(ctx.game_root, 'Content', 'TheShard'))
    ed = os.path.join(ctx.devkit, 'Engine', 'Binaries', 'Win64', 'UE4Editor.exe')
    res('DevKit (editor)', os.path.exists(ed) and os.path.exists(os.path.join(ctx.devkit, 'Game', 'DNL.uproject')), ctx.devkit)
    res('Blender', bool(ctx.blender) and os.path.exists(ctx.blender), ctx.blender or L('(sin elegir)', '(not chosen)'))
    res(L('Python incluido', 'Bundled Python'), os.path.exists(ctx.python), ctx.python)
    res(L('UModel incluido', 'Bundled UModel'), os.path.exists(os.path.join(ctx.tools, 'umodel', 'umodel_64.exe')), os.path.join(ctx.tools, 'umodel'))
    gw = free_gb(ctx.work); gd = free_gb(ctx.devkit)
    res(L('Espacio de trabajo (30 GB)', 'Work space (30 GB)'), gw >= 30, L('%.0f GB libres en %s', '%.0f GB free on %s') % (gw, ctx.work))
    res(L('Espacio en el DevKit (8 GB)', 'DevKit space (8 GB)'), gd >= 8, L('%.0f GB libres en %s', '%.0f GB free on %s') % (gd, ctx.devkit))
    res(L('Editor cerrado', 'Editor closed'), not any(n.lower() in ('ue4editor.exe', 'ue4editor-cmd.exe') for n in tasklist()), '')
    say(L('REQUISITOS ', 'REQUIREMENTS ') + (L('CORRECTOS', 'OK') if ok else L('INCOMPLETOS', 'INCOMPLETE'))); return 0 if ok else 1

def main():
    a = sys.argv[1:]
    if not a or a[0] not in ('check', 'plan', 'run', 'undo'): say(__doc__); return 2
    def opt(name):
        if name in a: i = a.index(name); v = a[i + 1]; del a[i:i + 2]; return v
    cfg = opt('--config'); until = opt('--until'); only = opt('--only'); dry = '--dry-run' in a
    ctx = Ctx(cfg)
    return {'check': lambda: cmd_check(ctx), 'plan': lambda: cmd_plan(ctx), 'undo': lambda: undo(ctx),
            'run': lambda: cmd_run(ctx, until, only, dry)}[a[0]]()

if __name__ == '__main__':
    sys.exit(main())

"""Conversión de TheShard para el DevKit (todo lo que no necesita el editor). Reanudable: lo que ya existe no se repite.
  textures : UModel -> PNG (decodifica DXT1/DXT5/ATI2 y reconstruye la Z de los normales)   -> Staging\\ShardTex
  fbx      : Blender (psk2fbx.py) mallas estáticas, esqueléticas y animaciones           -> Staging\\ShardFBX
  sounds   : Blender (ogg2wav_blender.py) OGG -> WAV PCM 16 bits (antes ffmpeg)           -> Staging\\ShardWav
  jobs     : lista de trabajos para DNLShardImport (rutas /Game/... iguales que en el juego) -> Staging\\ShardPipeline\\jobs_all.tsv
Uso: python shard_pipeline.py [textures] [fbx] [sounds] [jobs]   (sin argumentos: todo)
"""
import os, sys, re, glob, subprocess, collections, time
import dnlpaths as P
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import skeleton_map as SM
import find_skeletal_pskx as FSP

EXT = P.EXT
SHARD = os.path.join(EXT, 'TheShard')
STG = P.STG
TEX, FBX, WAV, REF, PIPE = (os.path.join(STG, d) for d in ('ShardTex', 'ShardFBX', 'ShardWav', 'ShardRef', 'ShardPipeline'))
UMODEL = P.UMODEL
GAME = P.GAME
BLENDER = P.BLENDER
PSK2FBX = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'psk2fbx.py')
OGG2WAV = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ogg2wav_blender.py')
for d in (TEX, FBX, WAV, REF, PIPE): os.makedirs(d, exist_ok=True)
LOG = open(os.path.join(PIPE, 'progress.txt'), 'a', encoding='utf-8')
def log(*a):
    s = time.strftime('%H:%M:%S ') + ' '.join(str(x) for x in a); print(s, flush=True); LOG.write(s + '\n'); LOG.flush()

def rel_of(path, base=EXT): return os.path.relpath(path, base).replace(os.sep, '/')          # "TheShard/..."
def files(ext): return sorted(glob.glob(os.path.join(SHARD, '**', '*' + ext), recursive=True))

def umodel_export(pkg, out, flags):
    r = subprocess.run([UMODEL, '-path=' + GAME, '-game=ue4.5', '-export', '-out=' + out] + flags + [pkg], capture_output=True, timeout=300)
    return b'Exported' in r.stdout and not b'Exported 0/' in r.stdout

def stage_textures():
    pkgs = sorted({rel_of(p)[:-4] for p in files('.dds') + files('.tga')})
    todo = [p for p in pkgs if not os.path.exists(os.path.join(TEX, p.replace('/', os.sep) + '.png'))]
    log('texturas:', len(pkgs), 'pendientes:', len(todo))
    with ThreadPoolExecutor(8) as ex: res = list(ex.map(lambda p: umodel_export(p, TEX, ['-png']), todo))
    log('texturas exportadas:', sum(res), 'fallidas:', len(res) - sum(res))

def rest_psk_for(skel, meshes):
    """psk con el esqueleto completo para las animaciones de 'skel' ("TheShard/..." o "Mods/...")."""
    owner = [m for m, s in meshes.items() if s == skel and 'TheShard/' + m + '_Skeleton' == skel]
    if owner: return SM.mesh_file(owner[0])
    mesh_pkg = skel[:-len('_Skeleton')] if skel.endswith('_Skeleton') else None
    if mesh_pkg:                                                       # malla dueña del esqueleto exportada del juego con UModel
        outs = [os.path.join(REF, mesh_pkg.replace('/', os.sep) + e) for e in ('.psk', '.pskx')]
        if not any(os.path.exists(o) for o in outs): umodel_export(mesh_pkg, REF, ['-notex'])
        for o in outs:
            if os.path.exists(o): return o
    cands = [m for m, s in meshes.items() if s == skel]                # último recurso: la malla de TheShard con más huesos
    if cands:
        best = max(cands, key=lambda m: os.path.getsize(SM.mesh_file(m)))
        return SM.mesh_file(best)
    return None

def run_blender_batches(lines, nproc=4, tag='fbx'):
    if not lines: return
    chunks = [lines[i::nproc] for i in range(nproc)]
    procs = []
    for i, ch in enumerate(chunks):
        if not ch: continue
        lst = os.path.join(PIPE, '%s_batch_%d.tsv' % (tag, i))
        open(lst, 'w', encoding='utf-8').write('\n'.join('\t'.join(l) for l in ch) + '\n')
        logf = open(os.path.join(PIPE, '%s_batch_%d.log' % (tag, i)), 'w', encoding='utf-8')
        procs.append((subprocess.Popen([BLENDER, '-b', '--factory-startup', '-P', PSK2FBX, '--', 'batch', lst], stdout=logf, stderr=subprocess.STDOUT), logf))
    for p, lf in procs: p.wait(); lf.close()
    ok = fail = 0
    for i in range(nproc):
        lp = os.path.join(PIPE, '%s_batch_%d.log' % (tag, i))
        if os.path.exists(lp):
            t = open(lp, encoding='utf-8', errors='replace').read(); ok += t.count('ITEM_OK'); fail += t.count('ITEM_FAIL')
    log(tag, 'lotes Blender terminados: correctos', ok, 'fallidos', fail)

def stage_fbx():
    meshes, anims = SM.build()
    lines = []
    skx = set(FSP.skeletal_pskx())
    for p in files('.pskx'):
        if p in skx: continue
        out = os.path.join(FBX, rel_of(p)[:-5].replace('/', os.sep) + '.fbx')
        if not os.path.exists(out): lines.append(('static', p, out))
    for p in files('.psk') + sorted(skx):
        out = os.path.join(FBX, rel_of(p).rsplit('.', 1)[0].replace('/', os.sep) + '.fbx')
        if not os.path.exists(out): lines.append(('skeletal', p, out))
    log('mallas pendientes:', len(lines))
    run_blender_batches(lines, 4, 'meshes')
    groups = collections.defaultdict(list); noskel = []
    for a, s in anims.items():
        psa = os.path.join(SHARD, a.replace('/', os.sep) + '.psa')
        out = os.path.join(FBX, 'TheShard', a.replace('/', os.sep) + '.fbx')
        if os.path.exists(out): continue
        groups[(s, os.path.dirname(out))].append(psa)
    alines = []
    for (s, outdir), psas in sorted(groups.items()):
        rest = rest_psk_for(s, meshes)
        if not rest: noskel.append(s); continue
        alines.append(('anims', rest, outdir, '|'.join(psas)))
    log('grupos de animaciones pendientes:', len(alines), '| esqueletos sin pose de referencia:', sorted(set(noskel)))
    run_blender_batches(alines, 4, 'anims')

def ogg_to_wav(pairs, nproc=4, tag='sounds'):
    """Convierte [(ogg, wav)] con Blender (ogg2wav_blender.py) en nproc procesos. Devuelve cuántos WAV existen al terminar."""
    todo = [(o, w) for o, w in pairs if not os.path.exists(w)]
    chunks = [todo[i::nproc] for i in range(nproc)]
    procs = []
    for i, ch in enumerate(chunks):
        if not ch: continue
        lst = os.path.join(PIPE, '%s_ogg_%d.tsv' % (tag, i))
        open(lst, 'w', encoding='utf-8').write('\n'.join('%s\t%s' % p for p in ch) + '\n')
        logf = open(os.path.join(PIPE, '%s_ogg_%d.log' % (tag, i)), 'w', encoding='utf-8')
        procs.append((subprocess.Popen([BLENDER, '-b', '--factory-startup', '-P', OGG2WAV, '--', lst], stdout=logf, stderr=subprocess.STDOUT), logf))
    for p, lf in procs: p.wait(); lf.close()
    return sum(1 for _, w in pairs if os.path.exists(w))

def stage_sounds():
    oggs = files('.ogg')
    pairs = [(p, os.path.join(WAV, rel_of(p)[:-4].replace('/', os.sep) + '.wav')) for p in oggs]
    log('sonidos:', len(oggs), 'convertidos:', ogg_to_wav(pairs))

def stage_jobs():
    meshes, anims = SM.build()
    J = []
    def gpath(rel): return '/Game/' + rel                            # rel "TheShard/..."
    for p in sorted(glob.glob(os.path.join(TEX, '**', '*.png'), recursive=True)):
        r = rel_of(p, TEX)[:-4]; J.append(('tex', p, gpath(r), r.split('/')[-1]))
    skx = set(FSP.skeletal_pskx())
    for p in files('.pskx'):
        if p in skx: continue
        r = rel_of(p)[:-5]; f = os.path.join(FBX, r.replace('/', os.sep) + '.fbx')
        if os.path.exists(f): J.append(('static', f, gpath(r), r.split('/')[-1]))
    order = sorted(meshes.items(), key=lambda kv: (kv[1] or '', 0 if 'TheShard/' + kv[0] + '_Skeleton' == kv[1] else 1, kv[0]))
    for m, s in order:
        r = 'TheShard/' + m; f = os.path.join(FBX, r.replace('/', os.sep) + '.fbx')
        if os.path.exists(f): J.append(('skel', f, gpath(r), r.split('/')[-1], gpath(s) + '.' + s.split('/')[-1]))
    for a, s in sorted(anims.items()):
        r = 'TheShard/' + a; f = os.path.join(FBX, r.replace('/', os.sep) + '.fbx')
        if os.path.exists(f) and s: J.append(('anim', f, gpath(r), r.split('/')[-1], gpath(s) + '.' + s.split('/')[-1]))
    for p in sorted(glob.glob(os.path.join(WAV, '**', '*.wav'), recursive=True)):
        r = rel_of(p, WAV)[:-4]; J.append(('sound', p, gpath(r), r.split('/')[-1]))
    out = os.path.join(PIPE, 'jobs_all.tsv')
    open(out, 'w', encoding='utf-8').write('\n'.join('\t'.join(j) for j in J) + '\n')
    c = collections.Counter(j[0] for j in J); log('trabajos escritos:', len(J), dict(c), '->', out)

if __name__ == '__main__':
    st = sys.argv[1:] or ['textures', 'fbx', 'sounds', 'jobs']
    t0 = time.time()
    for s in st: log('=== etapa', s); globals()['stage_' + s]()
    log('=== fin en %d s' % (time.time() - t0))

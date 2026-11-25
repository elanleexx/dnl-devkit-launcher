"""Animaciones y sonidos del juego final que el DevKit no tiene y que no se pueden blanquear (sin datos de origen).
Los exporta con UModel, convierte con Blender (psk2fbx / ogg2wav_blender) y escribe trabajos anim/sound para DNLShardImport.
El esqueleto de cada animación se lee de su paquete cocinado; la pose de referencia, de la malla dueña del esqueleto.
Uso: python extra_assets.py <lista.tsv paquete\\tclase> <nombre_lote>   -> Staging\\ShardPipeline\\jobs_<lote>.tsv"""
import os, sys, struct, subprocess, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shard_pipeline as SP
import cooked_props as CP

XT = os.path.join(SP.STG, 'ExtraExtract'); XF = os.path.join(SP.STG, 'ExtraFBX'); XW = os.path.join(SP.STG, 'ExtraWav')
import texture_props as TP

def skeleton_of(pkg):
    p = CP.Pkg(pkg)
    e = [x for x in p.exports if x[3] == 'AnimSequence'][0]; t, _ = p.tags(e[1], e[2])
    for n, ty, ex, sz, ai, vo in t:
        if n == 'Skeleton': return p.obj_ref(struct.unpack_from('<i', p.b, vo)[0])[1]   # "/Game/Ruta/X_Skeleton.X_Skeleton"
    return None

if __name__ == '__main__':
    rows = [l.rstrip('\n').split('\t') for l in open(sys.argv[1], encoding='utf-8') if l.strip()]
    lote = sys.argv[2]; jobs = []; groups = collections.defaultdict(list); smeshes = []; sounds = []
    for pkg, cls in rows:
        SP.umodel_export(pkg, XT, ['-notex'] if cls == 'AnimSequence' else ['-sounds'])
        if cls == 'AnimSequence':
            sk = skeleton_of(pkg)
            psa = os.path.join(XT, pkg.replace('/', os.sep) + '.psa')
            if not sk or not os.path.exists(psa): print('sin psa/esqueleto:', pkg, sk); continue
            out = os.path.join(XF, pkg.replace('/', os.sep) + '.fbx')
            groups[(sk, os.path.dirname(out))].append((pkg, psa, out))
        elif cls == 'Texture2D':
            SP.umodel_export(pkg, XT, ['-png'])
            png = os.path.join(XT, pkg.replace('/', os.sep) + '.png')
            if not os.path.exists(png): print('sin png:', pkg); continue
            jobs.append(('tex', png, '/Game/' + pkg, pkg.split('/')[-1]))
            try:
                r = TP.props('/Game/' + pkg, pkg.split('/')[-1]); full = dict(TP.DEFAULTS); full.update({k: v for k, v in (r or {}).items() if not k.startswith('?')})
                jobs.append(('texprops', '-', '/Game/' + pkg, pkg.split('/')[-1], ';'.join('%s=%s' % kv for kv in sorted(full.items()))))
            except Exception as e: print('sin ajustes de textura:', pkg, e)
        elif cls == 'StaticMesh':
            src = [os.path.join(XT, pkg.replace('/', os.sep) + e) for e in ('.pskx', '.psk')]
            src = [f for f in src if os.path.exists(f)]
            if not src: print('sin pskx:', pkg); continue
            out = os.path.join(XF, pkg.replace('/', os.sep) + '.fbx'); os.makedirs(os.path.dirname(out), exist_ok=True)
            smeshes.append(('static', src[0], out)); jobs.append(('static', out, '/Game/' + pkg, pkg.split('/')[-1]))
        elif cls == 'SoundWave':
            ogg = os.path.join(XT, pkg.replace('/', os.sep) + '.ogg')
            if not os.path.exists(ogg): print('sin ogg:', pkg); continue
            wav = os.path.join(XW, pkg.replace('/', os.sep) + '.wav')
            sounds.append((ogg, wav, pkg))           # se convierten todos juntos con Blender al final (antes ffmpeg, uno a uno)
    alines = []
    for (sk, outdir), items in groups.items():
        skpkg = sk.split('.')[0][len('/Game/'):]
        rest = SP.rest_psk_for(skpkg, {})
        if not rest: print('sin pose de referencia para', sk); continue
        os.makedirs(outdir, exist_ok=True)
        alines.append(('anims', rest, outdir, '|'.join(psa for _, psa, _ in items)))
        for pkg, psa, out in items: jobs.append(('anim', out, '/Game/' + pkg, pkg.split('/')[-1], sk))
    SP.run_blender_batches(alines, max(1, min(4, len(alines))), 'extra_' + lote)
    SP.run_blender_batches(smeshes, max(1, min(4, len(smeshes))), 'extram_' + lote)
    if sounds:
        SP.ogg_to_wav([(o, w) for o, w, _ in sounds], max(1, min(4, len(sounds))), 'extras_' + lote)
        for _, wav, pkg in sounds: jobs.append(('sound', wav, '/Game/' + pkg, pkg.split('/')[-1]))
    ok = [j for j in jobs if j[1] == '-' or os.path.exists(j[1])]
    with open(os.path.join(SP.PIPE, 'jobs_%s.tsv' % lote), 'w', encoding='utf-8', newline='\n') as f:
        for j in ok: f.write('\t'.join(j) + '\n')
    print('trabajos:', len(ok), 'de', len(jobs), collections.Counter(j[0] for j in ok))

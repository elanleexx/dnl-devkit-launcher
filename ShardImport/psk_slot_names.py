"""Nombres reales de las ranuras de material (en orden de sección = orden de la malla importada) de cada malla de TheShard.
Los psk de Extracted se exportaron sin materiales resueltos (salen 'material_N'); aquí se re-exporta cada malla con UModel
(con texturas, que es lo que hace que resuelva los materiales) a una carpeta temporal, se lee el chunk MATT0000 y se borra.
Salida: Staging\\ShardPipeline\\psk_slot_names.tsv  (ruta_paquete \t nombre0|nombre1|...)"""
import os, sys, glob, shutil, subprocess, threading, struct
import dnlpaths as P
from concurrent.futures import ThreadPoolExecutor

UMODEL = P.UMODEL
GAME = P.GAME
DEV = (P.DEV + r'\TheShard')
TMP = (P.ST + r'\psk_tmp')
OUT = (P.ST + r'\psk_slot_names.tsv')
MESH_TSV = (P.ST + r'\mesh_materials.tsv')

def matt(path):
    d = open(path, 'rb').read(); o = 0
    while o + 32 <= len(d):
        cid = d[o:o + 20].split(b'\0')[0].decode('latin1'); ds, dc = struct.unpack_from('<ii', d, o + 24); o += 32
        if cid == 'MATT0000': return [d[o + 88 * k:o + 88 * k + 64].split(b'\0')[0].decode('latin1') for k in range(dc)]
        o += ds * dc
    return None

tl = threading.local()
def one(pkg):
    if not hasattr(tl, 'dir'):
        tl.dir = os.path.join(TMP, 't%d' % threading.get_ident())
    d = tl.dir
    shutil.rmtree(d, ignore_errors=True); os.makedirs(d, exist_ok=True)
    try:
        subprocess.run([UMODEL, '-path=' + GAME, '-game=ue4.5', '-export', '-dds', '-out=' + d, pkg], capture_output=True, timeout=600)
        base = os.path.join(d, pkg.replace('/', os.sep))
        for ext in ('.psk', '.pskx'):
            if os.path.exists(base + ext): return pkg, matt(base + ext)
        return pkg, None
    finally:
        shutil.rmtree(d, ignore_errors=True)

if __name__ == '__main__':
    pkgs = [l.split('\t')[0][len('/Game/'):] for l in open(MESH_TSV, encoding='utf-8') if l.strip()]
    if len(sys.argv) > 1: pkgs = pkgs[:int(sys.argv[1])]
    rows = []; bad = 0
    with ThreadPoolExecutor(8) as ex:
        for i, (pkg, names) in enumerate(ex.map(one, pkgs)):
            if names is None: bad += 1; continue
            rows.append((pkg, names))
            if i % 100 == 0: print(i, pkg, names, flush=True)
    shutil.rmtree(TMP, ignore_errors=True)
    with open(OUT, 'w', encoding='utf-8') as f:
        for pkg, names in rows: f.write('%s\t%s\n' % (pkg, '|'.join(names)))
    generic = sum(1 for _, n in rows if any(x.startswith('material_') for x in n))
    print('mallas:', len(rows), 'sin psk:', bad, 'con algún nombre genérico:', generic)

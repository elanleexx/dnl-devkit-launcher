"""Pasos intermedios que el 14 y 17-nov-2026 se hicieron a mano y que el launcher necesita automáticos. Reanudable.

  launcher_prep.py missing_png <lista.tsv>   exporta con UModel (-png) las texturas de los trabajos 'tex' cuyo PNG falta y está dentro
                                             de la carpeta de trabajo (p. ej. Staging\\ShardPipeline\\tex_extra\\<paquete>.png)
  launcher_prep.py land_png <mapa>           exporta con UModel (-png, sin pérdida) las texturas del mapa a
                                             Staging\\LandscapeExtract\\TheShard\\Maps\\<mapa>\\ (alturas y pesos del terreno)
  launcher_prep.py copy_cooked <lista.tsv>   copia al DevKit los paquetes cocinados de los trabajos 'launder' que aún no están
  launcher_prep.py restore_cooked <lista>    igual, pero sobrescribiendo (segundas pasadas que restauran del juego)
  launcher_prep.py backup_bps <lista.tsv>    copia los Blueprints de la lista (columna /Game/...) a Staging\\bpprep_backup_all
                                             antes de convertirlos (bp_verify_converted.py compara con esa copia)"""
import os, shutil, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dnlpaths as P

def rows(path):
    return [l.rstrip('\n').split('\t') for l in open(path, encoding='utf-8-sig') if l.strip() and not l.startswith('#')]

def umodel_png(pkg, out):
    r = subprocess.run([P.UMODEL, '-path=' + P.GAME, '-game=ue4.5', '-export', '-png', '-out=' + out, pkg], capture_output=True, timeout=900)
    return r.returncode

def missing_png(lst):
    done = miss = 0
    for r in rows(lst):
        if len(r) < 3 or r[0] != 'tex' or not r[2].startswith('/Game/'): continue
        png = r[1]; rel = r[2][len('/Game/'):].replace('/', os.sep) + '.png'
        if os.path.exists(png): continue
        if not png.lower().startswith(P.WORK.lower()) or not png.lower().endswith(rel.lower()):
            print('no se sabe exportar:', png); miss += 1; continue
        out = png[:-len(rel)]
        os.makedirs(out, exist_ok=True); umodel_png(r[2][len('/Game/'):], out)
        if os.path.exists(png): done += 1
        else: print('UModel no exportó', r[2]); miss += 1
    print('PNG exportados: %d, sin exportar: %d' % (done, miss))
    return 1 if miss else 0

def land_png(m):
    out = os.path.join(P.STG, 'LandscapeExtract'); d = os.path.join(out, 'TheShard', 'Maps', m)
    n = len([f for f in os.listdir(d) if f.endswith('.png')]) if os.path.isdir(d) else 0
    import cooked_props as CP                                    # cuántas texturas tiene el mapa (landscape_TheShard 502, cuevas menos)
    want = sum(1 for e in CP.Pkg('TheShard/Maps/' + m).exports if e[3] == 'Texture2D')
    if n < want:
        os.makedirs(out, exist_ok=True); umodel_png('TheShard/Maps/' + m, out)
        n = len([f for f in os.listdir(d) if f.endswith('.png')]) if os.path.isdir(d) else 0
    print('texturas PNG del mapa %s: %d' % (m, n))
    return 0 if n else 1

def copy_cooked(lst, force=False):
    """Para cada trabajo 'launder': copia el paquete cocinado del juego al DevKit (con los parches binarios de launder_set) si
    aún no está. Con force (restore_cooked) lo vuelve a copiar aunque exista: segundas pasadas que restauran del juego."""
    import launder_set as LS
    n = patched = 0
    for r in rows(lst):
        if len(r) < 3 or r[0] != 'launder' or not r[2].startswith('/Game/'): continue
        pkg = r[2][len('/Game/'):]; e = LS.ext_of(pkg)
        src = os.path.join(P.GAME, pkg.replace('/', os.sep) + e); dst = os.path.join(P.DEV, pkg.replace('/', os.sep) + e)
        if not os.path.exists(src): print('no está en el juego:', pkg); continue
        if os.path.exists(dst) and not force: continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        patched += bool(LS.patched_copy(src, dst)); n += 1
    print('paquetes cocinados copiados al DevKit: %d (con parche %d)%s' % (n, patched, ' [restaurados]' if force else ''))
    return 0

def backup_bps(lst):
    dst_root = os.path.join(P.STG, 'bpprep_backup_all'); n = 0
    for r in rows(lst):
        if len(r) < 3 or not r[2].startswith('/Game/'): continue
        rel = r[2][len('/Game/'):].replace('/', os.sep) + '.uasset'
        src = os.path.join(P.DEV, rel); dst = os.path.join(dst_root, rel)
        if os.path.exists(src) and not os.path.exists(dst):
            os.makedirs(os.path.dirname(dst), exist_ok=True); shutil.copy2(src, dst); n += 1
    print('Blueprints copiados a %s: %d' % (dst_root, n))
    return 0

if __name__ == '__main__':
    cmd, arg = sys.argv[1], sys.argv[2]
    sys.exit({'missing_png': missing_png, 'land_png': land_png, 'backup_bps': backup_bps,
              'copy_cooked': copy_cooked, 'restore_cooked': lambda a: copy_cooked(a, True)}[cmd](arg))

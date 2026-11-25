"""Exportación inicial de TheShard (y de los paquetes de Mods/DarkAndLight que el DevKit no tiene) desde el juego final con UModel.
Sustituye al script del 12-nov-2026, que no se guardó; la lista de paquetes sale de su manifiesto (Extracted\\_manifest\\results.jsonl).

Uso: python extract_game.py <lista.tsv> [--out <carpeta>] [--threads N]
  lista.tsv: <paquete>\\t<fase> por línea; fases: textures, materials, staticmeshes, skeletalmeshes, animations, sounds.
Salida: <out> (por defecto dnlpaths.EXT) y <out>\\_manifest\\results.jsonl. Reanudable: los paquetes ya exportados no se repiten.
Opciones de UModel por fase (deducidas de los ficheros del 12-nov): texturas -dds (UModel escribe .tga/.hdr cuando DDS no sirve),
sonidos -sounds; materiales -dds (sus texturas salen otra vez en DDS, iguales a las de la fase de texturas; con -notex no
exporta nada); mallas y animaciones -notex. Comprobado el 21-nov-2026 con 18 paquetes (3 por fase): los mismos 46 ficheros, con
los mismos tamaños, que la exportación del 12-nov; ni falta ni sobra ninguno."""
import json, os, subprocess, sys, threading, time
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dnlpaths as P

FLAGS = {'textures': ['-dds'], 'materials': ['-dds'], 'staticmeshes': ['-notex'], 'skeletalmeshes': ['-notex'],
         'animations': ['-notex'], 'sounds': ['-sounds']}
ORDER = ['textures', 'materials', 'staticmeshes', 'skeletalmeshes', 'animations', 'sounds']

def main():
    args = sys.argv[1:]
    out = P.EXT; threads = 8
    if '--out' in args: i = args.index('--out'); out = args[i + 1]; del args[i:i + 2]
    if '--threads' in args: i = args.index('--threads'); threads = int(args[i + 1]); del args[i:i + 2]
    rows = [l.rstrip('\n').split('\t') for l in open(args[0], encoding='utf-8') if l.strip() and not l.startswith('#')]
    man_dir = os.path.join(out, '_manifest'); os.makedirs(man_dir, exist_ok=True)
    man = os.path.join(man_dir, 'results.jsonl')
    done = set()
    if os.path.exists(man):
        for l in open(man, encoding='utf-8'):
            try:
                r = json.loads(l)
                if r.get('status') == 'OK': done.add((r['pkg'], r['phase']))
            except ValueError: pass
    lock = threading.Lock(); mf = open(man, 'a', encoding='utf-8')

    def run(pkg, phase):
        cmd = [P.UMODEL, '-path=' + P.GAME, '-game=ue4.5', '-export', '-out=' + out] + FLAGS[phase] + [pkg]
        try:
            r = subprocess.run(cmd, capture_output=True, timeout=600)
            text = r.stdout.decode('latin1', 'replace')
        except subprocess.TimeoutExpired:
            text = ''; r = None
        exported = total = 0
        for line in text.splitlines():
            if line.startswith('Exported '):                        # "Exported 3/3 objects ..."
                try: a, b = line.split()[1].split('/'); exported, total = int(a), int(b)
                except ValueError: pass
        status = 'OK' if exported > 0 else 'FAILED'
        rec = {'pkg': pkg, 'phase': phase, 'rc': r.returncode if r else -1, 'exported': exported, 'total': total, 'status': status}
        with lock: mf.write(json.dumps(rec) + '\n'); mf.flush()
        return status

    for phase in ORDER:
        todo = [(p, ph) for p, ph in rows if ph == phase and (p, ph) not in done]
        if not todo: continue
        t0 = time.time()
        with ThreadPoolExecutor(threads) as ex: res = list(ex.map(lambda a: run(*a), todo))
        print('%-15s %5d paquetes: %d correctos, %d sin nada exportable, %.0f s' % (phase, len(todo), res.count('OK'), res.count('FAILED'), time.time() - t0), flush=True)
    mf.close()
    print('FIN')

if __name__ == '__main__':
    main()

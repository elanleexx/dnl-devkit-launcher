"""Empaqueta las herramientas que el launcher lleva dentro: build\\toolkit.zip. Solo código, datos y programas propios o con
licencia que permite redistribuirlos; nada del contenido de Snail Games. Uso: python make_toolkit.py <versión>"""
import hashlib, json, os, re, sys, time, zipfile
HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
VERSION = sys.argv[1] if len(sys.argv) > 1 else '0.1'

def files():
    si = os.path.join(TOOLS, 'ShardImport')
    for f in sorted(os.listdir(si)):
        if f.endswith(('.py', '.ps1')): yield os.path.join(si, f), 'ShardImport/' + f
    yield os.path.join(si, 'plugin', 'DNLShardImport.uplugin'), 'ShardImport/plugin/DNLShardImport.uplugin'
    yield os.path.join(si, 'build', 'UE4Editor-DNLShardImport.dll'), 'ShardImport/build/UE4Editor-DNLShardImport.dll'
    for f in ('umodel_64.exe', 'SDL2_64.dll', 'LICENSE.txt', 'readme.txt'):
        yield os.path.join(TOOLS, 'umodel', f), 'umodel/' + f
    for plug in ('DNLReflectionPatch', 'DNLBlueprintGuard'):
        root = os.path.join(TOOLS, 'plugins', plug)
        for d, _, fs in os.walk(root):
            for f in fs:
                if f.endswith('.pdb'): continue
                p = os.path.join(d, f); yield p, 'plugins/' + plug + '/' + os.path.relpath(p, root).replace(os.sep, '/')
    py = os.path.join(TOOLS, 'third_party', 'python', 'python-3.13.14-embed-amd64')
    for f in sorted(os.listdir(py)):
        yield os.path.join(py, f), 'third_party/python/python-3.13.14-embed-amd64/' + f
    for f in ('recipe.json', 'devkit_update.py', 'validate_recipe.py'):
        yield os.path.join(HERE, f), 'DNLDevKitLauncher/' + f
    for f in sorted(os.listdir(os.path.join(HERE, 'lists'))):
        if not f.endswith(('.tsv', '.txt')): continue            # restos de compilación
        yield os.path.join(HERE, 'lists', f), 'DNLDevKitLauncher/lists/' + f
    yield os.path.join(TOOLS, 'DNLModFixSetup', 'build', 'DNLModFixSetup.exe'), 'DNLModFixSetup.exe'

NOTICE = """DNL DevKit Launcher %s - proyecto de la comunidad / community project
Creado por / Created by: elanleexx

No es oficial ni está afiliado a Snail Games USA. Dark and Light y Dark and Light: Shard of Faith son propiedad de Snail Games USA.
Este paquete no contiene contenido de Snail Games: el contenido de Shard of Faith se genera en tu equipo a partir de tu copia del juego.
Not official and not affiliated with Snail Games USA. This package contains no Snail Games content: Shard of Faith content is built
on your computer from your own copy of the game.

Programas de terceros incluidos / third-party software included:
- Python 3.13.14 (embeddable, python.org) - Python Software Foundation License: third_party/python/.../LICENSE.txt
- UE Viewer (UModel) de Konstantin Nosov (gildor.org) - licencia en umodel/LICENSE.txt
Requiere Blender (blender.org), que cada usuario instala por su cuenta / Requires Blender, installed separately.
"""

def main():
    out = os.path.join(HERE, 'build'); os.makedirs(out, exist_ok=True)
    zpath = os.path.join(out, 'toolkit.zip'); h = hashlib.sha256(); n = 0; missing = []
    with zipfile.ZipFile(zpath, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for src, arc in files():
            if not os.path.exists(src): missing.append(src); continue
            z.write(src, arc); n += 1
            h.update(arc.encode()); h.update(open(src, 'rb').read())
        z.writestr('NOTICE.txt', NOTICE % VERSION)
        z.writestr('VERSION.json', json.dumps({'version': VERSION, 'built': time.strftime('%Y-%m-%d %H:%M'), 'content_sha256': h.hexdigest()}, indent=1))
    nums = (re.findall(r'\d+', VERSION) + ['0'] * 4)[:4]          # versión del .exe (propiedades del fichero)
    open(os.path.join(out, 'Version.cs'), 'w', encoding='utf-8').write(
        '[assembly: System.Reflection.AssemblyVersion("%s")]\n[assembly: System.Reflection.AssemblyFileVersion("%s")]\n'
        '[assembly: System.Reflection.AssemblyInformationalVersion("%s")]\n' % ('.'.join(nums), '.'.join(nums), VERSION))
    for m in missing: print('FALTA', m)
    print('toolkit.zip: %d ficheros, %.1f MB, versión %s, huella %s' % (n, os.path.getsize(zpath) / 2**20, VERSION, h.hexdigest()[:16]))
    return 1 if missing else 0

if __name__ == '__main__':
    sys.exit(main())

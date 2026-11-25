"""Genera src\\version_exports.h: reenvía todas las funciones de version.dll a la copia del sistema.
El juego carga nuestro version.dll desde su carpeta y cada llamada sigue en C:\\Windows\\System32\\version.dll."""
import os, struct

SYS = os.path.join(os.environ.get('SystemRoot', r'C:\Windows'), 'System32', 'version.dll')
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'src', 'version_exports.h')

b = open(SYS, 'rb').read()
pe = struct.unpack_from('<I', b, 0x3c)[0]; n = struct.unpack_from('<H', b, pe + 6)[0]; opt = struct.unpack_from('<H', b, pe + 20)[0]
secs = [struct.unpack_from('<IIII', b, pe + 24 + opt + 40 * i + 8) for i in range(n)]
def r2o(r):
    for vs, va, rs, ro in secs:
        if va <= r < va + max(vs, rs): return ro + r - va
d = struct.unpack_from('<I', b, pe + 24 + 112)[0]
o = r2o(d); nf, nn, af, an, ao = struct.unpack_from('<IIIII', b, o + 20)
names = []
for i in range(nn):
    nr = struct.unpack_from('<I', b, r2o(an) + 4 * i)[0]; q = r2o(nr); names.append(b[q:b.index(b'\0', q)].decode())
lines = ['// Generado por gen_exports.py: reenvio de las %d funciones de version.dll del sistema.' % len(names)]
for name in names:
    lines.append('#pragma comment(linker, "/export:%s=\\\\\\\\.\\\\GLOBALROOT\\\\SystemRoot\\\\System32\\\\version.dll.%s")' % (name, name))
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'w', encoding='ascii', newline='\r\n').write('\n'.join(lines) + '\n')
print('funciones reenviadas:', len(names), names)

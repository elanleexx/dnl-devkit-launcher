"""Lector de paquetes cocinados del juego final (UE 4.5 modificado por Snail): tabla de nombres, imports, exports (vía UModel -list)
y propiedades etiquetadas de cada export. Formato de etiqueta observado en este juego:
  Name(FName) Type(FName) Size(int32) ArrayIndex(int32) [StructName/EnumName/InnerType (FName) según tipo] [Bool: 1 byte] valor
(ArrayProperty lleva además el tipo interno, a diferencia de UE 4.5 estándar). FName en disco = (índice, número)."""
import os, re, struct, subprocess, sys
import dnlpaths as P
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS

UMODEL = P.UMODEL
GAME = P.GAME

class Pkg:
    def __init__(self, pkg_path, content=GAME):
        self.pkg = pkg_path
        self.file = os.path.join(content, pkg_path.replace('/', os.sep) + '.uasset')
        if not os.path.exists(self.file): self.file = self.file[:-7] + '.umap'
        self.b = open(self.file, 'rb').read()
        b = self.b
        o = PS.after_custom_versions(b) + 4
        sl, = struct.unpack_from('<i', b, o); o += 4; o += sl if sl > 0 else -2 * sl
        o += 4
        nc, noff, ec, eoff, ic, ioff = struct.unpack_from('<iiiiii', b, o)
        p = noff; self.names = []
        for _ in range(nc):
            sl, = struct.unpack_from('<i', b, p); p += 4
            if sl > 0: self.names.append(b[p:p + sl - 1].decode('latin1')); p += sl
            else: self.names.append(b[p:p - sl * 2 - 2].decode('utf-16le')); p += -sl * 2
        self.imports = []
        for k in range(ic):
            cp, _, cn, _, outer, on, onum = struct.unpack_from('<iiiiiii', b, ioff + 28 * k)
            self.imports.append((self.names[cp], self.names[cn], outer, self.name(on, onum)))   # el número de FName es parte del nombre (MI_X_30)
        out = subprocess.run([UMODEL, '-path=' + content, '-game=ue4.5', '-list', pkg_path], capture_output=True).stdout.decode('utf-8', 'replace')
        self.exports = []   # (indice, offset, tamaño, clase, nombre)
        for l in out.splitlines():
            m = re.match(r'\s*(\d+)\s+([0-9A-F]+)\s+([0-9A-F]+)\s+(\S+)\s+(.+)$', l)
            if m: self.exports.append((int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16), m.group(4), m.group(5).strip()))

    def name(self, i, n=0):
        s = self.names[i] if 0 <= i < len(self.names) else '?%d' % i
        return s if n == 0 else '%s_%d' % (s, n - 1)

    def obj_ref(self, idx):
        """Índice de objeto: >0 export (1-based), <0 import, 0 = None."""
        if idx == 0: return None
        if idx > 0:
            e = self.exports[idx - 1] if idx - 1 < len(self.exports) else None
            return ('export', e[4] if e else '?', e[3] if e else '?')
        parts = []; i = idx
        while i < 0:
            cp, cn, outer, on = self.imports[-i - 1]; parts.append(on); i = outer
        return ('import', '.'.join(reversed(parts)), self.imports[-idx - 1][1])

    def tags(self, off, size):
        """Lista de propiedades: (nombre, tipo, extra, tamaño, índice_array, offset_valor)."""
        b = self.b; o = off; end = off + size; out = []
        while o + 8 <= end:
            ni, nn = struct.unpack_from('<ii', b, o); o += 8
            if not (0 <= ni < len(self.names)): break
            nm = self.name(ni, nn)
            if nm == 'None': break
            ti, tn = struct.unpack_from('<ii', b, o); o += 8; ty = self.names[ti]
            sz, ai = struct.unpack_from('<ii', b, o); o += 8
            extra = None
            if ty in ('StructProperty', 'ByteProperty', 'ArrayProperty'):
                ei, en = struct.unpack_from('<ii', b, o); o += 8; extra = self.name(ei, en)
            elif ty == 'BoolProperty':
                extra = b[o]; o += 1
            out.append((nm, ty, extra, sz, ai, o)); o += sz
        return out, o

    def fname_at(self, o):
        i, n = struct.unpack_from('<ii', self.b, o); return self.name(i, n)

if __name__ == '__main__':
    p = Pkg(sys.argv[1])
    for e in p.exports:
        if len(sys.argv) > 2 and sys.argv[2] not in e[3]: continue
        t, _ = p.tags(e[1], e[2])
        print('== export %d %s %s' % (e[0], e[3], e[4]))
        for nm, ty, extra, sz, ai, vo in t: print('    %-32s %-16s %-24s size=%d' % (nm, ty, extra, sz))

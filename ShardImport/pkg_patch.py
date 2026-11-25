"""Parcheo binario de paquetes cocinados (UE 4.5 de Snail, versión 401) para que el editor (402) los cargue.
Problema: algunas clases serializan en el editor un campo solo de editor que el juego cocinado no escribe cuando la versión del
paquete es anterior a la del editor. Ej.: USoundCue lee un objeto SoundCueGraph (4 bytes) al final -> «Serial size mismatch:
Got 336, Expected 332» y el editor se cae. Solución: insertar esos bytes (referencia nula) al final de cada export afectado y
recolocar SerialSize/SerialOffset de la tabla de exports (y BulkDataStartOffset si lo hay).
Tabla de exports (68 bytes): Class, Super, Outer (int32), ObjectName (FName 8), ObjectFlags (u32), SerialSize, SerialOffset,
bForcedExport, bNotForClient, bNotForServer (int32), PackageGuid (16), PackageFlags (u32)."""
import os, sys, struct
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import pkgsum as PS

EXPORT_SIZE = 68

class Summary:
    def __init__(self, b):
        o = PS.after_custom_versions(b)
        self.total_header_off = o; o += 4
        sl, = struct.unpack_from('<i', b, o); o += 4; o += sl if sl > 0 else -2 * sl
        self.flags_off = o; o += 4
        self.nc, self.noff, self.ec, self.eoff, self.ic, self.ioff = struct.unpack_from('<iiiiii', b, o); self.counts_off = o; o += 24
        self.depends_off = o; o += 4
        self.after_depends = o

def names(b, s):
    out = []; q = s.noff
    for _ in range(s.nc):
        sl, = struct.unpack_from('<i', b, q); q += 4
        if sl > 0: out.append(b[q:q + sl - 1].decode('latin1')); q += sl
        else: out.append(b[q:q - sl * 2 - 2].decode('utf-16le')); q += -sl * 2
    return out

def exports(b):
    s = Summary(b); nm = names(b, s)
    imps = [struct.unpack_from('<iiiiiii', b, s.ioff + 28 * k) for k in range(s.ic)]
    res = []
    for k in range(s.ec):
        o = s.eoff + EXPORT_SIZE * k
        cls, sup, outer, ni, nn, flags, size, off = struct.unpack_from('<iiiiiIii', b, o)
        if cls < 0: cname = nm[imps[-cls - 1][5]]
        elif cls > 0: cname = '(export %d)' % cls
        else: cname = 'Class'
        res.append(dict(index=k, entry=o, cls=cname, name=nm[ni] if nn == 0 else '%s_%d' % (nm[ni], nn - 1), size=size, off=off))
    return s, res

def find_bulk_offset_field(b, s, file_size, max_end):
    """BulkDataStartOffset (int64) del resumen: el primer int64 tras la tabla de generaciones que valga >= fin de exports y <= tamaño."""
    for o in range(s.after_depends, min(s.after_depends + 256, len(b) - 8), 4):
        v, = struct.unpack_from('<q', b, o)
        if max_end <= v <= file_size: return o, v
    return None, None

def insert_at_export_end(b, classes, nbytes=4):
    """Devuelve (paquete parcheado, nº de exports cambiados). Inserta nbytes a cero al final de cada export de esas clases."""
    s, ex = exports(b)
    match = classes if callable(classes) else (lambda c: c in classes)
    targets = [e for e in ex if match(e['cls'])]
    if not targets: return b, 0
    max_end = max(e['off'] + e['size'] for e in ex)
    bulk_field, bulk_val = find_bulk_offset_field(b, s, len(b), max_end)
    ins = sorted(e['off'] + e['size'] for e in targets)       # posiciones de inserción en el fichero original
    out = bytearray(); last = 0
    for p in ins: out += b[last:p] + b'\0' * nbytes; last = p
    out += b[last:]
    tset = {e['index'] for e in targets}
    for e in ex:
        # lo insertado en posiciones <= su inicio queda antes de él (incluido el final del export anterior)
        newoff = e['off'] + nbytes * sum(1 for p in ins if p <= e['off'])
        newsize = e['size'] + (nbytes if e['index'] in tset else 0)
        struct.pack_into('<ii', out, e['entry'] + 24, newsize, newoff)
    if bulk_field is not None:
        struct.pack_into('<q', out, bulk_field, bulk_val + nbytes * len(ins))
    return bytes(out), len(targets)

if __name__ == '__main__':
    b = open(sys.argv[1], 'rb').read()
    s, ex = exports(b)
    for e in ex[:int(sys.argv[2]) if len(sys.argv) > 2 else 12]: print('%3d %8X %6X %s %s' % (e['index'], e['off'], e['size'], e['cls'], e['name']))
    print('exports:', len(ex), '| fin de exports: %X' % max(e['off'] + e['size'] for e in ex), '| tamaño: %X' % len(b))

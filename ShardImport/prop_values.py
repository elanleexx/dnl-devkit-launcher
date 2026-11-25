"""Valores de propiedades decodificados semánticamente (nombres y objetos resueltos, structs y arrays recorridos) para poder
comparar el mismo objeto entre paquetes distintos (cocinado del juego y de editor del DevKit), cuyas tablas de nombres e
índices de objeto no coinciden."""
import struct

NATIVE = {'Vector': 12, 'Rotator': 12, 'Vector2D': 8, 'Vector4': 16, 'Quat': 16, 'Color': 4, 'LinearColor': 16, 'Guid': 16,
          'IntPoint': 8, 'Box': 25, 'Plane': 16, 'Box2D': 17, 'IntVector': 12}

def ref(p, i):
    try:
        r = p.obj_ref(i)
        return r[1] if r else None
    except Exception: return ('?', i)

def scalar(p, ty, b, o, sz, extra=None):
    if ty == 'IntProperty': return struct.unpack_from('<i', b, o)[0]
    if ty == 'FloatProperty': return round(struct.unpack_from('<f', b, o)[0], 5)
    if ty in ('ObjectProperty', 'ClassProperty', 'WeakObjectProperty', 'AssetObjectProperty_'): return ('obj', ref(p, struct.unpack_from('<i', b, o)[0]))
    if ty == 'NameProperty': return ('name', p.fname_at(o))
    if ty == 'ByteProperty':
        if sz == 8 or (extra and extra != 'None'): return ('enum', p.fname_at(o)) if sz == 8 else b[o]
        return b[o]
    if ty in ('StrProperty', 'AssetObjectProperty', 'TextProperty'):
        if ty == 'TextProperty': return ('text', b[o:o + sz].hex())
        n, = struct.unpack_from('<i', b, o)
        return b[o + 4:o + 4 + n - 1].decode('latin1') if n > 0 else (b[o + 4:o + 4 - 2 * n - 2].decode('utf-16le') if n < 0 else '')
    if ty == 'BoolProperty': return b[o] if sz else None
    if ty == 'UInt64Property': return struct.unpack_from('<Q', b, o)[0]
    return ('raw', ty, b[o:o + sz].hex())

import re
_ID = re.compile(r'^[A-Za-z_][A-Za-z0-9_]*$')
def valid(v):
    """Un struct decodificado con etiquetas tiene nombres de propiedad válidos (si no, eran bytes nativos mal leídos)."""
    return isinstance(v, dict) and all(isinstance(k[0], str) and _ID.match(k[0]) for k in v)

def tagged(p, off, size):
    tags, end = p.tags(off, size); out = {}
    for n, ty, extra, sz, ai, vo in tags:
        out[(n, ai)] = value(p, ty, extra, vo, sz)
    return out, end

def value(p, ty, extra, vo, sz):
    b = p.b
    if ty == 'BoolProperty': return bool(extra)
    if ty == 'StructProperty':
        if extra in NATIVE: return ('struct', extra, tuple(round(x, 4) if isinstance(x, float) else x for x in struct.unpack_from('<%df' % (sz // 4), b, vo))) if sz % 4 == 0 else ('struct', extra, b[vo:vo + sz].hex())
        try:
            v, end = tagged(p, vo, sz)
            if end == vo + sz and valid(v): return ('struct', extra, v)
        except Exception: pass
        return ('struct', extra, ('nativo', b[vo:vo + sz].hex()))          # serialización nativa: bytes en crudo
    if ty == 'ArrayProperty':
        cnt, = struct.unpack_from('<i', b, vo); o = vo + 4; items = []
        inner = extra
        if inner == 'StructProperty':
            try:
                for k in range(cnt):
                    v, o = tagged(p, o, vo + sz - o); items.append(v)
                if o != vo + sz or not all(valid(x) for x in items): raise ValueError
            except Exception:
                n = (sz - 4) // cnt if cnt else 0
                if cnt and n * cnt == sz - 4 and n in (8, 12, 16):        # arrays de structs nativos (Vector, Vector2D, Quat...)
                    items = [tuple(round(x, 4) for x in struct.unpack_from('<%df' % (n // 4), b, vo + 4 + n * k)) for k in range(cnt)]
                else: items = ('nativo', cnt, b[vo:vo + sz].hex())
        elif inner in ('ObjectProperty', 'ClassProperty', 'IntProperty', 'FloatProperty'):
            items = [scalar(p, inner, b, o + 4 * k, 4) for k in range(cnt)]
        elif inner == 'NameProperty':
            items = [('name', p.fname_at(o + 8 * k)) for k in range(cnt)]
        elif inner == 'ByteProperty' and cnt and sz - 4 == 8 * cnt:              # enum guardado como FName («Enum::Valor»)
            items = [('enum', p.fname_at(o + 8 * k)) for k in range(cnt)]
        elif inner in ('ByteProperty', 'BoolProperty'):
            items = list(b[o:o + cnt])
        elif inner == 'StrProperty':
            for k in range(cnt):
                n, = struct.unpack_from('<i', b, o); o += 4
                if n > 0: items.append(b[o:o + n - 1].decode('latin1')); o += n
                else: items.append(b[o:o - 2 * n - 2].decode('utf-16le')); o += -2 * n
        else:
            items = ('raw', inner, b[vo:vo + sz].hex())
        return ('array', inner, items)
    return scalar(p, ty, b, vo, sz, extra)

def diff(a, b, path=''):
    """Lista de diferencias entre dos valores decodificados (dicts de propiedades)."""
    out = []
    if isinstance(a, dict) and isinstance(b, dict):
        for k in set(a) | set(b):
            if k not in a: out.append((path + '/' + str(k[0]), 'falta en el juego', b[k]))
            elif k not in b: out.append((path + '/' + str(k[0]), a[k], 'falta en el devkit'))
            else: out += diff(a[k], b[k], path + '/' + str(k[0]))
    elif isinstance(a, tuple) and isinstance(b, tuple) and len(a) == len(b) and a and a[0] in ('struct', 'array'):
        if a[1] != b[1]: out.append((path, a, b))
        elif isinstance(a[2], list) and isinstance(b[2], list):
            if len(a[2]) != len(b[2]): out.append((path, 'len %d' % len(a[2]), 'len %d' % len(b[2])))
            else:
                for i, (x, y) in enumerate(zip(a[2], b[2])): out += diff(x, y, '%s[%d]' % (path, i))
        else: out += diff(a[2], b[2], path)
    elif a != b and not (repr(a) == repr(b)): out.append((path, a, b))
    return out

"""Datos de los LandscapeComponent de un mapa cocinado: textura de alturas y su desplazamiento (HeightmapScaleBias), tamaños,
SectionBase, texturas de pesos y capas. Salida JSON en Staging\\LandscapeExtract\\<mapa>_components.json"""
import os, sys, struct, json
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP

def read_tags(p, e):
    t, end = p.tags(e[1], e[2]); out = {}
    for n, ty, ex, sz, ai, vo in t:
        b = p.b
        if ty == 'IntProperty': v = struct.unpack_from('<i', b, vo)[0]
        elif ty == 'FloatProperty': v = struct.unpack_from('<f', b, vo)[0]
        elif ty == 'ObjectProperty':
            r = p.obj_ref(struct.unpack_from('<i', b, vo)[0]); v = r[1] if r else None
        elif ty == 'StructProperty' and ex == 'Vector4': v = list(struct.unpack_from('<4f', b, vo))
        elif ty == 'StructProperty' and ex == 'Vector': v = list(struct.unpack_from('<3f', b, vo))
        elif ty == 'ArrayProperty' and ex == 'ObjectProperty':
            cnt = struct.unpack_from('<i', b, vo)[0]
            v = [(lambda r: r[1] if r else None)(p.obj_ref(struct.unpack_from('<i', b, vo + 4 + 4 * k)[0])) for k in range(cnt)]
        elif ty == 'ArrayProperty': v = 'array<%s>[%d]' % (ex, struct.unpack_from('<i', b, vo)[0])
        else: v = ty
        out[n if ai == 0 else '%s[%d]' % (n, ai)] = v
    return out

if __name__ == '__main__':
    m = sys.argv[1]
    p = CP.Pkg('TheShard/Maps/' + m)
    comps = []
    for e in p.exports:
        if e[3] == 'LandscapeComponent':
            d = read_tags(p, e); d['_name'] = e[4]; comps.append(d)
    land = [read_tags(p, e) for e in p.exports if e[3] in ('Landscape', 'LandscapeProxy', 'LandscapeStreamingProxy')]
    out = os.path.join((P.STG + r'\LandscapeExtract'), m + '_components.json')
    json.dump({'components': comps, 'landscape': land}, open(out, 'w'), indent=1, default=str)
    print('componentes:', len(comps))
    print('ejemplo:', json.dumps(comps[0], default=str)[:900])
    print('landscape:', json.dumps(land, default=str)[:700])

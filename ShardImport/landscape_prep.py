"""Prepara la reconstrucción de los datos de editor del terreno de un mapa cocinado.
El juego cocinado no trae lo que el editor necesita del terreno: la fuente de las texturas de alturas/pesos ni las alturas de
colisión (CollisionHeightData). Aquí, a partir de las texturas exportadas por UModel (PNG, sin pérdida):
  - landtex   : cada Texture2D del mapa -> fichero BGRA crudo con toda su cadena de mips (fuente de la textura)
  - landheight: cada LandscapeComponent -> sus alturas (FColor BGRA, ComponentSizeVerts^2) para ULandscapeComponent::InitHeightmapData,
                que reescribe la textura de alturas con fuente y reconstruye la colisión.
Uso: python landscape_prep.py <mapa>   -> Staging\\LandscapeExtract\\<mapa>_jobs.tsv (trabajos que van antes del 'launder' del mapa)"""
import os, sys, struct, json, subprocess
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pkg_patch as PP
import pkgsum as PS

GAME = P.GAME
X = (P.STG + r'\LandscapeExtract')
import pngread   # lector de PNG propio (antes ffmpeg); mismos bytes, comprobado el 21-nov-2026

def object_paths(mappkg):
    f = os.path.join(GAME, mappkg.replace('/', os.sep) + '.umap'); b = open(f, 'rb').read()
    s, ex = PP.exports(b)
    outers = [struct.unpack_from('<i', b, e['entry'] + 8)[0] for e in ex]
    def path(k):
        parts = [ex[k]['name']]; o = outers[k]
        while o > 0: parts.append(ex[o - 1]['name']); o = outers[o - 1]
        parts.reverse()
        return '/Game/%s.%s' % (mappkg, parts[0]) + ('' if len(parts) == 1 else ':' + '.'.join(parts[1:]))
    return {ex[k]['name']: (ex[k]['cls'], path(k)) for k in range(len(ex))}

def png_raw(png):
    w, h, data = pngread.read_bgra(png)
    assert len(data) == w * h * 4
    return w, h, data

def mips(w, h, data):
    out = [data]; cw, ch = w, h; cur = data
    while cw > 1 or ch > 1:
        nw, nh = max(1, cw // 2), max(1, ch // 2); nxt = bytearray(nw * nh * 4)
        for y in range(nh):
            for x in range(nw):
                for c in range(4):
                    s = 0; n = 0
                    for dy in (0, 1):
                        for dx in (0, 1):
                            sx, sy = min(cw - 1, 2 * x + dx), min(ch - 1, 2 * y + dy)
                            s += cur[(sy * cw + sx) * 4 + c]; n += 1
                    nxt[(y * nw + x) * 4 + c] = s // n
        out.append(bytes(nxt)); cur = bytes(nxt); cw, ch = nw, nh
    return out

if __name__ == '__main__':
    m = sys.argv[1]; mappkg = 'TheShard/Maps/' + m
    info = json.load(open(os.path.join(X, m + '_components.json')))
    paths = object_paths(mappkg)
    texdir = os.path.join(X, 'TheShard', 'Maps', m); rawdir = os.path.join(X, m + '_raw'); os.makedirs(rawdir, exist_ok=True)
    jobs = []; ntex = 0
    for name, (cls, p) in sorted(paths.items()):
        if cls != 'Texture2D': continue
        png = os.path.join(texdir, name + '.png')
        if not os.path.exists(png): print('sin png', name); continue
        w, h, data = png_raw(png); chain = mips(w, h, data)
        raw = os.path.join(rawdir, name + '.bgra'); open(raw, 'wb').write(b''.join(chain))
        jobs.append('landtex\t%s\t%s\t%s\t%dx%dx%d' % (raw, p, name, w, h, len(chain))); ntex += 1
    for c in info['components']:
        verts = c['NumSubsections'] * (c['SubsectionSizeQuads'] + 1)
        hm = c['HeightmapTexture']; sb = c['HeightmapScaleBias']
        w, h, data = png_raw(os.path.join(texdir, hm + '.png'))
        ox, oy = int(round(sb[2] * w)), int(round(sb[3] * h))
        rows = b''.join(data[((oy + y) * w + ox) * 4:((oy + y) * w + ox + verts) * 4] for y in range(verts))
        assert len(rows) == verts * verts * 4
        raw = os.path.join(rawdir, c['_name'] + '.heights'); open(raw, 'wb').write(rows)
        jobs.append('landheight\t%s\t%s\t%s\t%d' % (raw, paths[c['_name']][1], c['_name'], verts))
    out = os.path.join(X, m + '_jobs.tsv'); open(out, 'w', encoding='utf-8', newline='\n').write('\n'.join(jobs) + '\n')
    print('texturas:', ntex, '| componentes:', len(info['components']), '->', out)
    print(jobs[0][:200]); print(jobs[-1][:200])

"""Lector de PNG en Python puro (solo biblioteca estándar), para no depender de ffmpeg.

read_bgra(path) -> (ancho, alto, bytes BGRA de 8 bits, filas de arriba abajo), igual que
`ffmpeg -i png -f rawvideo -pix_fmt bgra -`: gris, RGB, paleta, gris+alfa y RGBA, de 1 a 16 bits; sin entrelazado (Adam7 no se usa
en los PNG que exporta UModel). Los canales de 16 bits se reducen a 8 como ffmpeg (redondeando: (v * 255 + 32767) // 65535).
"""
import struct, zlib

def _paeth(a, b, c):
    p = a + b - c; pa = abs(p - a); pb = abs(p - b); pc = abs(p - c)
    return a if pa <= pb and pa <= pc else (b if pb <= pc else c)

def read_bgra(path):
    d = open(path, 'rb').read()
    if d[:8] != b'\x89PNG\r\n\x1a\n': raise ValueError('no es PNG: %s' % path)
    o = 8; idat = []; plte = b''; trns = None
    while o < len(d):
        n, typ = struct.unpack('>I4s', d[o:o + 8]); body = d[o + 8:o + 8 + n]; o += 12 + n
        if typ == b'IHDR': w, h, depth, ctype, _, _, inter = struct.unpack('>IIBBBBB', body)
        elif typ == b'PLTE': plte = body
        elif typ == b'tRNS': trns = body
        elif typ == b'IDAT': idat.append(body)
        elif typ == b'IEND': break
    if inter: raise ValueError('PNG entrelazado no admitido: %s' % path)
    chans = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    bpp = max(1, chans * depth // 8)                         # bytes por píxel para los filtros
    stride = (w * chans * depth + 7) // 8
    raw = zlib.decompress(b''.join(idat))
    out = bytearray(h * stride); prev = bytearray(stride); pos = 0
    for y in range(h):
        f = raw[pos]; line = bytearray(raw[pos + 1:pos + 1 + stride]); pos += 1 + stride
        if f == 1:
            for i in range(bpp, stride): line[i] = (line[i] + line[i - bpp]) & 255
        elif f == 2:
            for i in range(stride): line[i] = (line[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride): line[i] = (line[i] + (((line[i - bpp] if i >= bpp else 0) + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride): line[i] = (line[i] + _paeth(line[i - bpp] if i >= bpp else 0, prev[i], prev[i - bpp] if i >= bpp else 0)) & 255
        elif f != 0: raise ValueError('filtro PNG desconocido %d en %s' % (f, path))
        out[y * stride:(y + 1) * stride] = line; prev = line
    # muestras por píxel
    def samples(row):
        if depth == 8: return list(row)
        if depth == 16: return [((row[i] << 8 | row[i + 1]) * 255 + 32767) // 65535 for i in range(0, len(row), 2)]
        per = 8 // depth; mask = (1 << depth) - 1; vals = []
        for b in row:
            for k in range(per): vals.append((b >> (8 - depth * (k + 1))) & mask)
        vals = vals[:w * chans]
        if ctype == 3: return vals                           # índices de paleta
        return [v * 255 // mask for v in vals]
    bgra = bytearray(w * h * 4)
    alpha_pal = list(trns) if (ctype == 3 and trns) else []
    for y in range(h):
        s = samples(out[y * stride:(y + 1) * stride]); q = y * w * 4
        for x in range(w):
            if ctype == 6: r, g, b, a = s[4 * x:4 * x + 4]
            elif ctype == 2: r, g, b = s[3 * x:3 * x + 3]; a = 255
            elif ctype == 0: r = g = b = s[x]; a = 255
            elif ctype == 4: r = g = b = s[2 * x]; a = s[2 * x + 1]
            else:
                i = s[x]; r, g, b = plte[3 * i:3 * i + 3]; a = alpha_pal[i] if i < len(alpha_pal) else 255
            bgra[q + 4 * x:q + 4 * x + 4] = bytes((b, g, r, a))
    return w, h, bytes(bgra)

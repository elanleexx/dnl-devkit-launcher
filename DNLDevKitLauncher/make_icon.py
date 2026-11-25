"""Dibuja el icono del launcher (build\\launcher.ico): disco dorado eclipsado por la noche, con aro dorado; el mismo emblema
que dibuja la ventana. Sin imágenes externas. Uso: python make_icon.py"""
import math, os, struct, zlib
HERE = os.path.dirname(os.path.abspath(__file__))

PALE, GOLD_HI, GOLD_LO, NIGHT = (0xFB, 0xEC, 0xC2), (0xF3, 0xDA, 0x9C), (0x8A, 0x68, 0x30), (0x0B, 0x16, 0x1E)

def lerp(a, b, t): return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))

def sample(x, y):
    """Color RGBA en coordenadas 0..1 (sin antialias; se suaviza con supermuestreo)."""
    cx = cy = .5; R = .47
    d = math.hypot(x - cx, y - cy)
    if d > R: return (0, 0, 0, 0)
    ring = R * .11
    if d > R - ring:                                             # aro dorado con brillo arriba
        t = (y - (cy - R)) / (2 * R)
        return lerp(GOLD_HI, GOLD_LO, t * .8) + (255,)
    # disco interior: dorado con luz arriba a la derecha, tapado por la noche desplazada a la izquierda
    Ri = R - ring
    dx, dy = x - (cx - Ri * .5), y - (cy - Ri * .08)
    if math.hypot(dx, dy) < Ri * .82:
        return NIGHT + (255,)
    lx, ly = cx + Ri * .35, cy - Ri * .3
    t = min(1, math.hypot(x - lx, y - ly) / (Ri * 1.3))
    return lerp(PALE, GOLD_LO, t) + (255,)

def render(size, ss):
    rows = []
    for py in range(size):
        row = bytearray([0])                                     # filtro PNG «None»
        for px in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    r, g, b, a = sample((px + (sx + .5) / ss) / size, (py + (sy + .5) / ss) / size)
                    acc[0] += r * a; acc[1] += g * a; acc[2] += b * a; acc[3] += a
            n = ss * ss; a = acc[3] / n
            if a > 0: row += bytes((int(acc[0] / acc[3] + .5), int(acc[1] / acc[3] + .5), int(acc[2] / acc[3] + .5), int(a + .5)))
            else: row += b'\0\0\0\0'
        rows.append(bytes(row))
    return rows

def png(size, rows):
    def chunk(tag, data): return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b''))

def dib(size, rows):
    """Entrada clásica del .ico (BMP de 32 bits, abajo arriba, más máscara AND vacía): la leen bien Windows y .NET."""
    hdr = struct.pack('<IiiHHIIiiII', 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    px = bytearray()
    for r in reversed(rows):                                     # cada fila empieza con el byte de filtro PNG
        for i in range(1, len(r), 4): px += bytes((r[i + 2], r[i + 1], r[i], r[i + 3]))
    mask = b'\0' * (((size + 31) // 32) * 4 * size)
    return hdr + bytes(px) + mask

def main():
    sizes = [(16, 8), (24, 8), (32, 6), (48, 5), (64, 4), (128, 3), (256, 2)]
    imgs = []
    for s, ss in sizes:
        rows = render(s, ss)
        imgs.append((s, png(s, rows) if s >= 256 else dib(s, rows)))
    out = os.path.join(HERE, 'build'); os.makedirs(out, exist_ok=True)
    head = struct.pack('<HHH', 0, 1, len(imgs)); off = 6 + 16 * len(imgs); dirs = b''; data = b''
    for s, d in imgs:
        dirs += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(d), off + len(data)); data += d
    p = os.path.join(out, 'launcher.ico')
    open(p, 'wb').write(head + dirs + data)
    print('launcher.ico: %d tamaños, %d bytes' % (len(imgs), os.path.getsize(p)))

if __name__ == '__main__':
    main()

"""Cubemaps de TheShard -> DDS de cubo sin comprimir, que el importador de texturas de UE 4.5 acepta (TextureCube).
UModel exporta cada TextureCube como 6 caras (Side_0..5 = +X,-X,+Y,-Y,+Z,-Z, el mismo orden que DDS):
  .png (8 bits)  -> DDS A8R8G8B8 (pngread decodifica el PNG a BGRA)
  .hdr (RGBE)    -> DDS A16B16G16R16F (FourCC 113), conserva el rango HDR
Uso: python make_cubemaps.py <ruta_paquete> ...   Salida: Staging\\ShardPipeline\\cubemaps\\<ruta>.dds"""
import os, sys, struct, subprocess, math, glob
import dnlpaths as P

UMODEL = P.UMODEL
import pngread   # lector de PNG propio (antes ffmpeg); mismos bytes, comprobado el 21-nov-2026
GAME = P.GAME
OUT = (P.ST + r'\cubemaps')

def dds_header(w, h, fmt):
    if fmt == 'bgra8':
        pf = struct.pack('<IIIIIIII', 32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
        pitch = w * 4
    else:                                           # rgba16f
        pf = struct.pack('<IIIIIIII', 32, 0x4, 113, 0, 0, 0, 0, 0)
        pitch = w * 8
    hdr = struct.pack('<IIIIIII', 124, 0x1 | 0x2 | 0x4 | 0x8 | 0x1000, h, w, pitch, 0, 1) + b'\0' * 44 + pf
    hdr += struct.pack('<IIIII', 0x8 | 0x1000, 0x200 | 0xFC00, 0, 0, 0)   # COMPLEX|TEXTURE, CUBEMAP + 6 caras
    assert len(hdr) == 124
    return b'DDS ' + hdr

def read_png_bgra(path):
    w, h, data = pngread.read_bgra(path)
    assert len(data) == w * h * 4, (path, len(data))
    return w, h, data

def png_size(path):
    b = open(path, 'rb').read(24); return struct.unpack('>II', b[16:24])

def read_hdr_half(path):
    d = open(path, 'rb').read(); o = 0; lines = []
    while True:
        e = d.index(b'\n', o); line = d[o:e]; o = e + 1
        if line.startswith(b'-Y') or line.startswith(b'+Y'): break
    parts = line.split(); assert parts[0] == b'-Y' and parts[2] == b'+X', line
    h, w = int(parts[1]), int(parts[3])
    px = d[o:]
    if len(px) != w * h * 4: raise ValueError('HDR comprimido (RLE) no soportado: %s' % path)
    out = bytearray(w * h * 8)
    for i in range(w * h):
        r, g, b, e = px[4 * i:4 * i + 4]
        f = math.ldexp(1.0, e - 136) if e else 0.0
        struct.pack_into('<eeee', out, 8 * i, r * f, g * f, b * f, 1.0)
    return w, h, bytes(out)

def build(pkg):
    tmp = os.path.join(OUT, '_faces')
    subprocess.run([UMODEL, '-path=' + GAME, '-game=ue4.5', '-export', '-png', '-out=' + tmp, pkg], capture_output=True, check=True)
    fdir = os.path.join(tmp, pkg.replace('/', os.sep))
    faces = [glob.glob(os.path.join(fdir, 'Side_%d.*' % k))[0] for k in range(6)]
    hdr = faces[0].endswith('.hdr')
    data = []; size = None
    for f in faces:
        w, h, px = read_hdr_half(f) if hdr else read_png_bgra(f)
        assert w == h and (size is None or size == w); size = w; data.append(px)
    dst = os.path.join(OUT, pkg.replace('/', os.sep) + '.dds'); os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, 'wb') as fo:
        fo.write(dds_header(size, size, 'rgba16f' if hdr else 'bgra8'))
        for px in data: fo.write(px)
    print('%s -> %s (%dx%d x6, %s)' % (pkg, dst, size, size, 'RGBA16F' if hdr else 'BGRA8'))
    return dst

if __name__ == '__main__':
    for p in sys.argv[1:]: build(p)

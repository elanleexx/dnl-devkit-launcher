"""Lista los .pskx de TheShard que en realidad son mallas esqueléticas (tienen huesos en REFSKELT).
UModel usa .pskx también para mallas esqueléticas grandes; shard_pipeline.py los trataba como estáticas."""
import struct, glob, os, sys
import dnlpaths as P
ROOT = (P.EXT + r'\TheShard')

def bones(p):
    b = open(p, 'rb').read(); o = 0
    while o + 32 <= len(b):
        cid = b[o:o + 20].split(b'\0')[0].decode('latin1'); tf, ds, dc = struct.unpack_from('<iii', b, o + 20)
        if cid == 'REFSKELT': return dc
        o += 32 + ds * dc
    return 0

def skeletal_pskx():
    return sorted(p for p in glob.glob(os.path.join(ROOT, '**', '*.pskx'), recursive=True) if bones(p) > 0)

if __name__ == '__main__':
    lst = skeletal_pskx()
    print('pskx esqueléticos:', len(lst))
    for p in lst: print(bones(p), os.path.relpath(p, ROOT))

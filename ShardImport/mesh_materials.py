"""Materiales por ranura de cada malla importada de TheShard, leídos del paquete cocinado del juego:
  StaticMesh   -> Materials (ArrayProperty de ObjectProperty)
  SkeletalMesh -> Materials (ArrayProperty de StructProperty SkeletalMaterial { MaterialInterface })
Salida: Staging\\ShardPipeline\\mesh_materials.tsv   (ruta_malla \t clase \t mat0|mat1|...  con '-' para ranura vacía)"""
import os, sys, struct, glob, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
from concurrent.futures import ThreadPoolExecutor

DEV = (P.DEV + r'\TheShard')
OUT = (P.ST + r'\mesh_materials.tsv')

def ref_path(p, idx):
    r = p.obj_ref(idx)
    if not r: return '-'
    if r[0] == 'import':
        parts = r[1].split('.')            # "/Game/Ruta/Paquete.Objeto"
        return parts[0] + '.' + parts[-1]
    return '/Game/' + p.pkg + '.' + r[1]

EXTR = P.EXT

def psk_mats(pkg):
    """Nombres de material (chunk MATT0000) del psk/pskx exportado por UModel: es el orden de las ranuras de la malla importada."""
    base = os.path.join(EXTR, pkg.replace('/', os.sep))
    for ext in ('.psk', '.pskx'):
        if not os.path.exists(base + ext): continue
        d = open(base + ext, 'rb').read(); o = 0
        while o + 32 <= len(d):
            cid = d[o:o + 20].split(b'\0')[0].decode('latin1'); ds, dc = struct.unpack_from('<ii', d, o + 24); o += 32
            if cid == 'MATT0000': return [d[o + 88 * k:o + 88 * k + 64].split(b'\0')[0].decode('latin1') for k in range(dc)]
            o += ds * dc
    return None

def mesh_mats(pkg):
    p = CP.Pkg(pkg)
    nm = pkg.split('/')[-1]
    main = [e for e in p.exports if e[4] == nm and e[3] in ('StaticMesh', 'SkeletalMesh')]
    if not main: return None
    e = main[0]; tags, o = p.tags(e[1], e[2])
    if e[3] == 'SkeletalMesh' and not any(t[0] == 'Materials' for t in tags):
        # USkeletalMesh::Serialize nativo tras las etiquetas: [bHasGuid int32 (+FGuid)] FStripDataFlags(2) ImportedBounds(28)
        # TArray<FSkeletalMaterial> = count, count x (int32 objref, uint32 bEnableShadowCasting)
        hasguid, = struct.unpack_from('<i', p.b, o); o += 4 + (16 if hasguid else 0)
        o += 2 + 28
        cnt, = struct.unpack_from('<i', p.b, o); o += 4
        if not (0 <= cnt < 256): return e[3], []
        mats = [ref_path(p, struct.unpack_from('<i', p.b, o + 8 * k)[0]) for k in range(cnt)]
        return e[3], mats
    for (n, ty, extra, sz, ai, vo) in tags:
        if n != 'Materials' or ty != 'ArrayProperty': continue
        cnt, = struct.unpack_from('<i', p.b, vo); o = vo + 4; mats = []
        if extra == 'ObjectProperty':
            for k in range(cnt): mats.append(ref_path(p, struct.unpack_from('<i', p.b, o + 4 * k)[0]))
        else:                                  # StructProperty SkeletalMaterial: elementos etiquetados
            for k in range(cnt):
                sub, o2 = p.tags(o, vo + sz - o); mat = '-'
                for (sn, sty, sx, ssz, sai, svo) in sub:
                    if sn == 'MaterialInterface': mat = ref_path(p, struct.unpack_from('<i', p.b, svo)[0])
                mats.append(mat); o = o2
        return e[3], mats
    return e[3], []

if __name__ == '__main__':
    meshes = []
    for f in glob.glob(os.path.join(DEV, '**', '*.uasset'), recursive=True):
        rel = 'TheShard/' + os.path.relpath(f, DEV)[:-7].replace(os.sep, '/')
        meshes.append(rel)
    def one(rel):
        try: return rel, mesh_mats(rel)
        except Exception as ex: return rel, None
    rows = []
    with ThreadPoolExecutor(8) as ex:
        for rel, r in ex.map(one, meshes):
            if r: rows.append((rel, r[0], r[1]))
    c = collections.Counter(cls for _, cls, _ in rows)
    print('mallas con materiales leídos:', len(rows), dict(c), '| ranuras:', sum(len(m) for _, _, m in rows))
    # ranuras en el orden del psk (= orden de la malla importada), cada nombre emparejado con el material cocinado del mismo nombre
    slotnames = {}
    for l in open(os.path.join(os.path.dirname(OUT), 'psk_slot_names.tsv'), encoding='utf-8'):
        k, v = l.rstrip('\n').split('\t'); slotnames[k] = v.split('|')
    out = []; stats = collections.Counter()
    for rel, cls, mats in sorted(rows):
        pm = slotnames.get(rel)                      # nombres reales por sección (psk_slot_names.py)
        if pm is not None and len(pm) != len(psk_mats(rel) or []): stats['nº de secciones distinto al psk importado'] += 1
        if pm is None or not mats: stats['sin psk o sin materiales'] += 1; continue
        byname = {m.split('.')[-1].lower(): m for m in mats if m != '-'}
        slots = []
        for k, n in enumerate(pm):
            m = byname.get(n.lower())
            if m is None: m = mats[k] if k < len(mats) else '-'; stats['ranura por índice'] += 1
            else: stats['ranura por nombre'] += 1
            slots.append(m)
        if len(pm) != len(mats): stats['nº de ranuras psk != cocinado'] += 1
        out.append((rel, cls, slots))
    with open(OUT, 'w', encoding='utf-8') as f:
        for rel, cls, slots in out: f.write('/Game/%s\t%s\t%s\n' % (rel, cls, '|'.join(slots)))
    print('filas escritas:', len(out), dict(stats))

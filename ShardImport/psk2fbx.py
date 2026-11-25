"""Conversor PSK/PSKX/PSA (exportados por UModel desde el juego final) -> FBX, para importar en el DevKit (UE 4.5).
Se ejecuta dentro de Blender (probado con Blender 5.2 portable en D:\\):
  blender -b --factory-startup -P psk2fbx.py -- <modo> <args...>
Modos:
  static   <in.pskx> <out.fbx>                          malla estática
  skeletal <in.psk>  <out.fbx>                          malla esquelética + esqueleto
  anims    <in.psk>  <out_dir> <a.psa> [b.psa ...]      un FBX por animación (solo esqueleto + acción), nombre = nombre de la secuencia
  render   <in.psk|pskx> <out.png> [anim.psa frame]     imagen de control (para revisar geometría/pose sin abrir Blender)
Convenciones:
  - UE es levógiro (X adelante, Y derecha, Z arriba); Blender dextrógiro: al leer se refleja Y (x,-y,z) y las rotaciones en
    consecuencia (w,-x,y,-z); el importador FBX de UE vuelve a reflejar Y, así que el viaje de ida y vuelta es exacto.
  - Las caras se invierten al reflejar (para que la normal siga hacia fuera).
  - En PSK/PSA los cuaterniones de los huesos no raíz están conjugados (convención ActorX/UModel).
  - Escena con 1 unidad = 1 cm (scale_length 0.01): el FBX lleva UnitScaleFactor=1 y UE importa 1:1.
  - La orientación original de cada hueso se conserva (EditBone.matrix = matriz original) y el exportador usa
    primary_bone_axis='Y', secondary='X' (sin corrección), así que los ejes de hueso en UE son los del juego.
"""
import bpy, struct, sys, os, math
from mathutils import Matrix, Quaternion, Vector

def read_chunks(path):
    b = open(path, 'rb').read(); o = 0; out = {}
    while o + 32 <= len(b):
        cid = b[o:o + 20].split(b'\0')[0].decode('latin1')
        tf, ds, dc = struct.unpack_from('<iii', b, o + 20)
        out[cid] = (ds, dc, b[o + 32:o + 32 + ds * dc]); o += 32 + ds * dc
    return out

def cstr(bb): return bb.split(b'\0')[0].decode('latin1')

def conv_pos(x, y, z): return Vector((x, -y, z))
def conv_quat(x, y, z, w): return Quaternion((w, -x, y, -z))

def read_psk(path):
    ch = read_chunks(path)
    ds, dc, d = ch['PNTS0000']; pts = [conv_pos(*struct.unpack_from('<3f', d, i * 12)) for i in range(dc)]
    ds, dc, d = ch['VTXW0000']
    wedges = []
    for i in range(dc):
        if len(pts) > 65536: pidx, u, v, mat = struct.unpack_from('<IffB', d, i * 16)
        else: pidx, _, u, v, mat = struct.unpack_from('<HHffB', d, i * 16)
        wedges.append((pidx, u, v, mat))
    faces = []
    if 'FACE3200' in ch:
        ds, dc, d = ch['FACE3200']
        for i in range(dc): a, b_, c, mat, aux, sg = struct.unpack_from('<IIIBBI', d, i * 18); faces.append((a, b_, c, mat, sg))
    else:
        ds, dc, d = ch['FACE0000']
        for i in range(dc): a, b_, c, mat, aux, sg = struct.unpack_from('<HHHBBI', d, i * 12); faces.append((a, b_, c, mat, sg))
    ds, dc, d = ch['MATT0000']; mats = [cstr(d[i * 88:i * 88 + 64]) for i in range(dc)]
    bones = []
    if 'REFSKELT' in ch:
        ds, dc, d = ch['REFSKELT']
        for i in range(dc):
            o = i * 120
            name = cstr(d[o:o + 64]); flags, nch, parent = struct.unpack_from('<Iii', d, o + 64)
            qx, qy, qz, qw, px, py, pz = struct.unpack_from('<7f', d, o + 76)
            q = Quaternion((qw, qx, qy, qz))
            if i > 0: q = q.conjugated()                      # convención ActorX: huesos no raíz conjugados
            q = conv_quat(q.x, q.y, q.z, q.w); q.normalize()
            bones.append((name, parent, conv_pos(px, py, pz), q))
    weights = []
    if 'RAWWEIGHTS' in ch:
        ds, dc, d = ch['RAWWEIGHTS']
        weights = [struct.unpack_from('<fii', d, i * 12) for i in range(dc)]
    extra = []
    for k in range(8):
        key = 'EXTRAUVS%d' % k
        if key in ch:
            ds, dc, d = ch[key]; extra.append([struct.unpack_from('<2f', d, i * 8) for i in range(dc)])
    colors = None
    if 'VERTEXCOLOR' in ch:
        ds, dc, d = ch['VERTEXCOLOR']; colors = [struct.unpack_from('<4B', d, i * 4) for i in range(dc)]
    return dict(pts=pts, wedges=wedges, faces=faces, mats=mats, bones=bones, weights=weights, extra=extra, colors=colors)

def read_psa(path):
    ch = read_chunks(path)
    ds, dc, d = ch['BONENAMES']; names = [cstr(d[i * 120:i * 120 + 64]) for i in range(dc)]
    ds, dc, d = ch['ANIMINFO']
    seqs = []
    for i in range(dc):
        o = i * 168
        name = cstr(d[o:o + 64]); total_bones, root_inc, kcs, kq, kred, ttime, rate, startb, first, nframes = struct.unpack_from('<iiiiffiiii', d, o + 128)
        seqs.append(dict(name=name, rate=rate, first=first, frames=nframes, bones=total_bones))
    ds, dc, d = ch['ANIMKEYS']; keys = [struct.unpack_from('<8f', d, i * 32) for i in range(dc)]
    return names, seqs, keys

def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = 'METRIC'; sc.unit_settings.scale_length = 0.01   # 1 unidad = 1 cm
    return sc

def local_matrix(pos, quat): return Matrix.Translation(pos) @ quat.to_matrix().to_4x4()

def build_armature(name, bones):
    arm_data = bpy.data.armatures.new(name + '_Armature')
    arm = bpy.data.objects.new(name, arm_data)   # el objeto armadura se llama como la malla (raíz del FBX)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='EDIT')
    world = []
    for i, (bn, parent, pos, q) in enumerate(bones):
        m = local_matrix(pos, q)
        if i > 0 and parent >= 0 and parent != i: m = world[parent] @ m
        world.append(m)
    ebs = []
    for i, (bn, parent, pos, q) in enumerate(bones):
        eb = arm_data.edit_bones.new(bn)
        length = 3.0
        for j, (cn, cp, cpos, cq) in enumerate(bones):
            if cp == i and j != i: length = max(length, cpos.length); break
        eb.head = (0, 0, 0); eb.tail = (0, length, 0)
        eb.matrix = world[i]                                   # conserva la orientación original del hueso
        ebs.append(eb)
    for i, (bn, parent, pos, q) in enumerate(bones):
        if i > 0 and 0 <= parent < len(ebs) and parent != i: ebs[i].parent = ebs[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    return arm, world

def build_mesh(name, psk, arm=None):
    pts, wedges, faces = psk['pts'], psk['wedges'], psk['faces']
    me = bpy.data.meshes.new(name)
    # caras invertidas (la reflexión invierte el orden)
    polys = [(wedges[a][0], wedges[c][0], wedges[b][0]) for (a, b, c, mat, sg) in faces]
    me.from_pydata([tuple(p) for p in pts], [], polys)
    me.update()
    for mn in psk['mats']:
        mat = bpy.data.materials.get(mn) or bpy.data.materials.new(mn); me.materials.append(mat)
    for poly, f in zip(me.polygons, faces): poly.material_index = f[3]; poly.use_smooth = True
    order = [(a, c, b) for (a, b, c, mat, sg) in faces]           # wedges por esquina, en el orden de las caras creadas
    uvl = me.uv_layers.new(name='UVMap')
    for li, loop in enumerate(me.loops):
        w = wedges[order[li // 3][li % 3]]; uvl.data[li].uv = (w[1], 1.0 - w[2])
    for k, extra in enumerate(psk['extra']):
        l2 = me.uv_layers.new(name='UVMap%d' % (k + 1))
        for li in range(len(me.loops)):
            u, v = extra[order[li // 3][li % 3]]; l2.data[li].uv = (u, 1.0 - v)
    if psk['colors']:
        ca = me.color_attributes.new(name='Col', type='BYTE_COLOR', domain='CORNER')
        for li in range(len(me.loops)):
            b_, g, r, a = psk['colors'][order[li // 3][li % 3]]; ca.data[li].color = (r / 255, g / 255, b_ / 255, a / 255)
    me.validate(); me.update()
    ob = bpy.data.objects.new(name + ('_Mesh' if arm else ''), me)
    bpy.context.scene.collection.objects.link(ob)
    if arm:
        for bn, *_ in psk['bones']: ob.vertex_groups.new(name=bn)
        for wgt, pidx, bidx in psk['weights']:
            if 0 <= bidx < len(psk['bones']): ob.vertex_groups[bidx].add([pidx], wgt, 'ADD')
        ob.parent = arm
        mod = ob.modifiers.new('Armature', 'ARMATURE'); mod.object = arm
    return ob

_patched = False
def patch_fbx_exporter():
    """El exportador FBX de Blender escribe el objeto armadura como nodo con atributo 'Null'. El importador FBX de UE 4.5 trata
    los nodos Null como huesos, así que el esqueleto ganaría una raíz extra (el objeto armadura). Se quita ese atributo (y su
    conexión): el nodo queda sin atributo, UE no lo considera hueso y la raíz del esqueleto es la raíz real del juego."""
    import io_scene_fbx.export_fbx_bin as efb
    if getattr(efb.fbx_data_from_scene, '_dnl_patched', False): return     # idempotente aunque Blender recargue el módulo
    orig = efb.fbx_data_from_scene
    def patched(scene, depsgraph, settings):
        sd = orig(scene, depsgraph, settings)
        for ob in [o for o in list(sd.data_empties.keys()) if o.type == 'ARMATURE']:
            uid = efb.get_fbx_uuid_from_key(sd.data_empties[ob])
            sd.connections[:] = [c for c in sd.connections if c[1] != uid]
            del sd.data_empties[ob]
        return sd
    patched._dnl_patched = True
    efb.fbx_data_from_scene = patched

def convert_textures(pairs):
    """DDS (DXT1/DXT5/ATI2) -> PNG sin compresión: el importador de texturas de UE 4.5 no acepta DDS comprimidos."""
    n = 0
    for src, dst in pairs:
        try:
            img = bpy.data.images.load(src, check_existing=False)
            img.colorspace_settings.name = 'Non-Color'                 # copiar los valores tal cual, sin transformar color
            os.makedirs(os.path.dirname(dst) or '.', exist_ok=True)
            img.filepath_raw = dst; img.file_format = 'PNG'; img.save()
            bpy.data.images.remove(img); n += 1
        except Exception as e:
            print('TEXFAIL', src, e)
    return n

def export_fbx(path, objects, anim=False):
    patch_fbx_exporter()
    bpy.ops.object.select_all(action='DESELECT')
    for o in objects: o.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS',
                             object_types={'ARMATURE', 'MESH'}, use_mesh_modifiers=False, mesh_smooth_type='FACE',
                             add_leaf_bones=False, primary_bone_axis='Y', secondary_bone_axis='X', armature_nodetype='NULL',
                             bake_anim=anim, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, use_armature_deform_only=False)

def apply_psa_action(arm, psk_bones, psa_path, rest_world):
    names, seqs, keys = read_psa(psa_path)
    seq = seqs[0]; nb = len(names); fr = seq['frames']
    act = bpy.data.actions.new(seq['name']); arm.animation_data_create(); arm.animation_data.action = act
    bindex = {n.lower(): i for i, (n, *_r) in enumerate(psk_bones)}
    rest_local = [local_matrix(p, q) for (_n, _p, p, q) in psk_bones]
    sc = bpy.context.scene; sc.render.fps = max(1, int(round(seq['rate']))) if seq['rate'] > 0 else 30
    sc.frame_start = 0; sc.frame_end = max(0, fr - 1)
    for f in range(fr):
        for t in range(nb):
            bi = bindex.get(names[t].lower())
            if bi is None: continue
            px, py, pz, qx, qy, qz, qw, _time = keys[(seq['first'] + f) * nb + t]
            q = Quaternion((qw, qx, qy, qz))
            if bi > 0: q = q.conjugated()
            q = conv_quat(q.x, q.y, q.z, q.w); q.normalize()
            anim_local = local_matrix(conv_pos(px, py, pz), q)
            basis = rest_local[bi].inverted() @ anim_local
            pb = arm.pose.bones[psk_bones[bi][0]]
            loc, rot, _sca = basis.decompose()
            pb.location = loc; pb.rotation_mode = 'QUATERNION'; pb.rotation_quaternion = rot
            pb.keyframe_insert('location', frame=f); pb.keyframe_insert('rotation_quaternion', frame=f)
    return act, seq

def render_check(out_png, objs):
    sc = bpy.context.scene
    import mathutils
    mins = Vector((1e9, 1e9, 1e9)); maxs = Vector((-1e9, -1e9, -1e9))
    bpy.context.view_layer.update()
    for o in objs:
        if o.type != 'MESH': continue
        dg = bpy.context.evaluated_depsgraph_get(); ev = o.evaluated_get(dg)
        for v in ev.to_mesh().vertices:
            w = o.matrix_world @ v.co; mins = Vector(map(min, mins, w)); maxs = Vector(map(max, maxs, w))
    c = (mins + maxs) / 2; size = (maxs - mins).length
    cam_data = bpy.data.cameras.new('cam'); cam = bpy.data.objects.new('cam', cam_data); sc.collection.objects.link(cam)
    cam.location = c + Vector((size * 0.9, -size * 0.9, size * 0.5))
    cam.rotation_euler = (c - cam.location).to_track_quat('-Z', 'Y').to_euler()
    cam_data.clip_end = size * 10; cam_data.clip_start = size / 1000
    sc.camera = cam
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); sc.collection.objects.link(sun); sun.rotation_euler = (0.8, 0.2, 0.6)
    sc.render.engine = 'BLENDER_WORKBENCH'; sc.display.shading.show_backface_culling = True
    sc.render.resolution_x = 900; sc.render.resolution_y = 700; sc.render.filepath = out_png
    bpy.ops.render.render(write_still=True)
    print('BOUNDS_CM', tuple(round(x, 1) for x in mins), tuple(round(x, 1) for x in maxs))

def main():
    argv = sys.argv[sys.argv.index('--') + 1:]
    mode = argv[0]
    reset_scene()
    if mode == 'static':
        psk = read_psk(argv[1]); name = os.path.splitext(os.path.basename(argv[1]))[0]
        ob = build_mesh(name, psk); export_fbx(argv[2], [ob]); print('OK static', name, len(psk['pts']), 'pts')
    elif mode == 'skeletal':
        psk = read_psk(argv[1]); name = os.path.splitext(os.path.basename(argv[1]))[0]
        arm, world = build_armature(name, psk['bones']); ob = build_mesh(name, psk, arm)
        export_fbx(argv[2], [arm, ob]); print('OK skeletal', name, len(psk['bones']), 'bones')
    elif mode == 'anims':
        psk = read_psk(argv[1]); name = os.path.splitext(os.path.basename(argv[1]))[0]
        arm, world = build_armature(name, psk['bones'])
        n = 0
        for pa in argv[3:]:
            act, seq = apply_psa_action(arm, psk['bones'], pa, world)
            export_fbx(os.path.join(argv[2], seq['name'] + '.fbx'), [arm], anim=True); n += 1
            arm.animation_data.action = None; bpy.data.actions.remove(act)
        print('OK anims', name, n)
    elif mode == 'batch':         # batch <lista.tsv>: líneas "static\tin\tout", "skeletal\tin\tout", "anims\tpsk\toutdir\ta.psa|b.psa"
        ok = fail = 0
        for line in open(argv[1], encoding='utf-8'):
            f = line.rstrip('\n').split('\t')
            if len(f) < 3: continue
            try:
                reset_scene()
                if f[0] == 'static':
                    if os.path.exists(f[2]): ok += 1; continue
                    psk = read_psk(f[1]); ob = build_mesh(os.path.splitext(os.path.basename(f[1]))[0], psk); export_fbx(f[2], [ob])
                elif f[0] == 'skeletal':
                    if os.path.exists(f[2]): ok += 1; continue
                    psk = read_psk(f[1]); name = os.path.splitext(os.path.basename(f[1]))[0]
                    arm, world = build_armature(name, psk['bones']); ob = build_mesh(name, psk, arm); export_fbx(f[2], [arm, ob])
                elif f[0] == 'anims':
                    psk = read_psk(f[1]); name = os.path.splitext(os.path.basename(f[1]))[0]
                    arm, world = build_armature(name, psk['bones'])
                    for pa in f[3].split('|'):
                        out = os.path.join(f[2], os.path.splitext(os.path.basename(pa))[0] + '.fbx')
                        if os.path.exists(out): continue
                        act, seq = apply_psa_action(arm, psk['bones'], pa, world)
                        export_fbx(os.path.join(f[2], seq['name'] + '.fbx'), [arm], anim=True)
                        arm.animation_data.action = None; bpy.data.actions.remove(act)
                ok += 1; print('ITEM_OK', f[0], f[1], flush=True)
            except Exception as e:
                fail += 1; print('ITEM_FAIL', f[0], f[1], repr(e), flush=True)
        print('OK batch', ok, 'fallos', fail)
    elif mode == 'textures':      # textures <lista.tsv con origen\tdestino>
        pairs = [l.rstrip('\n').split('\t') for l in open(argv[1], encoding='utf-8') if '\t' in l]
        print('OK textures', convert_textures(pairs), 'de', len(pairs))
    elif mode == 'render':
        psk = read_psk(argv[1]); name = os.path.splitext(os.path.basename(argv[1]))[0]
        objs = []
        if psk['bones'] and argv[1].lower().endswith('.psk'):
            arm, world = build_armature(name, psk['bones']); ob = build_mesh(name, psk, arm); objs = [arm, ob]
            if len(argv) > 3:
                act, seq = apply_psa_action(arm, psk['bones'], argv[3], world); bpy.context.scene.frame_set(int(argv[4]) if len(argv) > 4 else 0)
        else:
            objs = [build_mesh(name, psk)]
        render_check(argv[2], objs)

main()

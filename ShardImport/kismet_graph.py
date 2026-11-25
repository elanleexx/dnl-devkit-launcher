"""Reconstruye los grafos K2 de un Blueprint del juego a partir de su bytecode (UE 4.5) y escribe una especificación que el
importador (bpprep con «spec:<fichero>») convierte en nodos reales antes de compilar.

Modelo de compilación de 4.5 que se deshace aquí:
  - cada nodo ejecutable es un bloque: [nodos puros que lo alimentan] + [su operación] + salto (goto / pop / ...);
  - Branch:  [puros] if not (c) goto F ; goto T      (o «pop if not (c)» si «else» no está conectado)
  - Sequence: push B ; goto A      (salidas then 0 = A, then 1 = B, ...)
  - DynamicCast: As = Cast<C>(o) ; Success = prim71(As) ; if not/pop if not (Success) ; goto T
  - llamadas latentes (Delay...): la LatentActionInfo lleva el punto de reanudación (@N) = salida «then» (Completed)
  - eventos: una función stub copia los parámetros a K2Node_Event_<p> y llama a ExecuteUbergraph(N) -> N = salida del evento
  - temporales CallFunc_<F>_<pin>, K2Node_Event_<p>, K2Node_DynamicCast_As<C>... = pines de salida de nodos.

Uso:
  python kismet_graph.py sigs <paquete> ...        -> trabajos funcsig (firmas que hacen falta)
  python kismet_graph.py spec <paquete> [salida]   -> especificación (necesita funcsig.tsv del editor)
"""
import os, sys, struct, re, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP, pkg_patch as PP, kismet_decode as KD

ST = P.ST
SIGFILE = (P.DEVKIT + r'\Game\Saved\ShardImport\funcsig.tsv')
CPF_PARM, CPF_OUT, CPF_RET, CPF_REF, CPF_CONST = 0x80, 0x100, 0x400, 0x8000000, 0x2
FUNC_PURE, FUNC_STATIC, FUNC_LATENT = 0x10000000, 0x2000, 0
CONTROL = {'Jump', 'JumpIfNot', 'PopExecutionFlow', 'PopExecutionFlowIfNot', 'PushExecutionFlow', 'Return', 'EndOfScript',
           'ComputedJump', 'Tracepoint', 'WireTracepoint'}


NATIVE_MEMBER_CLASS = {'CharacterMovement': '/Script/Engine.CharacterMovementComponent', 'Mesh': '/Script/Engine.SkeletalMeshComponent',
                       'CapsuleComponent': '/Script/Engine.CapsuleComponent', 'RootComponent': '/Script/Engine.SceneComponent'}
TEMP_NAMES = ('CallFunc_', 'K2Node_', 'Temp_')      # temporales del compilador (no son variables locales del usuario)
sys.setrecursionlimit(20000)


class Unsupported(Exception):
    pass


class PendingTemp(Exception):
    """Temporal cuyo nodo productor aún no se ha recorrido (bucles y ramas): la conexión se resuelve al acabar el grafo."""


# ---------------------------------------------------------------------------------------------------------------- paquete
def objinfo(o):
    """('obj', idx, ('import'|'export', ruta|nombre, clase)) -> (tipo, ruta/nombre, clase)"""
    if not o or o[0] != 'obj' or not o[2]: return (None, None, None)
    return o[2]


def short(path):
    if path is None: return None
    for sep in (':', '.'):
        if sep in path: path = path.rsplit(sep, 1)[1]
    return path


class BP:
    def __init__(self, pkg, root=None):
        self.pkg = pkg; self.p = p = CP.Pkg(pkg, root) if root else CP.Pkg(pkg); self.s, self.ex = PP.exports(p.b)
        self.outers = [struct.unpack_from('<i', p.b, e['entry'] + 8)[0] for e in self.ex]
        gen = [k for k, e in enumerate(self.ex) if e['cls'].endswith('BlueprintGeneratedClass')]
        self.gen = gen[0] + 1
        self.name = self.ex[gen[0]]['name']                       # X_C
        self.classpath = '/Game/%s.%s' % (pkg, self.name)
        self.funcs = {}; self.props = {}
        for k, e in enumerate(self.ex):
            if e['cls'] == 'Function' and self.outers[k] == self.gen:
                b = p.b[e['off']:e['off'] + e['size']]
                st, info = KD.decode_function(b, p.names, lambda v: p.obj_ref(v))
                sup, = struct.unpack_from('<i', b, 16)
                self.funcs[e['name']] = dict(stmts=st, super=objinfo(('obj', sup, p.obj_ref(sup))) if sup else (None, None, None),
                                             flags=struct.unpack_from('<I', info['trailer'][:4].ljust(4, b'\0'))[0], index=k + 1)
            if e['cls'].endswith('Property'):
                b = p.b[e['off']:e['off'] + e['size']]
                ref = None
                if e['cls'] in ('ObjectProperty', 'ClassProperty', 'StructProperty', 'WeakObjectProperty', 'AssetObjectProperty',
                                'AssetClassProperty', 'InterfaceProperty', 'ArrayProperty', 'ByteProperty'):
                    v, = struct.unpack_from('<i', b, len(b) - (8 if e['cls'] in ('ClassProperty', 'AssetClassProperty') else 4))
                    try: ref = p.obj_ref(v)
                    except Exception: ref = None
                flags, = struct.unpack_from('<Q', b, 20)          # None(8) ?(4) Next(4) ArrayDim(4) PropertyFlags(8)
                owner = self.ex[self.outers[k] - 1]['name'] if self.outers[k] > 0 else None
                self.props[(owner, e['name'])] = dict(cls=e['cls'], ref=ref, flags=flags, member=self.outers[k] == self.gen)

    def prop(self, info, func=None):
        """Datos de una propiedad referenciada por el bytecode (export del paquete) o None (nativa)."""
        kind, name, cls = info
        if kind != 'export': return None
        for key in ((func, name), (self.name, name)):
            if key in self.props: return self.props[key]
        for (o, n), v in self.props.items():
            if n == name: return v
        return None

    def parent_class(self):
        """ParentClass del objeto Blueprint (propiedad etiquetada)."""
        for e in self.ex:
            if e['cls'] in ('Blueprint', 'AnimBlueprint', 'WidgetBlueprint'):
                tags, _ = self.p.tags(e['off'], e['size'])
                for n, ty, extra, sz, ai, vo in tags:
                    if n == 'ParentClass':
                        r = self.p.obj_ref(struct.unpack_from('<i', self.p.b, vo)[0]); return r[1] if r else None
        return None

    def delegate_bindings(self):
        """ComponentDelegateBinding del paquete: función -> (propiedad del componente, propiedad del delegado)."""
        import prop_values as PV
        out = {}
        for e in self.ex:
            if e['cls'] != 'ComponentDelegateBinding': continue
            v, _ = PV.tagged(self.p, e['off'], e['size'])
            for (n, ai), val in v.items():
                if n == 'ComponentDelegateBindings' and val[0] == 'array' and isinstance(val[2], list):
                    for it in val[2]:
                        d = {k[0]: x for k, x in it.items()}
                        fn = d.get('FunctionNameToBind'); cp = d.get('ComponentPropertyName'); dp = d.get('DelegatePropertyName')
                        if fn and cp and dp: out[fn[1]] = (cp[1], dp[1])
        return out

    def member_type(self, name, depth=0):
        """Clase de una variable miembro, buscando también en los Blueprints padre (componentes heredados)."""
        pr = self.props.get((self.name, name))
        if pr and pr['ref']: return pr['ref'][1]
        par = self.parent_class()
        if depth < 8 and par and par.startswith('/Game/'):
            pkg = par[len('/Game/'):].split('.')[0]
            try: return BP(pkg).member_type(name, depth + 1)
            except Exception: return None
        return None


# ---------------------------------------------------------------------------------------------------------------- firmas
def load_sigs():
    sigs = {}
    if not os.path.exists(SIGFILE): return sigs
    cur = None
    for l in open(SIGFILE, encoding='utf-8-sig', errors='replace'):
        c = l.rstrip('\n').split('\t')
        if c[0] == 'FUNC':
            cur = dict(cls=c[1], name=c[2], flags=int(c[3], 16), owner=c[4], params=[]); sigs[(c[1], c[2])] = cur
            sigs.setdefault(('*', c[2]), cur)
        elif c[0] == 'PARM' and cur is not None:
            cur['params'].append(dict(name=c[1], type=c[2].rsplit('.', 1)[-1], flags=int(c[3], 16)))
        elif c[0] == 'MISSING':
            sigs[(c[1], c[2])] = None; cur = None
    return sigs


# ---------------------------------------------------------------------------------------------------------------- spec
class Spec:
    def __init__(self):
        self.lines = []; self.n = 0; self.unsupported = []

    def node(self, gid, cls, x, y):
        self.n += 1; nid = 'n%d' % self.n
        self.lines.append(('N', nid, gid, cls, str(x), str(y))); return nid

    def add(self, *cols): self.lines.append(tuple(str(c) for c in cols))

    def write(self, path):
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            for l in self.lines: f.write('\t'.join(l) + '\n')


def fmt_default(e):
    """Literal del bytecode -> (tipo, texto) para un pin: ('D', texto) valor, ('O', ruta) objeto, None si no es literal."""
    op = e[0]
    if op in ('IntConst', 'ByteConst', 'IntConstByte'): return ('D', str(e[1]))
    if op == 'IntZero': return ('D', '0')
    if op == 'IntOne': return ('D', '1')
    if op == 'FloatConst': return ('D', repr(round(e[1], 6)))
    if op == 'True': return ('D', 'true')
    if op == 'False': return ('D', 'false')
    if op == 'NameConst': return ('D', e[1])
    if op in ('StringConst', 'UnicodeStringConst'): return ('D', e[1])
    if op == 'VectorConst': return ('D', '%s,%s,%s' % tuple(repr(round(x, 6)) for x in e[1]))
    if op == 'RotationConst': return ('D', '%s,%s,%s' % tuple(repr(round(x, 6)) for x in e[1]))
    if op in ('NoObject', 'EmptyLiteral'): return ('D', '')
    if op == 'TransformConst':                                                    # cuaternión, traslación, escala -> «T|R|S»
        import math
        qx, qy, qz, qw, tx, ty, tz, sx, sy, sz = e[1]
        st = qz * qx - qw * qy; yy = 2 * (qw * qz + qx * qy); yx = 1 - 2 * (qy * qy + qz * qz)
        pitch = 90.0 if st > 0.4999995 else -90.0 if st < -0.4999995 else math.degrees(math.asin(2 * st))
        yaw = math.degrees(math.atan2(yy, yx)); roll = math.degrees(math.atan2(-2 * (qw * qx + qy * qz), 1 - 2 * (qx * qx + qy * qy)))
        f = lambda *v: ','.join('%.3f' % (x + 0.0) for x in v)
        return ('D', '%s|%s|%s' % (f(tx, ty, tz), f(pitch, yaw, roll), f(sx, sy, sz)))
    if op == 'ObjectConst':
        k, path, cls = objinfo(e[1]); return ('O', path)
    if op == 'StructConst':
        k, path, cls = objinfo(e[1]); sname = short(path)
        if sname == 'Color' and len(e[3]) == 4: return ('D', '(R=%s,G=%s,B=%s,A=%s)' % tuple(fmt_default(x)[1] for x in e[3]))
        if sname == 'LinearColor' and len(e[3]) == 4: return ('D', '(R=%s,G=%s,B=%s,A=%s)' % tuple(fmt_default(x)[1] for x in e[3]))
        if sname in ('Vector', 'Rotator') and len(e[3]) == 3: return ('D', ','.join(fmt_default(x)[1] for x in e[3]))
        if sname == 'LatentActionInfo': return ('LATENT', e[3][0][1] if e[3] and e[3][0][0] == 'SkipOffsetConst' else None)
        return None
    return None


class Decompiler:
    def __init__(self, bp, sigs):
        self.bp = bp; self.sigs = sigs; self.spec = Spec(); self.need = set()

    # --- firmas
    def sig_for(self, clspath, fname):
        s = self.sigs.get((clspath, fname)) if clspath else None
        if s is None: s = self.sigs.get(('*', fname))
        if s is None: self.need.add((clspath or '*', fname))
        return s

    def ctx_class(self, e, func):
        """Ruta de la clase de un objeto de contexto (para resolver VirtualFunction)."""
        op = e[0]
        if op == 'Self': return self.bp.classpath
        if op in ('InstanceVariable', 'LocalVariable', 'LocalOutVariable', 'DefaultVariable'):
            pr = self.bp.prop(objinfo(e[1]), func)
            if pr and pr['ref']: return pr['ref'][1]
            k, path, c = objinfo(e[1])
            if op == 'InstanceVariable' and path:
                return NATIVE_MEMBER_CLASS.get(short(path)) or self.bp.member_type(short(path))
            return None
        if op == 'ObjectConst':
            k, path, cls = objinfo(e[1])
            if path and short(path).startswith('Default__'): return path.rsplit('.', 1)[0] + '.' + short(path)[9:]
            return None
        if op in ('Context', 'Context_FailSilent'): return self.ctx_class(e[4], func)
        return None

    # --- análisis de una función en bloques
    def blocks(self, stmts):
        at = [a for a, _ in stmts]; idx = {a: i for i, a in enumerate(at)}
        return at, idx

    def run(self):
        bp = self.bp
        uber = [n for n in bp.funcs if n.startswith('ExecuteUbergraph_')]
        self.uber = bp.funcs[uber[0]]['stmts'] if uber else []
        self.uidx = {a: i for i, (a, _) in enumerate(self.uber)}
        self.varget = {}; self.temps = {}; self.done = {}; self.y = 0
        self.pure_seen = set(); self.used_result = set(); self.sig_class = {}; self.params = {}
        self.temp_src = {}; self.delegate_fn = {}; self.pending = []; self.alias = {}
        # eventos: funciones stub que llaman al ubergraph
        events = []; others = []
        for name, f in sorted(bp.funcs.items()):
            if name.startswith('ExecuteUbergraph_') or self.skip_function(name): continue
            call = [s for _, s in f['stmts'] if s[0] in ('VirtualFunction', 'FinalFunction') and
                    (s[1] if s[0] == 'VirtualFunction' else short(objinfo(s[1])[1]) or '').startswith('ExecuteUbergraph_')]
            if call: events.append((name, f, call[0][2][0][1]))
            else: others.append((name, f))
        self.spec.add('G', 'uber', 'uber')
        # grafos de función con sus terminales y la clase esqueleto antes que ningún nodo: las llamadas a funciones propias
        # se resuelven contra el esqueleto
        for name, f in others:
            sk, spath, scls = f['super']
            if name == 'UserConstructionScript': self.spec.add('G', 'g_' + name, 'ucs')
            else: self.spec.add('G', 'g_' + name, 'func', name, 'parent' if spath else 'own')
            for loc in self.locals_of(name): self.spec.add('V', 'g_%s.entry' % name, name, loc)
        bindings = self.bp.delegate_bindings()
        # nodos de evento primero (sus parámetros son pines de salida usados en el ubergraph)
        self.event_nodes = {}
        for name, f, entry in events:
            sk, spath, scls = f['super']
            m = re.match(r'^BndEvt__(.+)_K2Node_ComponentBoundEvent_\d+_(.+)__DelegateSignature$', name)
            if m:                                                                       # evento de un delegado de componente
                comp, deleg = m.group(1), m.group(2)
                if name in bindings: comp, deleg = bindings[name]                        # nombres reales de la vinculación
                owner = self.bp.member_type(comp)
                if not owner: raise Unsupported('evento enlazado sin clase de componente: ' + name)
                nid = self.spec.node('uber', 'K2Node_ComponentBoundEvent', 0, self.y); self.y += 300
                self.spec.add('B', nid, comp, owner, deleg)                              # InitializeComponentBoundEventParams
                self.spec.add('P', nid, 'CustomFunctionName', name)                      # nombre original de la función
            elif spath:
                owner = re.split(r'[.:](?=[^.:]*$)', spath)[0]
                nid = self.spec.node('uber', 'K2Node_Event', 0, self.y); self.y += 300
                self.spec.add('P', nid, 'EventSignatureName', name)
                self.spec.add('P', nid, 'EventSignatureClass', owner)
                self.spec.add('P', nid, 'bOverrideFunction', 'True')
            else:
                nid = self.spec.node('uber', 'K2Node_CustomEvent', 0, self.y); self.y += 300
                self.spec.add('P', nid, 'CustomFunctionName', name)
            self.spec.add('A', nid)
            if not spath and not m: self.spec.add('C', nid, name)                       # parámetros y banderas de red
            self.event_nodes[name] = (nid, entry)
            for _, s in f['stmts']:
                if s[0] in ('Let', 'LetObj', 'LetBool', 'LetWeakObjPtr'):
                    k, tname, c = objinfo(s[1][1]); k2, pname, c2 = objinfo(s[2][1])
                    self.temps[tname] = (nid, pname)
        self.spec.add('S', '-')                                                     # esqueleto: funciones y eventos propios ya declarados
        for name, (nid, entry) in self.event_nodes.items():
            self.link_exec(nid, 'then', 'uber', entry, 'ExecuteUbergraph', depth=1)
        self.flush_pending()
        for name, f in others:
            if name == 'UserConstructionScript': self.function_graph(name, f, 'ucs')
            else: self.function_graph(name, f, 'func')
        self.after_graphs()
        return self.spec

    def skip_function(self, name):
        """Funciones generadas que no son eventos del grafo (las sobrescribe el generador de grafos de animación)."""
        return False

    def after_graphs(self):
        """Grafos adicionales, una vez creados los eventos y las funciones."""

    # --- ejecución
    def link_exec(self, src, pin, gid, target, func, depth):
        dst = self.exec_node(gid, target, func, depth)
        if dst: self.spec.add('L', src, pin, dst[0], dst[1])

    def stmts_of(self, func):
        if func == 'ExecuteUbergraph': return self.uber, self.uidx
        st = self.bp.funcs[func]['stmts']; return st, {a: i for i, (a, _) in enumerate(st)}

    def exec_node(self, gid, target, func, depth):
        """Nodo ejecutable que empieza en «target»: devuelve (id, pin de entrada) o None si es un final (pop/return)."""
        key = (func, target)
        if key in self.done: return self.done[key]
        st, idx = self.stmts_of(func)
        if target not in idx: raise Unsupported('destino %s fuera de %s' % (target, func))
        i = idx[target]; body = []
        while True:
            a, s = st[i]
            if s[0] in ('Tracepoint', 'WireTracepoint'): i += 1; continue
            if s[0] not in CONTROL: body.append((a, s)); i += 1; continue
            break
        # copias de valores para pasarlos por referencia (<pin>_RefProperty): no son nodos, solo alias de la expresión
        kept = []
        for it in body:
            if self.is_ref_copy(it[1]): self.pure_stmt(gid, it[1], func, 0)
            else: kept.append(it)
        body = kept
        a, term = st[i]
        x = 350 * depth
        if not body:
            if term[0] == 'Jump': r = self.exec_node(gid, term[1], func, depth); self.done[key] = r; return r
            if term[0] in ('PopExecutionFlow', 'Return', 'EndOfScript'): self.done[key] = None; return None
            if term[0] == 'PushExecutionFlow':                                  # Sequence
                pushes = []
                while st[i][1][0] in ('PushExecutionFlow', 'Tracepoint', 'WireTracepoint'):
                    if st[i][1][0] == 'PushExecutionFlow': pushes.append(st[i][1][1])
                    i += 1
                if st[i][1][0] != 'Jump': raise Unsupported('secuencia sin salto en %d' % a)
                outs = [st[i][1][1]] + pushes[::-1]
                nid = self.spec.node(gid, 'K2Node_ExecutionSequence', x, self.y); self.y += 150
                self.spec.add('A', nid)
                for _ in range(len(outs) - 2): self.spec.add('X', nid, 'seqpin')
                self.done[key] = (nid, 'execute')
                for k, o in enumerate(outs): self.link_exec(nid, 'then_%d' % k, gid, o, func, depth + 1)
                return self.done[key]
            if term[0] in ('JumpIfNot', 'PopExecutionFlowIfNot'):           # Branch con condición directa
                return self.branch(gid, key, st, i, func, depth, [])
            raise Unsupported('bloque vacío con %s en %d' % (term[0], a))
        # DynamicCast
        if len(body) >= 2 and body[-2][1][0] == 'Let' and body[-2][1][2][0] in ('DynamicCast', 'MetaCast') and body[-1][1][0] == 'Let' \
                and body[-1][1][2][0] == 'PrimitiveCast':
            return self.cast(gid, key, st, i, func, depth, body)
        if term[0] in ('JumpIfNot', 'PopExecutionFlowIfNot'):
            return self.branch(gid, key, st, i, func, depth, body)
        # nodo de resultado de función: asignaciones finales a los parámetros de salida
        outs = self.out_params(func)
        nres = 0
        while nres < len(body) and self.is_out_let(body[len(body) - 1 - nres][1], outs): nres += 1
        if nres:
            for _, s in body[:len(body) - nres]: self.pure_stmt(gid, s, func, x - 200)
            rid = self.result_node(gid, func, x)
            self.done[key] = (rid, 'execute')
            for _, s in body[len(body) - nres:]:
                k, pname, c = objinfo(s[1][1]); self.data_in(gid, rid, pname, s[2], func, x - 200)
            if term[0] not in ('Jump', 'PopExecutionFlow', 'Return'): raise Unsupported('resultado con final %s en %s@%d' % (term[0], func, a))
            return self.done[key]
        # nodo normal: los anteriores son puros, el último es la operación
        for _, s in body[:-1]: self.pure_stmt(gid, s, func, x - 200)
        nid, inpin, outpin, latent = self.op_node(gid, body[-1][1], func, x)
        self.done[key] = (nid, inpin)
        if latent is not None:
            if term[0] != 'PopExecutionFlow': raise Unsupported('latente sin pop en %d' % a)
            self.link_exec(nid, outpin, gid, latent, func, depth + 1)
        elif term[0] == 'Jump': self.link_exec(nid, outpin, gid, term[1], func, depth + 1)
        elif term[0] in ('PopExecutionFlow', 'Return', 'EndOfScript'): pass
        else: raise Unsupported('final %s tras operación en %d' % (term[0], a))
        return self.done[key]

    @staticmethod
    def is_ref_copy(s):
        if s[0] in ('Let', 'LetBool', 'LetObj', 'SetArray') and s[1][0] in ('LocalVariable', 'InstanceVariable'):
            return (objinfo(s[1][1])[1] or '').endswith('_RefProperty')
        return False

    def out_params(self, func):
        if func == 'ExecuteUbergraph': return set()
        return {n for (o, n), v in self.bp.props.items() if o == func and v['flags'] & (CPF_OUT | CPF_RET) and v['flags'] & CPF_PARM}

    def is_out_let(self, s, outs):
        return s[0] in ('Let', 'LetBool', 'LetObj') and s[1][0] in ('LocalVariable', 'LocalOutVariable') and objinfo(s[1][1])[1] in outs

    def result_node(self, gid, func, x):
        """El primer nodo de resultado es el que crean los terminales; los demás son nodos nuevos con la misma firma."""
        if gid not in self.used_result:
            self.used_result.add(gid); return gid + '.result'
        nid = self.spec.node(gid, 'K2Node_FunctionResult', x, self.y); self.y += 150
        self.spec.add('P', nid, 'SignatureName', func)
        if self.bp.funcs[func]['super'][1]:                                         # sobrescritura: firma del padre
            self.spec.add('P', nid, 'SignatureClass', self.sig_class.get(func, self.bp.classpath)); self.spec.add('A', nid)
        else:                                                                       # función propia: pines de usuario
            self.spec.add('A', nid); self.spec.add('R', nid, func)
        return nid

    @staticmethod
    def next_real(st, i):
        i += 1
        while i < len(st) and st[i][1][0] in ('Tracepoint', 'WireTracepoint'): i += 1
        return st[i][1] if i < len(st) else None

    @staticmethod
    def next_at(st, i):
        """Desplazamiento de la siguiente sentencia real (la rama «then» que cae al bloque siguiente)."""
        i += 1
        while i < len(st) and st[i][1][0] in ('Tracepoint', 'WireTracepoint'): i += 1
        return st[i][0] if i < len(st) else None

    def locals_of(self, func):
        """Variables locales de una función: propiedades suyas que no son parámetros ni temporales del compilador."""
        return [n for (o, n), v in self.bp.props.items() if o == func and not v['flags'] & CPF_PARM and not n.startswith(TEMP_NAMES)]

    def branch(self, gid, key, st, i, func, depth, body):
        a, term = st[i]
        for _, s in body: self.pure_stmt(gid, s, func, 350 * depth - 200)
        nid = self.spec.node(gid, 'K2Node_IfThenElse', 350 * depth, self.y); self.y += 150
        self.spec.add('A', nid); self.done[key] = (nid, 'execute')
        cond = term[2] if term[0] == 'JumpIfNot' else term[1]
        self.data_in(gid, nid, 'Condition', cond, func, 350 * depth - 200)
        nxt = self.next_real(st, i)
        if not nxt: raise Unsupported('rama sin continuación en %d' % a)
        # sin salto explícito la rama «then» cae a la sentencia siguiente (cadenas de un Switch expandido)
        self.link_exec(nid, 'then', gid, nxt[1] if nxt[0] == 'Jump' else self.next_at(st, i), func, depth + 1)
        if term[0] == 'JumpIfNot': self.link_exec(nid, 'else', gid, term[1], func, depth + 1)
        return self.done[key]

    def cast(self, gid, key, st, i, func, depth, body):
        a, term = st[i]
        for _, s in body[:-2]: self.pure_stmt(gid, s, func, 350 * depth - 200)
        let = body[-2][1]; succ = body[-1][1]
        k, cpath, ccls = objinfo(let[2][1]); k2, asname, c2 = objinfo(let[1][1]); k3, sname, c3 = objinfo(succ[1][1])
        meta = let[2][0] == 'MetaCast'                                              # conversión de una clase: K2Node_ClassDynamicCast
        nid = self.spec.node(gid, 'K2Node_ClassDynamicCast' if meta else 'K2Node_DynamicCast', 350 * depth, self.y); self.y += 150
        self.spec.add('P', nid, 'TargetType', cpath); self.spec.add('A', nid); self.done[key] = (nid, 'execute')
        self.data_in(gid, nid, 'Class' if meta else 'Object', let[2][2], func, 350 * depth - 200)
        self.temps[asname] = (nid, re.sub(r'^K2Node_ClassDynamicCast\d*_', '', asname) if meta else 'As' + short(cpath)); self.temps[sname] = (nid, '@cast_success')
        nxt = self.next_real(st, i)
        if term[0] in ('JumpIfNot', 'PopExecutionFlowIfNot') and nxt:
            # salida correcta: salto explícito, final (pop: sin conectar) o caída a la sentencia siguiente
            self.link_exec(nid, 'then', gid, nxt[1] if nxt[0] == 'Jump' else self.next_at(st, i), func, depth + 1)
            if term[0] == 'JumpIfNot': self.link_exec(nid, 'CastFailed', gid, term[1], func, depth + 1)
        else: raise Unsupported('cast sin rama en %d' % a)
        return self.done[key]

    # --- operaciones y datos
    def call_parts(self, e, func):
        """Expresión de llamada -> (clase, función, args, contexto o None, estática)"""
        ctx = None
        if e[0] in ('Context', 'Context_FailSilent'):
            ctx = e[1]; e = e[4]
        if e[0] == 'FinalFunction':
            k, path, cls = objinfo(e[1])
            if k == 'export': clspath, fname = self.bp.classpath, path
            else: clspath, fname = path.rsplit('.', 1)
            return clspath, fname, e[2], ctx
        if e[0] == 'VirtualFunction':
            clspath = self.ctx_class(ctx, func) if ctx is not None else self.bp.classpath
            return clspath, e[1], e[2], ctx
        return None

    def is_call(self, e):
        if e[0] in ('Context', 'Context_FailSilent'): e = e[4]
        return e[0] in ('FinalFunction', 'VirtualFunction')

    def call_node(self, gid, e, func, x, ret_temp=None):
        clspath, fname, args, ctx = self.call_parts(e, func)
        static = False
        if ctx is not None and ctx[0] == 'ObjectConst':
            k, path, cls = objinfo(ctx[1])
            if path and short(path).startswith('Default__'): static = True
        sig = self.sig_for(clspath, fname)
        # llamada a la versión del padre de la función que se está reconstruyendo (FinalFunction a la función homónima del padre)
        parent_call = (self.is_call(e) and e[0] == 'FinalFunction' and fname == func and clspath != self.bp.classpath)
        ncls = 'K2Node_CallParentFunction' if parent_call else ('K2Node_CallArrayFunction' if (clspath or '').endswith('KismetArrayLibrary') else 'K2Node_CallFunction')
        nid = self.spec.node(gid, ncls, x, self.y); self.y += 150
        owner = (re.split(r'[.:](?=[^.:]*$)', sig['owner'])[0] if sig and sig['owner'] else clspath) or clspath
        self.spec.add('F', nid, owner if sig else (clspath or '*'), fname); self.spec.add('A', nid)
        if sig is None:
            return nid, sig
        params = [p for p in sig['params'] if not p['flags'] & CPF_RET]
        if len(params) != len(args):
            self.spec.unsupported.append('%s: %d args para %d parámetros' % (fname, len(args), len(params)))
        latent = None
        for p, a in zip(params, args):
            if p['name'] == 'ArrayProperty' and ncls == 'K2Node_CallArrayFunction': continue   # lo rellena el compilador
            out = (p['flags'] & CPF_OUT) and not (p['flags'] & CPF_REF) and not (p['flags'] & CPF_CONST)
            if out:
                k, tname, c = objinfo(a[1]) if a[0] in ('LocalVariable', 'InstanceVariable', 'LocalOutVariable') else (None, None, None)
                if tname: self.temps[tname] = (nid, p['name'])
                continue
            d = fmt_default(a)
            if d and d[0] == 'LATENT': latent = d[1]; continue
            self.data_in(gid, nid, p['name'], a, func, x - 200)
        if ret_temp: self.temps[ret_temp] = (nid, 'ReturnValue')
        if ctx is not None and not static and ctx[0] != 'Self':
            self.data_in(gid, nid, 'self', ctx, func, x - 200)
        return nid, dict(sig, latent=latent)

    def pure_stmt(self, gid, s, func, x):
        """Sentencia de un nodo puro (CallFunc_X = f(...)) o campo de MakeStruct."""
        if s[0] in ('Let', 'LetBool', 'LetObj') and s[1][0] in ('LocalVariable', 'InstanceVariable') and (objinfo(s[1][1])[1] or '').endswith('_RefProperty'):
            self.alias[objinfo(s[1][1])[1]] = s[2]; return
        if s[0] in ('Let', 'LetBool', 'LetObj') and self.is_call(s[2]):
            k, tname, c = objinfo(s[1][1])
            if tname in self.temps and self.temp_src.get(tname, repr(s[2])) == repr(s[2]): return   # mismo nodo puro ya creado
            self.temp_src[tname] = repr(s[2])                                       # un temporal reutilizado con otra expresión (CmpSuccess de un Switch) es otro nodo
            self.call_node(gid, s[2], func, x, ret_temp=tname); return
        if s[0] == 'BindDelegate':                                                  # K2Node_CreateDelegate
            k, tname, c = objinfo(s[2][1])
            if tname in self.temps: return
            nid = self.spec.node(gid, 'K2Node_CreateDelegate', x, self.y); self.y += 150
            self.spec.add('A', nid)
            self.data_in(gid, nid, 'InputObject', s[3], func, x - 200)               # siempre conectado: fija la clase del delegado
            self.temps[tname] = (nid, 'OutputDelegate'); self.delegate_fn[nid] = s[1]; return
        if self.is_call(s):                                                         # puro con salidas por parámetro (BreakVector...)
            key = (gid, repr(s))
            if key in self.pure_seen: return
            self.pure_seen.add(key); self.call_node(gid, s, func, x); return
        if s[0] == 'SetArray':
            k, tname, c = objinfo(s[1][1]) if s[1][0] in ('LocalVariable', 'InstanceVariable') else (None, None, None)
            if tname and tname.endswith('_RefProperty'):
                if not s[2]: self.alias[tname] = ('EmptyLiteral',); return               # array vacío: pin sin conectar
                nid = self.spec.node(gid, 'K2Node_MakeArray', x, self.y); self.y += 150
                self.spec.add('A', nid)
                for _ in range(len(s[2]) - 1): self.spec.add('X', nid, 'arraypin')
                for k2, item in enumerate(s[2]): self.data_in(gid, nid, '[%d]' % k2, item, func, x - 200)
                self.temps[tname] = (nid, 'Array'); return
            if tname and tname.startswith('CallFunc_') and not s[2]: return          # el compilador vacía el array de salida
            if tname and re.match(r'^K2Node_MakeArray\d*_', tname):
                if tname in self.temps: return
                nid = self.spec.node(gid, 'K2Node_MakeArray', x, self.y); self.y += 150
                self.spec.add('A', nid)
                for _ in range(max(0, len(s[2]) - 1)): self.spec.add('X', nid, 'arraypin')
                for k2, item in enumerate(s[2]): self.data_in(gid, nid, '[%d]' % k2, item, func, x - 200)
                self.temps[tname] = (nid, 'Array'); return
            raise Unsupported('SetArray sobre %s' % tname)
        if s[0] in ('Let', 'LetBool', 'LetObj') and s[1][0] == 'StructMemberContext':
            inner = s[1][2]; k, sname, c = objinfo(inner[1]) if inner[0] in ('LocalVariable', 'InstanceVariable') else (None, None, None)
            k2, field, c2 = objinfo(s[1][1])
            if sname and sname.startswith('K2Node_MakeStruct_'):
                if sname not in self.temps:
                    pr = self.bp.prop(objinfo(inner[1]), func)
                    nid = self.spec.node(gid, 'K2Node_MakeStruct', x, self.y); self.y += 150
                    self.spec.add('P', nid, 'StructType', pr['ref'][1] if pr and pr['ref'] else '?'); self.spec.add('A', nid)
                    self.temps[sname] = (nid, short(pr['ref'][1]) if pr and pr['ref'] else re.sub(r'^K2Node_MakeStruct\d*_', '', sname))
                self.data_in(gid, self.temps[sname][0], short(field), s[2], func, x - 200); return
        raise Unsupported('sentencia pura no reconocida: %s' % (s[0],))

    def op_node(self, gid, s, func, x):
        """Operación de un nodo ejecutable -> (id, pin de entrada, pin de salida, reanudación latente)"""
        if self.is_call(s):
            nid, sig = self.call_node(gid, s, func, x)
            return nid, 'execute', 'then', sig.get('latent') if sig else None
        if s[0] in ('Let', 'LetBool', 'LetObj') and self.is_call(s[2]):
            k, tname, c = objinfo(s[1][1])
            nid, sig = self.call_node(gid, s[2], func, x, ret_temp=tname)
            return nid, 'execute', 'then', sig.get('latent') if sig else None
        if s[0] in ('Let', 'LetBool', 'LetObj'):
            dst = s[1]; target = None
            if dst[0] in ('Context', 'Context_FailSilent'): target = dst[1]; dst = dst[4]
            if dst[0] == 'InstanceVariable' and target is None and self.is_temp_var(objinfo(dst[1])[1]):
                tv = self.temp_var(gid, objinfo(dst[1])[1], func, x - 200)
                nid = self.spec.node(gid, 'K2Node_AssignmentStatement', x, self.y); self.y += 150
                self.spec.add('A', nid); self.spec.add('L', tv, 'Variable', nid, 'Variable')
                self.data_in(gid, nid, 'Value', s[2], func, x - 200)
                return nid, 'execute', 'then', None
            if dst[0] == 'LocalVariable' and target is None:                        # variable local o temporal de una función
                lname = objinfo(dst[1])[1]
                if self.is_temp_var(lname, func):
                    tv = self.temp_var(gid, lname, func, x - 200)
                    nid = self.spec.node(gid, 'K2Node_AssignmentStatement', x, self.y); self.y += 150
                    self.spec.add('A', nid); self.spec.add('L', tv, 'Variable', nid, 'Variable')
                    self.data_in(gid, nid, 'Value', s[2], func, x - 200)
                    return nid, 'execute', 'then', None
                if lname in self.locals_of(func):
                    nid = self.spec.node(gid, 'K2Node_VariableSet', x, self.y); self.y += 150
                    self.spec.add('M', nid, gid + '.entry', func, lname); self.spec.add('A', nid)
                    self.data_in(gid, nid, lname, s[2], func, x - 200)
                    return nid, 'execute', 'then', None
            if dst[0] == 'InstanceVariable' or target is not None:
                k, vpath, c = objinfo(dst[1]); vname = short(vpath)
                nid = self.spec.node(gid, 'K2Node_VariableSet', x, self.y); self.y += 150
                if target is None:                                                  # variable propia o heredada: contexto self
                    self.spec.add('P', nid, 'VariableReference', '(MemberName="%s",bSelfContext=True)' % vname)
                else:
                    owner = vpath.rsplit(':', 1)[0].rsplit('.', 1)[0] if k == 'import' else self.ctx_class(target, func)
                    self.spec.add('P', nid, 'VariableReference', '(MemberParentClass=Class\'%s\',MemberName="%s")' % (owner, vname))
                self.spec.add('A', nid)
                self.data_in(gid, nid, vname, s[2], func, x - 200)
                if target is not None and target[0] != 'Self': self.data_in(gid, nid, 'self', target, func, x - 200)
                return nid, 'execute', 'then', None
            if dst[0] in ('LocalOutVariable',):                                       # salida de función (nodo de resultado)
                raise Unsupported('asignación a salida fuera del nodo de resultado')
        raise Unsupported('operación no reconocida: %s' % (s[0],))

    PINCAT = {'IntProperty': 'int', 'BoolProperty': 'bool', 'FloatProperty': 'float', 'ByteProperty': 'byte', 'NameProperty': 'name',
              'StrProperty': 'string', 'TextProperty': 'text', 'ObjectProperty': 'object', 'ClassProperty': 'class', 'StructProperty': 'struct'}

    def is_temp_var(self, name, func=None):
        if not name or not name.startswith('Temp_'): return False
        return (self.bp.name, name) in self.bp.props or (func, name) in self.bp.props

    def temp_var(self, gid, name, func, x):
        """Variable temporal de una macro expandida (ForLoop, ForEachLoop, DoOnce...): un nodo por grafo."""
        key = (gid, 'temp', name)
        if key in self.varget: return self.varget[key]
        pr = self.bp.props.get((func, name)) or self.bp.props[(self.bp.name, name)]; cat = self.PINCAT.get(pr['cls'])
        if not cat: raise Unsupported('variable temporal de tipo %s: %s' % (pr['cls'], name))
        t = '(PinCategory="%s"' % cat
        if cat in ('object', 'class', 'struct') and pr['ref']: t += ",PinSubCategoryObject=%s'%s'" % ('ScriptStruct' if cat == 'struct' else 'Class', pr['ref'][1])
        t += ')'
        nid = self.spec.node(gid, 'K2Node_TemporaryVariable', x, self.y); self.y += 100
        self.spec.add('P', nid, 'VariableType', t); self.spec.add('A', nid)
        self.varget[key] = nid; return nid

    def data_in(self, gid, nid, pin, e, func, x):
        """Conecta o asigna el valor de la expresión «e» al pin de entrada «pin» del nodo."""
        if e[0] in ('LocalVariable', 'InstanceVariable'):
            vname = objinfo(e[1])[1] or ''
            if vname in self.alias: e = self.alias[vname]
            elif vname.endswith('_RefProperty'): return                             # copia nunca asignada: el pin se queda con su valor por defecto
        d = fmt_default(e)
        if d:
            if d[0] == 'O': self.spec.add('O', nid, pin, d[1])
            elif d[0] == 'D':
                if d[1] != '': self.spec.add('D', nid, pin, d[1])
            return
        try: src = self.data_src(gid, e, func, x)
        except PendingTemp as t:
            self.pending.append((nid, pin, t.args[0])); return
        if src:
            self.spec.add('L', src[0], src[1], nid, pin)
            # la función de un delegado se elige después de conectarlo: la conexión fija la firma
            if src[0] in self.delegate_fn: self.spec.add('P', src[0], 'SelectedFunctionName', self.delegate_fn[src[0]])

    def data_src(self, gid, e, func, x):
        op = e[0]
        if op == 'Self':
            nid = self.spec.node(gid, 'K2Node_Self', x, self.y); self.y += 100; self.spec.add('A', nid); return (nid, 'self')
        if op == 'StructMemberContext':                                            # campo de un struct: K2Node_BreakStruct
            k, fpath, c = objinfo(e[1]); key = (gid, 'break', repr(e[2]))
            if key not in self.varget:
                spath = re.split(r'[.:](?=[^.:]*$)', fpath)[0]
                inner = e[2][4] if e[2][0] in ('Context', 'Context_FailSilent') else e[2]     # el campo puede ser de un struct padre
                if inner[0] == 'InstanceVariable' and short(objinfo(inner[1])[1]) == 'NavAgentProps': spath = '/Script/Engine.NavigationTypes.NavAgentProperties'
                nid = self.spec.node(gid, 'K2Node_BreakStruct', x, self.y); self.y += 150
                self.spec.add('P', nid, 'StructType', spath); self.spec.add('A', nid)
                self.data_in(gid, nid, short(spath), e[2], func, x - 200); self.varget[key] = nid
            return (self.varget[key], short(fpath))
        if op in ('LocalVariable', 'LocalOutVariable', 'InstanceVariable'):
            k, name, c = objinfo(e[1])
            if name in self.temps: return self.temps[name]
            if self.is_temp_var(name, func):
                return (self.temp_var(gid, name, func, x), 'Variable')
            if op != 'InstanceVariable' and name in self.locals_of(func):            # variable local de la función
                key = (gid, 'local', name)
                if key not in self.varget:
                    nid = self.spec.node(gid, 'K2Node_VariableGet', x, self.y); self.y += 100
                    self.spec.add('M', nid, gid + '.entry', func, name); self.spec.add('A', nid); self.varget[key] = (nid, name)
                return self.varget[key]
            if op == 'InstanceVariable':
                key = (gid, name)
                if key not in self.varget:
                    nid = self.spec.node(gid, 'K2Node_VariableGet', x, self.y); self.y += 100
                    self.spec.add('P', nid, 'VariableReference', '(MemberName="%s",bSelfContext=True)' % short(name))   # propia o heredada
                    self.spec.add('A', nid); self.varget[key] = (nid, short(name))
                return self.varget[key]
            if (func, name) in self.params: return self.params[(func, name)]
            if name.startswith(TEMP_NAMES): raise PendingTemp(name)
            raise Unsupported('variable local sin origen: %s' % name)
        if op in ('Context', 'Context_FailSilent'):
            inner = e[4]
            if inner[0] == 'InstanceVariable':                                     # obj.Variable
                k, vpath, c = objinfo(inner[1]); vname = short(vpath)
                owner = vpath.rsplit(':', 1)[0].rsplit('.', 1)[0] if k == 'import' else self.ctx_class(e[1], func)
                nid = self.spec.node(gid, 'K2Node_VariableGet', x, self.y); self.y += 100
                self.spec.add('P', nid, 'VariableReference', '(MemberParentClass=Class\'%s\',MemberName="%s")' % (owner, vname))
                self.spec.add('A', nid); self.data_in(gid, nid, 'self', e[1], func, x - 200)
                return (nid, vname)
            if self.is_call(e):
                nid, sig = self.call_node(gid, e, func, x); return (nid, 'ReturnValue')
        if self.is_call(e):
            nid, sig = self.call_node(gid, e, func, x); return (nid, 'ReturnValue')
        raise Unsupported('expresión de datos no reconocida: %s' % op)

    def flush_pending(self):
        """Conexiones de temporales cuyo productor se recorrió después que su consumidor."""
        for nid, pin, name in self.pending:
            if name not in self.temps: raise Unsupported('temporal sin nodo productor: %s' % name)
            src = self.temps[name]; self.spec.add('L', src[0], src[1], nid, pin)
            if src[0] in self.delegate_fn: self.spec.add('P', src[0], 'SelectedFunctionName', self.delegate_fn[src[0]])
        self.pending = []

    # --- grafos de función
    def function_graph(self, name, f, kind):
        st = f['stmts']; sk, spath, scls = f['super']
        gid = 'g_' + name                                                           # el grafo ya se declaró en run()
        self.temps = {}; self.temp_src = {}                                         # los nodos puros no se comparten entre grafos
        self.sig_class[name] = (self.bp.parent_class() if spath else self.bp.classpath) or self.bp.classpath
        # parámetros de entrada: pines del nodo de entrada
        for (o, n), v in self.bp.props.items():
            if o == name and v['flags'] & CPF_PARM and not v['flags'] & CPF_RET and not (v['flags'] & CPF_OUT and not v['flags'] & CPF_REF):
                self.params[(name, n)] = (gid + '.entry', n)
        real = [x for x in st if x[1][0] not in ('Tracepoint', 'WireTracepoint')]
        if not real or real[0][1][0] != 'PushExecutionFlow': raise Unsupported('función sin prólogo: ' + name)
        end = real[0][1][1]; first = real[1][1]
        if first[0] == 'PopExecutionFlow': return                                    # vacía
        if first[0] != 'Jump': raise Unsupported('prólogo raro en ' + name)
        self.result_gid = gid
        self.link_exec(gid + '.entry', 'then', gid, first[1], name, depth=1)
        self.flush_pending()


COMPILER_DUP = {'FlushNetDormancy'}      # el compilador del DevKit (2018) emite dos veces cada llamada a estas funciones


def flatten_sequences(lines):
    """Una Sequence cuya última salida va a otra Sequence (con esa única entrada) es la misma Sequence con más salidas: el
    compilador del DevKit las emite encadenadas (push/goto por salida)."""
    while True:
        seq = {l[1] for l in lines if l[0] == 'N' and l[3] == 'K2Node_ExecutionSequence'}
        outs = collections.defaultdict(list)
        for l in lines:
            if l[0] == 'L' and l[1] in seq and l[2].startswith('then_'): outs[l[1]].append((int(l[2][5:]), l))
        merge = None
        for s, o in outs.items():
            o.sort(); last = o[-1][1]
            if last[3] in seq and last[3] != s and len([x for x in lines if x[0] == 'L' and x[3] == last[3] and x[4] == 'execute']) == 1:
                merge = (s, last[3], len(o) - 1); break
        if not merge: return lines
        s, t, base = merge
        out = []
        for l in lines:
            if l[0] in ('N', 'A', 'X', 'P') and l[1] == t: continue
            if l[0] == 'L' and l[1] == s and l[3] == t: continue
            if l[0] == 'L' and l[1] == t and l[2].startswith('then_'): l = ('L', s, 'then_%d' % (base + int(l[2][5:]))) + l[3:]
            out.append(l)
        lines = out


def drop_passthrough(lines):
    """Quita lo que el editor añade o elimina sin cambiar la lógica: Sequence con una sola salida conectada y la conversión segura
    byte -> enumerado (GetValidIndex) que crea al conectar un byte a un pin de enumerado."""
    while True:
        seq = {l[1] for l in lines if l[0] == 'N' and l[3] == 'K2Node_ExecutionSequence'}
        conv = {l[1] for l in lines if l[0] == 'F' and l[3] == 'GetValidIndex'}
        drop = None
        for s in seq:
            o = [l for l in lines if l[0] == 'L' and l[1] == s and l[2].startswith('then_')]
            if len(o) == 1: drop = (s, 'seq', o[0]); break
        if not drop:
            for c in conv:
                i = [l for l in lines if l[0] == 'L' and l[3] == c]
                if len(i) == 1: drop = (c, 'conv', i[0]); break
        if not drop: return lines
        n, kind, via = drop; out = []
        for l in lines:
            if l is via or (l[0] in ('N', 'A', 'X', 'P', 'F', 'D', 'O') and l[1] == n): continue
            if kind == 'seq' and l[0] == 'L' and l[3] == n: l = l[:3] + (via[3], via[4])
            if kind == 'conv' and l[0] == 'L' and l[1] == n: l = ('L', via[1], via[2]) + l[3:]
            out.append(l)
        lines = out


def normalize_compiler(lines):
    """Quita lo que depende del compilador y no del grafo: EventSignatureClass (el «super» compilado apunta a la implementación
    más cercana del padre) y las llamadas consecutivas duplicadas a COMPILER_DUP (A.then -> B.execute, misma función)."""
    lines = [l for l in lines if isinstance(l, tuple) and not (l[0] == 'P' and l[2] == 'EventSignatureClass') and not (l[0] == 'X' and l[2] == 'seqpin')]
    lines = drop_passthrough(flatten_sequences(lines))
    func = {l[1]: (l[2], l[3]) for l in lines if l[0] == 'F'}
    while True:
        drop = None
        for l in lines:
            if l[0] == 'L' and l[2] == 'then' and l[4] == 'execute' and l[1] in func and l[3] in func \
                    and func[l[1]] == func[l[3]] and func[l[1]][1] in COMPILER_DUP:
                ins = [x for x in lines if x[0] == 'L' and x[3] == l[3] and x[4] == 'execute']
                if len(ins) == 1: drop = (l[1], l[3]); break
        if not drop: return lines
        a, b = drop
        out = []
        for l in lines:
            if l[0] in ('N', 'F', 'A', 'P', 'D', 'O') and l[1] == b: continue
            if l[0] == 'L' and l[1] == a and l[2] == 'then' and l[3] == b: continue
            if l[0] == 'L' and l[1] == b: l = ('L', a) + l[2:]
            out.append(l)
        lines = out; func.pop(b, None)


def canonical(lines, rounds=8):
    """Multiconjunto de etiquetas de nodo independientes de la numeración (refinamiento de Weisfeiler-Lehman sobre nodos y
    conexiones). Dos especificaciones con la misma estructura dan el mismo resultado aunque el orden de los nodos cambie."""
    import hashlib
    lines = normalize_compiler(lines)
    nodes = collections.OrderedDict(); links = []
    for l in lines:
        if not isinstance(l, tuple): continue
        op = l[0]
        if op == 'N': nodes[l[1]] = [l[2], l[3]]
        elif op in ('P', 'F', 'D', 'O', 'B', 'X', 'M') and l[1] in nodes: nodes[l[1]].append('|'.join(l[:1] + l[2:]))
        elif op == 'L': links.append(l[1:5])
    for s, sp, d, dp in links:
        for n in (s, d):
            if n not in nodes: nodes[n] = [n]                                     # nodos de entrada/resultado de un grafo
    h = lambda x: hashlib.md5(repr(x).encode()).hexdigest()[:16]
    lab = {n: h((a[0], a[1] if len(a) > 1 else '', sorted(a[2:]))) for n, a in nodes.items()}
    for _ in range(rounds):
        out = collections.defaultdict(list); inn = collections.defaultdict(list)
        for s, sp, d, dp in links:
            out[s].append((sp, lab[d], dp)); inn[d].append((dp, lab[s], sp))
        lab = {n: h((lab[n], sorted(out[n]), sorted(inn[n]))) for n in nodes}
    return collections.Counter(lab.values()), len(nodes), len(links)


def collect_refs(bp):
    """(clase, función) de todas las llamadas, para pedir sus firmas al editor."""
    dec = Decompiler(bp, {})
    out = set()
    def walk(e, func):
        if not isinstance(e, tuple): return
        if e and e[0] in ('Context', 'Context_FailSilent', 'FinalFunction', 'VirtualFunction'):
            r = dec.call_parts(e, func) if dec.is_call(e) else None
            if r:
                out.add((r[0] or '*', r[1]))
                if e[0] in ('Context', 'Context_FailSilent'):           # la llamada interna ya está resuelta con su contexto
                    walk(e[1], func)
                    for a in r[2]: walk(a, func)
                    return
        for x in e[1:]:
            if isinstance(x, tuple): walk(x, func)
            elif isinstance(x, list):
                for y in x: walk(y, func)
    for name, f in bp.funcs.items():
        for _, s in f['stmts']: walk(s, name)
    return out


def _expand_args(args):
    """Argumentos «@fichero» (una ruta de paquete por línea) se sustituyen por su contenido (para el launcher)."""
    out = []
    for a in args:
        if a.startswith('@'):
            out += [l.strip() for l in open(a[1:], encoding='utf-8-sig') if l.strip() and not l.startswith('#')]
        else: out.append(a)
    return out

if __name__ == '__main__':
    sys.argv = sys.argv[:2] + _expand_args(sys.argv[2:])
    mode = sys.argv[1]
    if mode == 'specs':                                       # spec de varios paquetes, con la ruta de salida por defecto
        bad = 0
        for pkg in sys.argv[2:]:
            try:
                bp = BP(pkg); dec = Decompiler(bp, load_sigs()); spec = dec.run()
                out = os.path.join(ST, 'graphspec', pkg.replace('/', '__') + '.tsv')
                os.makedirs(os.path.dirname(out), exist_ok=True); spec.write(out)
                print('%-70s nodos %5d | sin firma: %s' % (pkg, spec.n, sorted(dec.need) or '-'))
                if dec.need: bad += 1
            except Unsupported as e:
                print('NO SOPORTADO:', pkg, e); bad += 1
        sys.exit(1 if bad else 0)
    if mode == 'sigs':
        refs = set()
        for pkg in sys.argv[2:]:
            refs |= collect_refs(BP(pkg))
        out = os.path.join(ST, 'jobs_funcsig.tsv')
        with open(out, 'w', encoding='utf-8', newline='\n') as f:
            for c, n in sorted(refs, key=lambda x: (x[0] or '', x[1])):
                if n.startswith('ExecuteUbergraph_'): continue
                f.write('funcsig\t-\t%s\t%s\t\n' % (c, n))
        print('firmas:', len(refs), '->', out)
    elif mode == 'compare':                                   # mismo grafo en el juego y en el DevKit (sin posiciones)
        DEV = P.DEV; sigs = load_sigs(); bad = 0
        for pkg in sys.argv[2:]:
            res = []
            for root in (None, DEV):
                try:
                    sp = Decompiler(BP(pkg, root), sigs).run()
                    res.append([l if l[0] != 'N' else l[:4] for l in sp.lines])
                except Unsupported as e: res.append(['NO SOPORTADO: %s' % e])
            same = res[0] == res[1]
            if not same and all(isinstance(r[0], tuple) for r in res if r):      # misma estructura con otro orden de nodos
                c0, c1 = canonical(res[0]), canonical(res[1]); same = c0 == c1
                if same: print('%-9s %s  (mismo grafo, otro orden: %d nodos, %d conexiones)' % ('IGUAL', pkg, c0[1], c0[2])); continue
            bad += not same
            print('%-9s %s' % ('IGUAL' if same else 'DISTINTO', pkg))
            if not same:
                import difflib
                for d in list(difflib.unified_diff(['	'.join(x) if isinstance(x, tuple) else x for x in res[0]],
                                                   ['	'.join(x) if isinstance(x, tuple) else x for x in res[1]], lineterm='', n=1))[:40]: print('   ', d)
        sys.exit(1 if bad else 0)
    elif mode == 'spec':
        pkg = sys.argv[2]; bp = BP(pkg); dec = Decompiler(bp, load_sigs())
        try:
            spec = dec.run()
        except Unsupported as e:
            print('NO SOPORTADO:', e); sys.exit(2)
        out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ST, 'graphspec', pkg.replace('/', '__') + '.tsv')
        os.makedirs(os.path.dirname(out), exist_ok=True); spec.write(out)
        print('nodos:', spec.n, '| líneas:', len(spec.lines), '| sin firma:', sorted(dec.need), '| avisos:', spec.unsupported, '->', out)

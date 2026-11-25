"""Reconstruye el grafo de animación de un Blueprint de animación cocinado (UE 4.5) y escribe la especificación para bpprep.

Lo que queda en el paquete cocinado y cómo se deshace aquí:
  - cada nodo es una propiedad AnimGraphNode_<Tipo>_<GUID del nodo>; su valor por defecto en el CDO guarda los datos del nodo;
  - un enlace de pose guarda LinkID: índice inverso en la lista de propiedades de nodo (N - 1 - LinkID);
  - StateRootNodeIndex, CanTakeDelegateIndex y RootAnimNodeIndex son índices directos en esa misma lista;
  - los pines conectados se compilan en EvaluateGraphExposedInputs_*: un trozo del ubergraph que asigna los campos del nodo;
  - BakedStateMachines describe estados, transiciones y fundidos.

Uso: python kismet_animgraph.py <Nombre del Blueprint> ...   -> graphspec\\animgraph__*.tsv y jobs_animgraph_<nombre>.tsv"""
import os, sys, re, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kismet_graph as KG, prop_values as PV
from kismet_graph import objinfo, short, Unsupported

ST = KG.ST
NODE = re.compile(r'^AnimGraphNode_(\w+)_([0-9A-F]{32})$')
POSE_STRUCTS = ('PoseLink', 'ComponentSpacePoseLink')
POSE_ARRAYS = ('BlendPose', 'BlendPoses')
# campos que el compilador o la ejecución rellenan: no forman parte de la definición del nodo
RUNTIME = {'EvaluateGraphExposedInputs', 'StateMachineIndexInClass', 'CurrentState', 'ElapsedTime', 'RemainingBlendTimes',
           'LastActiveChildIndex', 'BlendFilter', 'BlendSampleDataCache', 'EnumToPoseIndex', 'InternalTimeAccumulator'}
BLEND_LISTS = ('AnimNode_BlendListByBool', 'AnimNode_BlendListByEnum', 'AnimNode_BlendListByInt')
NATIVE_FIELDS = {'Vector': 'XYZ', 'Rotator': ('Pitch', 'Yaw', 'Roll'), 'Vector2D': 'XY', 'Quat': 'XYZW', 'Vector4': 'XYZW',
                 'LinearColor': 'RGBA', 'Color': 'BGRA'}
ENUMS = {'/Script/Engine.EngineTypes.EMovementMode': ['MOVE_None', 'MOVE_Walking', 'MOVE_Falling', 'MOVE_Swimming', 'MOVE_Flying', 'MOVE_Custom', 'MOVE_MAX']}
GETTERS = {'GetAnimAssetPlayerTimeFromEnd': 'AnimationAsset_GetTimeFromEnd', 'GetAnimAssetPlayerLength': 'AnimationAsset_GetLength',
           'GetAnimAssetPlayerTimeFromEndFraction': 'AnimationAsset_GetTimeFromEndFraction',
           'GetAnimAssetPlayerTime': 'AnimationAsset_GetCurrentTime', 'GetAnimAssetPlayerTimeFraction': 'AnimationAsset_GetCurrentTimeFraction'}


def text(v):
    """Valor decodificado -> texto que entiende UProperty::ImportText."""
    if isinstance(v, bool): return 'True' if v else 'False'
    if isinstance(v, int): return str(v)
    if isinstance(v, float): return repr(v)
    if isinstance(v, str): return '"%s"' % v
    if isinstance(v, dict): return struct_text(v)
    kind = v[0]
    if kind == 'name': return '"%s"' % v[1]
    if kind == 'enum': return v[1].split('::')[-1]
    if kind == 'obj': return v[1] if v[1] else 'None'
    if kind == 'struct':
        if isinstance(v[2], dict): return struct_text(v[2])
        names = NATIVE_FIELDS.get(v[1])
        if names and isinstance(v[2], tuple) and len(names) == len(v[2]): return '(' + ','.join('%s=%s' % (n, text(x)) for n, x in zip(names, v[2])) + ')'
        raise Unsupported('struct nativo sin formato: %s' % v[1])
    if kind == 'array':
        if not isinstance(v[2], list): raise Unsupported('array sin decodificar: %s' % (v[1],))
        return '(' + ','.join(text(x) for x in v[2]) + ')'
    raise Unsupported('valor sin formato: %r' % (v,))


def struct_text(d):
    return '(' + ','.join(('%s(%d)=%s' % (k[0], k[1], text(x))) if k[1] else '%s=%s' % (k[0], text(x)) for k, x in d.items()) + ')'


class AnimDecompiler(KG.Decompiler):
    def skip_function(self, name):
        return name.startswith('EvaluateGraphExposedInputs_')

    # --- lectura del paquete cocinado
    def load_nodes(self):
        bp = self.bp
        self.names = [n for (o, n), v in bp.props.items() if o == bp.name and v['cls'] == 'StructProperty' and NODE.match(n)]
        c = [e for e in bp.ex if e['name'].startswith('Default__')][0]
        vals, _ = PV.tagged(bp.p, c['off'], c['size'])
        self.vals = {k[0]: v for k, v in vals.items() if k[0] in self.names}
        missing = [n for n in self.names if n not in self.vals]
        if missing: raise Unsupported('nodos sin valor en el CDO: %s' % missing[:3])
        e = [x for x in bp.ex if x['cls'] == 'AnimBlueprintGeneratedClass'][0]
        cv, _ = PV.tagged(bp.p, e['off'], e['size'])
        self.machines = cv[('BakedStateMachines', 0)][2] if ('BakedStateMachines', 0) in cv else []
        self.root = self.names[cv[('RootAnimNodeIndex', 0)]]
        if self.kind(self.root) != 'Root': raise Unsupported('el índice raíz apunta a %s' % self.root)
        self.exposed = self.read_exposed()

    def kind(self, name): return NODE.match(name).group(1)
    def guid(self, name): return NODE.match(name).group(2)
    def link(self, i): return self.names[len(self.names) - 1 - i]

    def pose_inputs(self, name):
        """[(pin, nodo de origen)] de los enlaces de pose del nodo."""
        out = []
        for (f, i), val in self.vals[name][2].items():
            if f == 'LinkToCachingNode': continue
            if isinstance(val, tuple) and val[0] == 'struct' and val[1] in POSE_STRUCTS:
                k = val[2].get(('LinkID', 0), -1)
                if k >= 0: out.append((f, self.link(k)))
            elif f in POSE_ARRAYS and isinstance(val, tuple) and val[0] == 'array':
                for n, el in enumerate(val[2]):
                    k = el.get(('LinkID', 0), -1)
                    if k >= 0: out.append(('%s_%d' % (f, n), self.link(k)))
        return out

    def cache_target(self, name):
        val = self.vals[name][2].get(('LinkToCachingNode', 0))
        k = val[2].get(('LinkID', 0), -1) if val else -1
        return self.link(k) if k >= 0 else None

    def read_exposed(self):
        """{nodo: [sentencias del trozo de ubergraph que alimenta sus pines]}"""
        out = {}
        for fn, f in self.bp.funcs.items():
            if not fn.startswith('EvaluateGraphExposedInputs_'): continue
            entry = [s for _, s in f['stmts'] if s[0] == 'VirtualFunction'][0][2][0][1]
            uber = [x for n, x in self.bp.funcs.items() if n.startswith('ExecuteUbergraph_')][0]['stmts']
            idx = {a: i for i, (a, _) in enumerate(uber)}; i = idx[entry]; body = []
            for _ in range(5000):
                a, s = uber[i]
                if s[0] == 'Jump': i = idx[s[1]]; continue
                if s[0] in ('Tracepoint', 'WireTracepoint'): i += 1; continue
                if s[0] in ('PopExecutionFlow', 'Return', 'EndOfScript'): break
                body.append(s); i += 1
            targets = {t[0] for t in map(self.assign_target, body) if t}
            if len(targets) != 1: raise Unsupported('%s asigna a %d nodos' % (fn, len(targets)))
            out[targets.pop()] = body
        return out

    @staticmethod
    def assign_target(s):
        """(nodo, pin, expresión) si la sentencia asigna un campo de un nodo de animación."""
        if s[0] in ('Let', 'LetBool', 'LetObj') and s[1][0] == 'StructMemberContext' and s[1][2][0] == 'InstanceVariable':
            n = objinfo(s[1][2][1])[1]
            if NODE.match(n or ''): return n, short(objinfo(s[1][1])[1]), s[2]
        if s[0] in ('Context', 'Context_FailSilent') and s[4][0] == 'FinalFunction' and short(objinfo(s[4][1])[1]) == 'Array_Set':
            a = s[4][2]
            if a[0][0] == 'StructMemberContext' and a[0][2][0] == 'InstanceVariable':
                n = objinfo(a[0][2][1])[1]
                if NODE.match(n or ''): return n, '%s_%d' % (short(objinfo(a[0][1])[1]), a[2][1]), a[3]
        return None

    # --- reparto de nodos por grafo
    def visit(self, name, gid):
        if name in self.where:
            if self.where[name] != gid: raise Unsupported('nodo %s en dos grafos: %s y %s' % (name, self.where[name], gid))
            return
        self.where[name] = gid; self.order[gid].append(name)
        for pin, src in self.pose_inputs(name): self.visit(src, gid)
        if self.kind(name) == 'StateMachine': self.visit_machine(name)

    def visit_machine(self, name):
        m = self.vals[name][2].get(('StateMachineIndexInClass', 0), 0); sm = self.machines[m]; self.machine_of[name] = m
        for si, st in enumerate(sm[('States', 0)][2]):
            if st[('bIsAConduit', 0)]: raise Unsupported('estado de tipo conducto')
            root = self.names[st[('StateRootNodeIndex', 0)]]
            if self.kind(root) != 'StateResult': raise Unsupported('el estado %d apunta a %s' % (si, root))
            self.visit(root, 'gs_%d_%d' % (m, si))
            for t in st[('Transitions', 0)][2]:
                if t[('CustomResultNodeIndex', 0)] != -1 or t[('PoseEvaluatorLinks', 0)][2] or not t[('bDesiredTransitionReturnValue', 0)]:
                    raise Unsupported('transición con fundido personalizado o regla invertida')
                rule = self.names[t[('CanTakeDelegateIndex', 0)]]
                if self.kind(rule) != 'TransitionResult': raise Unsupported('la transición apunta a %s' % rule)
                self.visit(rule, 'gt_%d_%d' % (m, t[('TransitionIndex', 0)]))

    # --- especificación de cada nodo
    def node_text(self, name):
        typ, _, fields = self.vals[name][1:] + (None,) if False else (self.vals[name][1], None, self.vals[name][2])
        parts = []
        for (f, i), val in fields.items():
            if f in RUNTIME or (f == 'BlendWeights' and typ in BLEND_LISTS): continue
            if isinstance(val, tuple) and val[0] == 'struct' and val[1] in POSE_STRUCTS: continue
            if f in POSE_ARRAYS: parts.append('%s=(%s)' % (f, ','.join('(LinkID=-1)' for _ in val[2]))); continue
            parts.append(('%s(%d)=%s' % (f, i, text(val))) if i else '%s=%s' % (f, text(val)))
        return '(' + ','.join(parts) + ')' if parts else None

    def emit_node(self, name, gid, col):
        kind = self.kind(name)
        nid = self.spec.node(gid, 'AnimGraphNode_' + kind, -420 * col, self.y); self.y += 180
        self.aid[name] = nid; self.spec.add('U', nid, self.guid(name))
        t = self.node_text(name)
        if t: self.spec.add('P', nid, 'Node', t)
        pins = sorted({re.sub(r'_\d+$', '', x[1]) for x in map(self.assign_target, self.exposed.get(name, [])) if x})
        if pins: self.spec.add('P', nid, 'ShowPinForProperties', '(' + ','.join('(PropertyName="%s",bShowPin=True)' % p for p in pins) + ')')
        if kind == 'SaveCachedPose': self.spec.add('P', nid, 'CacheName', 'Cache_' + self.guid(name)[:8])
        if kind == 'UseCachedPose':
            target = self.cache_target(name)
            if not target: raise Unsupported('pose en caché sin origen: %s' % name)
            self.spec.add('P', nid, 'NameOfCache', 'Cache_' + self.guid(target)[:8])
        if kind == 'BlendListByEnum': self.enum_node(name, nid)
        group = self.vals[name][2].get(('GroupIndex', 0), -1)
        if group >= 0:                                       # el compilador calcula GroupIndex desde el grupo de sincronización del nodo
            role = self.vals[name][2].get(('GroupRole', 0), ('enum', 'CanBeLeader'))[1].split('::')[-1]
            names = self.sync_groups()
            if group >= len(names): raise Unsupported('grupo de sincronización %d sin nombre en %s' % (group, name))
            self.spec.add('P', nid, 'SyncGroup', '(GroupName="%s",GroupRole=%s)' % (names[group], role))
        self.spec.add('A', nid)
        if kind == 'StateMachine': self.emit_machine(name, nid)
        return nid

    def sync_groups(self):
        """Nombres de UAnimBlueprint::Groups: GroupIndex es la posición en esta lista."""
        e = [x for x in self.bp.ex if x['cls'] == 'AnimBlueprint'][0]
        v, _ = PV.tagged(self.bp.p, e['off'], e['size'])
        return [g[('Name', 0)][1] for g in v[('Groups', 0)][2]] if ('Groups', 0) in v else []

    def enum_node(self, name, nid):
        """Lista por enumerado: el enumerado sale del tipo de la variable que alimenta el pin; las entradas visibles, de EnumToPoseIndex."""
        src = [x[2] for x in map(self.assign_target, self.exposed.get(name, [])) if x and x[1] == 'ActiveEnumValue']
        var = objinfo(src[0][1])[1] if src and src[0][0] == 'InstanceVariable' else None
        pr = self.bp.props.get((self.bp.name, var)) or {}
        enum = pr['ref'][1] if pr.get('ref') else None
        idx = self.vals[name][2].get(('EnumToPoseIndex', 0)); idx = idx[2] if idx else []
        if enum is None and len(idx) == 7 and var == 'PhysicsMode': enum = '/Script/Engine.EngineTypes.EMovementMode'    # variable de tipo byte sin enumerado propio
        entries = ENUMS.get(enum)
        if not entries or len(entries) != len(idx): raise Unsupported('lista por enumerado sin enumerado conocido: %s (%s)' % (name, enum))
        visible = [entries[i] for p in range(1, max(idx) + 1) for i, v in enumerate(idx) if v == p]
        self.spec.add('P', nid, 'BoundEnum', enum)
        self.spec.add('P', nid, 'VisibleEnumEntries', '(' + ','.join('"%s"' % v for v in visible) + ')')

    def emit_graph(self, gid, col=0):
        for k, name in enumerate(self.order[gid]): self.emit_node(name, gid, col + k)

    def emit_machine(self, name, nid):
        m = self.machine_of[name]; sm = self.machines[m]; gsm = 'gsm_%d' % m
        self.spec.add('Y', gsm, nid, 'AnimationStateMachineGraph', 'AnimationStateMachineSchema', sm[('MachineName', 0)][1], 'EditorStateMachineGraph')
        self.spec.add('Q', gsm, 'OwnerAnimGraphNode', nid)
        entry = self.spec.node(gsm, 'AnimStateEntryNode', -300, 0); self.spec.add('A', entry); self.spec.add('Q', gsm, 'EntryNode', entry)
        states = sm[('States', 0)][2]; sid = {}
        for si, st in enumerate(states):
            s = self.spec.node(gsm, 'AnimStateNode', 400 * (si % 4), 300 * (si // 4)); sid[si] = s
            gs = 'gs_%d_%d' % (m, si)
            self.spec.add('Y', gs, s, 'AnimationStateGraph', 'AnimationStateGraphSchema', st[('StateName', 0)][1], 'BoundGraph')
            self.spec.add('A', s)
            self.emit_graph(gs)
            self.spec.add('Q', gs, 'MyResultNode', self.aid[self.names[st[('StateRootNodeIndex', 0)]]])
        self.spec.add('E', entry, '@out', sid[sm[('InitialState', 0)]], '@in')
        baked = sm[('Transitions', 0)][2]
        for si, st in enumerate(states):
            for prio, t in enumerate(st[('Transitions', 0)][2]):
                ti = t[('TransitionIndex', 0)]; b = baked[ti]
                if b[('PreviousState', 0)] != si: raise Unsupported('transición %d no sale del estado %d' % (ti, si))
                tn = self.spec.node(gsm, 'AnimStateTransitionNode', 200 + 400 * (si % 4), 150 + 300 * (si // 4) + 40 * prio)
                gt = 'gt_%d_%d' % (m, ti)
                self.spec.add('Y', gt, tn, 'AnimationTransitionGraph', 'AnimationTransitionSchema', 'Transition', 'BoundGraph')
                self.spec.add('P', tn, 'CrossfadeDuration', repr(b[('CrossfadeDuration', 0)]))
                self.spec.add('P', tn, 'CrossfadeMode', b[('CrossfadeMode', 0)][1].split('::')[-1])
                self.spec.add('P', tn, 'LogicType', b[('LogicType', 0)][1].split('::')[-1])
                self.spec.add('P', tn, 'PriorityOrder', str(prio + 1))
                self.spec.add('A', tn); self.spec.add('W', tn, sid[si], sid[b[('NextState', 0)]])
                self.emit_graph(gt)
                self.spec.add('Q', gt, 'MyResultNode', self.aid[self.names[t[('CanTakeDelegateIndex', 0)]]])

    # --- pines alimentados por expresiones
    def pure_stmt(self, gid, s, func, x):
        if s[0] == 'Let' and s[2][0] == 'FinalFunction':
            fname = short(objinfo(s[2][1])[1])
            if fname in GETTERS:
                player = s[2][2][1]
                if player[0] != 'StructMemberContext': raise Unsupported('consulta de animación sin nodo reproductor')
                nid = self.spec.node(gid, 'K2Node_TransitionRuleGetter', x, self.y); self.y += 120
                self.spec.add('P', nid, 'GetterType', GETTERS[fname])
                self.spec.add('Q', nid, 'AssociatedAnimAssetPlayerNode', self.aid[objinfo(player[2][1])[1]])
                self.spec.add('A', nid); self.temps[objinfo(s[1][1])[1]] = (nid, 'Output'); return
        return super().pure_stmt(gid, s, func, x)

    def emit_exposed(self):
        for name, body in self.exposed.items():
            gid = self.where[name]; nid = self.aid[name]; self.y += 200
            # los nodos puros se comparten dentro de cada grafo: el compilador repite el cálculo en cada pin que los usa
            self.temps = self.graph_temps.setdefault(gid, {}); self.temp_src = self.graph_src.setdefault(gid, {})
            for s in body:
                t = self.assign_target(s)
                if t: self.data_in(gid, nid, t[1], t[2], 'ExecuteUbergraph', -600)
                else: self.pure_stmt(gid, s, 'ExecuteUbergraph', -900)
            self.flush_pending()

    def after_graphs(self):
        self.load_nodes()
        self.where = {}; self.order = collections.defaultdict(list); self.machine_of = {}; self.aid = {}
        self.graph_temps = {}; self.graph_src = {}
        self.visit(self.root, 'ganim')
        for n in self.names:
            if self.kind(n) == 'SaveCachedPose': self.visit(n, 'ganim')
        lost = [n for n in self.names if n not in self.where]
        if lost: raise Unsupported('nodos sin conectar al grafo: %s' % lost[:4])
        self.spec.add('G', 'ganim', 'anim', 'AnimGraph')
        self.y = 0; self.emit_graph('ganim')
        for name in self.names:
            for pin, src in self.pose_inputs(name): self.spec.add('E', self.aid[src], '@out', self.aid[name], pin)
        self.emit_exposed()


def build(pkg):
    bp = KG.BP(pkg); dec = AnimDecompiler(bp, KG.load_sigs()); spec = dec.run()
    if dec.need: raise Unsupported('faltan firmas: %s' % sorted(dec.need)[:6])
    if spec.unsupported: raise Unsupported('avisos: %s' % spec.unsupported[:4])
    return dec, spec


if __name__ == '__main__':
    rows = {l.split('\t')[0].split('/')[-1]: l.rstrip('\n').split('\t') for l in open(os.path.join(ST, 'bp_classes.tsv'), encoding='utf-8')}
    for name in sys.argv[1:]:
        row = rows[name]; pkg = row[0]
        try: dec, spec = build(pkg)
        except Unsupported as e: print('NO SOPORTADO', name, ':', e); continue
        out = os.path.join(ST, 'graphspec', 'animgraph__' + pkg.replace('/', '__') + '.tsv'); spec.write(out)
        var = '|'.join(v for v in row[2].split('|') if v and not NODE.match(v))
        job = os.path.join(ST, 'jobs_animgraph_%s.tsv' % name)
        with open(job, 'w', encoding='utf-8', newline='\n') as f: f.write('bpprep\tspec:%s\t/Game/%s\t%s\t%s\n' % (out, pkg, name, var))
        print('%s: %d nodos de animación, %d grafos, %d líneas -> %s' % (name, len(dec.names), len(dec.order), len(spec.lines), job))

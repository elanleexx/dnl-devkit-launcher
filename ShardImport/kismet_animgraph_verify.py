"""Compara un Blueprint de animación reconstruido en el DevKit con el del juego:
nodos y tipos, enlaces de pose, datos de cada nodo, máquinas de estados, expresiones de los pines, grafo de eventos y variables.
Los índices internos se resuelven a nombres de nodo (GUID), así que el orden de compilación no influye.
Uso: python kismet_animgraph_verify.py <Nombre del Blueprint> ..."""
import os, sys, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kismet_graph as KG, kismet_animgraph as KA, prop_values as PV, cooked_props as CP
from kismet_graph import objinfo, short

DEV = P.DEV
if hasattr(sys.stdout, 'reconfigure'): sys.stdout.reconfigure(encoding='utf-8', errors='replace')


def canon(e, env):
    """Expresión sin temporales ni desplazamientos: forma comparable entre compilaciones."""
    if isinstance(e, list): return [canon(x, env) for x in e]
    if not isinstance(e, tuple) or not e: return e
    op = e[0]
    if op in ('InstanceVariable', 'LocalVariable', 'LocalOutVariable'):
        n = objinfo(e[1])[1]; return env.get(n, ('var', short(n)))
    if op in ('Context', 'Context_FailSilent'): return ('ctx', canon(e[1], env), canon(e[4], env))
    if op == 'FinalFunction': return ('call', short(objinfo(e[1])[1]), canon(e[2], env))
    if op == 'VirtualFunction': return ('call', e[1], canon(e[2], env))
    if op == 'StructMemberContext': return ('member', short(objinfo(e[1])[1]), canon(e[2], env))
    if op == 'ObjectConst': return ('obj', objinfo(e[1])[1])
    if op == 'FloatConst': return ('float', round(e[1], 4))
    return tuple([op] + [canon(x, env) if isinstance(x, (tuple, list)) else x for x in e[1:]])


def exposed_map(dec):
    """{nodo: {pin: expresión canónica}}"""
    out = {}
    for name, body in dec.exposed.items():
        env = {}; pins = {}
        for s in body:
            t = dec.assign_target(s)
            if t: pins[t[1]] = repr(canon(t[2], env)); continue
            if s[0] in ('Let', 'LetBool', 'LetObj') and s[1][0] in ('InstanceVariable', 'LocalVariable'):
                env[objinfo(s[1][1])[1]] = canon(s[2], env)
            elif dec.is_call(s):
                c = canon(s, env); inner = s[4] if s[0].startswith('Context') else s
                for i, a in enumerate(inner[2]):
                    if a[0] in ('InstanceVariable', 'LocalVariable') and (objinfo(a[1])[1] or '').startswith('CallFunc_'): env[objinfo(a[1])[1]] = ('out', c[1:2], i)
        out[name] = pins
    return out


def node_fields(dec, name):
    typ = dec.vals[name][1]; out = {}
    for k, v in dec.vals[name][2].items():
        if k[0] in KA.RUNTIME or (k[0] == 'BlendWeights' and typ in KA.BLEND_LISTS) or k[0] == 'LinkToCachingNode': continue
        if isinstance(v, tuple) and v[0] == 'struct' and v[1] in KA.POSE_STRUCTS: continue
        if k[0] in KA.POSE_ARRAYS: out[k] = len(v[2]); continue
        out[k] = v
    return out


def machines(dec):
    out = []
    for sm in dec.machines:
        st = []; baked = sm[('Transitions', 0)][2]
        for s in sm[('States', 0)][2]:
            tr = []
            for t in s[('Transitions', 0)][2]:
                b = baked[t[('TransitionIndex', 0)]]
                tr.append((dec.names[t[('CanTakeDelegateIndex', 0)]], sm[('States', 0)][2][b[('NextState', 0)]][('StateName', 0)][1],
                           round(b[('CrossfadeDuration', 0)], 4), b[('CrossfadeMode', 0)][1], b[('LogicType', 0)][1], t[('bDesiredTransitionReturnValue', 0)]))
            st.append((s[('StateName', 0)][1], dec.names[s[('StateRootNodeIndex', 0)]], tr))
        out.append((sm[('MachineName', 0)][1], sm[('States', 0)][2][sm[('InitialState', 0)]][('StateName', 0)][1], st))
    return out


class EventOnly(KA.AnimDecompiler):
    def after_graphs(self): pass


def event_lines(bp):
    sp = EventOnly(bp, KG.load_sigs()).run()
    return [l if l[0] != 'N' else l[:4] for l in sp.lines]


def variables(bp, root):
    c = [e for e in bp.ex if e['name'].startswith('Default__')][0]
    v, _ = PV.tagged(bp.p, c['off'], c['size'])
    return {k: x for k, x in v.items() if not KA.NODE.match(k[0])}


def verify(pkg):
    bad = []
    g = KA.AnimDecompiler(KG.BP(pkg), KG.load_sigs()); d = KA.AnimDecompiler(KG.BP(pkg, DEV), KG.load_sigs())
    g.load_nodes(); d.load_nodes()
    if set(g.names) != set(d.names):
        bad.append('nodos solo en el juego %s | solo en el DevKit %s' % (sorted(set(g.names) - set(d.names))[:4], sorted(set(d.names) - set(g.names))[:4]))
    same = [n for n in g.names if n in d.names]
    if g.root != d.root: bad.append('raíz distinta: %s / %s' % (g.root, d.root))
    for n in same:
        a, b = sorted(g.pose_inputs(n)), sorted(d.pose_inputs(n))
        if a != b: bad.append('enlaces %s: juego %s | DevKit %s' % (n, a, b))
        if g.vals[n][1] != d.vals[n][1]: bad.append('tipo %s: %s / %s' % (n, g.vals[n][1], d.vals[n][1]))
        for x in PV.diff(node_fields(g, n), node_fields(d, n), n): bad.append('valor %s: juego %s | DevKit %s' % (x[0], str(x[1])[:110], str(x[2])[:110]))
        ca, cb = g.cache_target(n), d.cache_target(n)
        if ca != cb: bad.append('caché %s: %s / %s' % (n, ca, cb))
    if machines(g) != machines(d): bad.append('máquinas de estados: juego %s | DevKit %s' % (str(machines(g))[:500], str(machines(d))[:500]))
    ea, eb = exposed_map(g), exposed_map(d)
    for n in sorted(set(ea) | set(eb)):
        if ea.get(n) != eb.get(n): bad.append('pines %s:\n      juego  %s\n      DevKit %s' % (n, str(ea.get(n))[:600], str(eb.get(n))[:600]))
    la, lb = event_lines(g.bp), event_lines(d.bp)
    if la != lb and KG.canonical(la) != KG.canonical(lb): bad.append('grafo de eventos distinto (%d / %d líneas)' % (len(la), len(lb)))
    va, vb = variables(g.bp, None), variables(d.bp, DEV)
    for x in PV.diff(va, vb): bad.append('variable %s: juego %s | DevKit %s' % (x[0], str(x[1])[:90], str(x[2])[:90]))
    return bad, len(same), sum(len(v) for v in ea.values())


if __name__ == '__main__':
    rows = {l.split('\t')[0].split('/')[-1]: l.split('\t')[0] for l in open(os.path.join(KG.ST, 'bp_classes.tsv'), encoding='utf-8')}
    total = 0
    for name in sys.argv[1:]:
        bad, n, p = verify(rows[name]); total += len(bad)
        print('%-8s %s: %d nodos, %d pines conectados, %d diferencias' % ('IGUAL' if not bad else 'DISTINTO', name, n, p, len(bad)))
        for b in bad[:30]: print('   -', b)
    sys.exit(1 if total else 0)

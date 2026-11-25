"""Clasifica los Blueprints de TheShard según su código (decodificado del juego):
  trivial : sin lógica propia. Ubergraph vacío (solo saltos/flujo) y, como mucho, UserConstructionScript que solo llama a la del
            padre. Con las variables (NewVariables) y los grafos base vacíos, compilarlo reproduce lo mismo.
  logica  : el resto (eventos, funciones propias, llamadas...). Necesita reconstruir los grafos.
  anim    : Blueprints de animación (el grafo de animación va aparte).
Además lista las variables propias de cada uno (propiedades de la clase generada que no son componentes del SCS ni temporales
del compilador). Salida: Staging\\ShardPipeline\\bp_classes.tsv  (paquete \t tipo \t var1|var2|...)"""
import os, sys, struct, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP
import pkg_patch as PP
import kismet_decode as KD
from concurrent.futures import ThreadPoolExecutor
ST = P.ST
FLOW = {'PushExecutionFlow', 'PopExecutionFlow', 'Jump', 'ComputedJump', 'Return', 'Nothing', 'EndOfScript', 'LocalVariable', 'PopExecutionFlowIfNot'}
TEMP_PREFIX = ('K2Node_', 'CallFunc_', 'Temp_', 'UberGraphFrame', 'Array_', 'LocalVar_')

def safe_ref(p, v):
    try: return p.obj_ref(v)
    except Exception: return ('?', v)

def classify(pkg, kind):
    p = CP.Pkg(pkg); s, ex = PP.exports(p.b)
    outers = [struct.unpack_from('<i', p.b, e['entry'] + 8)[0] for e in ex]
    gen = [k for k, e in enumerate(ex) if e['cls'].endswith('BlueprintGeneratedClass')]
    if not gen: return 'sin_clase', [], False
    g = gen[0] + 1
    trivial = True; calls_parent = False
    for k, e in enumerate(ex):
        if e['cls'] != 'Function' or outers[k] != g: continue
        stmts, info = KD.decode_function(p.b[e['off']:e['off'] + e['size']], p.names, lambda v: safe_ref(p, v))
        if e['name'].startswith('ExecuteUbergraph'):
            if any(st[0] not in FLOW for _, st in stmts): trivial = False
        elif e['name'] == 'UserConstructionScript':
            for _, st in stmts:
                if st[0] in FLOW: continue
                if st[0] == 'FinalFunction' and st[1][2] and st[1][2][1].endswith('UserConstructionScript') and not st[2]: calls_parent = True; continue
                trivial = False
        else: trivial = False                                   # eventos o funciones propias
    # variables propias: propiedades cuyo outer es la clase generada
    scs_vars = set()
    for k, e in enumerate(ex):
        if e['cls'] == 'SCS_Node':
            t, _ = p.tags(e['off'], e['size'])
            for n, ty, extra, sz, ai, vo in t:
                if n == 'VariableName': scs_vars.add(p.fname_at(vo))
        # widgets de un WidgetBlueprint: el editor crea sus variables desde el árbol de widgets (si se añaden, «Duplicate property»)
        elif k < len(outers) and outers[k] and ex[outers[k] - 1]['cls'] == 'WidgetTree': scs_vars.add(e['name'])
    vars_ =[e['name'] for k, e in enumerate(ex) if outers[k] == g and e['cls'].endswith('Property')
             and not e['name'].startswith(TEMP_PREFIX) and e['name'] not in scs_vars]
    if kind == 'AnimBlueprintGeneratedClass': return 'anim', vars_, calls_parent
    return ('trivial' if trivial else 'logica'), vars_, calls_parent

if __name__ == '__main__':
    rows = [l.rstrip('\n').split('\t') for l in open(os.path.join(ST, 'bp_list.tsv'), encoding='utf-8') if l.strip()]
    def one(r):
        try: return r[0], classify(r[0], r[1])
        except Exception as e: return r[0], ('error:' + str(e)[:60], [], False)
    with ThreadPoolExecutor(8) as ex: res = list(ex.map(one, rows))
    with open(os.path.join(ST, 'bp_classes.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for pkg, (k, v, cp) in res: f.write('%s\t%s\t%s\t%s\n' % (pkg, k, '|'.join(v), 'P' if cp else '-'))
    c = collections.Counter(k for _, (k, v, cp) in res)
    print(dict(c)); print('variables en total:', sum(len(v) for _, (k, v, cp) in res), '| llaman a la construcción del padre:', sum(1 for _, (k, v, cp) in res if cp))


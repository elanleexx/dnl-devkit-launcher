"""Pseudocódigo legible de las funciones de un Blueprint del juego (a partir del bytecode decodificado).
Uso: python kismet_pseudo.py <paquete> [funcion]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cooked_props as CP, pkg_patch as PP, kismet_decode as KD

def short(r):
    if not r: return 'None'
    s = r[1] if isinstance(r, tuple) else str(r)
    return s.split('.')[-1] if '.' in s else s.split('/')[-1]

def ex(e):
    if not isinstance(e, tuple): return str(e)
    op = e[0]
    if op == 'obj': return short(e[2])
    if op in ('LocalVariable', 'InstanceVariable', 'LocalOutVariable', 'DefaultVariable'): return ex(e[1])
    if op == 'Self': return 'self'
    if op in ('IntConst', 'FloatConst', 'ByteConst', 'IntConstByte'): return repr(e[1])
    if op in ('StringConst', 'UnicodeStringConst'): return repr(e[1])
    if op == 'NameConst': return "N'%s'" % e[1]
    if op in ('True', 'False'): return op.lower()
    if op in ('IntZero', 'IntOne'): return '0' if op == 'IntZero' else '1'
    if op == 'NoObject': return 'None'
    if op == 'ObjectConst': return ex(e[1])
    if op in ('VectorConst', 'RotationConst'): return '%s%s' % (op[:3], tuple(round(x, 3) for x in e[1]))
    if op in ('VirtualFunction', 'FinalFunction', 'CallMulticastDelegate'):
        f = e[1] if op == 'VirtualFunction' else ex(e[1])
        return '%s(%s)' % (f, ', '.join(ex(a) for a in e[2]))
    if op in ('Context', 'Context_FailSilent', 'ClassContext'): return '%s.%s' % (ex(e[1]), ex(e[4]))
    if op == 'StructMemberContext': return '%s.%s' % (ex(e[2]), ex(e[1]))
    if op in ('DynamicCast', 'MetaCast', 'ObjToInterfaceCast', 'CrossInterfaceCast'): return 'Cast<%s>(%s)' % (ex(e[1]), ex(e[2]))
    if op == 'PrimitiveCast': return 'prim%d(%s)' % (e[1], ex(e[2]))
    if op == 'StructConst': return '%s{%s}' % (ex(e[1]), ', '.join(ex(a) for a in e[3]))
    if op == 'SetArray': return '%s = [%s]' % (ex(e[1]), ', '.join(ex(a) for a in e[2]))
    if op == 'TextConst': return 'Text(%s)' % ex(e[1])
    if op == 'SkipOffsetConst': return '@%d' % e[1]
    if op == 'BindDelegate': return 'Bind(%s, %s, %s)' % (e[1], ex(e[2]), ex(e[3]))
    if op == 'InstanceDelegate': return 'Delegate(%s)' % e[1]
    return op + '(' + ', '.join(ex(a) for a in e[1:]) + ')'

def stmt(at, e):
    op = e[0]
    if op in ('Let', 'LetBool', 'LetObj', 'LetWeakObjPtr', 'LetDelegate', 'LetMulticastDelegate'): return '%5d  %s = %s' % (at, ex(e[1]), ex(e[2]))
    if op == 'Jump': return '%5d  goto %d' % (at, e[1])
    if op == 'JumpIfNot': return '%5d  if not (%s) goto %d' % (at, ex(e[2]), e[1])
    if op == 'PushExecutionFlow': return '%5d  push %d' % (at, e[1])
    if op == 'PopExecutionFlow': return '%5d  pop' % at
    if op == 'PopExecutionFlowIfNot': return '%5d  pop if not (%s)' % (at, ex(e[1]))
    if op == 'ComputedJump': return '%5d  goto [%s]' % (at, ex(e[1]))
    if op == 'Return': return '%5d  return %s' % (at, ex(e[1]) if e[1][0] != 'Nothing' else '')
    if op == 'EndOfScript': return '%5d  end' % at
    return '%5d  %s' % (at, ex(e))

if __name__ == '__main__':
    p = CP.Pkg(sys.argv[1]); s, exps = PP.exports(p.b)
    for e in exps:
        if e['cls'] != 'Function' or (len(sys.argv) > 2 and e['name'] != sys.argv[2]): continue
        st, info = KD.decode_function(p.b[e['off']:e['off'] + e['size']], p.names, lambda v: (lambda: p.obj_ref(v))())
        print('--- %s  (%d bytes)' % (e['name'], info['mem']))
        for at, x in st: print(stmt(at, x))

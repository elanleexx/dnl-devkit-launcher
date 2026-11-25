"""Decodificador del bytecode Kismet (UE 4.5) de los paquetes cocinados de Dark and Light.
En disco: referencia a objeto/propiedad = int32 (índice de paquete), FName = 8 bytes (índice, número).
En memoria (lo que usan los saltos): puntero = 8 bytes, FName = 12 bytes (editor con nombres que conservan mayúsculas).
Cada función se valida: tras decodificar, la posición en disco debe coincidir con ScriptStorageSize y la de memoria con
BytecodeBufferSize. Devuelve una lista de sentencias [(offset_memoria, árbol)] con árboles (op, args...)."""
import struct

T = {0x00: 'LocalVariable', 0x01: 'InstanceVariable', 0x02: 'DefaultVariable', 0x04: 'Return', 0x06: 'Jump', 0x07: 'JumpIfNot',
     0x09: 'Assert', 0x0B: 'Nothing', 0x0F: 'Let', 0x12: 'ClassContext', 0x13: 'MetaCast', 0x14: 'LetBool', 0x15: 'EndParmValue',
     0x16: 'EndFunctionParms', 0x17: 'Self', 0x18: 'Skip', 0x19: 'Context', 0x1A: 'Context_FailSilent', 0x1B: 'VirtualFunction',
     0x1C: 'FinalFunction', 0x1D: 'IntConst', 0x1E: 'FloatConst', 0x1F: 'StringConst', 0x20: 'ObjectConst', 0x21: 'NameConst',
     0x22: 'RotationConst', 0x23: 'VectorConst', 0x24: 'ByteConst', 0x25: 'IntZero', 0x26: 'IntOne', 0x27: 'True', 0x28: 'False',
     0x29: 'TextConst', 0x2A: 'NoObject', 0x2B: 'TransformConst', 0x2C: 'IntConstByte', 0x2E: 'DynamicCast', 0x2F: 'StructConst',
     0x30: 'EndStructConst', 0x31: 'SetArray', 0x32: 'EndArray', 0x34: 'UnicodeStringConst', 0x38: 'PrimitiveCast',
     0x42: 'StructMemberContext', 0x43: 'LetMulticastDelegate', 0x44: 'LetDelegate', 0x48: 'LocalOutVariable',
     0x4B: 'InstanceDelegate', 0x4C: 'PushExecutionFlow', 0x4D: 'PopExecutionFlow', 0x4E: 'ComputedJump',
     0x4F: 'PopExecutionFlowIfNot', 0x50: 'Breakpoint', 0x51: 'InterfaceContext', 0x52: 'ObjToInterfaceCast', 0x53: 'EndOfScript',
     0x54: 'CrossInterfaceCast', 0x5A: 'WireTracepoint', 0x5B: 'SkipOffsetConst', 0x5C: 'AddMulticastDelegate',
     0x5D: 'ClearMulticastDelegate', 0x5E: 'Tracepoint', 0x5F: 'LetObj', 0x60: 'LetWeakObjPtr', 0x61: 'BindDelegate',
     0x62: 'RemoveMulticastDelegate', 0x63: 'CallMulticastDelegate'}

class DecodeError(Exception): pass

class Reader:
    def __init__(self, b, names, objref):
        self.b = b; self.d = 0; self.m = 0; self.names = names; self.objref = objref
    def u8(self): v = self.b[self.d]; self.d += 1; self.m += 1; return v
    def i32(self): v, = struct.unpack_from('<i', self.b, self.d); self.d += 4; self.m += 4; return v
    def u16(self): v, = struct.unpack_from('<H', self.b, self.d); self.d += 2; self.m += 2; return v
    def f32(self): v, = struct.unpack_from('<f', self.b, self.d); self.d += 4; self.m += 4; return v
    def obj(self): v, = struct.unpack_from('<i', self.b, self.d); self.d += 4; self.m += 8; return ('obj', v, self.objref(v))
    def name(self):
        i, n = struct.unpack_from('<ii', self.b, self.d); self.d += 8; self.m += 12
        s = self.names[i] if 0 <= i < len(self.names) else '?%d' % i
        return s if n == 0 else '%s_%d' % (s, n - 1)
    def skip(self): return self.i32()                            # CodeSkipSizeType = uint32 (offset en memoria)
    def cstr(self):
        e = self.b.index(b'\0', self.d); s = self.b[self.d:e].decode('latin1'); n = e - self.d + 1; self.d += n; self.m += n; return s
    def wstr(self):
        e = self.d
        while self.b[e:e + 2] != b'\0\0': e += 2
        s = self.b[self.d:e].decode('utf-16le'); n = e - self.d + 2; self.d += n; self.m += n; return s

def expr(r):
    at = r.m; op = r.u8(); t = T.get(op)
    if t is None: raise DecodeError('opcode desconocido 0x%02X en %d' % (op, at))
    if t in ('LocalVariable', 'InstanceVariable', 'DefaultVariable', 'LocalOutVariable'): return (t, r.obj())
    if t in ('Return', 'ComputedJump', 'PopExecutionFlowIfNot', 'InterfaceContext', 'ClearMulticastDelegate'): return (t, expr(r))
    if t in ('Jump', 'PushExecutionFlow', 'SkipOffsetConst'): return (t, r.skip())
    if t == 'JumpIfNot': s = r.skip(); return (t, s, expr(r))
    if t == 'Assert': ln = r.u16(); dbg = r.u8(); return (t, ln, dbg, expr(r))
    if t in ('Nothing', 'EndParmValue', 'EndFunctionParms', 'Self', 'IntZero', 'IntOne', 'True', 'False', 'NoObject', 'EndStructConst',
             'EndArray', 'PopExecutionFlow', 'Breakpoint', 'EndOfScript', 'WireTracepoint', 'Tracepoint'): return (t,)
    if t in ('Let', 'LetBool', 'LetObj', 'LetWeakObjPtr', 'LetDelegate', 'LetMulticastDelegate', 'AddMulticastDelegate', 'RemoveMulticastDelegate'):
        return (t, expr(r), expr(r))
    if t in ('Context', 'Context_FailSilent', 'ClassContext'):
        o = expr(r); s = r.skip(); p = r.obj(); rsize = r.u8()     # byte de tamaño del valor (heredado de UE3)
        return (t, o, s, p, expr(r))
    if t in ('MetaCast', 'DynamicCast', 'ObjToInterfaceCast', 'CrossInterfaceCast'): c = r.obj(); return (t, c, expr(r))
    if t == 'Skip': s = r.skip(); return (t, s, expr(r))
    if t in ('VirtualFunction', 'FinalFunction', 'CallMulticastDelegate'):
        f = r.name() if t == 'VirtualFunction' else r.obj(); args = []
        while True:
            a = expr(r)
            if a[0] == 'EndFunctionParms': break
            args.append(a)
        return (t, f, args)
    if t == 'IntConst': return (t, r.i32())
    if t == 'FloatConst': return (t, r.f32())
    if t == 'StringConst': return (t, r.cstr())
    if t == 'UnicodeStringConst': return (t, r.wstr())
    if t == 'ObjectConst': return (t, r.obj())
    if t in ('NameConst', 'InstanceDelegate'): return (t, r.name())
    if t in ('RotationConst', 'VectorConst'): return (t, struct.unpack('<3f', bytes(r.u8() for _ in range(12))))
    if t == 'TransformConst': return (t, struct.unpack('<10f', bytes(r.u8() for _ in range(40))))
    if t in ('ByteConst', 'IntConstByte'): return (t, r.u8())
    if t == 'TextConst': return (t, expr(r), expr(r), expr(r))     # fuente, clave, espacio de nombres
    if t == 'StructConst':
        s = r.obj(); size = r.i32(); items = []
        while True:
            a = expr(r)
            if a[0] == 'EndStructConst': break
            items.append(a)
        return (t, s, size, items)
    if t == 'SetArray':
        target = expr(r); items = []
        while True:
            a = expr(r)
            if a[0] == 'EndArray': break
            items.append(a)
        return (t, target, items)
    if t == 'PrimitiveCast': k = r.u8(); return (t, k, expr(r))
    if t == 'StructMemberContext': p = r.obj(); return (t, p, expr(r))
    if t == 'BindDelegate': n = r.name(); return (t, n, expr(r), expr(r))
    raise DecodeError('sin implementar: ' + t)

def decode_function(export_bytes, names, objref):
    """Localiza la cabecera de script (tamaño en memoria, tamaño en disco) y decodifica. Devuelve (sentencias, info)."""
    b = export_bytes
    # tags (None = 8) + bHasGuid?(4) + Next(4) + SuperStruct(4) + Children(4) + BytecodeBufferSize + ScriptStorageSize
    o = 8 + 4 + 4 + 4 + 4
    mem, disk = struct.unpack_from('<ii', b, o); o += 8
    if not (0 <= disk <= len(b) - o and disk <= mem):
        raise DecodeError('cabecera de script no reconocida (%d, %d)' % (mem, disk))
    code = b[o:o + disk]
    r = Reader(code, names, objref); stmts = []
    while r.d < len(code):
        at = r.m; e = expr(r); stmts.append((at, e))
        if e[0] == 'EndOfScript': break
    ok = (r.d == disk and r.m == mem)
    return stmts, {'mem': mem, 'disk': disk, 'end_disk': r.d, 'end_mem': r.m, 'ok': ok, 'trailer': b[o + disk:]}

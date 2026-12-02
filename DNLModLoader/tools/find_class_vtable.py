"""Tabla virtual de una clase nativa en DNL.exe / DNLServer.exe (sin RTTI ni nombres): el texto UTF-16 del nombre de la clase ->
quien lo pasa en rdx a su GetPrivateStaticClass (lea rdx,[nombre]; call) -> el ClassConstructor que guarda en [UClass+0x90] -> el
InternalConstructor, que escribe la tabla en [objeto] (y la de la interfaz en [objeto+0x28]). Devuelve también el constructor base al
que llama y el tamaño de la clase ([UClass+0x40]). Solo lectura. Uso: python -I find_class_vtable.py <exe> Clase1 Clase2 ..."""
import re, struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from capstone import x86

LEA_RDX = bytes([0x48, 0x8D, 0x15])

def rip_target(ins):
    for op in ins.operands:
        if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP: return ins.address + ins.size + op.mem.disp

def find_class(g, T, t, name):
    w = name.encode('utf-16le') + bytes(2); res = []; seen = set()
    for m in re.finditer(re.escape(w), g.b):
        r = g.rva_of(m.start())
        if r is None: continue
        for mm in re.finditer(re.escape(LEA_RDX), T):
            i = mm.start()
            if t[1] + i + 7 + struct.unpack_from('<i', T, i + 3)[0] != r: continue
            nxt = list(g.md.disasm(T[i:i + 40], t[1] + i))[1:4]
            cl = next((a for a in nxt if a.mnemonic == 'call' and a.operands[0].type == x86.X86_OP_IMM), None)
            if not cl: continue
            f = g.func_at(cl.operands[0].imm)
            if not f or f[0] in seen: continue
            seen.add(f[0])
            ctor = size = None
            ins = g.insns(f)
            for k, a in enumerate(ins):
                if a.mnemonic == 'mov' and a.operands[0].type == x86.X86_OP_MEM and a.operands[0].mem.disp == 0x90 and k and ins[k - 1].mnemonic == 'lea':
                    ctor = rip_target(ins[k - 1])
                if a.mnemonic == 'mov' and a.operands[0].type == x86.X86_OP_MEM and a.operands[0].mem.disp == 0x40 and a.operands[1].type == x86.X86_OP_IMM:
                    size = a.operands[1].imm
            if not ctor: continue
            cf = g.func_at(ctor); vt = []; base = None
            ci = g.insns(cf) if cf else []
            for k, a in enumerate(ci):
                if a.mnemonic == 'call' and a.operands[0].type == x86.X86_OP_IMM and base is None: base = a.operands[0].imm
                if k and a.mnemonic == 'mov' and a.operands[0].type == x86.X86_OP_MEM and a.operands[0].mem.base != x86.X86_REG_RIP \
                        and a.operands[0].mem.disp in (0, 0x28) and a.operands[1].type == x86.X86_OP_REG:
                    pv = ci[k - 1]
                    if pv.mnemonic == 'lea' and rip_target(pv): vt.append((a.operands[0].mem.disp, rip_target(pv)))
            res.append((cl.address, f[0], ctor, size, base, vt))
    return res

def main(path, names):
    g = PE(path); t = next(x for x in g.secs if x[0] == '.text'); T = g.b[t[3]:t[3] + t[4]]
    for n in names:
        for call, gpsc, ctor, size, base, vt in find_class(g, T, t, n):
            print('%-42s GetPrivateStaticClass %X  tamaño %s  InternalConstructor %X (llama a %s)  tablas %s' % (n, gpsc, hex(size) if size else '?', ctor,
                  '%X' % base if base else '-', ' '.join('+%X:%X' % v for v in vt)))

if __name__ == '__main__': main(sys.argv[1], sys.argv[2:])

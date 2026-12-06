"""Busca la tabla virtual de una clase nativa por su nombre: texto UTF-16 del nombre -> función que lo usa (GetPrivateStaticClass)
-> punteros a funciones que pasa (lea r, [rip+X]) -> la que escribe una tabla virtual en el objeto (lea rax,[vtable]; mov [rcx/rbx],rax).
Solo lectura. Uso: python -I find_vtables.py <exe o dll> Clase1 Clase2 ..."""
import re, struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from capstone import x86

def lea_targets(g, f):
    out = []
    for ins in g.insns(f):
        if ins.mnemonic == 'lea' and ins.operands[1].type == x86.X86_OP_MEM and ins.operands[1].mem.base == x86.X86_REG_RIP:
            out.append((ins.address, ins.address + ins.size + ins.operands[1].mem.disp, ins.reg_name(ins.operands[0].reg)))
    return out

def sec_of(g, rva):
    for s in g.secs:
        if s[1] <= rva < s[1] + s[2]: return s[0]

def vtables_written(g, f, depth=0):
    """leas a .rdata seguidas de un mov [reg], reg en la función (y en las que llama directamente, 1 nivel)"""
    res = []; ins = g.insns(f)
    for i, a in enumerate(ins):
        if a.mnemonic == 'lea' and a.operands[1].type == x86.X86_OP_MEM and a.operands[1].mem.base == x86.X86_REG_RIP:
            tgt = a.address + a.size + a.operands[1].mem.disp
            if sec_of(g, tgt) != '.rdata': continue
            for b in ins[i + 1:i + 4]:
                if b.mnemonic == 'mov' and b.operands[0].type == x86.X86_OP_MEM and b.operands[0].mem.disp == 0 and b.operands[1].type == x86.X86_OP_REG and b.operands[1].reg == a.operands[0].reg:
                    res.append(tgt); break
    if depth == 0:
        for a in ins:
            if a.mnemonic in ('call', 'jmp') and a.operands[0].type == x86.X86_OP_IMM:
                ff = g.func_at(a.operands[0].imm)
                if ff and ff[1] - ff[0] < 0x800: res += [('sub', v) for v in vtables_written(g, ff, 1)]
    return res

def main(path, names):
    g = PE(path); t = next(x for x in g.secs if x[0] == '.text'); T = g.b[t[3]:t[3] + t[4]]
    for name in names:
        w = name.encode('utf-16le') + b'\0\0'
        offs = [m.start() for m in re.finditer(re.escape(b'\0\0' + w), g.b)]
        rvas = [g.rva_of(o + 2) for o in offs]
        print('==', name, ' texto:', ' '.join('%X' % r for r in rvas))
        for r in rvas:
            # instrucciones lea rip-relativas que apuntan al texto
            for m in re.finditer(rb'\x48\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]|\x4c\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]', T):
                i = m.start(); disp = struct.unpack_from('<i', T, i + 3)[0]
                if t[1] + i + 7 + disp != r: continue
                f = g.func_at(t[1] + i)
                print('  usado en %X (función %X-%X)' % (t[1] + i, f[0], f[1]) if f else '  usado en %X' % (t[1] + i))
                if not f: continue
                for addr, tgt, reg in lea_targets(g, f):
                    if sec_of(g, tgt) != '.text': continue
                    ff = g.func_at(tgt)
                    if not ff or ff[0] != tgt: continue
                    vt = vtables_written(g, ff)
                    if vt: print('    puntero a función %X -> tablas: %s' % (tgt, ' '.join(('%X' % v) if isinstance(v, int) else ('(%X)' % v[1]) for v in vt)))

if __name__ == '__main__': main(sys.argv[1], sys.argv[2:])

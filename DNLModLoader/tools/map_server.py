"""Busca en DNLServer.exe las direcciones que el cargador usa en DNL.exe. Solo lectura.
Método: cada dirección de código está dentro de una función de DNL.exe (tabla .pdata); se busca en el servidor la función con los
mismos bytes, ignorando los desplazamientos relativos (call/jmp rel32 y operandos [rip+disp32]), y se aplica el mismo desplazamiento
dentro de ella. Los datos globales y los textos se localizan por las instrucciones [rip+disp32] que los usan en funciones emparejadas.
Uso: python -I map_server.py <carpeta Win64>"""
import struct, sys, collections, os
sys.path.insert(0, r'D:\DarkandLightEditor\Tools\pylibs')
import capstone
from capstone import x86

class PE:
    def __init__(self, path):
        self.b = b = open(path, 'rb').read()
        pe = struct.unpack_from('<I', b, 0x3C)[0]; opt = pe + 24
        self.stamp = struct.unpack_from('<I', b, pe + 8)[0]
        self.base = struct.unpack_from('<Q', b, opt + 24)[0]
        n = struct.unpack_from('<H', b, pe + 6)[0]; so = opt + struct.unpack_from('<H', b, pe + 20)[0]
        self.secs = []
        for i in range(n):
            name = b[so + i * 40:so + i * 40 + 8].rstrip(b'\0').decode()
            vs, va, rs, ra = struct.unpack_from('<IIII', b, so + i * 40 + 8)
            self.secs.append((name, va, max(vs, rs), ra, rs))
        exc_rva, exc_size = struct.unpack_from('<II', b, opt + 112 + 3 * 8)
        o = self.off(exc_rva)
        self.funcs = sorted({struct.unpack_from('<II', b, o + i * 12) for i in range(exc_size // 12)})
        self.starts = [f[0] for f in self.funcs]
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64); self.md.detail = True
        self._sig = {}
    def off(self, rva):
        for _, va, sz, ra, rs in self.secs:
            if va <= rva < va + sz: return rva - va + ra
    def rva_of(self, o):
        for _, va, sz, ra, rs in self.secs:
            if ra <= o < ra + rs: return o - ra + va
    def read(self, rva, n): o = self.off(rva); return self.b[o:o + n]
    def func_at(self, rva):
        import bisect
        i = bisect.bisect_right(self.starts, rva) - 1
        if i >= 0 and self.funcs[i][0] <= rva < self.funcs[i][1]: return self.funcs[i]
    def insns(self, f):
        return list(self.md.disasm(self.read(f[0], f[1] - f[0]), f[0]))
    def sig(self, f):
        """bytes de la función con los desplazamientos relativos a cero + lista de (rva instr, destino) de las referencias rip"""
        if f in self._sig: return self._sig[f]
        code = bytearray(self.read(f[0], f[1] - f[0])); refs = []
        for ins in self.md.disasm(bytes(code), f[0]):
            rel = ins.address - f[0]
            for op in ins.operands:
                if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
                    d = ins.disp_offset
                    code[rel + d:rel + d + 4] = b'\0\0\0\0'; refs.append((ins.address, ins.address + ins.size + op.mem.disp, 'mem'))
                elif op.type == x86.X86_OP_IMM and ins.group(capstone.CS_GRP_JUMP) or op.type == x86.X86_OP_IMM and ins.group(capstone.CS_GRP_CALL):
                    if ins.imm_size == 4 or (ins.size >= 5 and ins.bytes[0] in (0xE8, 0xE9)) or (ins.bytes[0] == 0x0F and ins.size == 6):
                        d = ins.imm_offset
                        code[rel + d:rel + d + 4] = b'\0\0\0\0'
                    refs.append((ins.address, op.imm, 'code'))
        self._sig[f] = (bytes(code), refs)
        return self._sig[f]

def match_func(c, s, fc, by_len):
    """función del servidor con la misma firma enmascarada que fc (única)"""
    sc = c.sig(fc)[0]
    cands = [f for f in by_len.get(fc[1] - fc[0], []) if s.sig(f)[0] == sc]
    return cands

def main(win64):
    c = PE(os.path.join(win64, 'DNL.exe')); s = PE(os.path.join(win64, 'DNLServer.exe'))
    print('DNL.exe %08X | DNLServer.exe %08X | funciones %d / %d' % (c.stamp, s.stamp, len(c.funcs), len(s.funcs)))
    by_len = collections.defaultdict(list)
    for f in s.funcs: by_len[f[1] - f[0]].append(f)
    res = {}
    code = {'kLoadMods': 0x4E5010, 'kProbe': 0x4E55AA, 'kLoadModsSkip': 0x1801982, 'kLoadPackageAsync': 0xE3F720, 'kTechInit': 0x2C28C0,
            'kStaticLoadObject': 0xE9EC70, 'kSavePetCheck': 0x4B197F, 'kSavePetErr7': 0x4B18EE, 'kSavePetErr': 0x4B18F9, 'kSavePetOk': 0x4B199B}
    pairs = {}
    for k, rva in code.items():
        fc = c.func_at(rva)
        m = match_func(c, s, fc, by_len)
        if len(m) == 1:
            pairs[fc] = m[0]; res[k] = m[0][0] + (rva - fc[0])
            print('%-18s %07X -> %07X   (función %X+%X)' % (k, rva, res[k], fc[0], rva - fc[0]))
        else:
            print('%-18s %07X -> ?? (%d candidatas para la función %X, %d bytes)' % (k, rva, len(m), fc[0], fc[1] - fc[0]))
    # datos: buscar referencias rip en funciones emparejadas; si no hay, buscar en todo DNL.exe funciones que lo usan y emparejarlas
    data = {'kGEngine': 0x329A698, 'kGMalloc': 0x327DA90, 'kObjectClass': 0x3331DD0, 'kPetErrGlobal': 0x323D5B8,
            'fmt1': 0x28C53E8, 'fmt2': 0x28C5418, 'fmt3': 0x28C5438, 'fmt4': 0x28C5320}
    text = next(x for x in c.secs if x[0] == '.text')
    tb = c.b[text[3]:text[3] + text[4]]
    for k, target in data.items():
        votes = collections.Counter(); tried = 0
        # posiciones de .text cuyo disp32 apunta al objetivo suponiendo que el disp es lo último de la instrucción (o hay un imm8/imm32 detrás)
        cand_funcs = []
        for tail in (0, 1, 4):
            for i in range(len(tb) - 4):
                pass
            break
        import re
        for i in range(0, len(tb) - 4):
            d = struct.unpack_from('<i', tb, i)[0]
            r = text[1] + i
            if r + 4 + d == target or r + 5 + d == target or r + 8 + d == target:
                f = c.func_at(r)
                if f and f not in cand_funcs: cand_funcs.append(f)
            if len(cand_funcs) >= 40: break
        for fc in cand_funcs:
            m = match_func(c, s, fc, by_len)
            if len(m) != 1: continue
            tried += 1
            cr = c.sig(fc)[1]; sr = s.sig(m[0])[1]
            if len(cr) != len(sr): continue
            for (ca, ct, kind), (sa, st, _) in zip(cr, sr):
                if kind == 'mem' and ct == target: votes[st] += 1
            if tried >= 12: break
        if votes:
            best, n = votes.most_common(1)[0]
            extra = ''
            if k.startswith('fmt'): extra = repr(s.read(best, 40).decode('utf-16le', 'ignore').split('\0')[0])
            print('%-18s %07X -> %07X   (%d votos de %d funciones, otros %s) %s' % (k, target, best, n, tried, dict(list(votes.items())[1:3]), extra))
            res[k] = best
        else:
            print('%-18s %07X -> ?? (%d funciones candidatas, %d emparejadas)' % (k, target, len(cand_funcs), tried))
    # entrada de la tabla virtual que apunta a LoadGameMods
    if 'kLoadMods' in res:
        want = struct.pack('<Q', s.base + res['kLoadMods']); hits = []; i = s.b.find(want)
        while i >= 0: hits.append(s.rva_of(i)); i = s.b.find(want, i + 1)
        print('%-18s 2EC4E70 -> %s' % ('kLoadModsSlot', ' '.join('%07X' % h for h in hits)))
        if len(hits) == 1: res['kLoadModsSlot'] = hits[0]
    # comprobaciones de bytes en los sitios que se parchean
    chk = {'kLoadModsSkip': '7e20488d55c0e8', 'kLoadPackageAsync': '48895c2408488974241048897c2420', 'kTechInit': '488bc45553488d68a14881ecd8000000',
           'kSavePetCheck': 'f780f016000000020000', 'kLoadMods': '4c8bdc4588431849895310554157498dab28feffff4881ec', 'kProbe': '488d15'}
    for k, h in chk.items():
        if k in res: print('  bytes %-16s %s' % (k, 'OK' if s.read(res[k], len(h) // 2).hex() == h else 'DISTINTOS: ' + s.read(res[k], len(h) // 2).hex()))
    print('RESULT', {k: '0x%X' % v for k, v in res.items()})

if __name__ == "__main__": main(sys.argv[1])

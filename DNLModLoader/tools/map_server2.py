"""Segunda pasada: localiza en DNLServer.exe los puntos que la comparación de funciones enteras no encontró, con una ventana de bytes
alrededor de cada punto (los desplazamientos relativos se tratan como comodines) que tiene que aparecer una sola vez en el servidor.
Los datos (GMalloc, clase UObject, textos) se sacan de las instrucciones [rip+disp32] que los usan. Solo lectura.
Uso: python -I map_server2.py <carpeta Win64>"""
import re, struct, sys, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from capstone import x86

def masked(c, rva, before, after):
    """(bytes, máscara) de la ventana [rva-before, rva+after) de DNL.exe, con comodines en rel32 y disp32 rip"""
    f = c.func_at(rva)
    lo, hi = max(f[0], rva - before), min(f[1], rva + after)
    code = bytearray(c.read(lo, hi - lo)); mask = bytearray(b'\1' * len(code))
    for ins in c.md.disasm(c.read(f[0], f[1] - f[0]), f[0]):
        if ins.address + ins.size <= lo or ins.address >= hi: continue
        spans = []
        for op in ins.operands:
            if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP: spans.append((ins.disp_offset, 4))
        if ins.bytes[0] in (0xE8, 0xE9) and ins.size == 5: spans.append((1, 4))
        if ins.bytes[0] == 0x0F and 0x80 <= ins.bytes[1] <= 0x8F and ins.size == 6: spans.append((2, 4))
        for d, n in spans:
            for k in range(n):
                p = ins.address + d + k - lo
                if 0 <= p < len(mask): mask[p] = 0
    return lo, bytes(code), bytes(mask)

def regex(code, mask):
    return re.compile(b''.join(re.escape(bytes([b])) if m else b'.' for b, m in zip(code, mask)), re.S)

def find_code(c, s, stext, rva, sizes=((16, 16), (32, 32), (48, 48), (64, 64), (96, 96), (128, 128))):
    for before, after in sizes:
        lo, code, mask = masked(c, rva, before, after)
        hits = [m.start() for m in regex(code, mask).finditer(stext[2])]
        if len(hits) == 1: return stext[0] + hits[0] + (rva - lo), (before, after)
        if not hits: return None, (before, after, 0)
    return None, ('ambiguo', len(hits))

def server_ref(s, rva_ins):
    """destino rip de la instrucción del servidor en rva_ins"""
    ins = next(s.md.disasm(s.read(rva_ins, 16), rva_ins))
    for op in ins.operands:
        if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP: return ins.address + ins.size + op.mem.disp
    return None

def main(win64):
    c = PE(os.path.join(win64, 'DNL.exe')); s = PE(os.path.join(win64, 'DNLServer.exe'))
    t = next(x for x in s.secs if x[0] == '.text'); stext = (t[1], t[3], s.b[t[3]:t[3] + t[4]])
    ct = next(x for x in c.secs if x[0] == '.text'); ctext = c.b[ct[3]:ct[3] + ct[4]]
    res = {}
    for k, rva in {'kProbe': 0x4E55AA, 'kLoadModsSkip': 0x1801982, 'kTechInit': 0x2C28C0, 'kStaticLoadObject': 0xE9EC70,
                   'kSavePetCheck': 0x4B197F, 'kSavePetErr7': 0x4B18EE, 'kSavePetErr': 0x4B18F9, 'kSavePetOk': 0x4B199B}.items():
        r, how = find_code(c, s, stext, rva)
        print('%-18s %07X -> %s  %s' % (k, rva, '%07X' % r if r else '??', how))
        if r: res[k] = r
    for k, target in {'kGMalloc': 0x327DA90, 'kObjectClass': 0x3331DD0, 'kGEngine': 0x329A698, 'kPetErrGlobal': 0x323D5B8,
                      'fmt1': 0x28C53E8, 'fmt2': 0x28C5418, 'fmt3': 0x28C5438, 'fmt4': 0x28C5320}.items():
        votes = collections.Counter(); seen = 0
        for i in range(len(ctext) - 4):
            d = struct.unpack_from('<i', ctext, i)[0]; r = ct[1] + i
            if r + 4 + d != target: continue
            f = c.func_at(r)
            if not f: continue
            ins_rva = None
            for ins in c.md.disasm(c.read(max(f[0], r - 12), 16 + 12), max(f[0], r - 12)):
                if ins.address < r < ins.address + ins.size and ins.address + ins.size == r + 4: ins_rva = ins.address; break
            if ins_rva is None: continue
            sr, _ = find_code(c, s, stext, ins_rva, ((24, 24), (48, 48), (96, 96)))
            seen += 1
            if sr:
                st = server_ref(s, sr)
                if st: votes[st] += 1
            if seen >= 15 or (votes and votes.most_common(1)[0][1] >= 4): break
        if votes:
            best = votes.most_common(1)[0]
            extra = repr(s.read(best[0], 40).decode('utf-16le', 'ignore').split('\0')[0]) if k.startswith('fmt') else ''
            print('%-18s %07X -> %07X  votos %s %s' % (k, target, best[0], dict(votes), extra)); res[k] = best[0]
        else: print('%-18s %07X -> ??  (%d referencias probadas)' % (k, target, seen))
    chk = {'kLoadModsSkip': '7e20488d55c0e8', 'kTechInit': '488bc45553488d68a14881ecd8000000', 'kSavePetCheck': 'f780f016000000020000', 'kProbe': '488d15'}
    for k, h in chk.items():
        if k in res: print('  bytes %-16s %s' % (k, 'OK' if s.read(res[k], len(h) // 2).hex() == h else 'DISTINTOS: ' + s.read(res[k], len(h) // 2).hex()))
    if 'kSavePetCheck' in res: print('  servidor en kSavePetCheck:', s.read(res['kSavePetCheck'], 18).hex())
    print('RESULT', {k: '0x%X' % v for k, v in res.items()})

if __name__ == '__main__': main(sys.argv[1])

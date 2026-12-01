"""Busca en DNL.exe y DNLServer.exe las funciones de tienda de los comerciantes, comparando con las del editor (UE4Editor-DNL.dll, que las
exporta con nombre): UPrimalInventoryComponent_Trade::RefreshInitInventory, ::FirstOpenToRereshItem, ::InitializeInventory y
AHumanNpc_BusinessMan::CheckForRefreshMyStoreItems. Método: ventana de bytes con los desplazamientos relativos como comodines (las
funciones del editor y del juego son el mismo código, pero los offsets de los campos pueden cambiar: también se prueban con comodines).
Además lista quién llama a cada una en el juego. Solo lectura. Uso: python find_trade.py <carpeta Win64 del juego> <UE4Editor-DNL.dll>"""
import re, struct, sys, os, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from capstone import x86

def exports(path):
    b = open(path, 'rb').read(); pe = struct.unpack_from('<I', b, 0x3C)[0]; opt = pe + 24
    n = struct.unpack_from('<H', b, pe + 6)[0]; so = opt + struct.unpack_from('<H', b, pe + 20)[0]
    secs = [struct.unpack_from('<IIII', b, so + i * 40 + 8) for i in range(n)]
    def off(r):
        for vs, va, rs, ra in secs:
            if va <= r < va + max(vs, rs): return r - va + ra
    e = off(struct.unpack_from('<I', b, opt + 112)[0])
    nf, nn, af, an, ao = struct.unpack_from('<IIIII', b, e + 20)
    fun = struct.unpack_from('<%dI' % nf, b, off(af)); out = {}
    for i in range(nn):
        nr = struct.unpack_from('<I', b, off(an) + 4 * i)[0]; o = struct.unpack_from('<H', b, off(ao) + 2 * i)[0]
        out[b[off(nr):b.index(b'\0', off(nr))].decode()] = fun[o]
    return out

def masked_fn(pe, rva, length, mask_disp8=False):
    code = bytearray(pe.read(rva, length)); mask = bytearray(b'\1' * len(code))
    for ins in pe.md.disasm(bytes(code), rva):
        rel = ins.address - rva; spans = []
        for op in ins.operands:
            if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP: spans.append((ins.disp_offset, 4))
            elif op.type == x86.X86_OP_MEM and op.mem.disp and ins.disp_size == 4: spans.append((ins.disp_offset, 4))   # campos (+0x508...)
        if ins.bytes[0] in (0xE8, 0xE9) and ins.size == 5: spans.append((1, 4))
        if ins.bytes[0] == 0x0F and 0x80 <= ins.bytes[1] <= 0x8F and ins.size == 6: spans.append((2, 4))
        for d, n in spans:
            for k in range(n):
                if rel + d + k < len(mask): mask[rel + d + k] = 0
    return bytes(code), bytes(mask)

def main(win64, dll):
    ex = exports(dll); ed = PE(dll)
    want = {k: ex[k] for k in ex if re.search(r'\?(RefreshInitInventory|FirstOpenToRereshItem|InitializeInventory)@UPrimalInventoryComponent_Trade@@|\?CheckForRefreshMyStoreItems@', k)}
    for exe in ('DNL.exe', 'DNLServer.exe'):
        g = PE(os.path.join(win64, exe)); t = next(x for x in g.secs if x[0] == '.text'); T = g.b[t[3]:t[3] + t[4]]
        print('==', exe)
        for name, rva in sorted(want.items()):
            f = ed.func_at(rva); L = min(f[1] - f[0], 96)
            for length in (L, 48, 32):
                code, mask = masked_fn(ed, rva, length)
                rx = re.compile(b''.join(re.escape(bytes([c])) if m else b'.' for c, m in zip(code, mask)), re.S)
                hits = [t[1] + m.start() for m in rx.finditer(T)]
                if len(hits) == 1 or not hits: break
            short = name.split('@')[0][1:]
            if len(hits) != 1: print('  %-30s ?? (%d coincidencias)' % (short, len(hits))); continue
            h = hits[0]; callers = []
            for i in range(len(T) - 5):
                if T[i] == 0xE8 and t[1] + i + 5 + struct.unpack_from('<i', T, i + 1)[0] == h:
                    fc = g.func_at(t[1] + i); callers.append('%X' % (fc[0] if fc else t[1] + i))
            print('  %-30s %07X  (editor %X, %d bytes comparados) | llamado desde: %s' % (short, h, rva, length, ', '.join(sorted(set(callers))) or '-'))

if __name__ == '__main__': main(sys.argv[1], sys.argv[2])

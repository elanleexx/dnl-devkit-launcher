"""Cargador 1.4 (CF-021 y CF-016): busca en DNL.exe y DNLServer.exe las funciones de las esencias de la armadura de llamas y de los
bastones, comparando con las del editor (UE4Editor-DNL.dll, que las exporta con nombre). Mismo método que find_trade.py. Además busca
en .rdata las tablas virtuales que apuntan a cada función encontrada. Solo lectura.
Uso: python -I find_staff.py <carpeta Win64 del juego> <UE4Editor-DNL.dll>"""
import re, struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from find_trade import exports, masked_fn

PAT = [r'\?CanUseWithItemSource@UPrimalItemResource_FlameArmorElement_Base@@', r'\?Used@UPrimalItemResource_FlameArmorElement_Base@@',
       r'\?SetElementToMax@UPrimalItem_FlameArmor_Base@@', r'\?IncrementItemQuantity@UPrimalItem@@QEAAHH',
       r'\?FillEmptyArmorElementWhenAvailable@', r'\?EquippedItem@UPrimalItem@@UEAAXXZ', r'\?UnequippedItem@UPrimalItem@@UEAAXXZ',
       r'\?ServerUseWeaponItem@', r'\?FindFirstItemByItemType@', r'\?ResetUSStaffItemQuality@', r'\?UseItemOntoItem@UPrimalItem@@',
       r'\?GetOwnerActor@UPrimalItem@@']

def find(ed, g, T, t, rva):
    f = ed.func_at(rva)
    if not f: return [], 0
    L = min(f[1] - f[0], 160)
    for length in (L, 96, 64, 48, 32):
        code, mask = masked_fn(ed, rva, min(length, f[1] - f[0]))
        rx = re.compile(b''.join(re.escape(bytes([c])) if m else b'.' for c, m in zip(code, mask)), re.S)
        hits = [t[1] + m.start() for m in rx.finditer(T)]
        if len(hits) <= 1: return hits, length
    return hits, length

def main(win64, dll):
    ex = exports(dll); ed = PE(dll)
    want = {k: ex[k] for k in ex if any(re.search(p, k) for p in PAT)}
    for exe in ('DNL.exe', 'DNLServer.exe'):
        g = PE(os.path.join(win64, exe)); t = next(x for x in g.secs if x[0] == '.text'); T = g.b[t[3]:t[3] + t[4]]
        rd = next(x for x in g.secs if x[0] == '.rdata'); R = g.b[rd[3]:rd[3] + rd[4]]
        print('==', exe, 'base %X' % g.base)
        for name, rva in sorted(want.items(), key=lambda kv: kv[1]):
            hits, length = find(ed, g, T, t, rva)
            short = name.split('@@')[0][1:]
            if len(hits) != 1: print('  %-60s ?? (%d coincidencias)' % (short, len(hits))); continue
            h = hits[0]; va = struct.pack('<Q', g.base + h)
            vt = [rd[1] + m.start() for m in re.finditer(re.escape(va), R)]
            print('  %-60s %07X (editor %X, %d bytes) vtable: %s' % (short, h, rva, length, ' '.join('%X' % v for v in vt[:6]) or '-'))

if __name__ == '__main__': main(sys.argv[1], sys.argv[2])

"""Tercera pasada (puntos difíciles), solo lectura. Uso: python -I map_server3.py <carpeta Win64>"""
import re, struct, sys, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from map_server2 import find_code, server_ref
from capstone import x86

def show(pe, rva, n=40, label=''):
    print('   %s' % label)
    for ins in pe.md.disasm(pe.read(rva, n), rva): print('     %07X  %-22s %s %s' % (ins.address, ins.bytes.hex(), ins.mnemonic, ins.op_str))

def main(win64):
    c = PE(os.path.join(win64, 'DNL.exe')); s = PE(os.path.join(win64, 'DNLServer.exe'))
    t = next(x for x in s.secs if x[0] == '.text'); stext = (t[1], t[3], s.b[t[3]:t[3] + t[4]])
    ct = next(x for x in c.secs if x[0] == '.text'); ctext = c.b[ct[3]:ct[3] + ct[4]]
    # 1. SavePetCheck por el desplazamiento común de la función
    sp = 0x4B197F + (0x51D1DE - 0x4B18EE)
    print('kSavePetCheck -> %07X' % sp); show(c, 0x4B197F, 24, 'cliente'); show(s, sp, 24, 'servidor')
    # 2. textos
    for txt in ('%s/Mods/%lld', '/Game/Mods/%lld'):
        w = (txt + '\0').encode('utf-16le'); hits = []; i = s.b.find(w)
        while i >= 0: hits.append(s.rva_of(i)); i = s.b.find(w, i + 1)
        ch = []; i = c.b.find(w)
        while i >= 0: ch.append(c.rva_of(i)); i = c.b.find(w, i + 1)
        print('texto %-18r cliente %s | servidor %s' % (txt, ' '.join('%X' % h for h in ch), ' '.join('%X' % h for h in hits)))
    # 3. destinos de llamada (StaticLoadObject) y datos difíciles (UObject class) por votación de llamadores
    def vote_target(target, kind):
        votes = collections.Counter(); seen = 0
        for i in range(len(ctext) - 4):
            d = struct.unpack_from('<i', ctext, i)[0]; r = ct[1] + i
            if r + 4 + d != target: continue
            if kind == 'call' and ctext[i - 1] != 0xE8: continue
            ins_rva = r - 1 if kind == 'call' else None
            if kind == 'mem':
                f = c.func_at(r)
                if not f: continue
                for ins in c.md.disasm(c.read(r - 12, 28), r - 12):
                    if ins.address < r < ins.address + ins.size and ins.address + ins.size == r + 4: ins_rva = ins.address; break
            if ins_rva is None: continue
            sr, _ = find_code(c, s, stext, ins_rva, ((24, 24), (48, 48), (96, 96)))
            seen += 1
            if sr:
                if kind == 'call':
                    sb = s.read(sr, 5)
                    if sb[0] == 0xE8: votes[sr + 5 + struct.unpack_from('<i', sb, 1)[0]] += 1
                else:
                    st = server_ref(s, sr)
                    if st: votes[st] += 1
            if seen >= 60 or (votes and votes.most_common(1)[0][1] >= 5): break
        return votes, seen
    for k, tg, kind in (('kStaticLoadObject', 0xE9EC70, 'call'), ('kObjectClass', 0x3331DD0, 'mem')):
        v, n = vote_target(tg, kind); print('%s -> %s (%d llamadas probadas)' % (k, {'%X' % a: b for a, b in v.most_common(3)}, n))
    # 4. TechInit: prólogo exacto
    pro = bytes.fromhex('488bc45553488d68a14881ecd8000000'); hits = [m.start() + t[1] for m in re.finditer(re.escape(pro), stext[2])]
    print('TechInit candidatos (prólogo):', ' '.join('%X' % h for h in hits[:20]), '(%d)' % len(hits))
    show(c, 0x2C28C0, 80, 'cliente TechInit')
    # 5. salto de la lista vacía: contexto en el cliente
    show(c, 0x1801970, 60, 'cliente lista vacía')

if __name__ == '__main__': main(sys.argv[1])

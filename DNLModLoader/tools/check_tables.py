r"""Comprueba sin ejecutar nada que cada comprobación de bytes del cargador pasaría con los ficheros de DNL.exe y DNLServer.exe.
Copia a mano de las tablas kGame/kServer de src\loader.cpp. Uso: python -I check_tables.py <carpeta Win64>"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE

T = {
 'DNL.exe': dict(stamp=0x5DC9271D, loadMods=0x4E5010, slot=0x2EC4E70, skip=0x1801982, skipHex='7e20488d55c0e8', lpa=0xE3F720, tech=0x2C28C0,
     techHex='488bc45553488d68a14881ecd8000000', techStolen=16, slo=0xE9EC70, gEngine=0x329A698, gMalloc=0x327DA90, probe=0x4E55AA,
     fmt=[0x28C53E8, 0x28C5418, 0x28C5438, 0x28C5320], spc=0x4B197F, e7=0x4B18EE, e=0x4B18F9, ok=0x4B199B, peg=0x323D5B8, fl=0x16F0, busy=0x16FC),
 'DNLServer.exe': dict(stamp=0x5DC92A95, loadMods=0x54EAE0, slot=0x2A69E48, skip=0x167CAD1, skipHex='7e718b35', lpa=0xE8B0C0, tech=0x3293E0,
     techHex='4c8bdc5553498dab18fbffff4881ecd8050000', techStolen=19, slo=0xEE8910, gEngine=0x2E03478, gMalloc=0x2DE6898, probe=0x54F07A,
     fmt=[0x2606EA8, 0x2606EE8, 0x2606F10, 0x26071D0], spc=0x51D26F, e7=0x51D1DE, e=0x51D1E9, ok=0x51D28B, peg=0x2DA65B8, fl=0x17B0, busy=0x17BC),
}
def main(win64):
    bad = 0
    for exe, a in T.items():
        p = PE(os.path.join(win64, exe)); r = []
        def ck(name, cond): nonlocal bad; r.append('%s %s' % ('OK ' if cond else 'MAL', name)); bad += (not cond)
        ck('marca', p.stamp == a['stamp'])
        ck('sonda lea rdx', p.read(a['probe'], 3).hex() == '488d15')
        ck('LoadGameMods', p.read(a['loadMods'], 24).hex() == '4c8bdc4588431849895310554157498dab28feffff4881ec')
        ck('tabla virtual', struct.unpack('<Q', p.read(a['slot'], 8))[0] == p.base + a['loadMods'])
        ck('salto lista vacía', p.read(a['skip'], len(a['skipHex']) // 2).hex() == a['skipHex'])
        j = next(p.md.disasm(p.read(a['skip'], 2), a['skip'])); ck('  destino del jle tras la llamada +0x210', b'\xff\x90\x10\x02\x00\x00' in p.read(a['skip'], j.operands[0].imm - a['skip']))
        ck('LoadPackageAsync', p.read(a['lpa'], 15).hex() == '48895c2408488974241048897c2420')
        ck('TechInit prólogo', p.read(a['tech'], a['techStolen']).hex() == a['techHex'])
        ins = list(p.md.disasm(p.read(a['tech'], a['techStolen']), a['tech']))
        ck('  prólogo sin rip y cortado en instrucción', sum(i.size for i in ins) == a['techStolen'] and all('rip' not in i.op_str for i in ins))
        ck('  TechInit usa +0x3c68', b'\x80\xb9\x68\x3c\x00\x00\x00' in p.read(a['tech'], 0x40))
        for i, f in enumerate(a['fmt']):
            s = p.read(f, 40).decode('utf-16le', 'ignore').split('\0')[0]
            ck('texto %d %r' % (i, s), s == ('%s/Mods/%lld' if i < 2 else '/Game/Mods/%lld'))
        exp = bytes([0xF7, 0x80]) + struct.pack('<H', a['fl']) + bytes([0, 0, 0, 2, 0, 0, 0x74, 0x10, 0x8B, 0x05]) + struct.pack('<i', a['peg'] - (a['spc'] + 18))
        ck('SavePetParam comprobación', p.read(a['spc'], 18) == exp)
        ck('  jz original -> ok', a['spc'] + 12 + 0x10 == a['ok'])
        ck('  misma función (err7, err, ok)', len({p.func_at(x) for x in (a['spc'], a['e7'], a['e'], a['ok'])} - {None}) <= 2)
        # bIsReviveBusy: "or dword [reg+busy],2" existe
        ck('bIsReviveBusy +%X' % a['busy'], any(bytes([0x83, m]) + struct.pack('<I', a['busy']) + b'\x02' in p.b for m in range(0x88, 0x90)))
        # StaticLoadObject: inicio de función
        ck('StaticLoadObject es inicio de función', p.func_at(a['slo']) and p.func_at(a['slo'])[0] == a['slo'])
        print('==', exe); print('\n'.join('   ' + x for x in r))
    print('FALLOS:', bad)
if __name__ == '__main__': main(sys.argv[1])

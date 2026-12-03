"""Direcciones del cargador 1.5 en DNLServer.exe (y comprobación de bytes en los dos). Solo lectura.
Uso: python -I map15.py <carpeta Win64>"""
import sys, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE, match_func

# nombre: (RVA en DNL.exe, bytes esperados ahí)
CODE = {
    'areTribesAllied': (0x52C9A0, '48895c24084889742410574883ec20'),    # ShooterGameMode::AreTribesAllied(int, int), 15 bytes movibles
    'newAllianceCall': (0xBDDC5D, 'ff9090080000'),                      # exec de ServerTribeRequestNewAlliance: call [rax+0x890]
    'combatMusic':     (0x2C4C90, '4053'),                              # UPrimalGameData::GetCombatMusic (solo cliente)
    'execCmd':         (0x16334A0, '4053'),                             # UKismetSystemLibrary::ExecuteConsoleCommand (solo cliente)
    'guide1':          (0x1AF971, 'c644245000'),                        # mostrar TaskPermanentTxt (visibilidad 0)
    'guide2':          (0x1B04B4, 'c6451803'),                          # (visibilidad 3)
    'guide3':          (0x565A67, 'c644243000'),                        # (visibilidad 0, desde ShooterHUD)
    'gameModeIsPvP':   (0x52C9C2, 'ff9018090000'),
}

def main(win64):
    c = PE(os.path.join(win64, 'DNL.exe')); s = PE(os.path.join(win64, 'DNLServer.exe'))
    by_len = collections.defaultdict(list)
    for f in s.funcs: by_len[f[1] - f[0]].append(f)
    for k, (rva, hx) in CODE.items():
        got = c.read(rva, len(hx) // 2).hex()
        fc = c.func_at(rva)
        m = match_func(c, s, fc, by_len) if fc else []
        srv = m[0][0] + (rva - fc[0]) if len(m) == 1 else None
        sb = s.read(srv, len(hx) // 2).hex() if srv else ''
        print('%-16s juego %07X %s | función %X+%X | servidor %s %s' % (k, rva, 'OK' if got.startswith(hx) else 'DISTINTO ' + got, fc[0] if fc else 0,
              rva - fc[0] if fc else 0, ('%07X' % srv) if srv else '?? (%d candidatas)' % len(m), ('OK' if sb.startswith(hx) else 'DISTINTO ' + sb) if srv else ''))
        print('    bytes juego: %s' % c.read(rva, 24).hex())

if __name__ == '__main__': main(sys.argv[1])

"""Cuarta pasada: TechInit, salto de lista vacía y desplazamiento de bIsReviveBusy en el servidor. Solo lectura."""
import re, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from map_server2 import find_code
from map_server3 import show

def main(win64):
    c = PE(os.path.join(win64, 'DNL.exe')); s = PE(os.path.join(win64, 'DNLServer.exe'))
    t = next(x for x in s.secs if x[0] == '.text'); stext = (t[1], t[3], s.b[t[3]:t[3] + t[4]])
    for a in (0x123CFA0, 0x13D1610, 0x183E310, 0x18C0DF0, 0x1FD9A30): show(s, a, 64, 'servidor TechInit? %X' % a)
    pat = re.compile(re.escape(bytes.fromhex('7e20488d55c0e8')) + b'....' + re.escape(bytes.fromhex('488b0d')) + b'....' +
                     re.escape(bytes.fromhex('488d55c0488b014533c0ff9010020000')), re.S)
    print('lista vacía:', ' '.join('%X' % (t[1] + m.start()) for m in pat.finditer(stext[2])))
    # RevivePetFromRock pone el bit en 0x3D5812 y UpdatePetShadow lo quita en 0x3D4559
    for k, rva in (('RevivePetFromRock set', 0x3D5812), ('UpdatePetShadow clear', 0x3D4559)):
        show(c, rva, 10, 'cliente ' + k)
        r, how = find_code(c, s, stext, rva, ((24, 24), (48, 48), (96, 96), (160, 160)))
        if r: show(s, r, 10, 'servidor %s %X %s' % (k, r, how))
        else: print('   servidor %s: ?? %s' % (k, how))

if __name__ == '__main__': main(sys.argv[1])

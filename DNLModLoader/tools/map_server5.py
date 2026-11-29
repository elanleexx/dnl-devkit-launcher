"""Quinta pasada: búsquedas por instrucciones características en el servidor. Solo lectura."""
import re, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE
from map_server3 import show
win64 = sys.argv[1]
s = PE(os.path.join(win64, 'DNLServer.exe'))
t = next(x for x in s.secs if x[0] == '.text'); T = s.b[t[3]:t[3] + t[4]]
def rv(i): return t[1] + i
# TechInit: cmp byte [rcx+X],0 y mov byte [rcx+X],1 con el mismo X, y [rax+0x1d0] cerca
for m in re.finditer(rb'\x80\xb9(..)\x00\x00\x00', T, re.S):
    x = m.group(1)
    w = T[m.start():m.start() + 120]
    if (b'\xc6\x81' + x + b'\x00\x00\x01') in w and b'\x48\x8b\x88\xd0\x01\x00\x00' in w:
        print('TechInit?  %X  X=%X  función %s' % (rv(m.start()), int.from_bytes(x, 'little'), s.func_at(rv(m.start()))))
# llamadas a GEngine->LoadGameMods (vtable +0x210) con r8d = 0
for m in re.finditer(re.escape(bytes.fromhex('4533c0ff9010020000')), T):
    print('call [rax+210] %X' % rv(m.start() + 3)); show(s, rv(m.start()) - 40, 52)
# bIsReviveBusy: or ...,2 / and ...,fffffffd sobre el mismo campo
for m in re.finditer(rb'\x83[\x88-\x8f](..)\x00\x00\x02', T, re.S):
    off = int.from_bytes(m.group(1), 'little')
    if 0x1600 <= off <= 0x1900:
        clr = re.search(rb'\x83[\xa0-\xa7]' + re.escape(m.group(1)) + rb'\x00\x00\xfd', T)
        if clr: print('or %X,2 en %X ; and ...,fd en %X' % (off, rv(m.start()), rv(clr.start())))

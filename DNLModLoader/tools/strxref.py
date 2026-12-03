"""Quién usa un texto en DNL.exe / DNLServer.exe: busca el texto (ASCII y UTF-16, exacto con el cero final) y las instrucciones
[rip+disp32] que apuntan a él; muestra la función que lo contiene y las instrucciones de alrededor. Solo lectura.
Uso: python -I strxref.py <exe> Texto1 [Texto2 ...]   (opción -n N: instrucciones de contexto, por defecto 6)"""
import re, struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from map_server import PE

def rip_refs(g, targets):
    t = next(x for x in g.secs if x[0] == '.text'); T = g.b[t[3]:t[3] + t[4]]; base = t[1]; out = []
    # cualquier disp32 cuyo destino (fin de instrucción + disp) sea un objetivo; se confirma desensamblando
    for i in range(len(T) - 4):
        d, = struct.unpack_from('<i', T, i)
        for ln in (4, 5):                                     # tras el disp32 puede haber 0 o 1 byte inmediato
            tgt = base + i + ln + d
            if tgt in targets: out.append((base + i, tgt))
    return out

def main(path, words, ctx=6):
    g = PE(path); targets = {}
    for w in words:
        for enc, z in (('ascii', b'\0'), ('utf-16le', b'\0\0')):
            for m in re.finditer(re.escape(w.encode(enc) + z), g.b):
                r = g.rva_of(m.start())
                if r is not None: targets[r] = '%s(%s)' % (w, enc[:5])
    for loc, tgt in rip_refs(g, targets):
        f = g.func_at(loc)
        if not f: continue
        ins = g.insns(f)
        k = next((j for j, a in enumerate(ins) if a.address <= loc < a.address + a.size), None)
        if k is None: continue
        print('== %s en %X (función %X-%X)' % (targets[tgt], ins[k].address, f[0], f[1]))
        for a in ins[max(0, k - ctx):k + ctx + 1]: print('   %X  %-6s %s' % (a.address, a.mnemonic, a.op_str))

if __name__ == '__main__':
    a = sys.argv[1:]; n = 6
    if '-n' in a: i = a.index('-n'); n = int(a[i + 1]); del a[i:i + 2]
    main(a[0], a[1:], n)

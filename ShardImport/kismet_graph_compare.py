import sys, collections
import dnlpaths as P
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kismet_graph as KG
DEV = P.DEV
P = sys.argv[1] if len(sys.argv) > 1 else 'TheShard/Characters/Monster/SandLizard/Dharkhu_Character_BP'
sigs = KG.load_sigs()
def split(lines):
    lines = KG.normalize_compiler(lines)
    gid_of = {}; out = collections.defaultdict(list)
    for l in lines:
        if l[0] == 'N': gid_of[l[1]] = l[2]
    def g(n): return gid_of.get(n) or n.rsplit('.', 1)[0]
    for l in lines:
        if l[0] == 'N': out[l[2]].append(l[:4])
        elif l[0] in ('P', 'F', 'D', 'O', 'B', 'X', 'M', 'A', 'C', 'R'): out[g(l[1])].append(l)
        elif l[0] == 'L': out[g(l[1])].append(l)
    return out
def labels(lines):
    attrs = collections.defaultdict(list); cls = {}
    for l in lines:
        if l[0] == 'N': cls[l[1]] = l[3]
        elif l[0] in 'PFDOBXM' and l[1] in cls: attrs[l[1]].append('|'.join(l[2:]))
    lab = {n: cls[n] + ' ' + ' '.join(sorted(attrs[n])) for n in cls}
    links = collections.Counter()
    for l in lines:
        if l[0] == 'L': links[(lab.get(l[1], l[1]), l[2], lab.get(l[3], l[3]), l[4])] += 1
    return collections.Counter(lab.values()), links
a = split(KG.Decompiler(KG.BP(P), sigs).run().lines); b = split(KG.Decompiler(KG.BP(P, DEV), sigs).run().lines)
bad = 0; same = 0
for g in sorted(set(a) | set(b)):
    ca, cb = KG.canonical(a.get(g, [])), KG.canonical(b.get(g, []))
    if ca == cb: same += 1; continue
    bad += 1
    (na, la), (nb, lb) = labels(a.get(g, [])), labels(b.get(g, []))
    print('== %s  nodos %d/%d' % (g, sum(na.values()), sum(nb.values())))
    for x, v in list((na - nb).items())[:5]: print('   solo juego  ', v, x[:170])
    for x, v in list((nb - na).items())[:5]: print('   solo devkit ', v, x[:170])
    for x, v in list((la - lb).items())[:4]: print('   enlace juego ', str(x)[:230])
    for x, v in list((lb - la).items())[:4]: print('   enlace devkit', str(x)[:230])
print('grafos iguales: %d | distintos: %d' % (same, bad))

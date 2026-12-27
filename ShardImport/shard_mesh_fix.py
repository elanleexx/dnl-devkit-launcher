"""Paso D12: endereza las mallas estáticas de Shard of Faith y las demás de 2019 que se importaron en espejo (eje Y) y con las caras hacia dentro.
Uso: python shard_mesh_fix.py <lista.txt>     Lista: un paquete por línea, relativo a Content.
Sin abrir el editor: corrige cada .uasset del DevKit comparándolo con la malla del juego del usuario, lo relee, lo comprueba y solo entonces lo sustituye (deja copia en
{WORK}\\Staging\\mesh_fix_backup). Las que ya están reparadas se saltan: se puede repetir.
 - vértices y colisión simple: Y cambia de signo; el orden de los índices ya es el del juego.
 - normales y tangentes: las del juego cuando las caras corresponden una a una; si no, las actuales corregidas.
 - identificadores nuevos: sin esto el editor usaría la versión antigua de su caché (DDC)."""
import sys, os, struct, uuid, re, subprocess, shutil
import dnlpaths as RUTAS
import cooked_props as CP
I=struct.Struct('<i').unpack_from
def cooked(b,start=0):
    """LODs de una malla cocinada: [(pos, idx)]; busca buffers de posiciones stride12,N,12,N"""
    out=[]; k=start; pat=struct.pack('<i',12)
    L=len(b)
    while True:
        k=b.find(pat,k)
        if k<0 or k+16>L: break
        n,e,c=struct.unpack_from('<iii',b,k+4)
        if e==12 and n==c and n>2 and k+16+n*12<=L:
            P=list(struct.iter_unpack('<3f',b[k+16:k+16+n*12])); q=k+16+n*12
            # VertexBuffer: strip2, ntc, stride, nv, full, elemsize, count
            nt,st,nv,full,es,ct=struct.unpack_from('<iiiiii',b,q+2)
            ok= nv==n and es==st and ct==n
            N=None; UV=None
            if ok:
                q+=26; vb=b[q:q+st*n]; q+=st*n
                off=st-nt*(8 if full else 4)
                N=[tuple(x/127.5-1 for x in vb[i*st+4*(off//4-1):i*st+4*(off//4-1)+3]) for i in range(n)]
                T=[tuple(x/127.5-1 for x in vb[i*st:i*st+3]) for i in range(n)]
                W=[vb[i*st+4*(off//4-1)+3] for i in range(n)]
                fm='<%d%s'%(nt*2,'f' if full else 'e')
                UV=[struct.unpack_from(fm,vb,i*st+off) for i in range(n)]
                # color: strip2, stride, nv, [bulk]
                cs,cn=struct.unpack_from('<ii',b,q+2); q+=10
                if cn>0: ce,cc=struct.unpack_from('<ii',b,q); q+=8+ce*cc
                b32,es,ct=struct.unpack_from('<iii',b,q); q+=12
                if es==1: idx=struct.unpack_from('<%d%s'%(ct//(4 if b32 else 2),'I' if b32 else 'H'),b,q); q+=ct
                else: idx=None
            else: idx=None; T=W=None
            out.append(dict(P=P,N=N,T=T,W=W,UV=UV,I=idx,nt=nt)); k=q
        else: k+=1
    return out
def raws(b):
    out=[]; L=len(b)
    for m in re.finditer(rb'(?=[\0\1]\0\0\0\0\0\0\0)',b):
        k=m.start()
        if out and k<out[-1]['end']: continue
        try: r=_raw(b,k,L)
        except struct.error: r=None
        if r and r['end']<=L: out.append(r)
    return out
def _raw(b,k,L):
    nf=I(b,k+8)[0]
    if not 0<nf<5000000 or k+12+nf*4+4>L or I(b,k+12+nf*4)[0]!=nf: return None
    o=k+12; r=dict(start=k,nf=nf,mat=o); o+=nf*4+4; r['smooth']=o; o+=nf*4
    nv=I(b,o)[0]
    if not 0<nv<5000000 or o+4+nv*12+4>L: return None
    r['nv']=nv; r['pos']=o+4; o+=4+nv*12
    if I(b,o)[0]!=nf*3: return None
    r['idx']=o+4; o+=4+nf*12
    for t in ('tx','ty','tz'):
        c=I(b,o)[0]
        if c not in(0,3*nf): return None
        r[t]=(o+4,c); o+=4+c*12
    r['uv']=[]
    for _ in range(8):
        c=I(b,o)[0]
        if c not in(0,3*nf): return None
        r['uv'].append((o+4,c)); o+=4+c*8
    c=I(b,o)[0]; r['col']=(o+4,c); o+=4+c*4
    c=I(b,o)[0]; r['m2i']=(o+4,c); o+=4+c*4
    r['end']=o; return r
def bb(P):
    a=[min(p[i] for p in P) for i in range(3)]; z=[max(p[i] for p in P) for i in range(3)]
    return [(a[i]+z[i])/2 for i in range(3)]+[(z[i]-a[i])/2 for i in range(3)]
def V3(b,o,n): return list(struct.iter_unpack('<3f',b[o:o+n*12]))
def match(A,B):   # fraccion de A que cae en B (rejilla con vecinos)
    s=max(.05,2e-6*max(abs(v) for q in B for v in q))   # las mallas de kilómetros (cielo) no guardan medio milímetro
    H=set()
    for p in B:
        c=[p[i]/s for i in range(3)]; H.add(tuple(round(x) for x in c))
    n=0; k=0; st=max(1,len(A)//600)
    for p in A[::st]:
        k+=1; c=[round(x/s) for x in p]
        if any((c[0]+i,c[1]+j,c[2]+l) in H for i in(0,-1,1) for j in(0,-1,1) for l in(0,-1,1)): n+=1
    return n/k
def vol(P,F):
    s=0
    for a,b,c in F:
        A,B,C=P[a],P[b],P[c]; s+=A[0]*(B[1]*C[2]-B[2]*C[1])-A[1]*(B[0]*C[2]-B[2]*C[0])+A[2]*(B[0]*C[1]-B[1]*C[0])
    return s/6
def neg(b,o): struct.pack_into('<f',b,o,-struct.unpack_from('<f',b,o)[0])
def agg(p,b,off,size,st):
    for n,ty,ex,sz,ai,vo in p.tags(off,size)[0]:
        if ty=='StructProperty':
            if ex=='Vector' and n in('Center','Translation'): neg(b,vo+4)
            elif ex=='Quat': neg(b,vo); neg(b,vo+8)
            elif ex=='Box':
                a,z=struct.unpack_from('<f',b,vo+4)[0],struct.unpack_from('<f',b,vo+16)[0]; struct.pack_into('<f',b,vo+4,-z); struct.pack_into('<f',b,vo+16,-a)
            elif ex in('Vector',): pass
            else: agg(p,b,vo,sz,st)
        elif ty=='ArrayProperty' and ex=='StructProperty':
            c=I(b,vo)[0]
            if n=='VertexData':
                assert sz==4+12*c
                for k in range(c): neg(b,vo+8+12*k)
                st['conv']=st.get('conv',0)+1
            else:
                o=vo+4
                for k in range(c): e=p.tags(o,vo+sz-o)[1]; agg(p,b,o,e-o,st); o=e
                assert o==vo+sz,(n,o,vo+sz)
def cross(u,v): return (u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
def unit(v):
    l=sum(x*x for x in v)**.5; return tuple(x/l for x in v) if l>.5 else None
def geo_t(p,u,n):   # tangente por geometria, para las pocas esquinas sin pareja en el juego
    e=[p[1][i]-p[0][i] for i in range(3)]; f=[p[2][i]-p[0][i] for i in range(3)]; a,b,c,d=u[1][0]-u[0][0],u[1][1]-u[0][1],u[2][0]-u[0][0],u[2][1]-u[0][1]
    s=1 if a*d-c*b>0 else -1; X=[(d*x-b*y)*s for x,y in zip(e,f)]; Y=[(a*y-c*x)*s for x,y in zip(e,f)]; k=sum(x*y for x,y in zip(X,n)); X=[x-k*y for x,y in zip(X,n)]
    l=sum(x*x for x in X)**.5
    if l<1e-12: X=cross(n,(0,0,1) if abs(n[2])<.9 else (1,0,0)); l=sum(x*x for x in X)**.5
    X=tuple(x/l for x in X); return X,(1 if sum(x*y for x,y in zip(cross(n,X),Y))>=0 else -1)
def no_recompute(p,b,off,size):   # MeshBuildSettings.bRecomputeTangents = False
    k=0
    for n,ty,ex,sz,ai,vo in p.tags(off,size)[0]:
        if n=='bRecomputeTangents': b[vo-1]=0; k+=1
        elif n=='BuildSettings': k+=no_recompute(p,b,vo,sz)
        elif n=='SourceModels': assert I(b,vo)[0]==1; k+=no_recompute(p,b,vo+4,sz-4)
    return k
def fix(rel):
    p=CP.Pkg(rel,content=RUTAS.DEV); b=bytearray(p.b); st={}; R=raws(p.b); assert len(R)==1,'modelos %d'%len(R); r=R[0]
    c=cooked(open(os.path.join(RUTAS.GAME,rel+'.uasset'),'rb').read())[0]
    P=V3(b,r['pos'],r['nv']); 
    Y=[bb(P)[1],bb(c['P'])[1]]
    for k in range(r['nv']): neg(b,r['pos']+12*k+4)
    P=[(x,-y,z) for x,y,z in P]; ix=struct.unpack_from('<%dI'%(3*r['nf']),b,r['idx'])
    # correspondencia de caras con el juego: mismo trio de posiciones y mismo sentido de giro (puede empezar en otra esquina)
    gi=c['I']; ids={}; cid=[ids.setdefault(q,len(ids)) for q in c['P']]; h=.05; grid={}
    for q,i in ids.items(): grid.setdefault(tuple(int(v//h) for v in q),[]).append((q,i))
    def near(q):
        k=tuple(int(v//h) for v in q); m=None
        for x in(-1,0,1):
            for y in(-1,0,1):
                for w in(-1,0,1):
                    for u,i in grid.get((k[0]+x,k[1]+y,k[2]+w),()):
                        e=sum((s-t)**2 for s,t in zip(u,q))
                        if m is None or e<m[0]: m=(e,i)
        return m[1] if m else -1
    rid=[near(q) for q in P]; F={}
    for k in range(len(gi)//3):
        g=gi[3*k:3*k+3]; t=[cid[i] for i in g]; m=t.index(min(t)); F.setdefault((t[m],t[(m+1)%3],t[(m+2)%3]),[]).append([g[(m+q)%3] for q in range(3)])
    N=V3(b,r['tz'][0],r['tz'][1]); assert len(N)==3*r['nf'],'normales'
    hit=0; TX=[]; TY=[]; UO=r['uv'][0][0]
    for k in range(r['nf']):
        t=[rid[i] for i in ix[3*k:3*k+3]]; m=t.index(min(t)); L=F.get((t[m],t[(m+1)%3],t[(m+2)%3])); g=(L.pop(0) if len(L)>1 else L[0]) if L else None
        for q in range(3):
            n=N[3*k+q]; w=(-n[0],n[1],-n[2])
            if g:
                v=c['N'][g[(q-m)%3]]; l=sum(x*x for x in v)**.5
                if l>.5: w=tuple(x/l for x in v)
            struct.pack_into('<3f',b,r['tz'][0]+12*(3*k+q),*w); x=None
            if g:
                i=g[(q-m)%3]; x=unit(c['T'][i]); sg=1 if c['W'][i]>127 else -1
            if not x: x,sg=geo_t([P[i] for i in ix[3*k:3*k+3]],[struct.unpack_from('<2f',b,UO+8*(3*k+e)) for e in range(3)],w)
            TX.append(x); TY.append(tuple(sg*v for v in cross(w,x)))
        hit+=g is not None
    st.update(caras=r['nf'],con_normal_del_juego=hit,Y=Y)
    size=r['end']-r['start']; pat=struct.pack('<ii',size,size); sm=next(e for e in p.exports if e[3]=='StaticMesh'); o=p.b.find(pat,sm[1],sm[1]+sm[2]); assert o>0,'guid malla'
    assert I(b,o+32)[0] in(0,1); b[o+16:o+32]=uuid.uuid4().bytes; struct.pack_into('<i',b,o+32,0)
    for e in p.exports:
        if e[3]=='BodySetup':
            for n,ty,ex,sz,ai,vo in p.tags(e[1],e[2])[0]:
                if n=='AggGeom': agg(p,b,vo,sz,st)
            z=e[1]+e[2]; assert z-p.tags(e[1],e[2])[1]==24,'cola BodySetup'; b[z-20:z-4]=uuid.uuid4().bytes
    assert no_recompute(p,b,sm[1],sm[2])==1,'ajuste de tangentes'
    assert r['tx'][1]==0 and r['ty'][1]==0 and r['end']+4==len(p.b) and I(b,o+8)[0]>=0,'cola del paquete'
    pk=lambda L: struct.pack('<i',len(L))+b''.join(struct.pack('<3f',*v) for v in L)
    new=size+24*len(TX); struct.pack_into('<ii',b,o,new,new)          # los datos en bruto son lo ultimo del archivo: solo crece el final
    b=bytes(b[:r['tx'][0]-4])+pk(TX)+pk(TY)+bytes(b[r['tz'][0]-4:])
    z=raws(b); assert len(z)==1 and z[0]['end']+4==len(b) and z[0]['tx'][1]==3*r['nf'],'relectura'; return b,st

# ---------------- proceso ----------------
COPIA=os.path.join(RUTAS.STG,'mesh_fix_backup')
def mirar(rel,b):   # medidas, posiciones y sentido de las caras iguales que en el juego
    x=raws(b)[0]; Q=V3(b,x['pos'],x['nv']); c=cooked(open(os.path.join(RUTAS.GAME,rel+'.uasset'),'rb').read())[0]; ix=struct.unpack_from('<%dI'%(3*x['nf']),b,x['idx'])
    a,g=bb(Q),bb(c['P']); v=vol(Q,[ix[3*i:3*i+3] for i in range(x['nf'])]); w=vol(c['P'],[c['I'][3*i:3*i+3] for i in range(len(c['I'])//3)])
    return max(abs(u-z) for u,z in zip(a,g))<.05+max(g[3:])*1e-3 and match(Q,c['P'])>.95 and ((v>0)==(w>0) or abs(w)<1)
def una(rel):
    f=os.path.join(RUTAS.DEV,rel+'.uasset')
    if not os.path.exists(f): return 'falta'
    if not os.path.exists(os.path.join(RUTAS.GAME,rel+'.uasset')): return 'no_juego'
    b=open(f,'rb').read(); r=raws(b)
    if len(r)==1 and r[0]['tx'][1]==3*r[0]['nf'] and mirar(rel,b): return 'ya'
    n,_=fix(rel.replace(os.sep,'/'))
    if not mirar(rel,n): raise ValueError('no coincide con el juego')
    c=os.path.join(COPIA,rel+'.uasset'); os.makedirs(os.path.dirname(c),exist_ok=True); shutil.copy2(f,c)
    open(f+'.nuevo','wb').write(n); os.replace(f+'.nuevo',f); return 'ok'
def parte(lista,i,n):
    L=[l.strip().replace('/',os.sep) for l in open(lista,encoding='utf-8') if l.strip()][i::n]
    for rel in L:
        try: print('R\t%s\t%s'%(una(rel),rel),flush=True)
        except Exception as e: print('R\tERROR\t%s (%s)'%(rel,repr(e)[:120]),flush=True)
def main():
    if len(sys.argv)>3: return parte(sys.argv[1],int(sys.argv[2]),int(sys.argv[3]))
    if b'ue4editor' in subprocess.run(['tasklist'],capture_output=True).stdout.lower(): print('Cierra el editor antes de seguir / Close the editor first'); return 1
    lista=sys.argv[1]; total=sum(1 for l in open(lista,encoding='utf-8') if l.strip()); n=max(1,min(4,(os.cpu_count() or 2)//2)); d=os.path.dirname(os.path.abspath(__file__))
    code='import sys,runpy; d=%r; sys.path.insert(0,d); s=%r; sys.argv=[s]+sys.argv[1:]; runpy.run_path(s, run_name="__main__")'%(d,os.path.abspath(__file__))
    import threading,collections
    C=collections.Counter(); M=[]; k=threading.Lock()
    def leer(p):
        for raw in p.stdout:
            t=raw.decode('utf-8','replace').rstrip().split('\t')
            with k:
                if t[0]=='R': C[t[1]]+=1; h=sum(C.values()); (t[1]=='ERROR' and M.append(t[2])); h%50==0 and print('%d / %d'%(h,total),flush=True)
                else: print(' '.join(t),flush=True)
    W=[subprocess.Popen([sys.executable,'-c',code,lista,str(i),str(n)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT) for i in range(n)]; H=[threading.Thread(target=leer,args=(p,)) for p in W]
    [h.start() for h in H]; [h.join() for h in H]; [p.wait() for p in W]
    print('mallas / meshes: %d · enderezadas / fixed %d · ya estaban / already fixed %d · sin importar / not imported %d · sin malla en el juego / not in game %d · sin cambiar por error / left as is %d'%(total,C['ok'],C['ya'],C['falta'],C['no_juego'],C['ERROR']))
    for m in M[:20]: print('  AVISO / WARNING',m)
    return 0 if C['ok']+C['ya']>=total*.9 else 1
if __name__=='__main__': sys.exit(main() or 0)

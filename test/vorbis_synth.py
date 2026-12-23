"""Random but valid Vorbis streams for what encoders never write: floor 0, residue 0, lookup 2, sparse and
ordered books, submaps, odd block sizes. usage: vorbis_synth.py RENDER WORKDIR COUNT [SEED [PACKETSIZE]]   needs numpy, ffmpeg; soundfile = libvorbis as second reference"""
import sys,os,random,struct,subprocess,numpy as np
R,W,N=sys.argv[1],sys.argv[2],int(sys.argv[3]); S0=int(sys.argv[4]) if len(sys.argv)>4 else 0; os.makedirs(W,exist_ok=True); PS=int(sys.argv[5]) if len(sys.argv)>5 else 60000
try: import soundfile as sf
except ImportError: sf=None
class Bits:
    def __init__(s): s.v=0; s.n=0
    def __call__(s,v,n): assert 0<=v<1<<n,(v,n); s.v|=v<<s.n; s.n+=n
    def bytes(s): return s.v.to_bytes((s.n+7)//8,'little')
ilog=lambda v:v.bit_length()
def f32(b,m,e): b((m<0)<<31|(e+788)<<21|abs(m),32)
def tree(r,n):
    l=[0]
    while len(l)<n:
        i=r.randrange(len(l)); 
        if r.random()<.5: i=l.index(min(l))
        if l[i]<20: k=l.pop(i)+1; l+=[k,k]
    r.shuffle(l); return l
def book(b,r,n,dim,look,lsp=0):
    b(0x564342,24); l=tree(r,n); kind=r.choice('osd')
    if kind=='s': l+=[0]*r.randrange(1,20); r.shuffle(l)
    n=len(l); b(dim,16); b(n,24)
    if kind=='o':
        l.sort(); b(1,1); b(l[0]-1,5); i=0; k=l[0]
        while i<n: c=l.count(k); b(c,ilog(n-i)); i+=c; k+=1
    else:
        b(0,1); b(kind=='s',1)
        for x in l:
            if kind=='s': b(x>0,1)
            if x: b(x-1,5)
    b(look,4)
    if look:
        vb=r.randrange(2,7); q=n*dim
        if lsp: f32(b,round(22400/(lsp+1)),-13); f32(b,max(1,round(3300/(lsp+1)/(1<<vb))),-13)                                                         # rising line spectral pairs
        else: f32(b,-r.randrange(1,60),-10); f32(b,r.randrange(1,9),-12)
        b(vb-1,4); b(lsp>0 or r.random()<.2,1)
        if look==1:
            q=1
            while (q+1)**dim<=n: q+=1
        for _ in range(q): b(r.randrange(1<<vb),vb)
def make(seed):
    r=random.Random(seed); ch=r.choice((1,2,2,3,6)); s0=r.randrange(6,12); s1=r.randrange(s0,13); rate=r.choice((8000,22050,44100)); b=Bits()
    idh=b'\1vorbis'+struct.pack('<IBIiiiBB',0,ch,rate,0,0,0,s1<<4|s0,1); com=b'\3vorbis'+struct.pack('<I',1)+b'x'+struct.pack('<I',2)+b'\7\0\0\0title=T\x0a\0\0\0ArTiSt=A\xc3\xa9'+b'\1'
    # books: 0-2 scalar, 3-7 vector, 8 line spectral pairs, 9 residue classes (entries = classes^dim)
    o=r.randrange(2,31); easy=seed&1; nc=r.randrange(1,5); cd=r.randrange(1,4); b(9,8)
    for _ in range(3): book(b,r,r.randrange(2,44),r.randrange(1,4),0)   # floor values must stay below the range
    dims=[r.choice((1,2,4,8)) for _ in range(5)]
    for d in dims: book(b,r,r.randrange(2,300),d,1 if easy else r.choice((1,2)))   # ffmpeg knows neither lookup 2 nor many modes
    book(b,r,r.randrange(2,100),r.choice((1,2,4)),1,o)
    n=nc**cd; b(0x564342,24); b(cd,16); b(n,24); b(0,2)
    for x in tree(r,n) if n>1 else [1]: b(x-1,5)
    b(0,4); b(0,6); b(0,16); nf=r.randrange(1,4); b(nf-1,6)
    for _ in range(nf):
        if r.random()<.4:
            b(0,16); b(o,8); b(rate,16); b(r.randrange(20,600),16); b(r.randrange(4,10),6); b(r.randrange(10,30),8); k=r.randrange(1,4); b(k-1,4)
            for _ in range(k): b(8,8)
        else:
            b(1,16); np_=r.randrange(0,12); cl=[r.randrange(0,4) for _ in range(np_)]; b(np_,5); cdim=[]
            for x in cl: b(x,4)
            for _ in range(max(cl,default=-1)+1):
                d=r.randrange(1,6); cdim.append(d); s=r.randrange(0,4); b(d-1,3); b(s,2)
                if s: b(r.randrange(3),8)
                for _ in range(1<<s): b(r.choice((0,1,2,3)),8)
            b(r.randrange(4),2); rb=r.randrange(8,13); b(rb,4)
            for x in r.sample(range(1,1<<rb),sum(cdim[x] for x in cl)): b(x,rb)
    nr=r.randrange(1,4); b(nr-1,6); types=[]
    for _ in range(nr):
        t=r.randrange(3); b(t,16); ps=r.choice((8,16,32,48)); ps*={3:3,6:15}.get(ch,1); types.append(t); beg=ps*r.randrange(3)*(ch if t==2 else 1); end=beg+ps*r.randrange(0,60); b(beg,24); b(end,24); b(ps-1,24); b(nc-1,6); b(9,8)
        cas=[r.randrange(256)&r.randrange(256) for _ in range(nc)]
        for x in cas: b(x&7,3); b(x>7,1); x>7 and b(x>>3,5)
        for x in cas:
            for k in range(8):
                if x>>k&1: b(r.randrange(3,8),8)
    nm=r.randrange(1,3); b(nm-1,6)
    for _ in range(nm):
        b(0,16); ns=r.randrange(1,4); b(ns>1,1); ns>1 and b(ns-1,4); cp=ch>1 and r.random()<.7; b(cp,1)
        if cp:
            k=r.randrange(1,4); b(k-1,8)
            for _ in range(k):
                for x in r.sample(range(ch),2): b(x,ilog(ch-1))
        b(0,2)
        if ns>1:
            for _ in range(ch): b(r.randrange(ns),4)
        for _ in range(ns): b(0,8); b(r.randrange(nf),8); b(r.randrange(nr),8)
    nmo=r.randrange(1,3 if easy else 5); b(nmo-1,6); big=[]
    for _ in range(nmo): big.append(r.randrange(2)); b(big[-1],1); b(0,32); b(r.randrange(nm),8)
    b(1,1); pk=[]; pos=0; last=0
    for _ in range(25):
        m=r.randrange(nmo); p=Bits(); p(0,1); p(m,ilog(nmo-1)); big[m] and p(3,2); body=r.randbytes(PS if 0 in types or r.random()<.8 else r.randrange(1,400)); p(int.from_bytes(body,'little'),len(body)*8)
        bs=1<<(s1 if big[m] else s0); pos+=(last+bs)//4 if last else 0; last=bs; pk.append((p.bytes(),pos))
    return ch,rate,idh,com,b'\5vorbis'+b.bytes(),pk
CT=[]
for i in range(256):
    c=i<<24
    for _ in range(8): c=(c<<1^(0x04C11DB7 if c>>31 else 0))&0xFFFFFFFF
    CT.append(c)
def ogg(groups):
    out=b''; seq=0
    def page(fl,gr,lace,body):
        nonlocal out,seq
        h=bytearray(b'OggS\0'+struct.pack('<BqIII',fl,gr,77,seq,0)+bytes([len(lace)])+bytes(lace)); c=0
        for x in h+body: c=(c<<8&0xFFFFFFFF)^CT[c>>24^x]
        h[22:26]=struct.pack('<I',c); out+=h+body; seq+=1
    for gi,g in enumerate(groups):
        lace=[]; body=b''; gr=-1; cont=0
        for d,pos in g:
            l=[255]*(len(d)//255)+[len(d)%255]; o=0
            while l:
                k=l[:255-len(lace)]; l=l[len(k):]; lace+=k; body+=d[o:o+sum(k)]; o+=sum(k)
                if not l: gr=pos
                if len(lace)==255: page(cont|(2 if not seq else 0),gr,lace,body); lace=[]; body=b''; gr=-1; cont=1 if l else 0
        if lace: page(cont|(2 if not seq else 0)|(4 if gi==len(groups)-1 else 0),gr,lace,body)
    return out
bad=0; st={'ff':0,'lib':0}
for s in range(S0,S0+N):
    ch,rate,i,c,h,pk=make(s); r=random.Random(s); g=[]; a=0
    while a<len(pk): k=r.randrange(2,6); g.append(pk[a:a+k]); a+=k
    f=W+'/syn%d.ogg'%s; open(f,'wb').write(ogg([[(i,0)],[(c,0),(h,0)]]+g)); q=subprocess.run([R,f,W+'/s.f32'],capture_output=True,text=True)
    if q.returncode: print(s,q.stdout,q.returncode,'<<<'); bad+=1; continue
    y=np.fromfile(W+'/s.f32','<f4').reshape(-1,2); res=[]
    refs=[('ff',lambda:(subprocess.run(['ffmpeg','-v','quiet','-y','-i',f,'-f','f32le',W+'/s2.f32']),np.fromfile(W+'/s2.f32','<f4').reshape(-1,ch))[1])]
    if sf: refs.append(('lib',lambda:sf.read(f,always_2d=True)[0]))
    for nm,fn in refs:
        try: z=fn()
        except Exception as e: res.append((nm,str(e)[:40])); continue
        if ch>2: w=np.array([[1,0],[.7071068,.7071068],[0,1],[.7071068,0],[0,.7071068],[0,0]] if nm=='lib' else [[1,0],[0,1],[.7071068,.7071068],[0,0],[.7071068,0],[0,.7071068]])[:ch]; z=z@(w/w[:,0].sum())
        elif ch==1: z=np.repeat(z,2,1)
        n=min(len(y),len(z)); e=np.abs(y[:n]-z[:n])[np.abs(z[:n])<60].max(initial=0)/max(np.abs(z).max(initial=0),1e-9)   # samples beyond 64 are muted on purpose
        good=e<2e-5 and len(y)==len(z); st[nm]+=good; res.append((nm,len(z),'%.1e'%e,good))
    ok=any(x[-1] is True for x in res); bad+=not ok
    if not ok: print(s,q.stdout.strip(),'ch',ch,'type',res,'<<<')
print('streams %d, agree with ffmpeg %d, libvorbis %d, with neither %d'%(N,st['ff'],st['lib'],bad)); sys.exit(bad>0)

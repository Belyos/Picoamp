# Emits ISO 11172-3 / 13818-3 constants as (code,length) lists. Input: the public-domain
# (CC0) minimp3.h, from which only the standard's numbers are recovered, not its code.
import re,sys
s=open(sys.argv[1]).read()
def arr(n):
    m=re.search(r'\b'+n+r'(?:\[[^\]]*\])+\s*=\s*\{(.*?)\};',s,re.S); return m.group(1)
ints=lambda t:[int(x) for x in re.findall(r'-?\d+',t)]
tabs=ints(arr('tabs'));idx=ints(arr('tabindex'))
def walk(base):
    out={}
    def rec(off,w,code,ln):
        i=0
        while i<(1<<w):
            leaf=tabs[base+off+i] if base+off+i<len(tabs) else 0
            if leaf<0:
                # one table slot = full w bits consumed
                rec(-(leaf>>3),leaf&7,(code<<w)|i,ln+w); i+=1
            else:
                l=leaf>>8
                if l==0: i+=1; continue
                out[(leaf&15,(leaf>>4)&15)]=((code<<l)|(i>>(w-l)),ln+l)
                i+=1<<(w-l)
    rec(0,5,0,0); return out
o=open(sys.argv[2],'w')
o.write('/* Generated: constants from ISO/IEC 11172-3 and 13818-3. */\n')
sel=[1,2,3,5,6,7,8,9,10,11,12,13,15,16,24]
rows=[]
for t in sel:
    d=walk(idx[t]); n=max(x for x,_ in d)+1
    assert len(d)==n*n,(t,len(d),n)
    k=sum(2.0**-l for _,l in d.values()); assert abs(k-1)<1e-9,(t,k)
    o.write('static const uint32_t H%d[%d]={'%(t,n*n)+','.join(str(d[(x,y)][0]<<8|d[(x,y)][1]) for x in range(n) for y in range(n))+'};\n')
def two(n): return [ints(r) for r in re.findall(r'\{([^{}]*)\}',arr(n))]
def cum(r):
    a=[0]
    for v in r:
        if v==0: break
        a.append(a[-1]+v)
    return a
L=[cum(r) for r in two('g_scf_long')]; S=[cum(r[::3] if len(r)>=39 else r) for r in [q[:39] for q in two('g_scf_short')]]
for i,(a,b) in enumerate(zip(L,S)): assert a[-1]==576 and b[-1]==192 and len(a)==23 and len(b)==14,(i,a,b)
o.write('static const uint16_t SFBL[8][23]={'+','.join('{'+','.join(map(str,a))+'}' for a in L)+'};\n')
o.write('static const uint8_t SFBS[8][14]={'+','.join('{'+','.join(map(str,a))+'}' for a in S)+'};\n')
# synthesis window prototype, reorder to h[0..256], fix signs by smoothness
w=[abs(int(x)) for x in re.findall(r'-?\d+',arr('g_win'))]
h=[0]*257
assert len(w)==240
for r in range(15):
    # row order in the source is i=14..0 or 0..14: pick by value h[1]=1
    n=r+1
    for m in range(8):
        h[32*m+n]=w[r*16+2*m]; h[32*(m+1)-n]=w[r*16+2*m+1]
for k,v in zip(range(32,257,32),[29,213,459,2037,5153,6574,37489,75038]): h[k]=v
for k,v in zip(range(16,257,32),[5,104,146,1567,45,9727,9975,64019]): h[k]=v
sg=h[:]
for i in range(254,-1,-1):
    p=2*sg[i+1]-sg[i+2]; a,b=abs(h[i]-p),abs(-h[i]-p); s0=1 if sg[i+1]>0 else -1; sg[i]=s0*h[i] if a==b else (h[i] if a<b else -h[i])
d2=max(abs(sg[i]-2*sg[i+1]+sg[i+2]) for i in range(255)); print('max 2nd diff',d2, sg[:4],sg[64],sg[128],sg[144],sg[192],sg[208])
o.write('static const int32_t WIN[257]={'+','.join(map(str,sg))+'};\n')

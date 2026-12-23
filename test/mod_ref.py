import subprocess,sys,glob,os,numpy as np
from concurrent.futures import ThreadPoolExecutor
R=sys.argv[1]; files=sorted(sum([glob.glob(a,recursive=True) for a in sys.argv[2:]],[])); LIM=60
def spec(x):
    n=2048;h=1024;x=x[:len(x)//h*h]
    if len(x)<n*2: x=np.pad(x,(0,n*3))
    w=np.hanning(n);f=np.lib.stride_tricks.sliding_window_view(x,n)[::h]*w
    s=np.abs(np.fft.rfft(f))**2
    e=np.unique(np.geomspace(2,1024,41).astype(int)); return np.add.reduceat(s,e[:-1],axis=1)
def one(f):
    t='/tmp/c%d'%(abs(hash(f))%10**9)
    try:
        r=subprocess.run([R,f,t+'a',str(LIM)],capture_output=True,text=True,errors='replace',timeout=100)
        ff=subprocess.run(['ffmpeg','-v','error','-y','-f','libopenmpt','-i',f,'-t',str(LIM),'-ar','48000','-f','f32le',t+'b'],capture_output=True)
        if ff.returncode or not os.path.exists(t+'b') or os.path.getsize(t+'b')<8000: return None
        if r.returncode: return (0,f,'FAIL %d %s'%(r.returncode,r.stdout.strip()[:40]))
        a=np.fromfile(t+'a','<f4').reshape(-1,2);b=np.fromfile(t+'b','<f4').reshape(-1,2); la,lb=len(a)/48000,len(b)/48000
        if len(a)<4800: return (0,f,'short %.2f/%.2f'%(la,lb))
        n=min(len(a),len(b)); A=spec(a[:n].sum(1));B=spec(b[:n].sum(1)); k=np.sqrt(B.sum()/max(A.sum(),1e-20)); A=A*k*k
        fl=B.max()*1e-6+1e-9; d=np.abs(10*np.log10((A+fl)/(B+fl))); w=np.sqrt(B+fl); err=(d*w).sum()/w.sum()
        env=np.corrcoef(np.log(A.sum(1)+fl),np.log(B.sum(1)+fl))[0,1] if len(A)>4 else 1
        dur=float(r.stdout.split('|')[2].split(' of ')[1][:-1])
        return (max(0,100-err*8),f,'err %.2f dB env %.3f gain %.2f len %.1f/%.1f peak %.2f/%.2f'%(err,env,k,la,lb,abs(a).max(),abs(b).max()))
    except Exception as e: return (0,f,'EXC %r'%e)
    finally:
        for x in 'ab':
            if os.path.exists(t+x): os.remove(t+x)
with ThreadPoolExecutor(2) as p: res=[x for x in p.map(one,files) if x]
res.sort()
for s,f,m in res[:int(os.environ.get('N','40'))]: print('%5.1f %-44s %s'%(s,f.split('test-dev/')[-1][-44:],m))
s=np.array([r[0] for r in res]); print('n',len(s),'mean',s.mean().round(2),'median',np.median(s).round(2),'>=90:',(s>=90).sum(),'<70:',(s<70).sum())

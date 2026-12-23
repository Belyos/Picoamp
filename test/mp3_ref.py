import subprocess,sys,glob,os,numpy as np
R=sys.argv[1]; V=sys.argv[2]; bad=0
for f in sorted(glob.glob(V+'/*.bit')):
    b=os.path.basename(f); pcm=f[:-3]+'pcm'
    if not os.path.exists(pcm): continue
    r=subprocess.run([R,f,'/tmp/o.f32'],capture_output=True,text=True)
    if r.returncode: print('%-28s %s'%(b,r.stdout.strip() or r.returncode)); bad+=1; continue
    a=np.fromfile('/tmp/o.f32','<f4').reshape(-1,2)*32768; p=np.fromfile(pcm,'<i2').astype(float)
    ch=2 if abs(len(p)-2*len(a))<abs(len(p)-len(a)) else 1
    p=p.reshape(-1,ch) if len(p)%ch==0 else p[:-1].reshape(-1,ch)
    best=1e9
    for lag in (0,1152,-1152,576,-576,1105,-1105,528,529,-529):
        x=a[max(lag,0):,:ch]; y=p[max(-lag,0):]; n=min(len(x),len(y)); 
        if n<2000: continue
        e=np.sqrt(np.mean((np.clip(x[2400:n],-32768,32767)-y[2400:n])**2)); 
        if e<best: best,L,N=e,lag,n
    ok=best<1; bad+=not ok
    print('%-28s rms err %.3f LSB  lag %d  n %d/%d %s'%(b,best,L,N,len(p),'' if ok else '<<<'))
print('bad',bad)

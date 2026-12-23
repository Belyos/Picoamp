# where a render differs from libopenmpt over time: where.py FILE [ROWS], env R=renderer (default /tmp/rt)
import os,subprocess,sys,tempfile,numpy as np
R=os.environ.get('R','/tmp/rt'); T=tempfile.mkdtemp()
f=sys.argv[1]
exec(open('test/mod_ref.py').read().split('def one')[0].replace("sys.argv[2:]","[]").replace("sys.argv[1]","R"))
subprocess.run([R,f,T+'/a','60']);subprocess.run(['ffmpeg','-v','error','-y','-f','libopenmpt','-i',f,'-t','60','-ar','48000','-f','f32le',T+'/b'])
a=np.fromfile(T+'/a','<f4').reshape(-1,2).sum(1);b=np.fromfile(T+'/b','<f4').reshape(-1,2).sum(1);n=min(len(a),len(b));A=spec(a[:n]);B=spec(b[:n]);k=np.median(np.sqrt((B.sum(1)+1e-9)/(A.sum(1)+1e-9)));print('gain',k.round(3));A=A*k*k
fl=B.max()*1e-6+1e-9;d=10*np.log10((A+fl)/(B+fl));w=np.sqrt(B+fl);e=(abs(d)*w).sum(1)/w.sum(1);la=10*np.log10((A.sum(1)+fl)/(B.sum(1)+fl))
st=max(1,len(e)//int(sys.argv[2]) if len(sys.argv)>2 else len(e)//24)
for i in range(0,len(e)-st+1,st): print('%6.2fs err %5.1f lvl %+5.1f'%(i*1024/48000,e[i:i+st].mean(),la[i:i+st].mean()),end='\n' if (i//st)%3==2 else ' | ')
print()
fr=np.unique(np.geomspace(2,1024,41).astype(int))*48000/2048
bd=(10*np.log10((A.mean(0)+fl)/(B.mean(0)+fl))); be=10*np.log10(B.mean(0)/B.mean(0).max())
print(' '.join('%d:%+.0f(%.0f)'%(x,y,z) for x,y,z in list(zip(fr,bd,be))[::2]))

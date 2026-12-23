import subprocess,sys,numpy as np
R=sys.argv[1]; rng=np.random.default_rng(1); sr=44100; n=sr*6; t=np.arange(n)/sr
x=np.stack([.3*np.sin(2*np.pi*(200+300*t)*t)+.1*rng.standard_normal(n)*np.exp(-(t%.37)*25),.25*np.sin(2*np.pi*440*t)+.25*(rng.random(n)-.5)*((t%.5)<.02)],1)
x.astype('<f4').tofile('/tmp/s.f32'); bad=0
def go(name,args):
    global bad
    subprocess.run(['ffmpeg','-v','error','-y','-f','f32le','-ar','44100','-ac','2','-i','/tmp/s.f32']+args+['/tmp/t.mp3'],check=True)
    p=subprocess.run([R,'/tmp/t.mp3','/tmp/o.f32'],capture_output=True,text=True)
    if p.returncode: print(name,'FAIL',p.stdout); bad+=1; return
    subprocess.run(['ffmpeg','-v','error','-y','-c:a','mp3float','-i','/tmp/t.mp3','-ac','2','-f','f32le','/tmp/f.f32'],check=True)
    a=np.fromfile('/tmp/o.f32','<f4').reshape(-1,2);b=np.fromfile('/tmp/f.f32','<f4').reshape(-1,2)
    if '-ac' in args: b=b*(np.sum(a[:,0]*b[:,0])/np.sum(b[:,0]**2))
    m=min(len(a),len(b)); e=20*np.log10(np.sqrt(np.mean((a[2000:m-2000]-b[2000:m-2000])**2))+1e-12); ok=e<-90; bad+=not ok
    print('%-26s err %.1f dB len %d/%d %s'%(name,e,len(a),len(b),'' if ok else '<<<'))
for r in (48000,44100,32000,24000,22050,16000,12000,11025,8000):
    for br in (['-b:a','32k'],['-b:a','64k'],['-q:a','2']):
        for js in ('0','1'): go(f'{r} {br[1]} js{js}',['-ar',str(r)]+br+['-joint_stereo',js])
go('mono 64k',['-ac','1','-b:a','64k']); go('320k',['-b:a','320k'])
print('bad',bad)

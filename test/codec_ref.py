"""FLAC and Vorbis against ffmpeg (reference decoder) and the source PCM.
usage: codec_ref.py RENDER WORKDIR [flac|vorbis]   needs numpy, ffmpeg; soundfile adds libFLAC/libvorbis files"""
import subprocess,sys,os,re,numpy as np
R,W=sys.argv[1:3]; only=sys.argv[3] if len(sys.argv)>3 else ''; os.makedirs(W,exist_ok=True); bad=cnt=0; rng=np.random.default_rng(1)
try: import soundfile as sf
except ImportError: sf=None
A=.70710678
FM={1:[[1,1]],2:[[1,0],[0,1]],3:[[1,0],[0,1],[A,A]],4:[[1,0],[0,1],[A,0],[0,A]],5:[[1,0],[0,1],[A,A],[A,0],[0,A]],6:[[1,0],[0,1],[A,A],[0,0],[A,0],[0,A]],
    7:[[1,0],[0,1],[A,A],[0,0],[.5,.5],[A,0],[0,A]],8:[[1,0],[0,1],[A,A],[0,0],[A,0],[0,A],[A,0],[0,A]]}   # ffmpeg order for both codecs
def mix(x): m=np.array(FM[x.shape[1]]); return x@(m/m[:,0].sum())
def ff(*a): subprocess.run(['ffmpeg','-v','error','-y',*map(str,a)],check=True)
def sig(kind,n,ch,rate):
    t=np.arange(n)/rate; o=np.zeros((n,ch))
    for c in range(ch):
        if kind=='sweep': v=.6*np.sin(2*np.pi*(40*t+(rate*.45-40)*t*t/(2*t[-1]))+c)
        elif kind=='noise': v=rng.uniform(-.9,.9,n)
        elif kind=='silence': v=np.zeros(n)
        elif kind=='clicks': v=np.zeros(n); v[::rate//7]=.9; v=np.convolve(v,rng.normal(0,.3,rate//50)*np.exp(-np.arange(rate//50)/rate*400))[:n]
        elif kind=='full': v=np.sign(np.sin(2*np.pi*331*t))
        else: v=.3*np.sin(2*np.pi*220*(1+c*.01)*t)+.2*np.sin(2*np.pi*1375*t)*(np.sin(9*t)>0)+rng.normal(0,.02,n)*(np.sin(3*t)>.3)+(rng.uniform(-.5,.5,n)*(t%.31<.004))
        o[:,c]=v
    return np.clip(o,-1,1)
def render(f,fr=None,secs=1e9,rate=1):
    a=[R,f,W+'/o.f32',str(secs)]+([repr((fr+.5)/rate)] if fr is not None else []); r=subprocess.run(a,capture_output=True,text=True)
    if r.returncode: return None,r.stdout.strip() or 'rc %d'%r.returncode
    return np.fromfile(W+'/o.f32','<f4').reshape(-1,2),r.stdout.strip()
def ref(f,ch): ff('-i',f,'-f','f64le',W+'/r.f64'); return np.fromfile(W+'/r.f64','<f8').reshape(-1,ch)
def check(name,f,want,rate,tol):
    """want: stereo reference; every seek has to reproduce the linear decode"""
    global bad,cnt; cnt+=1; a,info=render(f); msg=''
    if a is None: print('%-34s %s <<<'%(name,info)); bad+=1; return
    n=min(len(a),len(want)); e=np.abs(a[:n]-want[:n]).max() if n else 0
    if len(a)!=len(want): msg+=' length %d/%d'%(len(a),len(want))
    if abs(float(re.search(r'of ([\d.]+)s',info)[1])-len(want)/rate)>.0011: msg+=' reported length'
    if e>tol: msg+=' error'
    for s in [0,1,n-1,n//2]+list(rng.integers(0,max(n,1),5)):
        b,_=render(f,int(s),3000/rate,rate)
        c=a[max(s,0):max(s,0)+3000]
        if b is None or len(b[:3000])!=len(c) or np.abs(b[:3000]-c).max(initial=0)>max(tol*.01,2e-7*(tol>0)): msg+=' seek %d'%s
    bad+=bool(msg); print('%-34s %7d fr  err %s  %s%s'%(name,n,'exact' if e==0 else '%.0f dB'%(20*np.log10(e)),info.split('|')[4],msg and msg+' <<<'),flush=True)
def flac(name,x,rate,bits,opt=(),ext='flac',sub=None):
    f='%s/%s.%s'%(W,name,ext); q=np.round(x*(2**(bits-1)-1)).astype(np.int64)
    if sub: q=(q>>sub)<<sub
    if opt=='sf': sf.write(f,(q<<(32-bits)).astype('<i4'),rate,subtype={8:'PCM_S8',16:'PCM_16',24:'PCM_24'}[bits])
    else:
        (q<<(32-bits)).astype('<i4').tofile(W+'/i.raw'); lay={3:'3.0',4:'quad',5:'5.0',6:'5.1',7:'6.1',8:'7.1'}.get(x.shape[1]); m=('-ch_layout',lay) if lay else ()
        fmt=('-sample_fmt','s16') if bits<=16 else ('-sample_fmt','s32','-bits_per_raw_sample',bits)
        ff('-f','s32le','-ar',rate,'-ac',x.shape[1],*m,'-i',W+'/i.raw','-c:a','flac',*fmt,'-strict','-2',*opt,f)
    y=ref(f,x.shape[1]); src=q/2.**(bits-1)
    if len(y)!=len(src) or np.abs(y-src).max()>2.**-40: print('  (ffmpeg differs from the source)',name)
    w=mix(src) if x.shape[1]>2 else src@np.array(FM[x.shape[1]]); check(name,f,w,rate,0 if bits<=24 and x.shape[1]<3 else 2e-7)
def vorbis(name,x,rate,opt,enc='libvorbis'):
    f='%s/%s.ogg'%(W,name); x.astype('<f4').tofile(W+'/i.raw'); lay={3:'3.0',4:'quad',5:'5.0',6:'5.1',7:'6.1',8:'7.1'}.get(x.shape[1]); m=('-ch_layout',lay) if lay else ()
    if enc=='sf': sf.write(f,x,rate,format='OGG',subtype='VORBIS',compression_level=opt)
    else: ff('-f','f32le','-ar',rate,'-ac',x.shape[1],*m,'-i',W+'/i.raw','-c:a',enc,'-strict','-2',*opt,f)
    w=mix(sf.read(f,always_2d=True)[0] if enc=='vorbis' else ref(f,x.shape[1])); check(name,f,w if enc=='vorbis' else w[:len(x)],rate,3e-5)   # ffmpeg does not trim one-page files, nor does its own encoder mark the end
if only!='vorbis':
    for r in (8000,16000,22050,44100,48000,96000,192000): flac('f_rate%d'%r,sig('music',r*2,2,r),r,16)
    for ch in (1,2,3,4,5,6,7,8): flac('f_ch%d'%ch,sig('music',60000,ch,44100),44100,16)
    for k in ('sweep','noise','silence','clicks','full'): flac('f_'+k,sig(k,90001,2,44100),44100,16); flac('f_24_'+k,sig(k,90001,2,48000),48000,24)
    for b in (16,192,576,1000,1152,4096,16384,65535): flac('f_bs%d'%b,sig('music',150000,2,44100),44100,16,('-frame_size',b))
    for l in (0,1,3,5,8,12): flac('f_lvl%d'%l,sig('music',100000,2,44100),44100,24,('-compression_level',l))
    for m in ('left_side','right_side','mid_side','indep'): flac('f_'+m,sig('music',50000,2,44100),44100,24,('-ch_mode',m))
    flac('f_wasted16',sig('music',50000,2,44100),44100,16,sub=5); flac('f_wasted24',sig('music',50000,2,44100),44100,24,sub=8)
    for m in ('left_side','right_side','mid_side','indep'): flac('f_32_'+m,sig('music',50000,2,44100),44100,32,('-ch_mode',m))
    flac('f_32_noise',sig('full',50000,2,44100)*sig('noise',50000,2,44100),44100,32,('-ch_mode','mid_side')); flac('f_32_wasted',sig('music',50000,2,44100),44100,32,('-ch_mode','mid_side'),sub=3)
    flac('f_order32',sig('music',60000,2,44100),44100,24,('-max_prediction_order',32,'-min_prediction_order',30)); flac('f_long',sig('music',44100*60,2,44100),44100,16)
    flac('f_ogg',sig('music',300000,2,44100),44100,16,ext='ogg'); flac('f_ogg24',sig('noise',100000,2,96000),96000,24,ext='oga'); flac('f_tiny',sig('music',20,1,44100),44100,16)
    if sf:
        for b in (8,16,24): flac('f_sf%d'%b,sig('music',44100*4,2,44100),44100,b,'sf')
        for k in ('noise','silence','full'): flac('f_sf_'+k,sig(k,70000,1,44100),44100,24,'sf')
if only!='flac':
    for r in (8000,11025,16000,22050,32000,44100,48000):
        for ch in (1,2): vorbis('v_%d_%d'%(r,ch),sig('music',r*4,ch,r),r,('-q:a',4))
    for q in (-1,0,2,6,8,10): vorbis('v_q%d'%q,sig('music',150000,2,44100),44100,('-q:a',q))
    for k in ('sweep','noise','silence','clicks','full'): vorbis('v_'+k,sig(k,120001,2,44100),44100,('-q:a',5))
    for ch in (3,4,5,6,7,8): vorbis('v_ch%d'%ch,sig('music',100000,ch,48000),48000,('-q:a',4))
    for n in (1,100,1000,3000): vorbis('v_len%d'%n,sig('noise',n,2,44100),44100,('-q:a',4))
    vorbis('v_long',sig('music',44100*60,2,44100),44100,('-q:a',5))
    if sf: vorbis('v_native',sig('music',150000,2,44100),44100,('-b:a','128k'),'vorbis')   # ffmpeg's own decoder disagrees with libvorbis on these (equal block sizes)
    if sf:
        for c in (0,.5,1): vorbis('v_sf%d'%(c*10),sig('music',150000,2,44100),44100,c,'sf')
def rd(n): return open(W+'/'+n,'rb').read()
def wr(n,d): open(W+'/'+n,'wb').write(d); return W+'/'+n
def pages(d):
    p=0
    while p<len(d): n=27+d[p+26]+sum(d[p+27:p+27+d[p+26]]); yield p,n; p+=n
if only!='vorbis':                                                              # containers: tags, seek table, unknown length, damage
    x=sig('noise',400000,2,44100)*np.linspace(0,1,400000)[:,None]; flac('c_base',x,44100,16); d=rd('c_base.flac'); w=np.round(x*32767)/32768; c=[]; q=4; off=0
    while not off: n=int.from_bytes(d[q+1:q+4],'big')+4; off=q+n if d[q]&128 else 0; q+=n
    q=off
    while (q:=d.find(b'\xff\xf8',q))>=0:
        if d[q+2]==d[off+2] and d[q+4]==len(c): c.append(q-off)
        q+=2
    assert len(c)>80
    tag=b'\4'+(60).to_bytes(3,'big')+b'\0\0\0\0\2\0\0\0'+b'\x18\0\0\0ARTIST=J\xc3\xb6rg and friends'+b'\x14\0\0\0title=Some long song'
    pts=[(k*4608,c[k],4608) for k in range(0,len(c),9)]+[(2**64-1,0,0)]*3; tb=lambda ps: b'\3'+(18*len(ps)).to_bytes(3,'big')+b''.join(a.to_bytes(8,'big')+o.to_bytes(8,'big')+n.to_bytes(2,'big') for a,o,n in ps)
    bs=int.from_bytes(d[8:10],'big'); pts=[(a//4608*bs,o,bs) if a<2**63 else (a,o,n) for a,o,n in pts]; head=d[:42]; head=head[:4]+b'\0'+head[5:]; end=b'\x81\0\0\5abcde'; au=d[off:]; id3=b'ID3\4\0\0\0\0\1\x10'+bytes(144)
    check('c_seektable+id3',wr('c1.flac',id3+head+tag+tb(pts)+end+au),w,44100,0); check('c_seektable_wrong',wr('c2.flac',head+tb([(a,o//2+7,n) for a,o,n in pts])+end+au),w,44100,0)
    h=bytearray(head); h[21]&=0xF0; h[22:26]=bytes(4); check('c_length_unknown',wr('c3.flac',bytes(h)+end+au),w,44100,0)
    e=bytearray(d); k=off+c[40]; e[k+300]^=85; a,_=render(wr('c4.flac',bytes(e))); g=w.copy(); g[40*bs:41*bs]=0; ok=len(a)==len(g) and np.abs(a-g).max()==0; print('c_damaged_frame',ok); bad+=not ok
    a,i=render(wr('c5.flac',d[:off+c[50]+99])); ok=np.array_equal(a,w[:50*bs].astype('f4')); print('c_truncated',ok); bad+=not ok
if only!='flac':
    x=sig('music',200000,2,44100); vorbis('c_v1',x,44100,('-q:a',3)); vorbis('c_v2',x[:90000,::-1],44100,('-q:a',6,'-serial_offset',99)); a,b=rd('c_v1.ogg'),rd('c_v2.ogg')
    w=ref(W+'/c_v1.ogg',2); check('c_chained',wr('c6.ogg',a+b),w,44100,3e-5); check('c_chained_long',wr('c7.ogg',a+b*60),w,44100,3e-5)
    pg=[a[p:p+n] for p,n in pages(a)]; r,i=render(wr('c8.ogg',b''.join(pg[:-3]))); ok=np.abs(r-w[:len(r)]).max()<3e-5 and len(r)==int.from_bytes(pg[-4][6:14],'little'); print('c_v_truncated',ok); bad+=not ok
    sk=int.from_bytes(pg[4][6:14],'little'); r,i=render(wr('c9.ogg',b''.join(pg[:2]+pg[5:]))); m=w[sk:]; print('c_v_cut_start',len(r),len(m),i); r=r[-len(m)+5000:]; ok=np.abs(r-m[-len(r):]).max()<3e-5; bad+=not ok; print('c_v_cut_start',ok)
    mux=b''.join(p+q for p,q in zip(pg,[b[p:p+n] for p,n in pages(b)]+[b'']*len(pg))); check('c_multiplexed',wr('c10.ogg',mux),w,44100,3e-5)
print('files %d, bad %d'%(cnt,bad)); sys.exit(bad>0)

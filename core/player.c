/* Playback engine: AAudio output, gapless queue, EQ, limiter, JNI. MIT. */
#include "pa.h"
#include "ui.h"
#include "avs.h"
#include <aaudio/AAudio.h>
#include <android/bitmap.h>
#include <jni.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
typedef struct { Dec*d; void*map; size_t n; uint8_t*own; } Trk;
static pthread_mutex_t mx=PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv=PTHREAD_COND_INITIALIZER; static pthread_t th; static int started;
static Trk*curt,*nxt; static int playing,stopreq; static int64_t tpos;       /* tpos: decoder position in frames */
static float vol=.8f,bal,eqg[11]; static int eqon,eqver; static JavaVM*vm; static jclass cls; static jmethodID mEnd;
#define RN 32768
static float ring[RN][2]; typedef struct { int64_t at; int n; ChanInfo c[64]; } Snap; static Snap snaps[128]; static volatile unsigned sidx; static volatile int64_t wr,aud; static volatile int srate=48000;
static int64_t mono(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000000LL+t.tv_nsec; }

static void tfree(Trk*t){ if(!t) return; if(t->d) t->d->close(t->d); if(t->map) munmap(t->map,t->n); free(t->own); free(t); }
static int unz(void*u,const char*nm,uint8_t*d,size_t n){ (void)nm; Trk*t=u; Dec*x=pa_open(d,n); if(!x) return 0; t->d=x; t->own=d; return 2; }
static Trk*topen(int fd){
    struct stat s; Trk*t=calloc(1,sizeof*t); if(!t) return 0; const uint8_t*p=0; size_t n=0;
    if(!fstat(fd,&s)&&S_ISREG(s.st_mode)&&s.st_size>0){ void*m=mmap(0,s.st_size,PROT_READ,MAP_PRIVATE,fd,0); if(m!=MAP_FAILED){ t->map=m; t->n=n=s.st_size; p=m; } }
    if(!p){ size_t cap=1<<20; uint8_t*b=malloc(cap); ssize_t k; while(b&&(k=read(fd,b+n,cap-n))>0){ n+=k; if(n==cap){ if(cap>=512u<<20) break; uint8_t*q=realloc(b,cap*=2); if(!q){free(b);b=0;} else b=q; } } t->own=b; p=b; }
    if(p&&n>4&&!memcmp(p,"PK\3\4",4)){ uint8_t*old=t->own; t->own=0; zip_each(p,n,unz,t); free(old); if(t->map){munmap(t->map,t->n);t->map=0;} }
    else if(p) t->d=pa_open(p,n);
    if(!t->d){ tfree(t); return 0; } return t;
}

/* ---- DSP ---- */
static const float FQ[10]={60,170,310,600,1000,3000,6000,12000,14000,16000};
typedef struct { float b0,b1,b2,a1,a2,x1[2],x2[2],y1[2],y2[2]; int on; } Bq; static Bq bq[10]; static float pre=1,lim=1; static int mver=-1,mrate;
static void eqset(int r){ for(int i=0;i<10;i++){ Bq*q=bq+i; float g=eqg[1+i]; q->on=eqon&&fabsf(g)>.05f&&FQ[i]<r*.45f; if(!q->on){ memset(q,0,sizeof*q); continue; } float A=powf(10,g/40),w=6.2831853f*FQ[i]/r,al=sinf(w)/(2*(i>6?1.8f:1.1f)),c=cosf(w),a0=1+al/A; q->b0=(1+al*A)/a0;q->b1=-2*c/a0;q->b2=(1-al*A)/a0;q->a1=-2*c/a0;q->a2=(1-al/A)/a0; } pre=eqon?powf(10,eqg[0]/20):1; mver=eqver; mrate=r; }
static void dsp(float*b,int n,float vl,float vr,float*pl,float*pr){
    if(pre!=1) for(int i=0;i<2*n;i++) b[i]*=pre;
    for(int k=0;k<10;k++){ Bq*q=bq+k; if(!q->on) continue; for(int c=0;c<2;c++){ float x1=q->x1[c],x2=q->x2[c],y1=q->y1[c],y2=q->y2[c]; for(int i=c;i<2*n;i+=2){ float x=b[i],y=q->b0*x+q->b1*x1+q->b2*x2-q->a1*y1-q->a2*y2; x2=x1;x1=x;y2=y1;y1=y; b[i]=y; } if(fabsf(y1)<1e-15f)y1=0; if(fabsf(y2)<1e-15f)y2=0; q->x1[c]=x1;q->x2[c]=x2;q->y1[c]=y1;q->y2[c]=y2; } }
    float p=0; for(int i=0;i<2*n;i++){ float a=fabsf(b[i]); if(a>p)p=a; } float t=p>.98f?.98f/p:1,to=t<lim?t:lim+(t-lim)*.02f; float g=lim,dg=(to-lim)/n,l=*pl,r=*pr,dl=(vl-l)/n,dr=(vr-r)/n; int64_t w=wr;
    for(int i=0;i<n;i++){ g+=dg;l+=dl;r+=dr; float a=b[2*i]*g,c=b[2*i+1]*g; a=a>1?1:a<-1?-1:a; c=c>1?1:c<-1?-1:c; ring[(w+i)&(RN-1)][0]=a; ring[(w+i)&(RN-1)][1]=c; b[2*i]=a*l; b[2*i+1]=c*r; } lim=to;*pl=vl;*pr=vr;
}
/* ---- audio thread ---- */
static AAudioStream*sopen(int rate){
    AAudioStreamBuilder*b; AAudioStream*s=0; if(AAudio_createStreamBuilder(&b)) return 0;
    AAudioStreamBuilder_setSampleRate(b,rate); AAudioStreamBuilder_setChannelCount(b,2); AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_FLOAT); AAudioStreamBuilder_setPerformanceMode(b,AAUDIO_PERFORMANCE_MODE_POWER_SAVING); AAudioStreamBuilder_setUsage(b,AAUDIO_USAGE_MEDIA); AAudioStreamBuilder_setContentType(b,AAUDIO_CONTENT_TYPE_MUSIC); AAudioStreamBuilder_setBufferCapacityInFrames(b,rate/4);
    aaudio_result_t r=AAudioStreamBuilder_openStream(b,&s); AAudioStreamBuilder_delete(b); if(r) return 0; AAudioStream_setBufferSizeInFrames(s,AAudioStream_getBufferCapacityInFrames(s)); return s;
}
static void*loop(void*u){
    (void)u; JNIEnv*e; (*vm)->AttachCurrentThread(vm,&e,0); setpriority(PRIO_PROCESS,0,-16); AAudioStream*s=0; int sr=0,run=0; float buf[960*2],pl=0,pr=0; int64_t base=0,fr=0; int fails=0;
    for(;;){
        pthread_mutex_lock(&mx);
        while(!playing||!curt){ if(s&&run){ pthread_mutex_unlock(&mx); if(stopreq) AAudioStream_requestStop(s); else AAudioStream_requestPause(s); run=0; pthread_mutex_lock(&mx); continue; }
            if(s){ struct timespec t; clock_gettime(CLOCK_REALTIME,&t); t.tv_sec+=5; if(pthread_cond_timedwait(&cv,&mx,&t)&&(!playing||!curt)){ AAudioStream_close(s); s=0; aud=wr; } } else pthread_cond_wait(&cv,&mx); }
        Trk*c=curt; int rate=c->d->rate; if(mver!=eqver||mrate!=rate) eqset(rate);
        int n=c->d->read(c->d,buf,rate/100>960?960:rate/100),end=0; if(n>0){ Snap*q=snaps+(sidx&127); q->n=c->d->chan?c->d->chan(c->d,q->c,64):0; q->at=wr; __sync_synchronize(); sidx++; } tpos+=n; float vv=vol*vol,vl=vv*(bal>0?1-bal:1),vr=vv*(bal<0?1+bal:1);
        if(n<rate/100&&n<960){ end=1; tfree(curt); curt=nxt; nxt=0; tpos=0; if(!curt) playing=0; }
        pthread_mutex_unlock(&mx);
        if(n>0){
            if(!s||sr!=rate){ if(s){ AAudioStream_requestStop(s); aaudio_stream_state_t st; AAudioStream_waitForStateChange(s,AAUDIO_STREAM_STATE_STOPPING,&st,300000000); AAudioStream_close(s); } s=sopen(rate); sr=srate=rate; run=0; base=wr; pl=pr=0; if(!s){ usleep(200000); if(++fails>10){ pthread_mutex_lock(&mx); playing=0; pthread_mutex_unlock(&mx); fails=0; } continue; } fails=0; }
            dsp(buf,n,vl,vr,&pl,&pr); __sync_synchronize(); wr+=n;
            if(!run){ AAudioStream_requestStart(s); run=1; }
            for(int o=0;o<n;){ aaudio_result_t k=AAudioStream_write(s,buf+2*o,n-o,500000000); if(k<0){ AAudioStream_close(s); s=0; break; } o+=k; if(k==0&&!playing) break; }
            if(s){ int64_t f,t; if(!AAudioStream_getTimestamp(s,CLOCK_MONOTONIC,&f,&t)) fr=f+(mono()-t)*sr/1000000000LL; else fr=AAudioStream_getFramesRead(s); int64_t a=base+fr; aud=a>wr?wr:a<wr-RN+2048?wr-RN+2048:a; }
        }
        if(end){ (*e)->CallStaticVoidMethod(e,cls,mEnd,(jboolean)(curt!=0)); if((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e); }
    }
    return 0;
}
static void kick(void){ if(!started){ started=1; pthread_create(&th,0,loop,0); } pthread_cond_signal(&cv); }
#define J(r,n) JNIEXPORT r JNICALL Java_io_github_belyos_picoamp_N_##n
J(jlong,open)(JNIEnv*e,jclass c,jint fd){ (void)e;(void)c; return (jlong)(intptr_t)topen(fd); }
J(void,free)(JNIEnv*e,jclass c,jlong h){ (void)e;(void)c; tfree((Trk*)(intptr_t)h); }
J(jstring,info)(JNIEnv*e,jclass c,jlong h){ (void)c; Trk*t=(Trk*)(intptr_t)h; char b[256]; snprintf(b,sizeof b,"%s\t%s\t%lld\t%d\t%d\t%d",t->d->title,t->d->fmt,(long long)(t->d->frames*1000/t->d->rate),t->d->kbps,t->d->rate,t->d->channels);
    /* titles may hold invalid UTF-8: hand Java UTF-16 built by hand */ jchar o[256]; int k=0; for(const uint8_t*p=(uint8_t*)b;*p&&k<255;){ unsigned v=*p++; int n=v>=0xF0?3:v>=0xE0?2:v>=0xC0?1:0; if(v>=0x80&&!n) v='?'; if(n){ v&=0x3F>>n; while(n--&&(*p&0xC0)==0x80) v=v<<6|(*p++&63); if(v>0xFFFF)v='?'; } o[k++]=(jchar)v; } return (*e)->NewString(e,o,k); }
J(void,play)(JNIEnv*e,jclass c,jlong h,jlong ms){ if(!cls){ (*e)->GetJavaVM(e,&vm); cls=(*e)->NewGlobalRef(e,c); mEnd=(*e)->GetStaticMethodID(e,c,"ended","(Z)V"); } pthread_mutex_lock(&mx); Trk*o=curt,*p=nxt; curt=(Trk*)(intptr_t)h; nxt=0; tpos=0; if(curt&&ms>0){ tpos=ms*curt->d->rate/1000; curt->d->seek(curt->d,tpos); } playing=curt!=0; stopreq=0; kick(); pthread_mutex_unlock(&mx); tfree(o); tfree(p); }
J(void,next)(JNIEnv*e,jclass c,jlong h){ (void)e;(void)c; pthread_mutex_lock(&mx); Trk*o=nxt; nxt=(Trk*)(intptr_t)h; pthread_mutex_unlock(&mx); tfree(o); }
J(void,pause)(JNIEnv*e,jclass c,jboolean p){ (void)e;(void)c; pthread_mutex_lock(&mx); playing=!p&&curt; stopreq=0; if(started) kick(); pthread_mutex_unlock(&mx); }
J(void,stop)(JNIEnv*e,jclass c){ (void)e;(void)c; pthread_mutex_lock(&mx); playing=0; stopreq=1; Trk*o=curt,*p=nxt; curt=nxt=0; tpos=0; if(started) kick(); pthread_mutex_unlock(&mx); tfree(o); tfree(p); }
J(void,seek)(JNIEnv*e,jclass c,jlong ms){ (void)e;(void)c; pthread_mutex_lock(&mx); if(curt){ tpos=ms*curt->d->rate/1000; if(tpos>curt->d->frames)tpos=curt->d->frames; curt->d->seek(curt->d,tpos); } pthread_mutex_unlock(&mx); }
static int64_t posms(void){ int64_t p=0; pthread_mutex_lock(&mx); if(curt){ p=tpos-(playing?wr-aud:0); if(p<0)p=0; p=p*1000/curt->d->rate; } pthread_mutex_unlock(&mx); return p; }
J(jlong,pos)(JNIEnv*e,jclass c){ (void)e;(void)c; return posms(); }
J(void,vol)(JNIEnv*e,jclass c,jfloat v,jfloat b){ (void)e;(void)c; vol=v; bal=b; }
J(void,duck)(JNIEnv*e,jclass c,jboolean d){ (void)e;(void)c; vol=d?ui.vol*.45f:ui.vol; }
static void eqpush(void){ pthread_mutex_lock(&mx); memcpy(eqg,ui.eq,sizeof eqg); eqon=ui.eqon; eqver++; pthread_mutex_unlock(&mx); }
J(jboolean,skin)(JNIEnv*e,jclass c,jbyteArray a){ (void)c; if(!a) return skin_load(0,0)!=0; jsize n=(*e)->GetArrayLength(e,a); uint8_t*b=malloc(n+1); if(!b) return 0; (*e)->GetByteArrayRegion(e,a,0,n,(jbyte*)b); int r=skin_load(b,n); free(b); return r!=0; }
J(void,state)(JNIEnv*e,jclass c,jint st,jbyteArray t,jlong len,jint kb,jint hz,jint ch){ (void)c; ui.state=st; ui.len=len; ui.kbps=kb; ui.khz=(hz+500)/1000; if(hz==44100)ui.khz=44; if(hz==22050)ui.khz=22; ui.ch=ch; if(t){ jsize n=(*e)->GetArrayLength(e,t); if(n>398)n=398; (*e)->GetByteArrayRegion(e,t,0,n,(jbyte*)ui.title); ui.title[n]=0; } }
J(void,prefs)(JNIEnv*e,jclass c,jfloatArray a){ (void)c; float f[20]; (*e)->GetFloatArrayRegion(e,a,0,20,f); ui.vol=f[0];ui.bal=f[1];ui.shuffle=f[2]>0;ui.repeat=f[3]>0;ui.eqwin=f[4]>0;ui.plwin=f[5]>0;ui.eqon=f[6]>0;ui.vis=(int)f[7]%3;ui.remain=f[8]>0; memcpy(ui.eq,f+9,44); vol=ui.vol;bal=ui.bal; eqpush(); }
J(void,getprefs)(JNIEnv*e,jclass c,jfloatArray a){ (void)c; float f[20]={ui.vol,ui.bal,ui.shuffle,ui.repeat,ui.eqwin,ui.plwin,ui.eqon,ui.vis,ui.remain}; memcpy(f+9,ui.eq,44); (*e)->SetFloatArrayRegion(e,a,0,20,f); }
J(void,draw)(JNIEnv*e,jclass c,jobject bm,jint h,jfloat scroll,jfloat thumb){ (void)c; ui.pos=posms(); ui.now=mono()/1000000; if(thumb>1){ thumb=1; if((ui.now/500)&1) ui.now-=500; } ui.scroll=scroll; ui.thumb=thumb; int64_t a=aud; if(ui.state==1){ for(int i=0;i<1024;i++) { const float*q=ring[(a-1024+i)&(RN-1)]; ui.wave[i]=(q[0]+q[1])*.5f; } } void*p; AndroidBitmapInfo I; if(AndroidBitmap_getInfo(e,bm,&I)||I.width!=UI_W||(int)I.height<h||I.stride!=UI_W*4||AndroidBitmap_lockPixels(e,bm,&p)) return; ui_draw(p,h); AndroidBitmap_unlockPixels(e,bm); }
J(jint,touch)(JNIEnv*e,jclass c,jint a,jint x,jint y,jint h){ (void)e;(void)c; int r=ui_touch(a,x,y,h); if(r==EV_VOL||r==EV_BAL){vol=ui.vol;bal=ui.bal;} if(r==EV_EQ) eqpush(); return r; }
J(jdouble,val)(JNIEnv*e,jclass c){ (void)e;(void)c; return ui.val; }
J(void,rect)(JNIEnv*e,jclass c,jint h,jintArray a){ (void)c; int r[4]; ui_plrect(h,r); jint q[4]={r[0],r[1],r[2],r[3]}; (*e)->SetIntArrayRegion(e,a,0,4,q); }
J(jint,color)(JNIEnv*e,jclass c,jint i){ (void)e;(void)c; return (jint)ui_plcolor(i); }
static Avs*avs;                                                    /* UI thread only, like everything visual */
J(jstring,loadavs)(JNIEnv*e,jclass c,jbyteArray a){ (void)c; jsize n=(*e)->GetArrayLength(e,a); uint8_t*b=malloc(n+1); if(!b) return (*e)->NewStringUTF(e,"!"); (*e)->GetByteArrayRegion(e,a,0,n,(jbyte*)b); char r[1500]="",o[400]=""; avs_free(avs); avs=avs_load(b,n,r,sizeof r); free(b); if(!avs) return (*e)->NewStringUTF(e,"!");
    for(char*l=strtok(r,"\n");l;l=strtok(0,"\n")) if(!strncmp(l,"unsupported: ",13)&&strlen(o)+strlen(l)<sizeof o-4){ if(*o) strcat(o,", "); strcat(o,l+13); } for(char*q=o;*q;q++) if((uint8_t)*q>126||(uint8_t)*q<32) *q='?'; return (*e)->NewStringUTF(e,o); }
J(jstring,editavs)(JNIEnv*e,jclass c,jbyteArray a,jint want,jboolean keep){ (void)c; jsize n=(*e)->GetArrayLength(e,a); uint8_t*b=malloc(n+1); if(!b) return 0; (*e)->GetByteArrayRegion(e,a,0,n,(jbyte*)b); char r[200]=""; avs=avs_edit(avs,b,n,want,keep,r,sizeof r); free(b); if(!*r) return 0; for(char*q=r;*q;q++) if((uint8_t)*q>126) *q='?'; return (*e)->NewStringUTF(e,r); }
J(jstring,setscope)(JNIEnv*e,jclass c,jobjectArray a,jboolean keep){ (void)c; char*b[4]; const char*k[4]; char err[200]; for(int i=0;i<4;i++){ jbyteArray x=(*e)->GetObjectArrayElement(e,a,i); jsize n=x?(*e)->GetArrayLength(e,x):0; b[i]=malloc(n+1); if(b[i]&&n) (*e)->GetByteArrayRegion(e,x,0,n,(jbyte*)b[i]); if(b[i]) b[i][n]=0; k[i]=b[i]?b[i]:""; if(x)(*e)->DeleteLocalRef(e,x); }
    int ok=scope_edit(k,err,sizeof err,keep); if(ok&&avs){ avs_free(avs); avs=0; } for(int i=0;i<4;i++) free(b[i]); if(ok) return 0; for(char*q=err;*q;q++) if((uint8_t)*q>126) *q='?'; return (*e)->NewStringUTF(e,err); }
J(jboolean,scope)(JNIEnv*e,jclass c,jobject bm){ (void)c; static int64_t last; static ScopeIn in; int64_t t=mono(); AndroidBitmapInfo I; void*p; if(AndroidBitmap_getInfo(e,bm,&I)||I.stride!=I.width*4) return 0; if(t-last<12000000) return 0; in.dt=(t-last)/1e9; last=t;
    int64_t a=aud; in.playing=ui.state==1; in.rate=srate; if(in.playing) for(int i=0;i<576;i++){ const float*q=ring[(a-576+i)&(RN-1)]; in.wave[i][0]=q[0]; in.wave[i][1]=q[1]; } else for(int i=0;i<576;i++){ in.wave[i][0]*=.9f; in.wave[i][1]*=.9f; }
    unsigned s=sidx; if(in.playing) for(unsigned k=1;k<120&&k<=s;k++){ Snap*q=snaps+((s-k)&127); if(q->at<=a){ in.nch=q->n; memcpy(in.ch,q->c,q->n*sizeof(ChanInfo)); break; } } if(!in.playing) for(int i=0;i<in.nch;i++) in.ch[i].vol*=.9f;
    if(AndroidBitmap_lockPixels(e,bm,&p)) return 0; if(avs) avs_frame(avs,p,(int)I.width,(int)I.height,&in); else scope_frame(p,(int)I.width,(int)I.height,&in); AndroidBitmap_unlockPixels(e,bm); return 1; }
J(jint,errpos)(JNIEnv*e,jclass c){ (void)e;(void)c; return ex_errpos; }
J(jdouble,scopevar)(JNIEnv*e,jclass c,jstring n){ (void)c; const char*q=(*e)->GetStringUTFChars(e,n,0); double r=!q?0:avs?avs_var(avs,q):scope_var(q); if(q)(*e)->ReleaseStringUTFChars(e,n,q); return r; }

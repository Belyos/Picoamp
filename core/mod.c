/* Tracker engine for IT, S3M, XM and MOD, written for Picoamp. MIT.
   All formats are translated to one internal pattern/instrument model on load. */
#include "pa.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define MAXCH 64
#define MAXV 192
#define RATE 48000
#define G 4                                        /* guard frames around sample data */
enum { T_MOD, T_S3M, T_XM, T_IT };
enum { N_NONE=0, N_FADE=253, N_CUT=254, N_OFF=255 }; /* notes 1..120, 61 = middle C (C-5 in IT) */
enum { V_NONE, V_VOL, V_FUP, V_FDN, V_UP, V_DN, V_PDN, V_PUP, V_PAN, V_TONE, V_VIB, V_PANL, V_PANR, V_VSPD };
typedef struct { uint8_t note, ins, vc, va, fx, pr; } Cell;
typedef struct { Cell *c; int rows; } Pat;
typedef struct {
    int16_t *d; int len, ls, le, ss, se, st, vol, gv, pan; uint8_t loop, bidi, sus, sbidi, haspan;
    double c5; uint8_t vs, vd, vr, vw; int rel;
} Smp;
typedef struct { uint8_t n, on, loop, sus, carry, filt; uint8_t lb, le, sb, se; int8_t v[26]; uint16_t t[26]; } Env;
typedef struct {
    uint8_t nna, dct, dca, haspan, pan, gv, ifc, ifr, pps, ppc; int fade; uint8_t nmap[120]; uint16_t smap[120]; Env e[3];
} Ins;
typedef struct { double t; int val; uint8_t on; } EPos;
typedef struct {
    Smp *s; Ins *i; int64_t pos; double P, c5; int note, dir, vol, cvol, pan, ch; uint8_t on, off, fading, bg, surround; double fade;
    EPos e[3]; int cut, res, sfreq_ok; float fa, fb, fc, y[2][2]; float gl, gr; uint8_t fresh, fltOn; float avd; uint8_t avp; int rowvol; uint8_t stopping, looped; float lev; double fr;
} Voice;
typedef struct {
    int v; Smp *s; Ins *i; int smpn, insn, note; int vol, cvol, pan; uint8_t mute, surr;
    double tgt; int hastgt; uint8_t gspd, mvol, mporta, mporg, mvib, mvsp, vibp, vibw, mtre, mtrs, trep, trew, mpan, mpanb, pbs, pbp, pbw, mret, retc, mtrem, tremc, mS, marp, moff, hoff, mchv, mgv, mtmp, last, mfu, mfd, mxf, mfvu, mfvd, mvc, mpdn, mpup, gliss, act; int cut, res;
    int looprow, loopn; int dvib, dtre, darp, dpan, tremoff, delay; Cell cell; uint8_t macro, trg;
} Chan;
typedef struct {
    int type, nch, nord, npat, nsmp, nins, insmode, linear, compatG, oldfx, spd0, tmp0, gv0, mv, sep, amiga; double K;
    uint8_t ord[256]; Pat *pat; Smp *smp; Ins *ins; uint8_t cpan[MAXCH], cvol[MAXCH], cmute[MAXCH]; int restart;
    Chan ch[MAXCH]; Voice v[MAXV];
    int o, r, tick, spd, tmp, gv, brk, jmp, loopr, pdelay, prow, ended, extratick, loops; uint32_t rng; double rem;
    int left; int64_t at, lim; uint8_t seen[256][32]; int dry; float *mix; int64_t *ordt;
    int zcut[256];
} M;

static uint16_t r2(const uint8_t*p){return p[0]|p[1]<<8;} static uint32_t r4(const uint8_t*p){return r2(p)|(uint32_t)r2(p+2)<<16;}
static uint16_t b2(const uint8_t*p){return p[0]<<8|p[1];}
static int clampi(int v,int a,int b){return v<a?a:v>b?b:v;}
static float sine[256];

/* ================= loading ================= */
static int smp_alloc(Smp*s){ int st=s->st?2:1; if(s->len<=0||s->len>1<<28){ s->len=0; return 0; } int16_t*p=calloc((size_t)(s->len+2*G)*st,2); if(!p){s->len=0;return 0;} s->d=p; return 1; }
static int16_t *lane(Smp*s,int c){ return s->d+G+c*(s->len+2*G); }
static void smp_fix(Smp*s){
    if(s->ls<0)s->ls=0; if(s->le>s->len)s->le=s->len; if(s->loop&&s->le-s->ls<1)s->loop=0;
    if(s->ss<0)s->ss=0; if(s->se>s->len)s->se=s->len; if(s->sus&&s->se-s->ss<1)s->sus=0;
}
typedef struct { const uint8_t*p,*e; uint32_t b; int n; } ZB;
static uint32_t zg(ZB*z,int n){ uint32_t v=0; for(int i=0;i<n;){ if(!z->n){ z->b=z->p<z->e?*z->p++:0; z->n=8; } int k=n-i<z->n?n-i:z->n; v|=(z->b&((1u<<k)-1))<<i; z->b>>=k; z->n-=k; i+=k; } return v; }
static const uint8_t* it_unpack(const uint8_t*p,const uint8_t*e,int16_t*o,int len,int b16,int v215){
    int W=b16?17:9,blk=b16?0x4000:0x8000;
    while(len>0){
        if(p+2>e) return e;
        int sz=r2(p); p+=2; ZB z={p,p+sz>e?e:p+sz,0,0}; p=z.e; int n=len<blk?len:blk,w=W,i=0; len-=n; int d1=0,d2=0;
        while(i<n){
            if(z.p>=z.e&&!z.n) break;
            int v=zg(&z,w);
            if(w<7){ if(v==1<<(w-1)){ int x=zg(&z,b16?4:3)+1; w=x<w?x:x+1; continue; } }
            else if(w<W){ int bd=((b16?0xFFFF:0xFF)>>(W-w))-(b16?8:4); if(v>bd&&v<=bd+(b16?16:8)){ v-=bd; w=v<w?v:v+1; continue; } }
            else { if(v&(1<<(W-1))){ w=(v+1)&255; if(w>W||w<1) return p; continue; } }
            int s=w<W?(int)((uint32_t)v<<(32-w))>>(32-w):b16?(int16_t)v:(int8_t)v;
            d1+=s; d1=b16?(int16_t)d1:(int8_t)d1; d2+=d1; d2=b16?(int16_t)d2:(int8_t)d2; int q=v215?d2:d1; o[i++]=b16?q:q*256;
        }
        o+=n;
    }
    return p;
}
static void raw(Smp*s,int c,const uint8_t*p,const uint8_t*e,int b16,int uns,int delta,int be){
    int16_t*o=lane(s,c); int a=0;
    for(int i=0;i<s->len;i++){ if(p+1+b16>e) break; int v=b16?(int16_t)(be?b2(p):r2(p)):(int8_t)*p; p+=1+b16; if(uns)v^=b16?~0x7FFF:~0x7F; if(delta){a+=v;v=b16?(int16_t)a:(int8_t)a;} o[i]=b16?(int16_t)v:(int16_t)((int8_t)v*256); }
}
static void adpcm(Smp*s,const uint8_t*p,const uint8_t*e){ if(p+16>e) return; const int8_t*t=(const int8_t*)p; p+=16; int16_t*o=lane(s,0); int8_t a=0; for(int i=0;i<s->len&&p<e;i++){ int n=i&1?*p++>>4:*p&15; a=(int8_t)(a+t[n]); o[i]=(int16_t)(a*256); } }
static Cell* pat_new(M*m,int i,int rows){ m->pat[i].rows=rows; return m->pat[i].c=calloc((size_t)rows*m->nch,sizeof(Cell)); }
static void itvc(Cell*c,int v){
    static const uint8_t R[9][3]={{0,64,V_VOL},{65,74,V_FUP},{75,84,V_FDN},{85,94,V_UP},{95,104,V_DN},{105,114,V_PDN},{115,124,V_PUP},{128,192,V_PAN},{193,202,V_TONE}};
    if(v>=203&&v<=212){c->vc=V_VIB;c->va=v-203;return;}
    for(int i=0;i<9;i++) if(v>=R[i][0]&&v<=R[i][1]){ c->vc=R[i][2]; c->va=v-R[i][0]; return; }
}
static void itenv(Env*e,const uint8_t*p){ int f=p[0]; e->on=f&1; e->loop=f>>1&1; e->sus=f>>2&1; e->carry=f>>3&1; e->filt=f>>7; e->n=p[1]>25?25:p[1]; e->lb=p[2]; e->le=p[3]; e->sb=p[4]; e->se=p[5];
    for(int i=0;i<e->n;i++){ e->v[i]=(int8_t)p[6+3*i]; e->t[i]=r2(p+7+3*i); } if(e->le>=e->n||e->lb>e->le)e->loop=0; if(e->se>=e->n||e->sb>e->se)e->sus=0; if(!e->n)e->on=0; }
static int load_it(M*m,const uint8_t*d,size_t n,Dec*D){
    if(n<0xC0) return 0; const uint8_t*E=d+n; m->type=T_IT; text_clean(D->title,sizeof D->title,d+4,26); strcpy(D->fmt,"IT");
    int no=r2(d+0x20),ni=r2(d+0x22),ns=r2(d+0x24),np=r2(d+0x26),cmwt=r2(d+0x2A),fl=r2(d+0x2C); if(0xC0+no+4*(size_t)(ni+ns+np)>n||np>256) return 0;
    m->gv0=d[0x30]; m->mv=d[0x31]; m->spd0=d[0x32]; m->tmp0=d[0x33]; m->sep=d[0x34]; m->linear=fl>>3&1; m->insmode=fl>>2&1; m->oldfx=fl>>4&1; m->compatG=fl>>5&1;
    m->nord=0; for(int i=0;i<no&&i<256;i++) m->ord[m->nord++]=d[0xC0+i];
    const uint8_t*t=d+0xC0+no; m->nins=ni; m->nsmp=ns; m->npat=np; m->ins=calloc(ni+1,sizeof(Ins)); m->smp=calloc(ns+1,sizeof(Smp)); m->pat=calloc(np+1,sizeof(Pat)); if(!m->ins||!m->smp||!m->pat) return 0;
    for(int i=1;i<=ni;i++,t+=4){ uint32_t o=r4(t); if((size_t)o+554>n) continue; const uint8_t*p=d+o; Ins*q=m->ins+i;
        if(cmwt>=0x200){ q->nna=p[0x11]&3; q->dct=p[0x12]&3; q->dca=p[0x13]&3; q->fade=r2(p+0x14); q->pps=p[0x16]; q->ppc=p[0x17]; q->gv=p[0x18]; q->haspan=!(p[0x19]&128); q->pan=p[0x19]&127; q->ifc=p[0x3A]; q->ifr=p[0x3B]; for(int k=0;k<3;k++) itenv(&q->e[k],p+0x130+82*k); }
        else { Env*e=q->e; e->on=p[0x11]&1; e->loop=p[0x11]>>1&1; e->sus=p[0x11]>>2&1; e->lb=p[0x12]; e->le=p[0x13]; e->sb=p[0x14]; e->se=p[0x15]; q->fade=r2(p+0x18)*2; q->nna=p[0x1A]&3; q->dct=p[0x1B]&1; q->gv=128;
            for(int k=0;k<25&&p[0x1F8+2*k]!=255;k++){ e->t[k]=p[0x1F8+2*k]; e->v[k]=p[0x1F9+2*k]; e->n=k+1; } if(e->le>=e->n)e->loop=0; if(e->se>=e->n)e->sus=0; if(!e->n)e->on=0; }
        for(int k=0;k<120;k++){ q->nmap[k]=p[0x40+2*k]; q->smap[k]=p[0x41+2*k]; } }
    for(int i=1;i<=ns;i++,t+=4){ uint32_t o=r4(t); if((size_t)o+80>n) continue; const uint8_t*p=d+o; Smp*s=m->smp+i; int f=p[0x12],cv=p[0x2E];
        s->gv=p[0x11]; s->vol=p[0x13]; s->haspan=p[0x2F]>>7; s->pan=p[0x2F]&127; s->len=(f&1)?(int)r4(p+0x30):0; s->ls=r4(p+0x34); s->le=r4(p+0x38); s->c5=r4(p+0x3C); s->ss=r4(p+0x40); s->se=r4(p+0x44);
        s->loop=f>>4&1; s->sus=f>>5&1; s->bidi=f>>6&1; s->sbidi=f>>7; s->st=f>>2&1; s->vs=p[0x4C]; s->vd=p[0x4D]; s->vr=p[0x4E]; s->vw=p[0x4F]; int b16=f>>1&1; uint32_t so=r4(p+0x48);
        if(so>=n) s->len=0; if(!(f&8)&&s->len>0&&(size_t)s->len>n) s->len=(int)(n-so); if((f&8)&&(size_t)s->len>n*64) s->len=0;
        if(!smp_alloc(s)) continue; const uint8_t*q=d+so;
        for(int c=0;c<=s->st;c++) if(f&8) q=it_unpack(q,E,lane(s,c),s->len,b16,cv&4); else if(cv==255&&!b16) adpcm(s,q,E); else { raw(s,c,q,E,b16,!(cv&1),cv&4,cv&2); q+=(size_t)s->len*(1+b16); if(q>E)q=E; }
        smp_fix(s); }
    m->nch=64; int maxc=0;
    for(int i=0;i<np;i++,t+=4){ uint32_t o=r4(t); if(!o||(size_t)o+8>n){ if(!pat_new(m,i,64)) return 0; continue; } const uint8_t*p=d+o; int len=r2(p),rows=r2(p+2); if(rows<1||rows>1024) rows=64; Cell*C=pat_new(m,i,rows); if(!C) return 0;
        p+=8; const uint8_t*e=p+len>E?E:p+len; uint8_t mask[64]={0}; Cell last[64]; uint8_t lv[64]; memset(last,0,sizeof last); memset(lv,255,64);
        for(int r=0;r<rows&&p<e;){ int c=*p++; if(!c){r++;continue;} int k=(c-1)&63; if(c&128){ if(p>=e)break; mask[k]=*p++; } int q=mask[k]; Cell*x=C+r*64+k; if(p+!!(q&1)+!!(q&2)+!!(q&4)+2*!!(q&8)>e) break; if(q&&k>maxc)maxc=k;
            if(q&1){ int v=*p++; last[k].note=v<120?v+1:v==255?N_OFF:v==254?N_CUT:N_FADE; } if(q&2) last[k].ins=*p++; if(q&4) lv[k]=*p++; if(q&8){ last[k].fx=*p++; last[k].pr=*p++; }
            if(q&0x11) x->note=last[k].note; if(q&0x22) x->ins=last[k].ins; if(q&0x44) itvc(x,lv[k]); if(q&0x88&&last[k].fx>=1&&last[k].fx<=26){ x->fx='A'+last[k].fx-1; x->pr=last[k].pr; } } }
    for(int i=0;i<64;i++){ int p=d[0x40+i]; m->cmute[i]=p>>7; p&=127; m->cpan[i]=p==100?100:p>64?32:p; m->cvol[i]=d[0x80+i]>64?64:d[0x80+i]; if(!(fl&1)) m->cpan[i]=32; }
    D->channels=maxc+1; m->K=14317056; return 1;
}
static int load_s3m(M*m,const uint8_t*d,size_t n,Dec*D){
    m->type=T_S3M; text_clean(D->title,sizeof D->title,d,28); strcpy(D->fmt,"S3M"); int no=r2(d+0x20),ni=r2(d+0x22),np=r2(d+0x24),ffi=r2(d+0x2A); if(0x60+no+2*(size_t)(ni+np)>n||np>256) return 0; const uint8_t*E=d+n;
    m->gv0=d[0x30]*2; m->spd0=d[0x31]; m->tmp0=d[0x32]; m->mv=d[0x33]&127; m->sep=128; int st=d[0x33]>>7; m->compatG=1; m->oldfx=1; if(m->mv<16)m->mv=48; if(m->gv0>128)m->gv0=128; if(!m->spd0)m->spd0=6; if(m->tmp0<33)m->tmp0=125;
    for(int i=0;i<no&&i<256;i++) m->ord[m->nord++]=d[0x60+i];
    m->nch=32; m->nsmp=ni; m->npat=np; m->smp=calloc(ni+1,sizeof(Smp)); m->ins=calloc(1,sizeof(Ins)); m->pat=calloc(np+1,sizeof(Pat)); if(!m->smp||!m->pat||!m->ins) return 0; const uint8_t*t=d+0x60+no;
    for(int i=1;i<=ni;i++,t+=2){ size_t o=(size_t)r2(t)*16; if(!o||o+80>n) continue; const uint8_t*p=d+o; if(p[0]!=1) continue; Smp*s=m->smp+i; int f=p[0x1F]; size_t so=((size_t)p[0x0D]<<16|r2(p+0x0E))*16;
        s->len=r4(p+0x10); s->ls=r4(p+0x14); s->le=r4(p+0x18); s->vol=p[0x1C]>64?64:p[0x1C]; s->gv=64; s->c5=r4(p+0x20); s->loop=f&1; s->st=f>>1&1; int b16=f>>2&1; if(so>=n) s->len=0; else if(s->len<0||(size_t)s->len>n) s->len=(int)(n-so);
        if(!smp_alloc(s)) continue; const uint8_t*q=d+so; if(p[0x1E]==4&&!b16){ adpcm(s,q,E); smp_fix(s); continue; } for(int c=0;c<=s->st;c++){ raw(s,c,q,E,b16,ffi!=1,0,0); q+=(size_t)s->len*(1+b16); if(q>E)q=E; } smp_fix(s); }
    int maxc=0;
    for(int i=0;i<np;i++,t+=2){ Cell*C=pat_new(m,i,64); if(!C) return 0; size_t o=(size_t)r2(t)*16; if(!o||o+2>n) continue; const uint8_t*p=d+o+2;
        for(int r=0;r<64&&p<E;){ int w=*p++; if(!w){r++;continue;} Cell*c=C+r*32+(w&31); if(p+2*!!(w&32)+!!(w&64)+2*!!(w&128)>E) break; if((w&31)>maxc) maxc=w&31;
            if(w&32){ int v=*p++; c->note=v==255?0:v==254?N_CUT:(v>>4)*12+(v&15)+13; if(c->note>120&&c->note<N_FADE)c->note=0; c->ins=*p++; } if(w&64){ int v=*p++; if(v<=64){c->vc=V_VOL;c->va=v;} else if(v>=128&&v<=192){c->vc=V_PAN;c->va=v-128;} }
            if(w&128){ int f=*p++,q=*p++; if(f>=1&&f<=26){ c->fx='A'+f-1; c->pr=f==3?(q>>4)*10+(q&15):q; if(f==24) c->pr=q<=128?(q*2>255?255:q*2):128; } } } }
    int pp=d[0x35]==252; for(int i=0;i<32;i++){ int s=d[0x40+i]; m->cmute[i]=s>=128; m->cvol[i]=64; m->cpan[i]=st?((s&15)<8?12:52):32; if(pp&&st&&t+i<E&&(t[i]&32)) m->cpan[i]=((t[i]&15)*64+7)/15; }
    D->channels=maxc+1; m->K=14317056; return 1;
}
/* effect letters shared by XM and MOD: lower case = no fine-slide encoding in the parameter */
static void ptfx(Cell*c,int f,int p,int xm){
    static const char T[37]="JudGHzyRXOvBc?.?wk???lk???p?mT?x?????"; int h=p>>4,l=p&15; c->pr=p; c->fx=0;
    if(f==0){ if(p) c->fx='J'; return; }
    if(f==0xD){ c->fx='C'; c->pr=h*10+l; return; }
    if(f==0xF){ if(!p&&!xm) return; c->fx=p<32?'A':'T'; return; }
    if(f==0xE){ c->pr=l; static const char X[17]="?fgLw?!#Prab^~M?"; (void)X;
        switch(h){ case 1:c->fx='f';break; case 2:c->fx='g';break; case 3:c->fx='S';c->pr=0x10|l;break; case 4:c->fx='S';c->pr=0x30|(l&3);break; case 5:c->fx='t';break; case 6:c->fx='S';c->pr=0xB0|l;break; case 7:c->fx='S';c->pr=0x40|(l&3);break;
            case 8:c->fx='S';c->pr=0x80|l;break; case 9:c->fx='r';break; case 0xA:c->fx='a';break; case 0xB:c->fx='b';break; case 0xC:c->fx='S';c->pr=0xC0|l;break; case 0xD:c->fx='S';c->pr=0xD0|l;break; case 0xE:c->fx='S';c->pr=0xE0|l;break; } return; }
    if(f==0xC){ c->fx='c'; if(p>64)c->pr=64; return; }
    if(f==0x10&&xm){ c->fx='V'; c->pr=p>64?128:p*2; return; }
    if(f==0x11){ c->fx='w'; return; } if(f==0x14){ c->fx='k'; return; } if(f==0x15){ c->fx='l'; return; } if(f==0x19){ c->fx='p'; return; } if(f==0x1B){ c->fx='q'; return; } if(f==0x1D){ c->fx='I'; return; } if(f==0x21){ c->fx=h==1?'x':h==2?'n':0; c->pr=l; return; }
    if(f<0xC&&T[f]!='?'&&T[f]!='.') c->fx=T[f];
}
static int load_mod(M*m,const uint8_t*d,size_t n,Dec*D){
    if(n<1084) return 0; const uint8_t*g=d+1080; int ch=0;
    if(!memcmp(g,"M.K.",4)||!memcmp(g,"M!K!",4)||!memcmp(g,"FLT4",4)||!memcmp(g,"4CHN",4)||!memcmp(g,"M&K!",4)||!memcmp(g,"N.T.",4)) ch=4; if(!memcmp(g,"M.K.",4)){ size_t z=1084; int q=0; for(int i=0;i<31;i++) { z+=b2(d+42+30*i)*2; if(b2(d+42+30*i)&&(d[44+30*i]||d[45+30*i]!=64)) z+=1u<<30; } for(int i=0;i<128;i++) if(d[952+i]>q) q=d[952+i]; size_t a=1084+(q+1)*1024u; if(z+(q+1)*2048u==n&&a+5<n&&memcmp(d+a,"ADPCM",5)) ch=8; } if(ch); else if(!memcmp(g+1,"CHN",3)&&g[0]>'0'&&g[0]<='9') ch=g[0]-'0'; else if(g[0]>='1'&&g[0]<='3'&&g[1]>='0'&&g[1]<='9'&&(!memcmp(g+2,"CH",2)||!memcmp(g+2,"CN",2))) ch=(g[0]-'0')*10+g[1]-'0'; else if(!memcmp(g,"CD81",4)||!memcmp(g,"OCTA",4)||!memcmp(g,"OKTA",4)||!memcmp(g,"FLT8",4)||!memcmp(g,"CD61",4)) ch=memcmp(g,"CD61",4)?8:6; else if(!memcmp(g,"FA0",3)&&(g[3]=='4'||g[3]=='6'||g[3]=='8')) ch=g[3]-'0'; else if(!memcmp(g,"FEST",4)) ch=4;
    if(!ch||ch>32) return 0; m->type=T_MOD; m->amiga=ch==4; m->nch=ch; text_clean(D->title,sizeof D->title,d,20); strcpy(D->fmt,"MOD"); D->channels=ch;
    m->nord=d[950]>128?128:d[950]; memcpy(m->ord,d+952,128); if(!memcmp(g,"FLT8",4)) for(int i=0;i<128;i++) m->ord[i]/=2; int mp=0; for(int i=0;i<128;i++) if(d[952+i]<128&&d[952+i]>mp) mp=d[952+i]; int f8=!memcmp(g,"FLT8",4),fa=!memcmp(g,"FA0",3); if(f8) mp/=2; m->npat=mp+1; if(d[951]<m->nord) m->restart=d[951];
    m->nsmp=31; m->smp=calloc(32,sizeof(Smp)); m->ins=calloc(1,sizeof(Ins)); m->pat=calloc(m->npat+1,sizeof(Pat)); if(!m->smp||!m->pat||!m->ins) return 0; const uint8_t*p=d+1084+(fa?4:0),*E=d+n; m->K=14187580; m->gv0=128; m->mv=48; m->spd0=6; m->tmp0=125; m->sep=128; m->compatG=1; m->oldfx=1;
    for(int i=0;i<m->npat;i++){ Cell*C=pat_new(m,i,64); if(!C) return 0; for(int k=0;k<64*ch&&p+4<=E;k++,p+=4){ int per=(p[0]&15)<<8|p[1]; Cell*c=C+(f8?(k/4%64)*8+(k/256)*4+(k&3):k); if(per){ int q=(int)floor(12*log2(428./per)+.5)+61; c->note=q<1||q>119?0:q; } c->ins=(p[0]&0xF0)|p[2]>>4; if(c->ins>31)c->ins=0; ptfx(c,p[2]&15,p[3],0); } }
    for(int i=1;i<=31;i++){ const uint8_t*h=d+20+30*(i-1); Smp*s=m->smp+i; s->len=b2(h+22)*2; int ft=h[24]&15; if(ft>7)ft-=16; s->vol=h[25]>64?64:h[25]; s->ls=b2(h+26)*2; int rl=b2(h+28)*2; s->le=s->ls+rl; s->loop=rl>2; s->gv=64; s->c5=3546895./428*pow(2,ft/96.);
        if(p>=E) s->len=0; else if(s->len>E-p&&(E-p<5||memcmp(p,"ADPCM",5))) s->len=(int)(E-p); int l=s->len,ad=E-p>5&&l>0&&!memcmp(p,"ADPCM",5); if(ad){ p+=5; l=16+(l+1)/2; } if(smp_alloc(s)){ if(ad) adpcm(s,p,E); else raw(s,0,p,E,0,0,0,0); smp_fix(s); } p+=l<E-p?l:E-p; }
    for(int i=0;i<ch;i++){ int a=(i&3)==0||(i&3)==3; m->cpan[i]=a?0:64; m->cvol[i]=64; }
    return 1;
}
static void xmenv(Env*e,const uint8_t*p,int n,int s,int lb,int le,int f,int pan){ if(n>12)n=12; e->n=n; e->on=(f&1)&&n; e->sus=f>>1&1; e->loop=f>>2&1; e->sb=e->se=s; e->lb=lb; e->le=le; for(int i=0;i<n;i++){ e->t[i]=r2(p+4*i); int v=r2(p+4*i+2); if(v>64)v=64; e->v[i]=pan?v-32:v; } if(s>=n)e->sus=0; if(le>=n||lb>le)e->loop=0; }
static int load_xm(M*m,const uint8_t*d,size_t n,Dec*D){
    if(n<336) return 0; const uint8_t*E=d+n; m->type=T_XM; text_clean(D->title,sizeof D->title,d+17,20); strcpy(D->fmt,"XM"); uint32_t hs=r4(d+60); if(hs>n-60) return 0; const uint8_t*p=d+60+hs;
    m->nord=r2(d+64); m->restart=r2(d+66); m->nch=r2(d+68); m->npat=r2(d+70); m->nins=r2(d+72); m->linear=r2(d+74)&1; m->spd0=r2(d+76); m->tmp0=r2(d+78); if(m->nch<1||m->nch>64||m->npat>256||m->nins>255||m->nord>256) return 0; if(m->spd0<1)m->spd0=6; if(m->tmp0<32)m->tmp0=125;
    memcpy(m->ord,d+80,256); m->insmode=1; m->gv0=128; m->mv=48; m->sep=128; m->compatG=1; m->oldfx=1; D->channels=m->nch; m->K=14317056; m->pat=calloc(m->npat+1,sizeof(Pat)); m->ins=calloc(m->nins+1,sizeof(Ins)); m->smp=calloc(m->nins*16+1,sizeof(Smp)); if(!m->pat||!m->ins||!m->smp) return 0;
    int npf=m->npat; for(int i=0;i<256;i++) if(m->ord[i]>=npf&&i<m->nord) m->ord[i]=254;
    for(int i=0;i<npf;i++){ if(p+9>E) { if(!pat_new(m,i,64)) return 0; continue; } uint32_t hl=r4(p); int rows=r2(p+5),sz=r2(p+7); if(hl>(size_t)(E-p)) return 0; p+=hl; if(rows<1||rows>1024) rows=64; Cell*C=pat_new(m,i,rows); if(!C) return 0; const uint8_t*q=p,*e=(size_t)sz>(size_t)(E-p)?E:p+sz;
        for(int k=0;k<rows*m->nch&&q<e;k++){ Cell*c=C+k; int b=*q,no=0,in=0,v=0,f=0,a=0,mask=31; if(b&128){mask=b;q++;} if(q+!!(mask&1)+!!(mask&2)+!!(mask&4)+!!(mask&8)+!!(mask&16)>e) break; if(mask&1)no=*q++; if(mask&2)in=*q++; if(mask&4)v=*q++; if(mask&8)f=*q++; if(mask&16)a=*q++;
            c->note=no==97?N_OFF:no>0&&no<97?no+12:0; c->ins=in; if(f||a) ptfx(c,f,a,1); int h=v>>4,l=v&15; c->va=l; switch(h){ case 1:case 2:case 3:case 4:case 5: if(v<=0x50){c->vc=V_VOL;c->va=v-16;} break; case 6:c->vc=V_DN;break; case 7:c->vc=V_UP;break; case 8:c->vc=V_FDN;break; case 9:c->vc=V_FUP;break; case 10:c->vc=V_VSPD;break; case 11:c->vc=V_VIB;break; case 12:c->vc=V_PAN;c->va=l*64/15;break; case 13:c->vc=V_PANL;break; case 14:c->vc=V_PANR;break; case 15:c->vc=V_TONE;break; } } p=e; }
    for(int i=1;i<=m->nins&&p+29<=E;i++){ uint32_t is=r4(p); int k=r2(p+27); if(is<29)is=29; Ins*q=m->ins+i; q->gv=128; if(k>0&&p+241<=E){ for(int j=0;j<120;j++){ q->nmap[j]=j; int s=j>=12&&j<108?p[33+j-12]:0; q->smap[j]=s<16&&s<k?(i-1)*16+s+1:0; }
            xmenv(&q->e[0],p+129,p[225],p[227],p[228],p[229],p[233],0); xmenv(&q->e[1],p+177,p[226],p[230],p[231],p[232],p[234],1); q->fade=r2(p+239); }
        uint32_t sh=k>0&&p+33<=E?r4(p+29):40; if(sh<40)sh=40; if(is>(size_t)(E-p)) break; const uint8_t*vb=p; p+=is; const uint8_t*h=p; if(k>256||(size_t)k*sh>(size_t)(E-p)) break; p+=(size_t)k*sh;
        for(int j=0;j<k;j++,h+=sh){ int len=r4(h),f=h[14]; int ad=h[17]==0xAD&&!(f&16); size_t bl=ad?16+((uint32_t)len+1)/2:(uint32_t)len; if(bl>(size_t)(E-p)) bl=E-p; if(j<16){ Smp*s=m->smp+(i-1)*16+j+1; int b16=f>>4&1; s->len=ad?(len<0||(size_t)len>2*n?0:len):(int)bl>>b16; s->ls=r4(h+4)>>b16; uint32_t ll=r4(h+8)>>b16; s->le=(int)(s->ls+ll); s->vol=h[12]>64?64:h[12]; s->st=f>>5&1&&!ad; if(s->st){ s->len/=2; s->ls/=2; s->le/=2; } s->loop=(f&3)!=0&&ll; s->bidi=(f&3)>=2; s->pan=(h[15]+2)/4; s->haspan=1; s->gv=64; s->c5=8363*pow(2,((int8_t)h[16]*128+(int8_t)h[13])/1536.); s->rel=(int8_t)h[16];
                if(vb+239<=E){ s->vw=vb[235]; s->vr=vb[236]; s->vd=vb[237]; s->vs=vb[238]; } if(smp_alloc(s)){ if(ad) adpcm(s,p,E); else for(int q=0;q<=s->st;q++) raw(s,q,p+(q?bl/2:0),E,b16,0,1,0); smp_fix(s); } } p+=bl; } }
    for(int i=0;i<m->nch;i++){ m->cpan[i]=32; m->cvol[i]=64; }
    return 1;
}

/* ================= voices ================= */
static double hz(M*m,Voice*v,double P){ return m->linear?v->c5*exp2(P/768):P<1?0:m->K/P; }
static double pitch(M*m,double c5,int note){ return m->linear?(note-61)*64.:m->K/(c5*exp2((note-61)/12.)); }
static double slide(M*m,double P,double up){ if(m->linear) return P+up; P-=up; return P<1?1:P; }
static void eput(EPos*e,Env*q){ e->t=0; e->on=q->on; e->val=q->n?q->v[0]*256:0; }
static void estep(M*m,Voice*v,EPos*e,Env*q){
    if(!e->on||!q->n) return;
    int t=(int)e->t,k=0,last=q->n-1;
    while(k<last&&q->t[k+1]<=t) k++;
    if(t>=q->t[last]) e->val=q->v[last]*256; else { int a=q->t[k],b=q->t[k+1]; e->val=b>a&&t>=a?(int)(q->v[k]*256+(q->v[k+1]-q->v[k])*256.*(t-a)/(b-a)):q->v[k]*256; }
    if(m->type==T_XM){
        if(q->sus&&!v->off&&t==q->t[q->sb]) return;
        t++; if(q->loop&&t>q->t[q->le]&&!(v->off&&q->sus&&q->sb==q->le)&&t-1==q->t[q->le]) t=q->t[q->lb]; if(t>q->t[last]) t=q->t[last]; e->t=t; return; }
    t++;
    if(q->sus&&!v->off){ if(t>q->t[q->se]) t=q->t[q->sb]; } else if(q->loop){ if(t>q->t[q->le]) t=q->t[q->lb]; }
    else if(t>q->t[last]){ t=q->t[last]; if(q==v->i->e){ v->fading=1; if(q->v[last]==0) v->stopping=1; } }
    e->t=t;
}
static void keyoff(M*m,Voice*v){
    if(v->off) return; v->off=1;
    if(v->i){ if(m->type==T_XM){ v->fading=1; if(!v->i->e[0].on) v->vol=m->ch[v->ch].vol=0; } else if(!v->e[0].on||v->i->e[0].loop) v->fading=1; }
    if(v->s&&v->s->sus&&v->dir<0&&!(v->s->loop&&v->s->bidi)) v->dir=1;
}
static int newvoice(M*m){ int b=-1; float q=1e9; for(int i=0;i<MAXV;i++){ Voice*v=m->v+i; if(!v->on) return i; if(v->bg){ float a=v->gl+v->gr; if(a<q){q=a;b=i;} } } return b<0?MAXV-1:b; }
static void vcut(Voice*v){ v->on=0; }
static Voice* fg(M*m,Chan*c){ if(c->v<0) return 0; Voice*v=m->v+c->v; if(!v->on||v->bg||v->ch!=(int)(c-m->ch)){ c->v=-1; return 0; } return v; }
static void setcut(Voice*v,int cut,int res){ v->cut=cut; v->res=res; }
static void nna(M*m,Chan*c,Ins*ni,Smp*ns,int note){
    Voice*v=fg(m,c); int id=(int)(c-m->ch);
    if(m->type==T_IT&&m->insmode){
        if(ni) for(int i=0;i<MAXV;i++){ Voice*w=m->v+i; if(!w->on||w->ch!=id||!w->i) continue; int d=w->i->dct; int hit=(d==1&&w->i==ni&&w->note==note)||(d==2&&w->s==ns&&w->i==ni)||(d==3&&w->i==ni); if(!hit) continue; int a=w->i->dca; if(a==0) vcut(w); else if(a==1) keyoff(m,w); else w->fading=1; }
        v=fg(m,c); if(!v) return; int a=c->act!=255?c->act:v->i?v->i->nna:0;
        if(a==0){ vcut(v); c->v=-1; return; }
        v->bg=1; c->v=-1; if(a==2) keyoff(m,v); else if(a==3) v->fading=1; if(v->gl+v->gr<1e-6f&&(v->vol==0||v->fade<=0)) vcut(v);
        return;
    }
    if(v){ /* declick: let the old note fade within one tick */ v->bg=1; v->stopping=1; c->v=-1; }
}
static void trig(M*m,Chan*c,int note,int row){
    Smp*s=c->s; Ins*q=c->i; int n2=note; (void)row; if(m->insmode&&!q){ if(m->type==T_XM){ Voice*o=fg(m,c); if(o){o->bg=1;o->stopping=1;c->v=-1;} } return; }
    if(m->insmode&&q){ int k=q->smap[note-1]; n2=q->nmap[note-1]+1; if(k<1||k>(m->type==T_XM?m->nins*16:m->nsmp)){ if(m->type==T_XM){ Voice*o=fg(m,c); if(o) vcut(o);} return; } s=c->s=m->smp+k; }
    if(!s||!s->d){ Voice*o=fg(m,c); if(o){o->bg=1;o->stopping=1;c->v=-1;} return; }
    Voice*pv=fg(m,c); EPos oe[3]; int had=0,pc=c->cut,pr=c->res; if(pv){ memcpy(oe,pv->e,sizeof oe); had=pv->i==q; }
    nna(m,c,q,s,note);
    int i=newvoice(m); Voice*v=m->v+i; memset(v,0,sizeof*v); c->v=i; v->on=1; v->ch=(int)(c-m->ch); v->s=s; v->i=m->insmode?q:0; v->note=note; v->c5=s->c5>0?s->c5:8363; v->P=pitch(m,v->c5,n2); v->dir=1; v->fade=1; v->fresh=1; v->vol=c->vol; v->cvol=c->cvol; v->pan=c->pan; v->surround=c->surr;
    v->cut=pc;v->res=pr;
    if(v->i){ for(int k=0;k<3;k++){ eput(&v->e[k],&v->i->e[k]); if(had&&v->i->e[k].carry) v->e[k]=oe[k]; }
        if(m->type==T_IT){ if(q->ifc&128) v->cut=q->ifc&127; if(q->ifr&128) v->res=q->ifr&127; c->cut=v->cut; c->res=v->res; } }
    c->trg++; c->note=note; if(!(c->vibw&4)) c->vibp=0; if(!(c->trew&4)) c->trep=0; c->pbp=0; c->retc=0; c->tremc=0; c->hastgt=0;
}
static float wave(M*m,int w,int p){ p&=255; switch(w&3){ case 0:return sine[p]; case 1:return m->type==T_IT?(128-p)/128.f:(p<128?-p:256-p)/128.f; case 2:return p<128?1:m->type==T_IT?0:-1; default: m->rng=m->rng*1103515245u+12345u; return ((m->rng>>16)&255)/128.f-1; } }

/* ================= sequencing ================= */
static void insvol(M*m,Chan*c){
    Smp*s=c->s; Ins*q=c->i; if(!s) return; c->vol=s->vol;
    if(m->type==T_IT){ if(m->insmode&&q&&q->haspan){ c->pan=q->pan; c->surr=0; } if(s->haspan){ c->pan=s->pan; c->surr=0; } } else if(m->type==T_XM) c->pan=s->pan;
}
static uint8_t mem(uint8_t*m,uint8_t p){ if(p)*m=p; return *m; }
static void vslide(M*m,Chan*c,int p,int t0){
    int h=p>>4,l=p&15;
    if(l==15&&h){ if(t0) c->vol+=h; } else if(h==15&&l){ if(t0) c->vol-=l; }
    else if(!t0||(m->type==T_IT&&0)) c->vol+=h&&(!l||m->type!=T_IT)?h:-l;
    c->vol=clampi(c->vol,0,64);
}
static void gcut(M*m,int x,int id){ Chan*c=m->ch+id; Voice*v=fg(m,c); if(x<128) c->cut=x; else if(x<0x90) c->res=(x&15)*8; if(v) setcut(v,c->cut,c->res); }
static void porta(M*m,Voice*v,int p,int t0,int up){
    if(!v) return; int s=up?1:-1; if((p&0xF0)==0xF0){ if(t0) v->P=slide(m,v->P,s*4*(p&15)); } else if((p&0xF0)==0xE0){ if(t0) v->P=slide(m,v->P,s*(p&15)); } else if(!t0) v->P=slide(m,v->P,s*4*p);
}
static void toneto(M*m,Chan*c,Voice*v,int sp){ (void)m; if(!v||!c->hastgt) return; if(v->P<c->tgt){ v->P+=sp; if(v->P>=c->tgt){v->P=c->tgt;if(m->type!=T_XM)c->hastgt=0;} } else { v->P-=sp; if(v->P<=c->tgt){v->P=c->tgt;if(m->type!=T_XM)c->hastgt=0;} } }
static void vib(M*m,Chan*c,int sp,int dp,int t0,int fine){
    /* returns pitch offset in slide units (1/64 semitone or 1/4 period) */
    int adv=m->type==T_IT?(!m->oldfx||!t0):!t0; float a=wave(m,c->vibw,c->vibp); if(m->type==T_MOD||m->type==T_S3M) { if(t0) return; }
    float k=m->type==T_IT?(m->oldfx?8:4):8; if(fine) k/=4; c->dvib=(int)lrintf(a*dp*k*16); if(m->type==T_MOD||m->type==T_S3M||!m->linear) c->dvib=c->dvib; if(adv) c->vibp+=sp*4;
}
static void note_row(M*m,Chan*c,Cell*x){
    int note=x->note,ins=x->ins,tone=x->fx=='G'||x->fx=='L'||x->fx=='z'||x->vc==V_TONE; Voice*v=fg(m,c);
    Smp*os=c->s; Ins*oi=c->i;
    if(ins){
        c->insn=ins;
        if(m->insmode){ if(ins<=m->nins){ c->i=m->ins+ins; int n=note>0&&note<=120?note:c->note; if(n){ int k=c->i->smap[n-1]; if(k>0&&k<=(m->type==T_XM?m->nins*16:m->nsmp)) c->s=m->smp+k; } } else c->i=0; }
        else if(ins<=m->nsmp) c->s=m->smp+ins; else c->s=0;
        if(m->type==T_XM&&v&&!note&&v->s) c->s=v->s;
        insvol(m,c);
        if(v&&m->insmode&&(!note||tone)&&v->i){ if(m->type==T_XM||c->i!=oi||1){ if(m->type==T_XM||c->i!=oi||(note==0||m->compatG)){ for(int k=0;k<3;k++) if(!(c->i&&c->i->e[k].carry)) if(c->i) eput(&v->e[k],&c->i->e[k]); } v->fade=1; if(m->type==T_XM){v->off=0;v->fading=0;} } }
    }
    if(m->type==T_XM&&x->fx=='k'&&!x->pr){ if(v) keyoff(m,v); x->fx=0; return; }
    if(note==N_CUT){ if(v) { v->bg=1; v->stopping=1; c->v=-1; } return; }
    if(note==N_OFF){ if(v) keyoff(m,v); return; }
    if(note==N_FADE){ if(v) v->fading=1; return; }
    if(!note){ if(ins&&!v&&m->type==T_IT&&!m->insmode&&c->s&&c->s!=os&&c->s->d&&c->note&&!tone){ trig(m,c,c->note,1); return; } if(ins&&v&&c->s&&c->s!=os&&c->s!=v->s&&!tone&&m->type!=T_XM&&c->s->d&&c->note){ if(m->type==T_IT||m->type==T_MOD){ int n=c->note; if(m->type==T_MOD){ v->s=c->s; v->pos=0; v->dir=1; } else trig(m,c,n,1); } } return; }
    if(tone&&v&&c->s){
        int n2=note; if(m->insmode&&c->i){ n2=c->i->nmap[note-1]+1; int k=c->i->smap[note-1]; if(k>0&&k<=(m->type==T_XM?m->nins*16:m->nsmp)&&m->type==T_IT) c->s=m->smp+k; }
        if(c->s!=v->s&&c->s->d&&m->type==T_IT){ v->s=c->s; v->pos=0; v->dir=1; double r=v->c5; v->c5=c->s->c5>0?c->s->c5:8363; if(m->linear) v->P+=768*log2(r/v->c5); if(c->i&&c->i!=v->i){ v->i=c->i; for(int k=0;k<3;k++) eput(&v->e[k],&c->i->e[k]); } v->off=0; v->fading=0; }
        if(m->type==T_XM&&c->s!=v->s) c->s=v->s; 
        c->tgt=pitch(m,m->type==T_MOD?c->s->c5:v->c5,n2); c->hastgt=1; c->note=note; return;
    }
    if(tone&&m->type==T_XM&&0) return;
    trig(m,c,note,1);
}
static void sfx(M*m,Chan*c,int p,int t){
    int h=p>>4,l=p&15; Voice*v=fg(m,c); int id=(int)(c-m->ch);
    if(t==0) switch(h){
        case 1:c->gliss=l;break; case 3:c->vibw=l;break; case 4:c->trew=l;break; case 5:c->pbw=l;break; case 6:m->extratick+=l;break;
        case 7: if(l<3){ for(int i=0;i<MAXV;i++) if(m->v[i].on&&m->v[i].bg&&m->v[i].ch==id){ if(l==0)vcut(m->v+i); else if(l==1)keyoff(m,m->v+i); else m->v[i].fading=1; } } else if(l<7) c->act=l-3; else if(v){ if(l<9)v->e[0].on=l-7; else if(l<11)v->e[1].on=l-9; else if(l<13)v->e[2].on=l-11; } break;
        case 8:c->pan=(l*64+7)/15;c->surr=0;break; case 9: if(l==1)c->surr=1; else if(l==0)c->surr=0; break; case 0xA:c->hoff=l;break;
        case 0xB: if(!l)c->looprow=m->r; else { if(!c->loopn){c->loopn=l;m->loopr=c->looprow;} else if(--c->loopn) m->loopr=c->looprow; else if(m->type==T_IT||m->type==T_S3M) c->looprow=m->r+1; } break;
        case 0xE: if(!m->pdelay&&m->prow==0) m->pdelay=l+1; break; case 0xF:c->macro=l;break; }
    if(h==0xC&&t==(l?l:m->type==T_IT||m->type==T_S3M?1:0)){ if(m->type==T_IT||m->type==T_S3M){ if(v&&(l||m->type==T_IT)){v->bg=1;v->stopping=1;c->v=-1;} } else c->vol=0; }
}
static void retrig(M*m,Chan*c){ Voice*v=fg(m,c); if(!v) return; if(v->pos>>32||1){ /* crossfade old position */ int i=newvoice(m); Voice*o=m->v+i; if(o!=v){ *o=*v; o->bg=1; o->stopping=1; } } v->pos=0; v->dir=1; v->fresh=1; v->gl=v->gr=0; if(c->hoff&&0)v->pos=0; }
static void fx_tick(M*m,Chan*c,Cell*x,int t){
    Voice*v=fg(m,c); int p=x->pr,t0=t==0,it=m->type==T_IT; c->dvib=0;c->dtre=0;c->darp=0;c->dpan=0;c->tremoff=0;
    if(m->type==T_S3M&&strchr("DEFIJKLQRS",x->fx?x->fx:' ')&&x->fx){ if(p)c->last=p; else p=c->last; }
    /* volume column */
    int a=x->va;
    switch(x->vc){
        case V_VOL: if(t0) c->vol=a; break; case V_PAN: if(t0){c->pan=a;c->surr=0;} break;
        case V_FUP: if(t0) c->vol+=it?mem(&c->mvc,a):a; break; case V_FDN: if(t0) c->vol-=it?mem(&c->mvc,a):a; break;
        case V_UP: if(t0&&it) mem(&c->mvc,a); if(!t0) c->vol+=it?c->mvc:a; break; case V_DN: if(t0&&it) mem(&c->mvc,a); if(!t0) c->vol-=it?c->mvc:a; break;
        case V_PUP: if(t0) mem(&c->mporta,a*4); if(!t0&&v) v->P=slide(m,v->P,4*c->mporta); break; case V_PDN: if(t0) mem(&c->mporta,a*4); if(!t0&&v) v->P=slide(m,v->P,-4*c->mporta); break;
        case V_TONE: { static const uint8_t T[10]={0,1,4,8,16,32,64,96,128,255}; uint8_t*g=it&&m->compatG?&c->gspd:it?&c->mporta:&c->gspd; if(t0) mem(g,it?T[a>9?9:a]:a*16); else toneto(m,c,v,4**g); break; }
        case V_VIB: if(t0) { if(a) c->mvib=a; } vib(m,c,c->mvsp,c->mvib,t0,0); break; case V_VSPD: if(t0&&a) c->mvsp=a; break;
        case V_PANL: if(!t0) c->pan=clampi(c->pan-(a+3)/4,0,64); break; case V_PANR: if(!t0) c->pan=clampi(c->pan+(a+3)/4,0,64); break; }
    c->vol=clampi(c->vol,0,64);
    switch(x->fx){
        case 'A': case '~': if(t0&&p) m->spd=p; break;
        case 'B': if(t0) { m->jmp=p; if(m->brk<0) m->brk=0; } break; case 'C': if(t0) m->brk=p; break;
        case 'D': if(it) p=mem(&c->mvol,p); vslide(m,c,p,t0); break;
        case 'E': if(it) p=mem(&c->mporta,p); porta(m,v,p,t0,0); break; case 'F': if(it) p=mem(&c->mporta,p); porta(m,v,p,t0,1); break;
        case 'G': { uint8_t*g=it&&!m->compatG?&c->mporta:&c->gspd; if(t0) mem(g,p); else toneto(m,c,v,4**g); break; }
        case 'H': case 'U': if(t0){ if(p>>4)c->mvsp=p>>4; if(p&15)c->mvib=p&15; } vib(m,c,c->mvsp,c->mvib,t0,x->fx=='U'); break;
        case 'I': { if(it||m->type==T_XM) p=mem(&c->mtrem,p); int on=(p>>4)+(m->oldfx),of=(p&15)+(m->oldfx); if(on<1)on=1; if(of<1)of=1; c->tremoff=(c->tremc%(on+of))>=on; c->tremc=(c->tremc+1)%(on+of); break; }
        case 'J': if(it) p=mem(&c->marp,p); { int k=t%3; if(m->type==T_XM&&t) k=(m->spd-t)%3; c->darp=k==0?0:k==1?p>>4:p&15; } break;
        case 'K': if(it) p=mem(&c->mvol,p); vib(m,c,c->mvsp,c->mvib,t0,0); vslide(m,c,p,t0); break;
        case 'L': if(it) p=mem(&c->mvol,p); if(!t0) toneto(m,c,v,4*(it&&!m->compatG?c->mporta:c->gspd)); vslide(m,c,p,t0); break;
        case 'M': if(t0&&p<=64) { c->cvol=p; if(v)v->cvol=p; } break;
        case 'N': p=mem(&c->mchv,p); { int o=c->vol; c->vol=c->cvol; vslide(m,c,p,t0); c->cvol=c->vol; c->vol=o; if(v)v->cvol=c->cvol; } break;
        case 'O': if(t0){ p=mem(&c->moff,p); if(v&&x->note&&x->note<=120&&v->fresh){ int64_t q=p*256+(int64_t)c->hoff*65536; if(q>=v->s->len){ if(it){ q=m->oldfx?v->s->len-1:0; } else if(m->type==T_XM){ vcut(v); break; } else q=v->s->loop?v->s->ls:v->s->len-1; } v->pos=q<<32; } } break;
        case 'P': p=mem(&c->mpan,p); { int h=p>>4,l=p&15; if(l==15&&h){ if(t0)c->pan-=h; } else if(h==15&&l){ if(t0)c->pan+=l; } else if(!t0) c->pan+=l?l:-h; c->pan=clampi(c->pan,0,64); } break;
        case 'Q': case 'q': p=mem(&c->mret,p); { int l=p&15,h=p>>4; if(!l)l=1; if(t0&&x->note&&x->note<=120) c->retc=0; c->retc++; if(c->retc>l||(0)){ c->retc=1; retrig(m,c); static const int8_t A[16]={0,-1,-2,-4,-8,-16,0,0,0,1,2,4,8,16,0,0}; c->vol=h==6?c->vol*2/3:h==7?c->vol/2:h==14?c->vol*3/2:h==15?c->vol*2:c->vol+A[h]; c->vol=clampi(c->vol,0,64); } } break;
        case 'r': if(p&&t&&t%p==0) retrig(m,c); break;
        case 'R': if(t0){ if(p>>4)c->mtrs=p>>4; if(p&15)c->mtre=p&15; } if(it||!t0){ c->dtre=(int)lrintf(wave(m,c->trew,c->trep)*c->mtre*(it?2:4)*(it?1:1)); if(it?!(m->oldfx&&t0):1) c->trep+=c->mtrs*4; } break;
        case 'S': if(it&&t0){ if(p)c->mS=p; } if(it)p=c->mS; sfx(m,c,p,t); break;
        case 'T': if(m->type==T_IT){ p=mem(&c->mtmp,p); if(p>=32){ if(t0)m->tmp=p; } else if(!t0){ m->tmp+=p&16?p&15:-(p&15); m->tmp=clampi(m->tmp,32,255); } } else if(t0&&p>=32) m->tmp=p; break;
        case 'V': if(t0){ if(it){ if(p<=128) m->gv=p; } else if(m->type==T_S3M){ if(p<=64)m->gv=p*2; } else m->gv=p; } break;
        case 'W': p=mem(&c->mgv,p); { int h=p>>4,l=p&15,k=it?1:2; if(l==15&&h){ if(t0)m->gv+=h*k; } else if(h==15&&l){ if(t0)m->gv-=l*k; } else if(!t0) m->gv+=h?h*k:-l*k; m->gv=clampi(m->gv,0,128); } break;
        case 'w': p=mem(&c->mgv,p); if(!t0) m->gv=clampi(m->gv+(p>>4?p>>4:-(p&15))*2,0,128); break;
        case 'X': if(t0){ c->pan=(p*64+128)/255; if(c->pan>64)c->pan=64; c->surr=0; } break;
        case 'Y': if(t0){ if(p>>4)c->pbs=p>>4; if(p&15)c->mpanb=p&15; } c->dpan=(int)lrintf(wave(m,c->pbw,c->pbp)*c->mpanb*2); c->pbp+=c->pbs; break;
        case 'Z': if(t0&&it){ if(p<128){ if(c->macro==0) gcut(m,p,(int)(c-m->ch)); else if(c->macro==1){ c->res=p; if(v)v->res=p; } } else { int q=m->zcut[p]; if(q>=0) { c->res=q; if(v)v->res=q; } } } break;
        /* protracker / FT2 style */
        case 'u': if(m->type==T_XM)p=mem(&c->mpup,p); if(!t0&&v) v->P=slide(m,v->P,4*p); break; case 'd': if(m->type==T_XM)p=mem(&c->mpdn,p); if(!t0&&v) v->P=slide(m,v->P,-4*p); break;
        case 'f': if(m->type==T_XM)p=mem(&c->mfu,p); if(t0&&v) v->P=slide(m,v->P,4*p); break; case 'g': if(m->type==T_XM)p=mem(&c->mfd,p); if(t0&&v) v->P=slide(m,v->P,-4*p); break;
        case 'x': if(t0&&v) v->P=slide(m,v->P,p); break; case 'n': if(t0&&v) v->P=slide(m,v->P,-p); break;
        case 'z': if(!t0) toneto(m,c,v,4*c->gspd); goto vs; case 'y': vib(m,c,c->mvsp,c->mvib,t0,0); /* fall through */
        case 'v': vs: if(m->type==T_XM)p=mem(&c->mvol,p); if(!t0) c->vol=clampi(c->vol+(p>>4?p>>4:-(p&15)),0,64); break;
        case 'a': if(m->type==T_XM)p=mem(&c->mfvu,p); if(t0) c->vol=clampi(c->vol+p,0,64); break; case 'b': if(m->type==T_XM)p=mem(&c->mfvd,p); if(t0) c->vol=clampi(c->vol-p,0,64); break;
        case 'c': if(t0) c->vol=p; break; case 'k': if(t==p&&v) keyoff(m,v); break; case 'l': if(t0&&v&&v->i) v->e[0].t=v->e[1].t=p; break;
        case 'p': p=mem(&c->mpan,p); if(!t0) c->pan=clampi(c->pan+((p>>4?p>>4:-(p&15)))/4,0,64); break;
        case 't': if(t0&&v&&x->note){ int f=p>7?p-16:p; if(m->type==T_XM) f=p-8; v->c5=3546895./428*pow(2,f/96.); if(!m->linear) v->P=pitch(m,v->c5,c->note); } break;
    }
}
static void advance_row(M*m){
    if(m->loopr>=0){ if(++m->loops<4000) for(int i=m->loopr;i<=m->r&&i<256;i++) m->seen[m->o&255][i>>3]&=~(1<<(i&7)); m->r=m->loopr; m->loopr=-1; m->jmp=-1; m->brk=-1; m->prow=0; return; }
    if(m->jmp>=0||m->brk>=0){ m->o=m->jmp>=0?m->jmp:m->o+1; m->r=m->brk>=0?m->brk:0; m->jmp=m->brk=-1; for(int i=0;i<m->nch;i++)m->ch[i].looprow=0; }
    else m->r++;
}
static int settle(M*m){                                             /* skip markers, detect end */
    for(int g=0;g<600;g++){
        if(m->o>=m->nord||(m->ord[m->o]==255&&m->type!=T_MOD&&m->type!=T_XM)){ m->ended=1; m->o=m->restart<m->nord?m->restart:0; m->r=0; if(m->ord[m->o]==254||m->ord[m->o]==255) { while(m->o<m->nord&&m->ord[m->o]>=254) m->o++; if(m->o>=m->nord) return 0; } return 1; }
        int p=m->ord[m->o]; if(p==254||p>=m->npat){ m->o++; m->r=0; continue; }      /* marker, or a pattern that does not exist */
        if(p<m->npat&&m->r>=m->pat[p].rows){ if(m->r==m->pat[p].rows||1){ int b=m->r; m->r=0; if(b==m->pat[p].rows){ m->o++; for(int i=0;i<m->nch;i++)m->ch[i].looprow=0; continue; } } }
        return 1; }
    return 0;
}
static const Cell* rowp(M*m){ int p=m->ord[m->o]; static const Cell z[MAXCH]; if(p>=m->npat||!m->pat[p].c||m->r>=m->pat[p].rows) return z; return m->pat[p].c+(size_t)m->r*m->nch; }

static void tick(M*m){
    if(m->tick==0){
        if(m->prow==0){
            if(!settle(m)){ m->ended=1; }
            if(m->r<256){ uint8_t*b=&m->seen[m->o&255][m->r>>3]; if(*b&(1<<(m->r&7))) m->ended=1; *b|=1<<(m->r&7); }
            if(m->ordt&&m->r==0&&m->ordt[m->o]<0) m->ordt[m->o]=m->at;
        }
        m->extratick=0; const Cell*R=rowp(m);
        for(int i=0;i<m->nch;i++){ Chan*c=m->ch+i; c->cell=R[i]; Cell*x=&c->cell; c->delay=0;
            int sp=x->pr; if(x->fx=='S'&&m->type==T_IT&&!sp) sp=c->mS; if(x->fx=='S'&&m->type==T_S3M&&!sp) sp=c->last;
            if(x->fx=='S'&&(sp>>4)==0xD){ c->delay=sp&15; if(!c->delay&&m->type!=T_MOD&&m->type!=T_XM) c->delay=1; }
            if(m->prow&&!c->delay) { if(m->type==T_IT||m->type==T_S3M){ continue; } else continue; }
            if(!c->delay&&!m->prow) note_row(m,c,x); }
    }
    int len=m->spd+(m->tick>=0?m->extratick:0),anyt=m->tick;
    for(int i=0;i<m->nch;i++){ Chan*c=m->ch+i; Cell*x=&c->cell;
        if(c->delay){ if(anyt==c->delay){ note_row(m,c,x); if(x->vc==V_VOL)c->vol=x->va; if(x->vc==V_PAN)c->pan=x->va; } c->dvib=c->dtre=c->darp=c->dpan=c->tremoff=0; if(anyt<c->delay&&anyt==0&&m->type==T_S3M) c->last=x->pr?x->pr:c->last; if(anyt==0&&m->type==T_IT&&x->pr) c->mS=x->pr; if(anyt>=c->delay){ Cell y=*x; if(y.vc==V_VOL||y.vc==V_PAN)y.vc=0; y.fx=0; fx_tick(m,c,&y,anyt-c->delay); } }
        else if(m->prow&&anyt==0){ /* repeated row: slides restart, notes do not */ Cell y=*x; y.note=0; if(y.fx=='S'||y.fx=='O'||y.fx=='C'||y.fx=='B')y.fx=0; fx_tick(m,c,&y,m->type==T_IT?0:1); }
        else fx_tick(m,c,x,anyt);
        Voice*v=fg(m,c); if(v){ v->vol=c->vol; v->cvol=c->cvol; v->pan=c->pan; v->surround=c->surr; }
    }
    len=m->spd+m->extratick;
    /* voices are updated by the caller before rows move on */
    m->tick++; if(m->tick>=len){ m->tick=0; if(m->pdelay>1){ m->pdelay--; m->prow=1; } else { m->pdelay=0; m->prow=0; advance_row(m); } }
}

/* ================= mixing ================= */
static inline int wrap(const Smp*s,int i,int lp,int ls,int le,int bd,int lo){
    if(lo&&i<ls) i=bd?2*ls-1-i:i+(le-ls);
    if(lp){ if(i>=le){ int L=le-ls; if(bd){ int k=(i-ls)%(2*L); i=ls+(k<L?k:2*L-1-k); } else i=ls+(i-ls)%L; } }
    return i<-G?-G:i>=s->len+G?s->len+G-1:i;
}
static void interp(const int16_t*d,float*o,int n,int64_t pos,int64_t inc){
    for(int i=0;i<n;i++,pos+=inc){ const int16_t*p=d+(pos>>32); float f=(float)((uint32_t)pos>>8)*(1.f/16777216.f);
        float a=p[-1],b=p[0],c=p[1],e=p[2],k1=.5f*(c-a),k2=a-2.5f*b+2*c-.5f*e,k3=.5f*(e-a)+1.5f*(b-c); o[i]=((k3*f+k2)*f+k1)*f+b; }
}
/* render n mono frames per lane, returns frames produced before sample end */
static int fetch(Voice*v,float*A,float*B,int n,double f){
    Smp*s=v->s; int sus=s->sus&&!v->off,lp=sus||s->loop,ls=sus?s->ss:s->ls,le=lp?(sus?s->se:s->le):s->len,bd=sus?s->sbidi:s->bidi,k=0;
    double st=f/RATE; if(st>2000)st=2000; int64_t inc=(int64_t)(st*4294967296.); if(inc<1)inc=1; int64_t E=(int64_t)le<<32,S=(int64_t)ls<<32,L=E-S;
    const int16_t*d=lane(s,0),*d2=s->st?lane(s,1):0; if(A==0){ /* dry run */
        if(!lp){ v->pos+=inc*n; if(v->pos>=E) return 0; return n; } }
    while(k<n){
        if(v->dir>0&&v->pos>=E){ if(!lp) return k; v->looped=1; if(bd){ int64_t o=(v->pos-E)%(2*L); if(o<L){v->pos=E-1-o;v->dir=-1;} else v->pos=S+(o-L); } else v->pos=S+(v->pos-S)%L; }
        if(v->dir<0&&v->pos<S){ if(!lp) return k; int64_t o=(S-v->pos)%(2*L); if(o<L){v->pos=S+o;v->dir=1;} else v->pos=E-1-(o-L); if(v->pos>=E)v->pos=E-1; }
        int64_t room=v->dir>0?(E-v->pos+inc-1)/inc:(v->pos-S)/inc+1; int c=room>n-k?n-k:(int)room; if(c<1)c=1;
        if(!A){ v->pos+=v->dir*inc*c; k+=c; continue; }
        /* fast path: every tap stays inside plain data */
        int64_t sf=v->dir>0?(((int64_t)(le-3)*4294967296LL)-v->pos)/inc:(v->pos-((int64_t)(ls+1)*4294967296LL))/inc; int i0=(int)(v->pos>>32);
        if(!lp){ sf=c; } if(sf>c)sf=c;
        if(sf>0&&(v->dir>0||i0<le-3)&&(!lp||i0>ls||!v->looped)){ c=(int)sf; interp(d,A+k,c,v->pos,v->dir*inc); if(d2) interp(d2,B+k,c,v->pos,v->dir*inc); v->pos+=v->dir*inc*c; k+=c; continue; }
        if(c>8)c=8;
        for(int q=0;q<c;q++,k++,v->pos+=v->dir*inc){ int i=(int)(v->pos>>32); if(i<0||i>=s->len+G){ A[k]=0; if(d2)B[k]=0; continue; }
            int16_t t[4]; for(int z=-1;z<3;z++){ int j=wrap(s,i+z,lp,ls,le,bd,v->looped); t[z+1]=d[j]; } int64_t fr=v->pos&0xFFFFFFFF; interp(t+1,A+k,1,fr,0);
            if(d2){ for(int z=-1;z<3;z++) t[z+1]=d2[wrap(s,i+z,lp,ls,le,bd,v->looped)]; interp(t+1,B+k,1,fr,0); } }
    }
    return n;
}
static void filter(Voice*v,float*a,int n,int l){ float x1=v->y[l][0],x2=v->y[l][1],A=v->fa,B=v->fb,C=v->fc; for(int i=0;i<n;i++){ float y=a[i]*A+x1*B+x2*C; x2=x1; x1=y<-131072?-131072:y>131072?131072:y; a[i]=y; } v->y[l][0]=x1; v->y[l][1]=x2; }

static void voices(M*m,int n){                                      /* one tick of n frames into m->mix */
    static const float RAMP=64; static _Thread_local float A[2*RATE/8],B[2*RATE/8];
    for(int i=0;i<MAXV;i++){ Voice*v=m->v+i; if(!v->on) continue; Chan*c=m->ch+v->ch; Smp*s=v->s; int front=!v->bg; Ins*q=v->i;
        if(q){ for(int k=0;k<3;k++) estep(m,v,&v->e[k],&q->e[k]); if(v->fading){ v->fade-=q->fade*(m->type==T_XM?1/32768.:1/1024.); if(v->fade<=0){ v->fade=0; v->stopping=1; } } }
        double P=v->P; float vol=(float)clampi(v->vol+(front?c->dtre:0),0,64)/64; if(front&&c->tremoff) vol=0; if(m->cmute[v->ch]) vol=0;
        if(front) P=slide(m,P,c->dvib/16.);
        double f=hz(m,v,P); if(front&&c->darp) f*=exp2(c->darp/12.);
        /* auto vibrato */
        if(s->vd){ if(m->type==T_XM){ float d=s->vr?v->avd:s->vd; if(s->vr&&!v->off){ v->avd+=(float)s->vd/s->vr; if(v->avd>s->vd)v->avd=s->vd; } float w=s->vw==0?sine[v->avp]:s->vw==1?(v->avp<128?1:-1):s->vw==2?(v->avp-128)/128.f:(128-v->avp)/128.f; f*=exp2(-w*d*16/16/768.*1.0); v->avp+=s->vs; }
            else { v->avd+=s->vr/256.f; if(v->avd>s->vd) v->avd=s->vd; float w=s->vw==0?sine[v->avp]:s->vw==1?(128-v->avp)/128.f:s->vw==2?(v->avp<128?1:0):wave(m,3,0); f*=exp2(w*v->avd/768.); v->avp+=s->vs; } }
        float g=vol*s->gv/64.f*v->cvol/64.f*m->gv/128.f*m->mv/128.f*(float)v->fade; int pan=v->pan;
        if(front) pan=clampi(pan+c->dpan,0,64);
        int mod=256; float g0=m->gv*m->mv/16384.f;
        if(q){ g*=q->gv/128.f; if(v->e[0].on) g*=v->e[0].val/(64*256.f); if(v->e[1].on){ int e=v->e[1].val/256; pan+=e*(32-abs(pan-32))/32; }
            if(m->type==T_IT&&q->pps) pan+=(v->note-1-q->ppc)*q->pps/8; pan=clampi(pan,0,64);
            if(v->e[2].on){ if(q->e[2].filt) mod=v->e[2].val/32; else f*=exp2(v->e[2].val/256./24.); } }
        if(m->type==T_IT){ if(v->cut<127||v->res>0||(q&&q->e[2].filt&&v->e[2].on)||v->fltOn){ int cf=v->cut; float eff=cf*(mod+256)/512.f; if(eff>=126.9f&&v->res==0&&!v->fltOn) v->fltOn=0; else {
                v->fltOn=1; double fc=110*exp2(.25+cf*(mod+256)/(24*512.)); if(fc>RATE/2.)fc=RATE/2.; double r=RATE/(6.28318530718*fc),df=pow(10,-v->res*(24./128)/20),dd=df*r+df-1,e=r*r,z=1/(1+dd+e); v->fa=(float)z; v->fb=(float)((dd+e+e)*z); v->fc=(float)(-e*z); } } }
        v->lev=g0>0?g/g0:0; v->fr=f/v->c5; if(pan==100||c->mute) pan=32;
        float sep=m->sep/128.f; if(m->amiga) sep=.6f; float pl=(32-pan)/32.f*sep,l=g*(1+pl)*.5f,r=g*(1-pl)*.5f; int sur=v->surround; if(sur){l=g*.5f;r=-g*.5f;}
        if(v->stopping) l=r=0;
        if(m->dry||!m->mix){ if(v->stopping){v->on=0;continue;} if(fetch(v,0,0,n,f)<n) v->on=0; v->gl=l; v->gr=r; v->fresh=0; continue; }
        int want=v->stopping&&n>64?64:n; int zero=l==0&&r==0&&v->gl==0&&v->gr==0;
        int got=zero?(fetch(v,0,0,n,f)<n?0:n):fetch(v,A,B,want,f);
        if(!zero){ if(v->fltOn){ filter(v,A,got,0); if(s->st) filter(v,B,got,1); }
            float a=v->fresh&&!(v->pos>>32<0)?0:v->gl,b=v->fresh?0:v->gr; float rl=v->fresh?16:RAMP; int e=got<(int)rl?got:(int)rl; float da=(l-a)/rl,db=(r-b)/rl; const float*Q=s->st?B:A; float*o=m->mix; int k=0;
            for(;k<e;k++){ a+=da;b+=db; o[2*k]+=A[k]*a; o[2*k+1]+=Q[k]*b; } if(!v->stopping) for(;k<got;k++){ o[2*k]+=A[k]*l; o[2*k+1]+=Q[k]*r; } }
        v->gl=l; v->gr=r; v->fresh=0; if(got<want||v->stopping) v->on=0;
    }
}
static void reset(M*m){
    memset(m->ch,0,sizeof m->ch); memset(m->v,0,sizeof m->v); memset(m->seen,0,sizeof m->seen);
    for(int i=0;i<m->nch;i++){ Chan*c=m->ch+i; c->v=-1; c->pan=m->cpan[i]==100?32:m->cpan[i]; c->surr=m->cpan[i]==100; c->cvol=m->cvol[i]; c->cut=127; c->act=255; }
    m->o=m->r=m->tick=m->pdelay=m->prow=m->ended=m->loops=0; m->brk=m->jmp=m->loopr=-1; m->spd=m->spd0?m->spd0:6; m->tmp=m->tmp0<1?125:m->tmp0; m->gv=m->gv0; m->left=0; m->at=0; m->rng=1; m->rem=0;
}
static int step(M*m){                                                /* advance one tick, returns its frame count */
    tick(m); double x=RATE*2.5/(m->tmp<20?20:m->tmp)+m->rem; int n=(int)x; m->rem=x-n;
#ifdef REFTICK
    m->rem=0;                                    /* test builds only: match libopenmpt's truncated ticks */
#endif
    return n;
}
static int rd(Dec*D,float*o,int n){
    M*m=D->p; int k=0; static const float S=1/32768.f;
    while(k<n){
        if(!m->left){ if(m->at>=D->frames) break; int t=step(m); memset(m->mix,0,t*8); voices(m,t); m->left=t; m->prow=m->prow; m->lim=t; }
        int c=m->left<n-k?m->left:n-k; if(c>D->frames-m->at) c=(int)(D->frames-m->at); if(c<=0) break; const float*q=m->mix+2*(m->lim-m->left); float gain=m->type==T_IT?S:m->type==T_S3M?S*.95f:S*1.05f;
        for(int i=0;i<2*c;i++) o[2*k+i]=q[i]*gain; k+=c; m->left-=c; m->at+=c;
    }
    return k;
}
static void sk(Dec*D,int64_t f){
    M*m=D->p; if(f>D->frames)f=D->frames; if(f<0)f=0; reset(m); m->dry=1; int64_t mixfrom=f-RATE/10;
    while(m->at<f){ int t=step(m); if(m->at+t>mixfrom) m->dry=0; if(!m->dry) memset(m->mix,0,t*8); voices(m,t); if(m->at+t>f){ m->left=(int)(m->at+t-f); m->lim=t; m->at=f; break; } m->at+=t; }
    m->dry=0;
}
static int chans(Dec*D,ChanInfo*o,int mx){ M*m=D->p; int n=D->channels<m->nch?D->channels:m->nch; if(n>mx)n=mx; for(int i=0;i<n;i++){ Chan*c=m->ch+i; Voice*v=fg(m,c); ChanInfo*q=o+i; memset(q,0,sizeof*q); q->trg=c->trg; q->ins=(uint8_t)c->insn; q->fx=c->cell.fx; q->par=c->cell.pr; q->note=(float)c->note; if(v&&v->fr>0){ q->vol=v->lev>1?1:v->lev; q->note=(float)(60+12*log2(v->fr)); q->pan=(v->pan-32)/32.f; } } return n; }
static void cl(Dec*D){ M*m=D->p; if(m){ for(int i=0;m->pat&&i<m->npat;i++) free(m->pat[i].c); int ns=m->type==T_XM?m->nins*16:m->nsmp; for(int i=0;m->smp&&i<=ns;i++) free(m->smp[i].d); free(m->pat); free(m->smp); free(m->ins); free(m->mix); free(m); } free(D); }
static int64_t measure(M*m){ reset(m); int64_t t=0; while(t<(int64_t)RATE*3600){ int x=step(m); if(m->ended) break; t+=x; } return t; }
static void swapfx(M*m,int a,int b){ for(int i=0;i<m->npat;i++) for(int j=0;m->pat[i].c&&j<m->pat[i].rows*m->nch;j++) if(m->pat[i].c[j].fx==a) m->pat[i].c[j].fx=(uint8_t)b; }
Dec*mod_open(const uint8_t*d,size_t n){
    if(n<96) return 0; int k=!memcmp(d,"IMPM",4)?1:!memcmp(d+44,"SCRM",4)?2:n>60&&!memcmp(d,"Extended Module: ",17)?3:4; if(k==4&&(n<1084||d[1080]<'0'||d[1083]<'!')) return 0;
    Dec*D=calloc(1,sizeof*D); M*m=calloc(1,sizeof*m); if(!D||!m){free(D);free(m);return 0;} D->p=m; for(int i=0;i<256;i++) sine[i]=(float)sin(i*6.283185307/256);
    for(int i=0;i<256;i++) m->zcut[i]=i>=128&&i<144?(i-128)*8:-1;
    int ok=k==1?load_it(m,d,n,D):k==2?load_s3m(m,d,n,D):k==3?load_xm(m,d,n,D):load_mod(m,d,n,D);
    if(ok){ ok=0; for(int i=0;i<m->nord;i++) if(m->ord[i]<m->npat) ok=1; }
    if(!ok||!(m->mix=calloc(RATE/8*2+32,sizeof(float)))){ cl(D); return 0; }
    D->rate=RATE; D->chan=chans; D->read=rd; D->seek=sk; D->close=cl;
    int64_t t=measure(m);
    if(k==4&&t>(int64_t)RATE*600){ /* implausibly slow: old Amiga songs without tempo support use Fxx purely as speed */ swapfx(m,'T','~'); int64_t q=measure(m); if(q<t) t=q; else swapfx(m,'~','T'); }
    D->frames=t; D->kbps=(int)(t?(double)n*8/((double)t/RATE)/1000:0); reset(m); return D;
}

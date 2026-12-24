/* Expression compiler and virtual machine (also used by avs.c), audio analysis, superscope renderer.
   Original implementation for Picoamp; the language follows the conventions AVS users know. MIT. */
#include "expr.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define NV EX_NV
#define MEM (1<<20)
enum { O_K,O_L,O_S,O_POP,O_DUP,O_ADD,O_SUB,O_MUL,O_DIV,O_MOD,O_POW,O_OR,O_AND,O_NEG,O_NOT,O_EQ,O_NE,O_LT,O_GT,O_LE,O_GE,O_JZ,O_JNZ,O_JMP,O_LOOP,O_NEXT,O_BOOL,O_ML,O_MS,O_GL,O_GS,O_F };
enum { F_SIN,F_COS,F_TAN,F_ASIN,F_ACOS,F_ATAN,F_ATAN2,F_SQR,F_SQRT,F_INVSQRT,F_POW,F_EXP,F_LOG,F_LOG10,F_ABS,F_MIN,F_MAX,F_SIGN,F_RAND,F_FLOOR,F_CEIL,F_SIGMOID,F_BNOT,F_BAND,F_BOR,F_EQUAL,F_ABOVE,F_BELOW,F_OSC,F_SPEC,F_TIME,F_NOTE,F_VOL,F_TRIG,F_PAN,F_FX,F_INS,F_FRAC,F_MIX,F_ZERO1,F_ZERO2,F_N };
static const struct { const char*n; uint8_t a; } FT[F_N]={{"sin",1},{"cos",1},{"tan",1},{"asin",1},{"acos",1},{"atan",1},{"atan2",2},{"sqr",1},{"sqrt",1},{"invsqrt",1},{"pow",2},{"exp",1},{"log",1},{"log10",1},{"abs",1},{"min",2},{"max",2},{"sign",1},{"rand",1},{"floor",1},{"ceil",1},{"sigmoid",2},{"bnot",1},{"band",2},{"bor",2},{"equal",2},{"above",2},{"below",2},{"getosc",3},{"getspec",3},{"gettime",1},{"note",1},{"vol",1},{"trig",1},{"pan",1},{"fx",1},{"ins",1},{"frac",1},{"mix",3},{"getkbmouse",1},{"setmousepos",2}};
typedef struct { uint8_t op; int32_t i; double k; } Op; typedef struct { Op*o; int n,cap; } Stk;
static double REG[100],TMP[256]; static float*gmem; int ex_budget;
enum { X_n,X_b,X_i,X_v,X_x,X_y,X_w,X_h,X_red,X_green,X_blue,X_linesize,X_skip,X_drawmode,X_nch,X_mod,X_time,X_dt,X_fade,X_zoom,X_rot,X_dx,X_dy,X_bass,X_mid,X_treb,X_FIX };
static const char XN[]="n b i v x y w h red green blue linesize skip drawmode nch mod time dt fade zoom rot dx dy bass mid treb";
static Ex*prog;

/* ---------------- compiler ---------------- */
typedef struct { const char*s,*p; Ex*g; Stk*c; char*err; int cap,bad,depth,sec,lab; } C;
int ex_errpos;
static void fail(C*c,const char*m){ if(c->bad) return; c->bad=1; ex_errpos=(int)(c->p-c->s); int l=1; for(const char*q=c->s;q<c->p;q++) if(*q=='\n') l++; static const char*S[4]={"init","frame","beat","point"}; snprintf(c->err,c->cap,"%s:%d: %s",S[c->sec],l,m); }
static double bin(int op,double x,double y);
static int em(C*c,int op,int i,double k){ Stk*q=c->c;
    if(q->n>c->lab&&op==O_NEG&&q->o[q->n-1].op==O_K){ q->o[q->n-1].k=-q->o[q->n-1].k; return q->n-1; }
    if(op>=O_ADD&&op<=O_DIV&&q->n>c->lab+1&&q->o[q->n-1].op==O_K&&q->o[q->n-2].op==O_K){ q->n--; q->o[q->n-1].k=bin(op,q->o[q->n-1].k,q->o[q->n].k); return q->n-1; }
    if(q->n==q->cap){ int n=q->cap?q->cap*2:64; Op*t=n>65536?0:realloc(q->o,n*sizeof*t); if(!t){ fail(c,"too long"); return 0; } q->o=t;q->cap=n; } q->o[q->n]=(Op){(uint8_t)op,i,k}; return q->n++; }
static void lab(C*c,int j){ if(!c->bad) c->c->o[j].i=c->c->n; c->lab=c->c->n; }                 /* jump j lands here; no folding across it */
static void ws(C*c){ for(;;){ while(isspace((uint8_t)*c->p)) c->p++; if(c->p[0]=='/'&&c->p[1]=='/') while(*c->p&&*c->p!='\n') c->p++; else if(c->p[0]=='/'&&c->p[1]=='*'){ c->p+=2; while(*c->p&&!(c->p[0]=='*'&&c->p[1]=='/')) c->p++; if(*c->p) c->p+=2; } else return; } }
static int eat(C*c,const char*t){ ws(c); size_t n=strlen(t); if(strncmp(c->p,t,n)) return 0; c->p+=n; return 1; }
static int var(C*c,const char*n){ if(!strncmp(n,"reg",3)&&isdigit((uint8_t)n[3])&&isdigit((uint8_t)n[4])&&!n[5]) return NV+(n[3]-'0')*10+n[4]-'0'; Ex*g=c->g; for(int i=0;i<g->nv;i++) if(!strcmp(g->nm[i],n)) return i; if(g->nv==NV){ fail(c,"too many variables"); return 0; } strcpy(g->nm[g->nv],n); return g->nv++; }
static void expr(C*c); static void seq(C*c,const char*end);
static void block(C*c){ seq(c,",)"); }                               /* argument: may hold a;b;c */
static int asg(C*c){ ws(c); const char*p=c->p; if(p[0]=='='&&p[1]!='='){ c->p++; return O_DUP; } if(p[0]&&p[1]=='='){ int o=p[0]=='+'?O_ADD:p[0]=='-'?O_SUB:p[0]=='*'?O_MUL:p[0]=='/'?O_DIV:p[0]=='%'?O_MOD:p[0]=='|'?O_OR:p[0]=='&'?O_AND:p[0]=='^'?O_POW:-1; if(o>=0){ c->p+=2; return o; } } return -1; }
static void need(C*c,const char*t){ if(!eat(c,t)){ char b[24]; snprintf(b,sizeof b,"expected '%s'",t); fail(c,b); } }
static void prim(C*c){
    if(c->bad) return; ws(c); const char*p=c->p;
    if(*p=='('){ c->p++; seq(c,")"); need(c,")"); return; }
    if(isdigit((uint8_t)*p)||(*p=='.'&&isdigit((uint8_t)p[1]))){ char b[40]; int n=0; while((isdigit((uint8_t)*c->p)||*c->p=='.')&&n<39) b[n++]=*c->p++; b[n]=0; em(c,O_K,0,atof(b)); return; }
    if(*p=='$'){ c->p++; char b[16]; int n=0; while(isalnum((uint8_t)*c->p)&&n<15) b[n++]=(char)tolower((uint8_t)*c->p++); b[n]=0; double k=!strcmp(b,"pi")?3.14159265358979:!strcmp(b,"e")?2.71828182845905:!strcmp(b,"phi")?1.61803398874989:-1; if(b[0]=='x'&&n>1) k=(double)strtol(b+1,0,16); if(k<0) fail(c,"unknown constant"); em(c,O_K,0,k); return; }
    if(isalpha((uint8_t)*p)||*p=='_'){
        char b[24]; int n=0; while(isalnum((uint8_t)*c->p)||*c->p=='_'||*c->p=='.'){ if(n<23) b[n++]=(char)tolower((uint8_t)*c->p); c->p++; } b[n]=0; ws(c);
        if(*c->p!='('){ int v=var(c,b),a=asg(c); if(a<0){ em(c,O_L,v,0); return; } if(a!=O_DUP) em(c,O_L,v,0); expr(c); if(a!=O_DUP) em(c,a,0,0); em(c,O_S,v,0); return; }
        c->p++;
        if(!strcmp(b,"if")){ block(c); need(c,","); int j=em(c,O_JZ,0,0); block(c); need(c,","); int k=em(c,O_JMP,0,0); lab(c,j); block(c); need(c,")"); lab(c,k); return; }
        if(!strcmp(b,"loop")){ block(c); need(c,","); int j=em(c,O_LOOP,0,0); c->lab=j+1; block(c); em(c,O_POP,0,0); em(c,O_NEXT,j+1,0); lab(c,j); em(c,O_K,0,0); need(c,")"); return; }
        if(!strcmp(b,"exec2")||!strcmp(b,"exec3")){ int k=b[4]-'0'; for(int i=0;i<k;i++){ if(i){ need(c,","); em(c,O_POP,0,0); } block(c); } need(c,")"); return; }
        if(!strcmp(b,"assign")){ ws(c); char q[24]; int m=0; const char*s=c->p; while(isalnum((uint8_t)*c->p)||*c->p=='_'){ if(m<23) q[m++]=(char)tolower((uint8_t)*c->p); c->p++; } q[m]=0; ws(c); if((!strcmp(q,"megabuf")||!strcmp(q,"gmegabuf"))&&*c->p=='('){ c->p++; block(c); need(c,")"); need(c,","); block(c); em(c,*q=='g'?O_GS:O_MS,0,0); need(c,")"); return; } if(!m){ c->p=s; fail(c,"assign needs a variable"); return; } int v=var(c,q); need(c,","); block(c); em(c,O_S,v,0); need(c,")"); return; }
        if(!strcmp(b,"megabuf")||!strcmp(b,"gmegabuf")){ int G=*b=='g',L=G?O_GL:O_ML; block(c); need(c,")"); int a=asg(c); if(a<0){ em(c,L,0,0); return; } if(a!=O_DUP){ em(c,O_DUP,0,0); em(c,L,0,0); } expr(c); if(a!=O_DUP) em(c,a,0,0); em(c,G?O_GS:O_MS,0,0); return; }
        for(int f=0;f<F_N;f++) if(!strcmp(b,FT[f].n)){ for(int i=0;i<FT[f].a;i++){ if(i) need(c,","); block(c); } need(c,")"); em(c,O_F,f,0); return; }
        char m[60]; snprintf(m,sizeof m,"unknown function '%s'",b); c->p=p; fail(c,m); return;
    }
    fail(c,*p?"unexpected character":"unexpected end");
}
static void una(C*c){ ws(c); if(++c->depth>200) fail(c,"nested too deeply"); if(*c->p=='-'){ c->p++; una(c); em(c,O_NEG,0,0); } else if(*c->p=='+'){ c->p++; una(c); } else if(*c->p=='!'&&c->p[1]!='='){ c->p++; una(c); em(c,O_NOT,0,0); } else { prim(c); ws(c); if(!c->bad&&*c->p=='^'){ c->p++; una(c); em(c,O_POW,0,0); } } c->depth--; }
static void mul(C*c){ una(c); for(;;){ ws(c); int o=*c->p=='*'?O_MUL:*c->p=='/'?O_DIV:*c->p=='%'?O_MOD:0; if(!o||c->bad) return; c->p++; una(c); em(c,o,0,0); } }
static void add(C*c){ mul(c); for(;;){ ws(c); int o=*c->p=='+'?O_ADD:*c->p=='-'?O_SUB:0; if(!o||c->bad) return; c->p++; mul(c); em(c,o,0,0); } }
static void bits(C*c){ add(c); for(;;){ ws(c); int o=*c->p=='|'&&c->p[1]!='|'?O_OR:*c->p=='&'&&c->p[1]!='&'?O_AND:0; if(!o||c->bad) return; c->p++; add(c); em(c,o,0,0); } }
static void cmp(C*c){ bits(c); for(;;){ ws(c); const char*p=c->p; int o=0,l=2; if(p[0]=='='&&p[1]=='=')o=O_EQ; else if(p[0]=='!'&&p[1]=='=')o=O_NE; else if(p[0]=='<'){ o=p[1]=='='?O_LE:O_LT; l=p[1]=='='?2:1; } else if(p[0]=='>'){ o=p[1]=='='?O_GE:O_GT; l=p[1]=='='?2:1; } if(!o||c->bad) return; c->p+=l; bits(c); em(c,o,0,0); } }
static void expr(C*c){ if(++c->depth>200) fail(c,"nested too deeply"); if(!c->bad) cmp(c); for(;!c->bad;){ int o=eat(c,"&&")?O_JZ:eat(c,"||")?O_JNZ:0; if(!o) break; em(c,O_BOOL,0,0); em(c,O_DUP,0,0); int j=em(c,o,0,0); em(c,O_POP,0,0); cmp(c); em(c,O_BOOL,0,0); lab(c,j); } c->depth--; }
static void seq(C*c,const char*end){                                 /* a;b;c -> value of the last one */
    int k=0; for(;!c->bad;){ ws(c); while(*c->p==';'){ c->p++; ws(c); } if(!*c->p||strchr(end,*c->p)) break; if(k++) em(c,O_POP,0,0); expr(c); ws(c); if(*c->p&&*c->p!=';'&&!strchr(end,*c->p)) fail(c,"missing ';' or operator"); } if(!k) em(c,O_K,0,0); if(!*c->p&&*end) fail(c,"missing ')'"); }
static double bin(int op,double x,double y){ return op==O_ADD?x+y:op==O_SUB?x-y:op==O_MUL?x*y:y==0?0:x/y; }
Ex*ex_new(const char*n){ Ex*g=calloc(1,sizeof*g); if(g) while(*n){ size_t l=strcspn(n," "); memcpy(g->nm[g->nv++],n,l); n+=l; if(*n) n++; } return g; }
/* stack code -> three address code; operands on the stack stay plain references as long as possible, jumps and labels force them into TMP[depth] */
typedef struct { const double*p; double k; } Ref; typedef struct { Ins*o; int n,cap,bad,s; Ref st[256]; } Low;   /* p 0 = constant */
static void put(Low*l,int op,Ref a,Ref b,double*d,int j){ if(l->n==l->cap){ int c=l->cap?l->cap*2:64; Ins*t=realloc(l->o,(size_t)c*sizeof*t); if(!t){ l->bad=1; return; } l->o=t; l->cap=c; } l->o[l->n++]=(Ins){a.p,b.p,d,a.p?b.k:a.k,op,j}; }
static const Ref NOREF={TMP,0};
static void home(Low*l,int i){ if(l->st[i].p!=TMP+i){ put(l,O_L,l->st[i],NOREF,TMP+i,0); l->st[i].p=TMP+i; } }
static void flush(Low*l){ for(int i=0;i<l->s;i++) home(l,i); }
static int lower(Ex*g,const Stk*c,Code*out){
    int n=c->n,dead=0; int*mp=calloc((size_t)n+1,2*sizeof*mp),*dep=mp+n+1; Low*l=calloc(1,sizeof*l); if(!mp||!l){ free(mp); free(l); return 0; } for(int i=0;i<=n;i++) dep[i]=-1; for(int i=0;i<n;i++){ int o=c->o[i].op; if(o==O_JZ||o==O_JNZ||o==O_JMP||o==O_LOOP||o==O_NEXT) dep[c->o[i].i]=0; }
    for(int i=0;i<=n&&!l->bad;i++){ if(dep[i]>=0){ if(dead){ l->s=dep[i]; for(int q=0;q<l->s;q++) l->st[q].p=TMP+q; } else flush(l); dead=0; } mp[i]=l->n; if(i==n) break; const Op*q=c->o+i; int o=q->op,s=l->s; Ref*t=l->st; if(s>250){ l->bad=1; break; }
        switch(o){ case O_K: t[l->s++]=(Ref){0,q->k}; break; case O_L: t[l->s++]=(Ref){q->i<NV?g->V+q->i:REG+q->i-NV,0}; break; case O_POP: l->s--; break; case O_DUP: home(l,s-1); t[l->s++]=t[s-1]; break;
        case O_S: { double*d=q->i<NV?g->V+q->i:REG+q->i-NV; for(int k=0;k<s-1;k++) if(t[k].p==d) home(l,k); if(t[s-1].p==TMP+s-1&&l->n&&dep[i]<0&&l->o[l->n-1].d==TMP+s-1) l->o[l->n-1].d=d; else put(l,O_L,t[s-1],NOREF,d,0); t[s-1]=(Ref){d,0}; break; }
        case O_JZ: case O_JNZ: case O_LOOP: { Ref a=t[--l->s]; flush(l); put(l,o,a,NOREF,TMP+255,q->i); dep[q->i]=l->s; break; }
        case O_JMP: case O_NEXT: flush(l); put(l,o,NOREF,NOREF,TMP+255,q->i); if(o==O_JMP){ dep[q->i]=l->s; dead=1; } break;
        case O_NEG: case O_NOT: case O_BOOL: case O_ML: case O_GL: put(l,o,t[s-1],NOREF,TMP+s-1,0); t[s-1].p=TMP+s-1; break;
        case O_MS: case O_GS: if(!t[s-2].p) home(l,s-2); put(l,o,t[s-2],t[s-1],TMP+255,0); t[s-2]=t[s-1]; l->s--; if(t[s-2].p==TMP+s-1){ t[s-2].p=TMP+s-1; if(c->o[i+1].op!=O_POP||i+1>=n) home(l,s-2); } break;
        default: { int a=2,z=o; if(o==O_F){ a=FT[q->i].a; z=64+q->i; } int b=s-a; if(a==3) for(int k=b;k<s;k++) home(l,k); else if(a==2&&!t[b].p&&!t[b+1].p) home(l,b); put(l,z,t[b],a==2?t[b+1]:NOREF,TMP+b,0); t[b].p=TMP+b; l->s=b+1; } } }
    int ok=!l->bad; if(ok) for(int i=0;i<l->n;i++){ Ins*q=l->o+i; q->j=mp[q->j]; if(!q->a) q->a=&q->k; if(!q->b) q->b=&q->k; } else { free(l->o); l->o=0; l->n=0; }
    free(out->o); out->o=l->o; out->n=l->n; free(l); free(mp); return ok; }
int ex_comp(Ex*g,int k,const char*src,char*err,int cap){ char d[8]; if(!cap){ err=d; cap=8; } *err=0; g->c[k].n=0; Stk t={0,0,0}; C c={src,src,g,&t,err,cap,0,0,k,0}; seq(&c,""); if(!c.bad){ em(&c,O_POP,0,0); if(!c.bad&&!lower(g,&t,g->c+k)) fail(&c,"too complex"); } free(t.o); return !c.bad; }
void ex_free(Ex*g){ if(g){ for(int i=0;i<4;i++) free(g->c[i].o); free(g->mem); free(g); } }
void ex_reset(void){ memset(REG,0,sizeof REG); free(gmem); gmem=0; }

/* ---------------- machine ---------------- */
static const ScopeIn*In; float snd_spec[3][288]; static float*const spec=snd_spec[0]; static struct { float note,vol,trig,pan,fx,ins; int seen; } K[64]; static int kn; static double T;
static uint32_t rs=0x1234567; uint32_t ex_rand(void){ rs^=rs<<13; rs^=rs>>17; rs^=rs<<5; return rs; } static double rnd(void){ return ex_rand()/4294967296.0; }
static int ci(double x){ return x>=0&&x<kn?(int)x:-1; }
static double fn(int f,const double*a){ int c; switch(f){
    case F_SIN:return sin(a[0]);case F_COS:return cos(a[0]);case F_TAN:return tan(a[0]);case F_ASIN:return a[0]<-1||a[0]>1?0:asin(a[0]);case F_ACOS:return a[0]<-1||a[0]>1?0:acos(a[0]);case F_ATAN:return atan(a[0]);case F_ATAN2:return atan2(a[0],a[1]);case F_SQR:return a[0]*a[0];case F_SQRT:return sqrt(fabs(a[0]));case F_INVSQRT:return a[0]==0?0:1/sqrt(fabs(a[0]));
    case F_POW:return pow(a[0],a[1]);case F_EXP:return exp(a[0]);case F_LOG:return a[0]>0?log(a[0]):0;case F_LOG10:return a[0]>0?log10(a[0]):0;case F_ABS:return fabs(a[0]);case F_MIN:return a[0]<a[1]?a[0]:a[1];case F_MAX:return a[0]>a[1]?a[0]:a[1];case F_SIGN:return a[0]>0?1:a[0]<0?-1:0;case F_RAND:return a[0]<1?0:floor(rnd()*a[0]);case F_FLOOR:return floor(a[0]);case F_CEIL:return ceil(a[0]);
    case F_SIGMOID:return 1/(1+exp(-a[0]*a[1]));case F_BNOT:return fabs(a[0])<1e-5;case F_BAND:return fabs(a[0])>1e-5&&fabs(a[1])>1e-5;case F_BOR:return fabs(a[0])>1e-5||fabs(a[1])>1e-5;case F_EQUAL:return fabs(a[0]-a[1])<1e-5;case F_ABOVE:return a[0]>a[1];case F_BELOW:return a[0]<a[1];
    case F_OSC:{ int p=(int)(a[0]*575),h=(int)(a[1]*575/2)+1,n=0; double s=0; if(p<0||p>575) return 0; for(int i=p-h/2;i<=p+h/2;i++) if(i>=0&&i<576){ s+=a[2]==1?In->wave[i][0]:a[2]==2?In->wave[i][1]:(In->wave[i][0]+In->wave[i][1])/2; n++; } return n?s/n:0; }
    case F_SPEC:{ int p=(int)(a[0]*287),h=(int)(a[1]*287/2)+1,n=0; double s=0; if(p<0||p>287) return 0; for(int i=p-h/2;i<=p+h/2;i++) if(i>=0&&i<288){ s+=snd_spec[a[2]==1?1:a[2]==2?2:0][i]; n++; } return n?s/n:0; }
    case F_TIME:return T-a[0];case F_NOTE:return (c=ci(a[0]))<0?0:K[c].note;case F_VOL:return (c=ci(a[0]))<0?0:K[c].vol;case F_TRIG:return (c=ci(a[0]))<0?0:K[c].trig;case F_PAN:return (c=ci(a[0]))<0?0:K[c].pan;case F_FX:return (c=ci(a[0]))<0?0:K[c].fx;case F_INS:return (c=ci(a[0]))<0?0:K[c].ins;case F_FRAC:return a[0]-floor(a[0]);case F_MIX:return a[0]+(a[1]-a[0])*a[2]; } return 0; }
static void store(float**m,double x,double y){ if(!*m) *m=calloc(MEM,sizeof**m); if(*m&&x>=0&&x<MEM&&fabs(y)<1e30) (*m)[(int)x]=(float)y; }
void ex_run(Ex*g,int slot){
    const Ins*const s=g->c[slot].o,*const e=s+g->c[slot].n; int lp[16],ls[16],l=0,avs=g->avs; if(s==e||ex_budget<=0) return; ex_budget-=(int)(e-s);
    for(const Ins*o=s;o<e;o++){ double x=*o->a,y=*o->b,r; switch(o->op){
        case O_L: r=x; break; case O_ADD: r=x+y; break; case O_SUB: r=x-y; break; case O_MUL: r=x*y; break; case O_DIV: r=y==0?0:x/y; break; case O_POW: r=pow(x,y); break; case O_NEG: r=-x; break;
        case O_EQ: case 64+F_EQUAL: r=fabs(x-y)<1e-5; break; case O_NE: r=fabs(x-y)>=1e-5; break; case O_LT: case 64+F_BELOW: r=x<y; break; case O_GT: case 64+F_ABOVE: r=x>y; break; case O_LE: r=x<=y; break; case O_GE: r=x>=y; break;
        #define I(v) (fabs(v)<9e15?(int64_t)(avs?rint(v):(v)):0)
        case O_MOD: { int64_t p=I(x),q=I(y); if(avs){ if(p<0)p=-p; if(q<0)q=-q; } r=q?(double)(p%q):0; break; } case O_OR: r=(double)(I(x)|I(y)); break; case O_AND: r=(double)(I(x)&I(y)); break;
        case O_NOT: case 64+F_BNOT: r=fabs(x)<1e-5; break; case O_BOOL: r=fabs(x)>=1e-5; break; case 64+F_BAND: r=(fabs(x)>1e-5)&(fabs(y)>1e-5); break; case 64+F_SQR: r=x*x; break; case 64+F_SQRT: r=sqrt(fabs(x)); break; case 64+F_ABS: r=fabs(x); break; case 64+F_MIN: r=x<y?x:y; break; case 64+F_MAX: r=x>y?x:y; break; case 64+F_SIN: r=sin(x); break; case 64+F_COS: r=cos(x); break;
        case O_JZ: if(fabs(x)<1e-5) o=s+o->j-1; continue; case O_JNZ: if(fabs(x)>=1e-5) o=s+o->j-1; continue; case O_JMP: o=s+o->j-1; continue;
        case O_LOOP: if(!(x>=1)||l==16){ o=s+o->j-1; continue; } ls[l]=(int)(o-s); lp[l++]=x>65536?65536:(int)x; continue; case O_NEXT: if(--lp[l-1]>0){ if((ex_budget-=(int)(o-s)-ls[l-1])<0) return; o=s+o->j-1; } else l--; continue;
        case O_ML: case O_GL: { const float*m=o->op==O_ML?g->mem:gmem; r=m&&x>=0&&x<MEM?m[(int)x]:0; break; } case O_MS: case O_GS: store(o->op==O_MS?&g->mem:&gmem,x,y); continue;
        default: if(FT[o->op-64].a==3) r=fn(o->op-64,o->a); else { double a[2]={x,y}; r=fn(o->op-64,a); } }
        if(!(fabs(r)<1e30)) r=0; *o->d=r; } }
int scope_set(const char*const code[4],char*err,int cap){ return scope_edit(code,err,cap,0); }
double scope_var(const char*n){ if(prog) for(int i=0;i<prog->nv;i++) if(!strcmp(prog->nm[i],n)) return prog->V[i]; return 0; }
int scope_edit(const char*const code[4],char*err,int cap,int keep){
    if(cap) err[0]=0; Ex*g=ex_new(XN); if(!g) return 0; double*V=g->V;
    for(int k=0;k<4;k++)if(!ex_comp(g,k,code[k],err,cap)){ ex_free(g); return 0; }
    Ex*old=prog; prog=g; V[X_n]=100; V[X_red]=V[X_green]=V[X_blue]=1; V[X_linesize]=1; V[X_drawmode]=1; V[X_fade]=.85; V[X_zoom]=1; V[X_w]=V[X_h]=300; static const ScopeIn z; In=&z; ex_budget=4000000; ex_run(g,0);
    if(old&&keep){ for(int i=X_FIX;i<g->nv;i++) for(int j=X_FIX;j<old->nv;j++) if(!strcmp(g->nm[i],old->nm[j])) V[i]=old->V[j]; float*t=g->mem; g->mem=old->mem; old->mem=t; }
    ex_free(old); return 1;
}

/* ---------------- drawing ---------------- */
static uint32_t*P; static int W,H; static uint32_t*prev; static int pw,ph;
static inline uint32_t lerp4(uint32_t a,uint32_t b,uint32_t f){ uint32_t m=0xFF00FF,x=((a&m)*(256-f)+(b&m)*f)>>8&m,y=((a>>8&m)*(256-f)+(b>>8&m)*f)&~m; return x|y; }
static void plot(int x,int y,const int c[3],int a){ if((unsigned)x>=(unsigned)W||(unsigned)y>=(unsigned)H||a<=0) return; uint32_t*p=P+y*W+x,q=*p; int r=(q&255)+(c[0]*a>>8),g=(q>>8&255)+(c[1]*a>>8),b=(q>>16&255)+(c[2]*a>>8); *p=0xFF000000u|(uint32_t)(b>255?255:b)<<16|(uint32_t)(g>255?255:g)<<8|(uint32_t)(r>255?255:r); }
static void line(float x0,float y0,float x1,float y1,const int c[3],float th){
    float dx=x1-x0,dy=y1-y0; int st=fabsf(dy)>fabsf(dx); if(st){ float t=x0;x0=y0;y0=t; t=x1;x1=y1;y1=t; t=dx;dx=dy;dy=t; } if(x0>x1){ float t=x0;x0=x1;x1=t; t=y0;y0=y1;y1=t; }
    float L=(float)(st?H:W),g=dx==0?0:dy/dx; if(x1<0||x0>L) return; if(x0<-1){ y0+=g*(-1-x0); x0=-1; } if(x1>L) x1=L; float half=th*.5f*sqrtf(1+g*g); int a=(int)floorf(x0+.5f),b=(int)floorf(x1+.5f); y0+=g*(a-x0); float lim=(float)(st?W:H);
    for(int x=a;x<=b;x++,y0+=g){ float t=y0-half,u=y0+half; if(u<-1||t>lim+1) continue; int i=(int)floorf(t+.5f),j=(int)floorf(u+.5f); if(i<0)i=0; if(j>lim)j=(int)lim; for(int y=i;y<=j;y++){ float lo=y-.5f>t?y-.5f:t,hi=y+.5f<u?y+.5f:u; int al=(int)((hi-lo)*256); if(st) plot(y,x,c,al); else plot(x,y,c,al); } }
}
static void feedback(double fade,double zoom,double rot,double dx,double dy){
    int f=(int)(fade*256); f=f<0?0:f>256?256:f; if(f<=0){ for(int i=0;i<W*H;i++) P[i]=0xFF000000u; return; }
    if(fabs(zoom-1)<1e-5&&fabs(rot)<1e-6&&dx==0&&dy==0){ for(int i=0;i<W*H;i++){ uint32_t q=prev[i]; P[i]=0xFF000000u|(((q&0xFF00FF)*f>>8)&0xFF00FF)|(((q>>8&0xFF)*f)&0xFF00); } return; }
    if(zoom<.01) zoom=.01; double z=1/zoom,ca=cos(rot)*z,sa=sin(rot)*z,cx=W*.5,cy=H*.5; int64_t ax=(int64_t)(ca*65536),ay=(int64_t)(-sa*65536); if(!(fabs(ca)<1000&&fabs(dx)<100&&fabs(dy)<100)) return;
    for(int y=0;y<H;y++){ double u=-cx,v=y-cy; int64_t sx=(int64_t)((u*ca+v*sa+cx-dx*cx)*65536),sy=(int64_t)((-u*sa+v*ca+cy-dy*cy)*65536); uint32_t*o=P+(size_t)y*W;
        for(int x=0;x<W;x++,sx+=ax,sy+=ay){ int64_t X=sx>>16,Y=sy>>16; if(X<0||Y<0||X>=W-1||Y>=H-1){ o[x]=0xFF000000u; continue; } const uint32_t*q=prev+Y*W+X; uint32_t fx=(uint32_t)(sx>>8)&255,fy=(uint32_t)(sy>>8)&255,r=lerp4(lerp4(q[0],q[1],fx),lerp4(q[W],q[W+1],fx),fy); o[x]=0xFF000000u|(((r&0xFF00FF)*f>>8)&0xFF00FF)|(((r>>8&0xFF)*f)&0xFF00); } }
}
static void fft(void){
    enum{N=512}; static float w[N],c[N/2],s[N/2]; static uint16_t rv[N]; if(!w[1]) for(int i=0;i<N;i++){ w[i]=.5f-.5f*cosf(6.2831853f*i/(N-1)); int r=0; for(int b=0;b<9;b++) if(i>>b&1) r|=256>>b; rv[i]=(uint16_t)r; if(i<N/2){ c[i]=cosf(6.2831853f*i/N); s[i]=-sinf(6.2831853f*i/N); } }
    float re[N],im[N]; for(int i=0;i<N;i++){ re[rv[i]]=In->wave[i+32][0]*w[i]; im[rv[i]]=In->wave[i+32][1]*w[i]; }
    for(int n=2;n<=N;n*=2) for(int k=0;k<N;k+=n) for(int j=0;j<n/2;j++){ int a=k+j,b=a+n/2; float C_=c[j*N/n],S_=s[j*N/n],r=re[b]*C_-im[b]*S_,q=re[b]*S_+im[b]*C_; re[b]=re[a]-r; im[b]=im[a]-q; re[a]+=r; im[a]+=q; }
    for(int i=0;i<288;i++){ int k=i*256/288; int j=(N-k)&(N-1); float a=(re[k]+re[j])/2,b=(im[k]-im[j])/2,c_=(im[k]+im[j])/2,d=(re[j]-re[k])/2;   /* L=a+ib R=c+id */
        for(int q=0;q<3;q++){ float x=q==0?(a+c_)/2:q==1?a:c_,y=q==0?(b+d)/2:q==1?b:d,m=log10f(1+9*sqrtf(x*x+y*y)/64*(1+k*.03f)); snd_spec[q][i]=m>1?1:m; } }
}
static double sbe,smi,str_;
int snd_frame(const ScopeIn*in,double*odt){
    In=in; double dt=in->dt; if(!(dt>0)) dt=1/60.; if(dt>.1) dt=.1; T+=dt; fft();
    double be=0,mi=0,tr=0; for(int i=1;i<5;i++) be+=spec[i]/4; for(int i=8;i<50;i++) mi+=spec[i]/42; for(int i=70;i<250;i++) tr+=spec[i]/180;
    static double avg,last; int beat=be>avg*1.25+.05&&T-last>.24&&in->playing; if(beat) last=T; avg+=(be-avg)*(dt*2.5>1?1:dt*2.5);
    float dec=(float)exp(-dt*6); int mod=in->nch>0; kn=mod?(in->nch>64?64:in->nch):8;
    for(int c=0;c<kn;c++){ K[c].trig*=dec; if(mod){ const ChanInfo*q=in->ch+c; K[c].note=q->note;K[c].vol=q->vol;K[c].pan=q->pan;K[c].fx=q->fx;K[c].ins=q->ins; if(q->trg!=K[c].seen){ if(K[c].seen>=0&&q->vol>0) K[c].trig=1; K[c].seen=q->trg; } }
        else { int a=(int)pow(2,c*.9)+(c>0),b=(int)pow(2,(c+1)*.9)+1; float m=0; for(int i=a;i<b&&i<288;i++) if(spec[i]>m) m=spec[i]; if(!in->playing) m=0; if(m>K[c].vol*1.35f+.06f) K[c].trig=1; K[c].vol=m>K[c].vol?m:K[c].vol+(m-K[c].vol)*.25f; K[c].note=36+c*7.f; K[c].pan=c%2?.3f:-.3f; K[c].fx=0; K[c].ins=(float)c+1; K[c].seen=-1; } }
    sbe=be; smi=mi; str_=tr; *odt=dt; return beat;
}
void scope_frame(uint32_t*px,int w,int h,const ScopeIn*in){
    if(w<8||h<8||w>4096||h>4096) return; if(pw!=w||ph!=h){ uint32_t*t=calloc((size_t)w*h,4); if(!t) return; free(prev); prev=t; pw=w; ph=h; } if(!prog){ for(int i=0;i<w*h;i++) px[i]=0xFF000000u; return; }
    P=px;W=w;H=h; double dt,*V=prog->V; int beat=snd_frame(in,&dt);
    V[X_w]=w;V[X_h]=h;V[X_b]=beat;V[X_nch]=kn;V[X_mod]=in->nch>0;V[X_time]=T;V[X_dt]=dt;V[X_bass]=sbe;V[X_mid]=smi;V[X_treb]=str_; V[X_linesize]=V[X_linesize]<=0?1:V[X_linesize];
    ex_budget=6000000; ex_run(prog,1); if(beat) ex_run(prog,2);
    double fa=V[X_fade]; if(fa>0&&fa<1) fa=pow(fa,dt*60); feedback(fa,pow(V[X_zoom]>.01?V[X_zoom]:.01,dt*60),V[X_rot]*dt*60,V[X_dx]*dt*60,V[X_dy]*dt*60);
    int n=V[X_n]<0?0:V[X_n]>16384?16384:(int)V[X_n]; float ox=0,oy=0; int have=0; float sc=(w<h?w:h)/300.f; if(sc<1)sc=1;
    for(int a=0;a<n&&ex_budget>0;a++){ double r=n>1?a/(double)(n-1):0; V[X_i]=r; double sp=r*575; int si=(int)sp; double f=sp-si; int sj=si<575?si+1:si; V[X_v]=((in->wave[si][0]+in->wave[si][1])*(1-f)+(in->wave[sj][0]+in->wave[sj][1])*f)*.5; V[X_skip]=0; ex_run(prog,3);
        double X=V[X_x],Y=V[X_y]; if(!(fabs(X)<1e4&&fabs(Y)<1e4)){ have=0; continue; } float x=(float)((X+1)*.5*(w-1)),y=(float)((Y+1)*.5*(h-1)); int c[3]; for(int k=0;k<3;k++){ double q=V[X_red+k]*255; c[k]=q<0?0:q>255?255:(int)q; } float th=(float)V[X_linesize]*sc; th=th<.5f?.5f:th>120?120:th;
        if(V[X_skip]<1e-5&&(c[0]|c[1]|c[2])){ if(V[X_drawmode]>1e-5){ if(have) line(ox,oy,x,y,c,th); } else { float R=th*.5f+.5f; for(int j=(int)floorf(y-R);j<=(int)ceilf(y+R);j++) for(int i=(int)floorf(x-R);i<=(int)ceilf(x+R);i++){ float d=R-hypotf(i-x,j-y); plot(i,j,c,d>=1?256:(int)(d*256)); } } } ox=x;oy=y;have=1; }
    memcpy(prev,px,(size_t)w*h*4);
}

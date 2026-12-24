/* Swaps presets while they run: avs_edit rounds file.avs ... ; build with -fsanitize=address,undefined.
   First checks that replacing a preset by itself does not change a single pixel. */
#include "../core/avs.h"
#include "../core/expr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
static uint32_t s=77; static uint32_t R(uint32_t n){ s^=s<<13; s^=s>>17; s^=s<<5; return s%n; }
static uint8_t*slurp(const char*p,size_t*n){ FILE*f=fopen(p,"rb"); if(!f) exit(2); uint8_t*d=malloc(200000); *n=fread(d,1,200000,f); fclose(f); return d; }
static void snd(ScopeIn*in,int k){ in->playing=1; in->rate=44100; in->dt=1/60.; for(int i=0;i<576;i++) in->wave[i][0]=in->wave[i][1]=(float)(((i*(3+k%5))%97)/97.-.5)*(k%20<4?1.f:.2f); }
int main(int c,char**v){ int N=atoi(v[1]),W=160,H=100,bad=0,skip=0; char err[160]; static ScopeIn in; uint32_t*a=mmap(0,W*H*8,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0),*b=a+W*H;
    for(int f=2;f<c;f++){ size_t n; uint8_t*d=slurp(v[f],&n); for(int q=0;q<3;q++){ /* a process each, so all start alike */ if(!fork()){ Avs*x=avs_load(d,n,0,0); if(x) for(int k=0;k<90;k++){ if(q==2&&k%7==3) x=avs_edit(x,d,n,1+k%5,k&1,err,160); snd(&in,k); avs_frame(x,q?b:a,W,H,&in); } _exit(0); } wait(0); if(q==1&&memcmp(a,b,W*H*4)){ skip++; printf("not repeatable: %s\n",v[f]); break; } if(q==2&&memcmp(a,b,W*H*4)){ bad++; printf("changed: %s\n",v[f]); } } free(d); }
    printf("%d presets, %d not repeatable, %d changed by editing\n",c-2,skip,bad);
    size_t n0; uint8_t*d0=slurp(v[2],&n0); Avs*x=avs_load(d0,n0,0,0); free(d0); long ed=0; for(int q=0;q<N;q++){ size_t n; uint8_t*d=slurp(v[2+R((uint32_t)c-2)],&n); for(int j=0;j<4;j++){ if(j) for(int m=0;m<3;m++){ size_t p=24+R((uint32_t)n-24); d[p]=(uint8_t)R(256); } size_t cut=R(9)?n:R((uint32_t)n+1); uint8_t*e=malloc(cut+!cut); memcpy(e,d,cut); x=avs_edit(x,e,cut,(int)R(12),(int)R(2),err,1+(int)R(159)); free(e); ed++; avs_var(x,"t"); int w=R(6)?W:40,h=R(6)?H:30; snd(&in,q); for(int k=0;k<2;k++) avs_frame(x,a,w,h,&in); } free(d); } avs_free(x); printf("%ld edits\n",ed); return bad>0; }

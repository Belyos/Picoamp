#define _GNU_SOURCE
#include "../core/pa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
int main(int c,char**v){
    FILE*f=fopen(v[1],"rb"); if(!f)return 2; fseek(f,0,SEEK_END); long n=ftell(f); rewind(f); uint8_t*d=malloc(n+1); if(fread(d,1,n,f)!=(size_t)n)return 2; fclose(f);
    double t0=now(); Dec*D=pa_open(d,n); double t1=now(); if(!D){puts("FAIL open");return 1;}
    FILE*o=c>2?fopen(v[2],"wb"):0; double lim=c>3?atof(v[3]):1e9; if(c>4) D->seek(D,(int64_t)(atof(v[4])*D->rate));
    float b[2048*2]; int64_t tot=0; int k; double pk=0;
    while(tot<lim*D->rate&&(k=D->read(D,b,2048))>0){ tot+=k; for(int i=0;i<2*k;i++){float a=b[i]<0?-b[i]:b[i]; if(!(a<1e6)){puts("NAN");return 3;} if(a>pk)pk=a;} if(o)fwrite(b,8,k,o); }
    double t2=now(); printf("%s|%d Hz|%.3fs of %.3fs|open %.2fms|%.0fx realtime|peak %.2f|%s\n",D->fmt,D->rate,(double)tot/D->rate,(double)D->frames/D->rate,(t1-t0)*1e3,tot/(double)D->rate/(t2-t1),pk,D->title);
    D->close(D); if(o)fclose(o); free(d); return 0; }

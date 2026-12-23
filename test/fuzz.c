#include "../core/pa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t R=1; static uint32_t rnd(void){R^=R<<13;R^=R>>17;R^=R<<5;return R;}
int main(int c,char**v){ int it=atoi(v[1]),op=0; for(int a=2;a<c;a++){ FILE*f=fopen(v[a],"rb"); if(!f)continue; fseek(f,0,2); long n=ftell(f); rewind(f); if(n<100||n>400000){fclose(f);continue;} uint8_t*o=malloc(n); if(fread(o,1,n,f)){} fclose(f);
    for(int i=0;i<it;i++){ R=a*7919+i*104729+1; long m=rnd()%4?n:1+rnd()%n; uint8_t*d=malloc(m+8); memset(d+m,0,8); memcpy(d,o,m); int k=1+rnd()%30; long h=rnd()%2?m:m<2000?m:2000; while(k--) d[rnd()%h]=rnd()%3?rnd():(rnd()%2?255:0);
        fprintf(stderr,"\r%s %d      ",v[a],i); Dec*D=pa_open(d,m); if(D){ op++; float b[1024]; for(int q=0;q<60;q++) if(D->read(D,b,512)<=0)break; D->seek(D,D->frames/2); for(int q=0;q<30;q++) if(D->read(D,b,512)<=0)break; D->seek(D,D->frames+5); D->read(D,b,512); D->seek(D,0); D->read(D,b,512); D->close(D);} free(d);} free(o);} printf("\nok, opened %d\n",op); return 0;}

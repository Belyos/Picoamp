/* renders an AVS preset over a music file: avs_shot music preset.avs out.ppm w h [frames]; three moments side by side */
#include "../core/pa.h"
#include "../core/avs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint8_t*slurp(const char*p,long*n){ FILE*f=fopen(p,"rb"); if(!f) return 0; fseek(f,0,2); *n=ftell(f); rewind(f); uint8_t*d=malloc(*n+8); if(fread(d,1,*n,f)){} fclose(f); return d; }
int main(int c,char**v){ long n,m; if(c<6) return 2; uint8_t*d=slurp(v[1],&n),*q=slurp(v[2],&m); if(!d||!q) return 2; Dec*D=pa_open(d,n); char rep[2000]; Avs*A=avs_load(q,m,rep,sizeof rep); if(!D||!A){ puts("cannot load"); return 1; } free(q);
    int w=atoi(v[4]),h=atoi(v[5]),N=c>6?atoi(v[6]):600,B=D->rate/60,W=w*3; uint32_t*p=malloc(w*h*4); uint8_t*o=calloc(W*h,3); static ScopeIn in; static float b[4096*2]; in.rate=D->rate; in.playing=1; in.dt=1/60.; D->seek(D,D->rate*12); double ms=0,mx=0;
    for(int i=0;i<N;i++){ D->read(D,b,B); for(int j=0;j<576;j++){ in.wave[j][0]=b[2*j]; in.wave[j][1]=b[2*j+1]; } in.nch=D->chan?D->chan(D,in.ch,64):0; struct timespec a,z; clock_gettime(CLOCK_MONOTONIC,&a); avs_frame(A,p,w,h,&in); clock_gettime(CLOCK_MONOTONIC,&z); double t=(z.tv_sec-a.tv_sec)*1e3+(z.tv_nsec-a.tv_nsec)/1e6; ms+=t; if(i&&t>mx) mx=t;
        int k=i==N/3-1?0:i==N*2/3-1?1:i==N-1?2:-1; if(k>=0) for(int y=0;y<h;y++) for(int x=0;x<w;x++){ uint8_t*t=o+3*(y*W+k*w+x); uint32_t s=p[y*w+x]; t[0]=s; t[1]=s>>8; t[2]=s>>16; } }
    FILE*f=fopen(v[3],"wb"); if(!f) return 2; fprintf(f,"P6 %d %d 255\n",W,h); fwrite(o,3,W*h,f); fclose(f); avs_free(A); D->close(D); free(d); free(p); free(o); const char*s=strrchr(v[2],'/'); printf("%-28s %6.2f ms/frame, max %6.2f\n%s",s?s+1:v[2],ms/N,mx,rep); return 0; }

#include "../core/scope.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char*T[]={"x","y","i","v","n","=","+=","*","/","-","+","(",")",",",";","if(","loop(","sin(","megabuf(","assign(","1","0.5","1e9","99999999","%","|","&","&&","||","!","==","<","^","$PI","$","reg05","pow(","exec2(","note(","getosc(","//","/*","\n","linesize","zoom","rot","dy","fade","0","rand(","exp(","1000","skip","drawmode"};
int main(int c,char**v){ int N=atoi(v[1]),ok=0; (void)c; static ScopeIn in; uint32_t*p=malloc(200*150*4); char b[4][600],e[200]; for(int q=0;q<N;q++){ srand(q); const char*k[4]; for(int s=0;s<4;s++){ b[s][0]=0; int m=rand()%(q%3?9:40); while(m--) strcat(b[s],T[rand()%(sizeof T/sizeof*T)]); k[s]=b[s]; } if(q%5==0) k[3]="x=rand(9)*pow(9,i*9)-3;y=1/(i-0.5);linesize=1e9*i;"; in.nch=q%65; for(int i=0;i<64;i++){ in.ch[i].vol=rand()%2; in.ch[i].trg=rand(); } for(int i=0;i<576;i++) in.wave[i][0]=in.wave[i][1]=(rand()%200-100)/100.f; in.playing=1; in.dt=q%7?.016:5; if(scope_set(k,e,200)) ok++; for(int f=0;f<2;f++) scope_frame(p,q%2?200:64,q%2?150:64,&in); } printf("ok %d of %d compiled\n",ok,N); return 0; }

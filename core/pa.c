#include "pa.h"
#include <string.h>
void text_clean(char*o,size_t cap,const uint8_t*s,size_t n){
    size_t k=0; for(size_t i=0;i<n&&s[i]&&k+3<cap;i++){ uint8_t c=s[i]; if(c<32)c=' '; if(c<128)o[k++]=c; else {o[k++]=0xC0|c>>6;o[k++]=0x80|(c&63);} }
    while(k&&o[k-1]==' ')k--; o[k]=0;
}
Dec*pa_open(const uint8_t*d,size_t n){
    Dec*r; if((r=wav_open(d,n))||(r=mod_open(d,n))||(r=mp3_open(d,n))) return r; return 0;
}

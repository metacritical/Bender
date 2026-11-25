/* AI-authored; Bender revcomp whole-input extraction and reverse lookup; no deviation. */
#include "input.h"
#include <string.h>
static void emit(char *b,size_t n,unsigned char *t){size_t col=0;while(n){putchar(t[(unsigned char)b[--n]]);if(++col==60){putchar('\n');col=0;}}if(col)putchar('\n');}
int main(void){size_t n;char *data=readall(&n),*bases=malloc(n+1);unsigned char t[256];for(int i=0;i<256;i++)t[i]=i;const char *a="ACGTUMRWSYKVHDBN",*b="TGCAAKYWSRMBDHVN";for(int i=0;a[i];i++){t[(unsigned char)a[i]]=b[i];t[(unsigned char)(a[i]+32)]=b[i];}size_t i=0,k=0;int in=0;while(i<n){if(data[i]=='>'){if(in){emit(bases,k,t);k=0;}in=1;while(i<n&&data[i]!='\n')putchar(data[i++]);if(i<n){putchar('\n');i++;}}else{if(data[i]!='\n')bases[k++]=data[i];i++;}}if(in)emit(bases,k,t);free(bases);free(data);}

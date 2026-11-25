/* AI-authored; whole-input byte buffer shared by FASTA readers. */
#include <stdio.h>
#include <stdlib.h>
static char *readall(size_t *n){size_t cap=65536;char *s=malloc(cap+1);*n=0;int c;while((c=getchar())!=EOF){if(*n==cap){cap*=2;s=realloc(s,cap+1);}s[(*n)++]=(char)c;}s[*n]=0;return s;}

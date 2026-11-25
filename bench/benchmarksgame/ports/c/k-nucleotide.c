/* AI-authored; Bender k-mer full-table counting. C11 lacks a library hash table, so an open-addressed table is used. */
#include "input.h"
#include <string.h>
#include <ctype.h>
#include <stdint.h>
typedef struct { uint64_t key; size_t count; int used; } Entry;
static uint64_t code(const char *s,int k){uint64_t v=0;for(int i=0;i<k;i++)v=(v<<2)|(s[i]=='A'?0:s[i]=='C'?1:s[i]=='G'?2:3);return v;}
static Entry *table;static size_t cap,used;
static void insert(uint64_t key,size_t count){size_t i=(key*11400714819323198485ull)&(cap-1);while(table[i].used&&table[i].key!=key)i=(i+1)&(cap-1);if(!table[i].used){table[i].used=1;table[i].key=key;used++;}table[i].count+=count;}
static void grow(void){Entry *old=table;size_t n=cap;cap*=2;table=calloc(cap,sizeof *table);used=0;for(size_t i=0;i<n;i++)if(old[i].used)insert(old[i].key,old[i].count);free(old);}
static void count(const char *s,size_t n,int k){cap=4096;used=0;table=calloc(cap,sizeof *table);if(n<(size_t)k)return;for(size_t i=0;i<=n-k;i++){if(used*10>=cap*7)grow();insert(code(s+i,k),1);}}
typedef struct {char s[3];size_t n;} Pair;
static int cmp(const void *a,const void *b){const Pair *x=a,*y=b;return x->n!=y->n?(x->n<y->n?1:-1):strcmp(x->s,y->s);}
int main(void){size_t n;char *raw=readall(&n),*s=malloc(n+1);size_t len=0;int in=0;for(size_t i=0;i<n;){if(raw[i]=='>'){in=!strncmp(raw+i,">THREE",6);while(i<n&&raw[i]!='\n')i++;}else{if(in&&raw[i]!='\n')s[len++]=toupper((unsigned char)raw[i]);i++;}}for(int k=1;k<=2;k++){count(s,len,k);Pair p[16];int np=0;for(size_t i=0;i<cap;i++)if(table[i].used){uint64_t x=table[i].key;for(int j=k-1;j>=0;j--){p[np].s[j]="ACGT"[x&3];x>>=2;}p[np].s[k]=0;p[np++].n=table[i].count;}qsort(p,np,sizeof *p,cmp);size_t total=len>=k?len-k+1:0;for(int i=0;i<np;i++)printf("%s %.3f\n",p[i].s,100.0*((double)p[i].n/total));putchar('\n');free(table);}const char *patterns[]={"GGT","GGTA","GGTATT","GGTATTTTAATT","GGTATTTTAATTTATAGT"};for(int j=0;j<5;j++){int k=strlen(patterns[j]);count(s,len,k);uint64_t key=code(patterns[j],k);size_t i=(key*11400714819323198485ull)&(cap-1);while(table[i].used&&table[i].key!=key)i=(i+1)&(cap-1);printf("%zu\t%s\n",table[i].count,patterns[j]);free(table);}free(raw);free(s);}

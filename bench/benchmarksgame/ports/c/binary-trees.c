/* AI-authored; Bender binary-trees algorithm; malloc/free replace GC. */
#include <stdio.h>
#include <stdlib.h>
typedef struct Node { struct Node *l,*r; } Node;
static Node *tree(int d){Node *n=malloc(sizeof *n); if(!n) exit(1); n->l=d?tree(d-1):NULL; n->r=d?tree(d-1):NULL; return n;}
static int check(Node *n){return n->l?1+check(n->l)+check(n->r):1;}
static void drop(Node *n){if(n->l){drop(n->l);drop(n->r);}free(n);}
int main(int argc,char **argv){int n=argc>1?atoi(argv[1]):10, m=n>4?n:4; Node *p=tree(m+1);printf("stretch tree of depth %d\t check: %d\n",m+1,check(p));drop(p); Node *longl=tree(m);for(int d=4;d<=m;d+=2){int it=1<<(m-d+4), sum=0;for(int i=0;i<it;i++){p=tree(d);sum+=check(p);drop(p);}printf("%d\t trees of depth %d\t check: %d\n",it,d,sum);}printf("long lived tree of depth %d\t check: %d\n",m,check(longl));drop(longl);}

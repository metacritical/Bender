/* AI-authored; Bender fasta LCG, cumulative linear search and line buffering; no deviation. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char alu[]="GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA";
static int seed=42;
static void randomseq(int n,const char *chars,double *prob,int count){double s=0;for(int i=0;i<count;i++){s+=prob[i];prob[i]=s;}char line[61];int col=0;for(int i=0;i<n;i++){seed=(seed*3877+29573)%139968;double r=(double)seed/139968;int k=0;while(k<count&&!(r<prob[k]))k++;line[col++]=chars[k<count?k:count-1];if(col==60){line[col++]='\n';fwrite(line,1,col,stdout);col=0;}}if(col){line[col++]='\n';fwrite(line,1,col,stdout);}}
int main(int argc,char **argv){int n=argc>1?atoi(argv[1]):1000;double iub[]={.27,.12,.12,.27,.02,.02,.02,.02,.02,.02,.02,.02,.02,.02,.02},h[]={.3029549426680,.1979883004921,.1975473066391,.3015094502008};puts(">ONE Homo sapiens alu");char slabs[sizeof alu-1][61];int len=sizeof alu-1;for(int i=0;i<len;i++){for(int j=0;j<60;j++)slabs[i][j]=alu[(i+j)%len];slabs[i][60]='\n';}int left=2*n,pos=0;while(left>=60){fwrite(slabs[pos],1,61,stdout);pos=(pos+60)%len;left-=60;}if(left){fwrite(slabs[pos],1,left,stdout);putchar('\n');}puts(">TWO IUB ambiguity codes");randomseq(3*n,"acgtBDHKMNRSVWY",iub,15);puts(">THREE Homo sapiens frequency");randomseq(5*n,"acgt",h,4);}

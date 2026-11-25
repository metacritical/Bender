/* AI-authored; Bender fannkuch count-down rotation algorithm; no deviation. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){int n=argc>1?atoi(argv[1]):7; if(n<1)return 1;int *p=malloc(n*sizeof(int)),*c=malloc(n*sizeof(int)),*q=malloc(n*sizeof(int));for(int i=0;i<n;i++)p[i]=i;int r=n,sign=1,max=0,checksum=0,run=1;while(run){while(r!=1){c[r-1]=r;--r;}memcpy(q,p,n*sizeof(int));int flips=0,k=q[0];while(k){for(int i=0,j=k;i<j;i++,j--){int t=q[i];q[i]=q[j];q[j]=t;}flips++;k=q[0];}if(flips>max)max=flips;checksum+=sign*flips;int gen=0;while(!gen&&run){if(r==n){gen=1;run=0;}else{int t=p[0];for(int i=0;i<r;i++)p[i]=p[i+1];p[r]=t;if(--c[r]>0)gen=1;else r++;}}sign=-sign;}printf("%d\nPfannkuchen(%d) = %d\n",checksum,n,max);free(p);free(c);free(q);}

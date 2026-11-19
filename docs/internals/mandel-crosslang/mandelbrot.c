/* AI-authored scalar PBM translation under user direction. */
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv) {
 if(argc!=2)return 2; int n=atoi(argv[1]); if(n<=0||n%8)return 2;
 size_t row=(size_t)n/8, len=row*(size_t)n; unsigned char *out=malloc(len); if(!out)return 2;
 for(int y=0;y<n;y++) { double ci=(2.0*y)/n-1.0; unsigned byte=0; int bits=0; size_t p=(size_t)y*row;
  for(int x=0;x<n;x++) { double cr=(2.0*x)/n-1.5,zi=0.0,zr=0.0; int i=0;
   while(i<50) { double zr2=zr*zr,zi2=zi*zi; zi=2.0*(zr*zi)+ci; zr=(zr2-zi2)+cr; if(zr*zr+zi*zi>4.0)break; ++i; }
   byte=(byte<<1)|(i==50); if(++bits==8) {out[p++]=(unsigned char)byte;bits=0;byte=0;}
  }
 }
 printf("P4\n%d %d\n",n,n); if(fwrite(out,1,len,stdout)!=len)return 2; free(out);return 0;
}

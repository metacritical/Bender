/* AI-authored; Bender mandelbrot scalar post-update escape test; no deviation. */
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){int n=argc>1?atoi(argv[1]):200;printf("P4\n%d %d\n",n,n);for(int y=0;y<n;y++){double ci=2.0*y/n-1.0;int byte=0,bits=0;for(int x=0;x<n;x++){double cr=2.0*x/n-1.5,zr=0,zi=0;int i;for(i=0;i<50;i++){double zr2=zr*zr,zi2=zi*zi;zi=2.0*(zr*zi)+ci;zr=zr2-zi2+cr;if(zr*zr+zi*zi>4.0)break;}byte=(byte<<1)|(i==50);if(++bits==8){putchar(byte);byte=bits=0;}}if(bits)putchar(byte<<(8-bits));}}

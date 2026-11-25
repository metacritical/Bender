/* AI-authored; Bender spectralnorm power method; unboxed doubles only. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static double a(double i,double j){double t=i+j;return 1.0/(t*(t+1)/2+i+1);}
static void atav(int n,double *v,double *w,double *tmp){for(int i=0;i<n;i++){double s=0;for(int j=0;j<n;j++)s+=a(i,j)*v[j];tmp[i]=s;}for(int i=0;i<n;i++){double s=0;for(int j=0;j<n;j++)s+=a(j,i)*tmp[j];w[i]=s;}}
int main(int argc,char **argv){int n=argc>1?atoi(argv[1]):100;double *u=malloc(n*sizeof(double)),*v=calloc(n,sizeof(double)),*tmp=malloc(n*sizeof(double));for(int i=0;i<n;i++)u[i]=1;for(int i=0;i<10;i++){atav(n,u,v,tmp);atav(n,v,u,tmp);}double uv=0,vv=0;for(int i=0;i<n;i++){uv+=u[i]*v[i];vv+=v[i]*v[i];}printf("%.9f\n",sqrt(uv/vv));free(u);free(v);free(tmp);}

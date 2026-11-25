/* AI-authored; Bender nbody pairwise integrator, unboxed arrays; no deviation. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define PI 3.141592653589793
#define SM (4.0*PI*PI)
#define D 365.24
static double x[]={0,4.8414314424647209,8.34336671824457987,12.894369562139131,15.3796971148509165},y[]={0,-1.16032004402742839,4.12479856412430479,-15.1111514016986312,-25.9193146099879641},z[]={0,-.103622044471123109,-.403523417114321381,-.223307578892655734,.179258772950371181};
static double vx[]={0,1.66007664274403694e-3*D,-2.76742510726862411e-3*D,2.96460137564761618e-3*D,2.68067772490389322e-3*D},vy[]={0,7.69901118419740425e-3*D,4.99852801234917238e-3*D,2.37847173959480950e-3*D,1.62824170038242295e-3*D},vz[]={0,-6.90460016972063023e-5*D,2.30417297573763929e-5*D,-2.96589568540237556e-5*D,-9.51592254519715870e-5*D},m[]={SM,9.54791938424326609e-4*SM,2.85885980666130812e-4*SM,4.36624404335156298e-5*SM,5.15138902046611451e-5*SM};
static double energy(void){double e=0;for(int i=0;i<5;i++){e+=.5*m[i]*(vx[i]*vx[i]+vy[i]*vy[i]+vz[i]*vz[i]);for(int j=i+1;j<5;j++){double dx=x[i]-x[j],dy=y[i]-y[j],dz=z[i]-z[j];e-=m[i]*m[j]/sqrt(dx*dx+dy*dy+dz*dz);}}return e;}
int main(int argc,char **argv){int n=argc>1?atoi(argv[1]):1000;double px=0,py=0,pz=0;for(int i=0;i<5;i++){px+=vx[i]*m[i];py+=vy[i]*m[i];pz+=vz[i]*m[i];}vx[0]=-px/SM;vy[0]=-py/SM;vz[0]=-pz/SM;printf("%.9f\n",energy());for(int k=0;k<n;k++){for(int i=0;i<5;i++)for(int j=i+1;j<5;j++){double dx=x[i]-x[j],dy=y[i]-y[j],dz=z[i]-z[j],ds=dx*dx+dy*dy+dz*dz,mag=.01/(ds*sqrt(ds));vx[i]-=dx*m[j]*mag;vy[i]-=dy*m[j]*mag;vz[i]-=dz*m[j]*mag;vx[j]+=dx*m[i]*mag;vy[j]+=dy*m[i]*mag;vz[j]+=dz*m[i]*mag;}for(int i=0;i<5;i++){x[i]+=.01*vx[i];y[i]+=.01*vy[i];z[i]+=.01*vz[i];}}printf("%.9f\n",energy());}

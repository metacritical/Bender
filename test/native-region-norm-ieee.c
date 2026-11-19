/* AI-authored independent RN norm-edge oracle. No production integration. */
#include <assert.h>
#include <fenv.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma STDC FENV_ACCESS ON
#pragma STDC FP_CONTRACT OFF
static uint64_t bits(double x) {uint64_t u;memcpy(&u,&x,sizeof u);return u;}
static double number(uint64_t u) {double x;memcpy(&x,&u,sizeof x);return x;}
static int cases;
static void check(const char *label,double x,double y,double threshold,double radius,int continuing,int equal) {
 volatile double xx=x,yy=y;
 volatile double square_x=xx*xx,square_y=yy*yy;
 volatile double sum=square_x+square_y;
 assert(isfinite(x)&&isfinite(y)&&isfinite(square_x)&&isfinite(square_y)&&isfinite(sum));
 int actual=!(sum>threshold);
 assert(actual==continuing);if(equal)assert(sum==threshold);
 if(actual) {assert(fabs(x)<=radius);assert(fabs(y)<=radius);}
 printf("%s x=%016" PRIx64 " y=%016" PRIx64 " sum=%016" PRIx64 " continue=%d\n",label,bits(x),bits(y),bits(sum),actual);
 cases++;
}
int main(int argc,char **argv) {
 assert(argc==3);double threshold=strtod(argv[1],NULL),radius=strtod(argv[2],NULL);
 assert(FLT_RADIX==2&&DBL_MANT_DIG==53&&DBL_MAX_EXP==1024&&FLT_EVAL_METHOD==0);
 assert(fegetround()==FE_TONEAREST);assert(threshold==4.0&&radius>=4.0);
 const double eta=number(UINT64_C(1)),normal=number(UINT64_C(0x0010000000000000));
 volatile double underflow=normal*0.5;assert(underflow>0); /* no FTZ */
 const double root=2.0,u=0x1p-52;
 double below=root*(1-u),above=root*(1+u);
 assert(bits(below)==UINT64_C(0x3ffffffffffffffe));
 assert(bits(above)==UINT64_C(0x4000000000000001));
 check("sqrtR*(1-2^-52)",below,0,threshold,radius,1,0);
 check("sqrtR*(1+2^-52)",above,0,threshold,radius,0,0);
 check("subnormal+",eta,0,threshold,radius,1,0);
 check("subnormal-",-eta,0,threshold,radius,1,0);
 check("minnormal+",normal,0,threshold,radius,1,0);
 check("minnormal-",-normal,0,threshold,radius,1,0);
 check("positive-zero",0,0,threshold,radius,1,0);
 check("negative-zero",-0.0,0,threshold,radius,1,0);
 /* A nonzero tiny y has positive rounded square below half an ulp at R;
  * the independently rounded sum is exactly R, so equality must continue. */
 check("sum-rounds-exactly-R",root,0x1p-30,threshold,radius,1,1);
 check("negative-sum-exactly-R",-root,-0x1p-30,threshold,radius,1,1);
 double largest=root;
 assert(largest*largest<=threshold);
 double successor=nextafter(largest,INFINITY);
 assert(successor*successor>threshold); /* monotonic square => largest */
 check("largest-square-le-R",largest,0,threshold,radius,1,1);
 check("successor-square-gt-R",successor,0,threshold,radius,0,0);
 check("negative-largest",-largest,0,threshold,radius,1,1);
 printf("RN binary64 certified radius boundary cases=%d passed R=%.17g radius=%.17g\n",cases,threshold,radius);
 return 0;
}

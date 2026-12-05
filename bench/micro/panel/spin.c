#include <time.h>
int main(void){struct timespec a,b;clock_gettime(CLOCK_MONOTONIC,&a);volatile double x=1.0;
for(;;){for(int i=0;i<100000;i++)x=x*1.0000001+1e-9;clock_gettime(CLOCK_MONOTONIC,&b);
if((b.tv_sec-a.tv_sec)*1000+(b.tv_nsec-a.tv_nsec)/1000000>=400)break;}return 0;}

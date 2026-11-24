#pragma STDC FENV_ACCESS ON
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fenv.h>
#include <math.h>
#include <unistd.h>
#include <sys/wait.h>
static uint64_t fpcr(void){uint64_t x; __asm__ volatile("mrs %0, fpcr":"=r"(x));return x;}
static uint64_t fpsr(void){uint64_t x; __asm__ volatile("mrs %0, fpsr":"=r"(x));return x;}
static void setcr(uint64_t x){__asm__ volatile("msr fpcr, %0; isb"::"r"(x):"memory");}
static void setsr(uint64_t x){__asm__ volatile("msr fpsr, %0"::"r"(x):"memory");}
static double d(uint64_t x){double y;memcpy(&y,&x,8);return y;}
static uint64_t u(double x){uint64_t y;memcpy(&y,&x,8);return y;}
__attribute__((noinline)) double add(double a,double b){return a+b;}
__attribute__((noinline)) double mul(double a,double b){return a*b;}
__attribute__((noinline)) double divd(double a,double b){return a/b;}
__attribute__((noinline)) double remd(double a,double b){return fmod(a,b);}
__attribute__((noinline)) double madd(double a,double b,double c){return a*b+c;}
__attribute__((noinline)) void array(double *restrict o,const double *restrict a,const double *restrict b,int n){for(int i=0;i<n;i++)o[i]=a[i]+b[i];}
static void run(const char *name,double (*f)(double,double),uint64_t a,uint64_t b){setsr(0);volatile double z=f(d(a),d(b));printf("%s=%016llx fpsr=%llx\n",name,(unsigned long long)u(z),(unsigned long long)fpsr());}
int main(void){uint64_t orig=fpcr(), sr=fpsr();printf("initial fpcr=%llx fpsr=%llx rounding=%d\n",(unsigned long long)orig,(unsigned long long)sr,fegetround());
setcr(orig & ~((0x1full << 8)|(1ull << 15)));
for(unsigned i=0;i<4;i++){setcr((orig&~((3ull<<22)|(0x1full<<8)|(1ull<<15)))|((uint64_t)i<<22));run(i==0?"round_nearest":i==1?"round_plus":i==2?"round_minus":"round_zero",add,0x3ff0000000000000,0x3ca0000000000000);printf(" round_fpcr=%llx\n",(unsigned long long)fpcr());}
setcr(orig&~((3ull<<22)|(1ull<<24)|(1ull<<25)|(0x1full<<8)|(1ull<<15)));
run("qnan_left",add,0xfff8000000001234,0x3ff0000000000000);run("snan_left",add,0xfff0000000001234,0x3ff0000000000000);run("qnan_pair",add,0x7ff8000000001111,0xfff8000000002222);run("snan_pair",add,0x7ff0000000001111,0xfff0000000002222);run("subnormal",mul,1,0x3ff0000000000000);run("underflow",mul,0x0010000000000000,0x3fe0000000000000);run("divzero",divd,0x3ff0000000000000,0);run("invalid",divd,0,0);run("remainder",remd,0x4016000000000000,0x4000000000000000);
setcr(fpcr()|(1ull<<24));printf("fz_read=%llx\n",(unsigned long long)fpcr());run("fz_subnormal",mul,1,0x3ff0000000000000);run("fz_underflow",mul,0x0010000000000000,0x3fe0000000000000);
setcr((fpcr()&~(1ull<<24))|(1ull<<25));printf("dn_read=%llx\n",(unsigned long long)fpcr());run("dn_snan",add,0xfff0000000001234,0x3ff0000000000000);
setcr(orig);fflush(stdout);pid_t p=fork();if(p<0){perror("fork");setcr(orig);setsr(sr);return 1;}if(p==0){setcr((orig&~(0x1full<<8))|(1ull<<8));printf("child_fpcr=%llx\n",(unsigned long long)fpcr());fflush(stdout);run("trap_invalid",divd,0,0);fflush(stdout);_exit(0);}int st=0;pid_t waited;do{waited=waitpid(p,&st,0);}while(waited<0 && errno==EINTR);if(waited<0){perror("waitpid");setcr(orig);setsr(sr);return 1;}printf("trap_child exited=%d code=%d signaled=%d signal=%d\n",WIFEXITED(st),WIFEXITED(st)?WEXITSTATUS(st):-1,WIFSIGNALED(st),WIFSIGNALED(st)?WTERMSIG(st):-1);setcr(orig);setsr(sr);return 0;}

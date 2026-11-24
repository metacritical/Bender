#pragma STDC FENV_ACCESS ON
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
static void cr(uint64_t x){__asm__ volatile("msr fpcr, %0; isb"::"r"(x):"memory");}
static uint64_t readcr(void){uint64_t x;__asm__ volatile("mrs %0, fpcr":"=r"(x));return x;}
__attribute__((noinline)) static double mul(double x,double y){return x*y;}
__attribute__((noinline)) static double divd(double x,double y){return x/y;}
int main(void){const char *names[]={"invalid","divzero","overflow","underflow","inexact"};for(int i=0;i<5;i++){fflush(stdout);pid_t p=fork();if(p<0){perror("fork");return 1;}if(p==0){cr((1ull<<(8+i)));printf("%s fpcr=%llx\n",names[i],(unsigned long long)readcr());fflush(stdout);volatile double r;switch(i){case 0:r=divd(0,0);break;case 1:r=divd(1,0);break;case 2:r=mul(0x1.fffffffffffffp1023,2);break;case 3:r=mul(0x1p-1022,0x1.0000000000001p-1);break;default:r=divd(1,3);}(void)r;_exit(0);}int s=0;pid_t waited;do{waited=waitpid(p,&s,0);}while(waited<0 && errno==EINTR);if(waited<0){perror("waitpid");return 1;}printf("%s exited=%d code=%d signaled=%d signal=%d\n",names[i],WIFEXITED(s),WIFEXITED(s)?WEXITSTATUS(s):-1,WIFSIGNALED(s),WIFSIGNALED(s)?WTERMSIG(s):-1);}return 0;}

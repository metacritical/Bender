#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <poll.h>
#include <time.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <assert.h>
static const char req[]="GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: keep-alive\r\n\r\n";
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+1e-9*t.tv_nsec;}
static int port,n,threads,ready;
static double start,finish;
static pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond=PTHREAD_COND_INITIALIZER;
static void sendreq(int s){assert(write(s,req,sizeof(req)-1)==sizeof(req)-1);}
static void *client(void *p){
 struct pollfd f[64]; char buf[64][2048]; int used[64]={0}; long count=0;
 for(int i=0;i<n;i++){
  int s=socket(AF_INET,SOCK_STREAM,0);assert(s>=0);
  int on=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,&on,sizeof(on));
  struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK),.sin_port=htons(port)};
  assert(connect(s,(void*)&a,sizeof(a))==0);f[i]=(struct pollfd){s,POLLIN,0};
 }
 pthread_mutex_lock(&m);
 if(++ready==threads){start=now()+1;finish=start+4;pthread_cond_broadcast(&cond);}
 while(ready<threads)pthread_cond_wait(&cond,&m);
 pthread_mutex_unlock(&m);
 for(int i=0;i<n;i++)sendreq(f[i].fd);
 for(;;){
  assert(poll(f,n,3000)>0);double t=now(); if(t>=finish)break;
  for(int i=0;i<n;i++)if(f[i].revents){
   char *b=buf[i];int k=read(f[i].fd,b+used[i],2047-used[i]);assert(k>0);
   used[i]+=k;b[used[i]]=0;
   char *end=strstr(b,"\r\n\r\n");if(!end || end+9>b+used[i])continue;
   assert(!strncmp(b,"HTTP/1.1 200 ",13)&&strcasestr(b,"Content-Length: 5\r\n")&&!strcmp(end+4,"hello"));
   if(t>=start)count++;used[i]=0;sendreq(f[i].fd);
  }
 }
 for(int i=0;i<n;i++)close(f[i].fd);
 return (void*)count;
}
int main(int argc,char **argv){
 port=atoi(argv[1]);threads=4;n=16;pthread_t ids[4];long total=0;
 for(int i=0;i<threads;i++)assert(!pthread_create(&ids[i],0,client,0));
 for(int i=0;i<threads;i++){void *r;pthread_join(ids[i],&r);total+=(long)r;}
 printf("%.1f\n",total/4.);
}

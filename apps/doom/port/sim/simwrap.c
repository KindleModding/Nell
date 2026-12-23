/* simulated e-ink driver: realistic delays, and saves each displayed screen */
#include <stdarg.h>
#include <string.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>
extern unsigned char *fb; int fb_dump(const char*); static int n;
static void nap(long ms){long t[2]={ms/1000,ms%1000*1000000};syscall(__NR_nanosleep,t,0);}
int __wrap_ioctl(int fd,unsigned long r,...){va_list a;va_start(a,r);unsigned*p=va_arg(a,unsigned*);va_end(a);
 if(r==0x4600){memset(p,0,160);p[0]=600;p[1]=800;p[6]=2;return 0;}
 long tv[2];syscall(__NR_gettimeofday,tv,0);
 if(r==0x46dd){fprintf(stderr,"U %d %ld.%03ld part %d %d %d %d\n",n,tv[0]%1000,tv[1]/1000,p[0],p[1],p[2],p[3]);
  if(p[0]%8||(p[2]-p[0])%8||p[2]>600||p[3]>800||p[1]>=p[3])fprintf(stderr,"BAD RECT\n");}
 else fprintf(stderr,"U %d %ld.%03ld ioctl %lx full=%ld\n",n,tv[0]%1000,tv[1]/1000,r,(long)p);
 char f[64];sprintf(f,"shots/%04d.pgm",n++);fb_dump(f);nap(r==0x46dd?540:1128);return 0;}

#include <stdarg.h>
#include <string.h>
#include <stdio.h>
int __real_ioctl(int,unsigned long,...);
int __wrap_ioctl(int fd,unsigned long r,...){va_list a;va_start(a,r);unsigned*p=va_arg(a,unsigned*);va_end(a);
 if(r==0x4600){memset(p,0,160);p[0]=600;p[1]=800;p[6]=2;return 0;}
 printf("[sim ioctl %lx arg %lx]\n",r,(unsigned long)p); if(r==0x46dd)printf("  %d %d %d %d fx=%d buf=%x\n",p[0],p[1],p[2],p[3],p[4],p[5]);return 0;}

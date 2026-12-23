/* The pretend e-ink driver of the Frotz tests, letting the terminal's own calls through. */
#include <stdarg.h>
#define __wrap_ioctl eink_ioctl
#define __wrap_open mapped_open
#include "../../../frotz/port/sim/simwrap.c"
#undef __wrap_ioctl
#undef __wrap_open
int __real_ioctl(int, unsigned long, void *);
int __wrap_ioctl(int fd, unsigned long r, ...)
{
    va_list a; void *p;
    va_start(a, r); p = va_arg(a, void *); va_end(a);
    if ((r & 0xff00) == 0x5000) { fprintf(stderr, "SOUND %lx %d\n", r & 0xffffffff, p ? *(int *)p : 0); return 0; }
    return (r & 0xff00) == 0x4600 ? eink_ioctl(fd, r, p) : __real_ioctl(fd, r, p);
}
#ifdef PC
int __wrap_open(const char *path, int flags, ...)
{
    va_list a; int mode;
    va_start(a, flags); mode = va_arg(a, int); va_end(a);
    if (!strncmp(path, "/dev/pt", 7)) return __real_open(path, flags, mode);    /* the real pseudo-terminals */
    return mapped_open(path, flags, mode);
}
#endif

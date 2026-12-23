/*
 * System calls as Linux 2.6.10 on ARM knows them, in place of the C library's.
 * The kernel has one "socketcall" for all socket functions, no ppoll/pselect6,
 * no getrandom and no accept4. Linked before libc.a, so these are used.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

/* The real kernel wants the old ABI's base in the number and says ENOSYS without it; qemu-arm doesn't mind. */
#define SYS(n) (0x900000 + (n))
#define SOCKETCALL SYS(102)
#define SC(n, ...) syscall(SOCKETCALL, n, (long[]) { __VA_ARGS__ })

int socket(int d, int t, int p) { return SC(1, d, t, p); }
int bind(int s, const struct sockaddr *a, socklen_t l) { return SC(2, s, (long) a, l); }
int connect(int s, const struct sockaddr *a, socklen_t l) { return SC(3, s, (long) a, l); }
int listen(int s, int n) { return SC(4, s, n); }
int accept(int s, struct sockaddr *a, socklen_t *l) { return SC(5, s, (long) a, (long) l); }
int getsockname(int s, struct sockaddr *a, socklen_t *l) { return SC(6, s, (long) a, (long) l); }
int getpeername(int s, struct sockaddr *a, socklen_t *l) { return SC(7, s, (long) a, (long) l); }
int socketpair(int d, int t, int p, int v[2]) { return SC(8, d, t, p, (long) v); }
ssize_t send(int s, const void *b, size_t n, int f) { return SC(9, s, (long) b, n, f); }
ssize_t recv(int s, void *b, size_t n, int f) { return SC(10, s, (long) b, n, f); }
ssize_t sendto(int s, const void *b, size_t n, int f, const struct sockaddr *a, socklen_t l)
{ return SC(11, s, (long) b, n, f, (long) a, l); }
ssize_t recvfrom(int s, void *b, size_t n, int f, struct sockaddr *a, socklen_t *l)
{ return SC(12, s, (long) b, n, f, (long) a, (long) l); }
int shutdown(int s, int how) { return SC(13, s, how); }
int setsockopt(int s, int l, int o, const void *v, socklen_t n) { return SC(14, s, l, o, (long) v, n); }
int getsockopt(int s, int l, int o, void *v, socklen_t *n) { return SC(15, s, l, o, (long) v, (long) n); }
ssize_t sendmsg(int s, const struct msghdr *m, int f) { return SC(16, s, (long) m, f); }
ssize_t recvmsg(int s, struct msghdr *m, int f) { return SC(17, s, (long) m, f); }

/* The kernel's timeval has 32-bit members; ours may not. */
int select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
	int t[2], ret;

	if (tv) { t[0] = tv->tv_sec; t[1] = tv->tv_usec; }
	ret = syscall(SYS(142), n, r, w, e, tv ? t : NULL);
	if (tv && ret >= 0) { tv->tv_sec = t[0]; tv->tv_usec = t[1]; }
	return ret;
}
int poll(struct pollfd *p, nfds_t n, int ms) { return syscall(SYS(168), p, n, ms); }

/* The kernel's struct stat64, laid out by the old ABI like the kernel itself. */
struct kstat {
	unsigned long long dev; unsigned pad0, ino32, mode, nlink, uid, gid;
	unsigned long long rdev; unsigned pad3; long long size; unsigned blksize, blocks, pad4;
	unsigned atime, atime_ns, mtime, mtime_ns, ctime, ctime_ns; unsigned long long ino;
};
static int stat_call(int nr, long what, struct stat *st)
{
	struct kstat k;

	if (syscall(nr, what, &k) < 0) return -1;
	memset(st, 0, sizeof *st);
	st->st_dev = k.dev; st->st_ino = k.ino; st->st_mode = k.mode; st->st_nlink = k.nlink;
	st->st_uid = k.uid; st->st_gid = k.gid; st->st_rdev = k.rdev; st->st_size = k.size;
	st->st_blksize = k.blksize; st->st_blocks = k.blocks;
	st->st_atime = k.atime; st->st_mtime = k.mtime; st->st_ctime = k.ctime;
	return 0;
}
int stat(const char *p, struct stat *st) { return stat_call(SYS(195), (long) p, st); }
int lstat(const char *p, struct stat *st) { return stat_call(SYS(196), (long) p, st); }
int fstat(int fd, struct stat *st) { return stat_call(SYS(197), fd, st); }

int clock_gettime(clockid_t c, struct timespec *ts)
{
	int t[2], ret = syscall(SYS(263), c, t);

	if (!ret) { ts->tv_sec = t[0]; ts->tv_nsec = t[1]; }
	return ret;
}
int gettimeofday(struct timeval *tv, __timezone_ptr_t tz)
{
	int t[2], ret = syscall(SYS(78), t, NULL);

	if (!ret) { tv->tv_sec = t[0]; tv->tv_usec = t[1]; }
	return ret;
}
time_t time(time_t *out)
{
	struct timeval tv = { 0 };

	gettimeofday(&tv, NULL);
	if (out) *out = tv.tv_sec;
	return tv.tv_sec;
}
int nanosleep(const struct timespec *ts, struct timespec *left)
{
	int t[2] = { ts->tv_sec, ts->tv_nsec }, l[2] = { 0, 0 }, ret = syscall(SYS(162), t, l);

	if (ret && left) { left->tv_sec = l[0]; left->tv_nsec = l[1]; }
	return ret;
}
int utimes(const char *p, const struct timeval tv[2])
{
	int t[4];

	if (tv) { t[0] = tv[0].tv_sec; t[1] = tv[0].tv_usec; t[2] = tv[1].tv_sec; t[3] = tv[1].tv_usec; }
	return syscall(SYS(269), p, tv ? t : NULL);
}

/* The kernel's limits are 32-bit. */
int getrlimit(__rlimit_resource_t r, struct rlimit *l)
{
	unsigned v[2]; int ret = syscall(SYS(191), r, v);

	if (!ret) { l->rlim_cur = v[0]; l->rlim_max = v[1]; }
	return ret;
}
int setrlimit(__rlimit_resource_t r, const struct rlimit *l)
{
	unsigned v[2] = { l->rlim_cur, l->rlim_max };

	return syscall(SYS(75), r, v);
}

char *ttyname(int fd)
{
	static char name[64];
	char link[32];
	int n;

	snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
	n = readlink(link, name, sizeof name - 1);
	if (!isatty(fd) || n <= 0) return NULL;
	name[n] = 0;
	return name;
}
int openpty(int *m, int *s, char *name, const struct termios *t, const struct winsize *w)
{
	char path[32];
	int n, unlock = 0;

	if ((*m = open("/dev/ptmx", O_RDWR | O_NOCTTY)) < 0) return -1;
	if (ioctl(*m, TIOCSPTLCK, &unlock) || ioctl(*m, TIOCGPTN, &n)) goto fail;
	snprintf(path, sizeof path, "/dev/pts/%d", n);
	if ((*s = open(path, O_RDWR | O_NOCTTY)) < 0) goto fail;
	return 0;
fail:
	close(*m);
	return -1;
}

/* Callers fall back to /dev/urandom. */
ssize_t getrandom(void *b, size_t n, unsigned f) { errno = ENOSYS; return -1; }

/* gcc calls these for byte swaps; in assembler, or it would turn the C back into a call. */
__asm__(".text\n.align 2\n.global __bswapsi2\n.type __bswapsi2,%function\n__bswapsi2:\n"
	"\teor r3, r0, r0, ror #16\n\tbic r3, r3, #0xff0000\n\tmov r0, r0, ror #8\n"
	"\teor r0, r0, r3, lsr #8\n\tmov pc, lr\n");
unsigned __bswapsi2(unsigned);
/* OABI keeps the low word of a 64-bit value in r0 on little-endian, so C handles this one. */
unsigned long long __bswapdi2(unsigned long long v)
{
	return ((unsigned long long) __bswapsi2((unsigned) v) << 32) | __bswapsi2((unsigned) (v >> 32));
}

/* double to 64-bit integer, missing from our libgcc */
unsigned long long __fixunsdfdi(double d)
{
	unsigned hi = (unsigned) (d / 4294967296.0);

	return ((unsigned long long) hi << 32) | (unsigned) (d - hi * 4294967296.0);
}
long long __fixdfdi(double d) { return d < 0 ? -(long long) __fixunsdfdi(-d) : (long long) __fixunsdfdi(d); }

/* The C library's own code uses these hidden names; without them it would bring its versions along.
 * Headers rename stat and the limits to their 64-bit names, the only kind this library has. */
#define ALSO(name, f) __asm__(".global " #name "\n.set " #name ", " #f "\n");
#define GI(f) ALSO(__GI_##f, f)
#define GI64(f) ALSO(__GI_##f, f##64) ALSO(__GI_##f##64, f##64) ALSO(f, f##64)
GI(socket) GI(connect) GI(send) GI(recv) GI(setsockopt) GI(select) GI(poll) GI(sendto) GI(recvfrom)
GI(clock_gettime) GI(gettimeofday) GI(time) GI(nanosleep) GI(utimes) GI(ttyname)
GI64(stat) GI64(lstat) GI64(fstat) GI64(getrlimit) GI64(setrlimit)

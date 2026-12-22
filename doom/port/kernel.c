/* Raw keyboard bytes, without k1key.h, whose names clash with Doom's. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static int fd = -1;

int kbd_open(void)
{
    fd = open("/dev/misc/keyboard", O_RDONLY | O_NONBLOCK);
    if (fd < 0) perror("open /dev/misc/keyboard");
    return fd;
}

int kbd_read(unsigned char *c) { return read(fd, c, 1); }

/* libc's rename() needs a newer kernel; this is the original system call.
 * Doom uses it when saving a game. */
#include <sys/syscall.h>
int rename(const char *from, const char *to)
{
    return syscall(__NR_rename, from, to);
}

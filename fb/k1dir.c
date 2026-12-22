#include <fcntl.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "k1dir.h"

int dir_list(const char *path, void (*each)(const char *, void *), void *arg)
{
    /* entry: 8 bytes inode, 8 offset, 2 record length, 1 type, then the name */
    static union { long long align; unsigned char b[4096]; } buf;
    int fd = open(path, O_RDONLY | O_DIRECTORY);
    long n, i;

    if (fd < 0) return -1;
    while ((n = syscall(__NR_getdents64, fd, buf.b, sizeof buf.b)) > 0)
        for (i = 0; i < n; i += buf.b[i + 16] | buf.b[i + 17] << 8) {
            const char *name = (const char *)buf.b + i + 19;
            if (strcmp(name, ".") && strcmp(name, "..")) each(name, arg);
        }
    close(fd);
    return n < 0 ? -1 : 0;
}

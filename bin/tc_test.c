/* Toolchain smoke test: exercises real uClibc (printf, malloc, getpid,
 * integer division, direct syscall()) to prove the OABI libc works. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/syscall.h>

int main(int argc, char **argv)
{
    printf("Hello from OABI uClibc!\n");

    printf("argc=%d pid=%d\n", argc, (int)getpid());

    char *p = malloc(64);
    if (!p) { printf("malloc failed\n"); return 1; }
    strcpy(p, "malloc works");
    printf("heap: %s (%p)\n", p, (void *)p);
    free(p);

    /* 100/7 exercises __udivsi3 / __umodsi3 (no hardware divider). */
    printf("div: 100/7=%d 100%%7=%d\n", 100 / 7, 100 % 7);

    /* Direct syscall() exercises the OABI non-constant syscall thunk. */
    long pid2 = syscall(SYS_getpid);
    printf("syscall(getpid)=%ld\n", pid2);

    if (argc > 1)
        printf("arg[1]=%s\n", argv[1]);

    return 0;
}

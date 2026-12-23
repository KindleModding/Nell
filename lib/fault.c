/* catch_faults() - print registers when the program crashes, since the device
 * has no debugger. Look the pc up with:
 *   arm-linux-gnueabi-addr2line -f -e PROGRAM PC   (or objdump -d) */
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include "k1fb.h"

static void say(const char *s) { write(2, s, strlen(s)); }

static void hex(const char *name, unsigned long v)
{
    char b[9];
    int i;
    for (i = 0; i < 8; i++) b[i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
    b[8] = 0;
    say(name); say("="); say(b);
}

static void on_fault(int sig, siginfo_t *si, void *ctx)
{
    static const char *reg[16] = { " r0", " r1", " r2", " r3", "\n r4", " r5",
        " r6", " r7", "\n r8", " r9", " sl", " fp", "\n ip", " sp", " lr", " pc" };
    unsigned long *u = ctx;     /* ucontext: 5 words, then struct sigcontext */
    unsigned long *sp = (unsigned long *)u[21], pc = u[23];
    int i;

    /* A second fault, while reading memory below, must end the program. */
    signal(SIGSEGV, SIG_DFL);
    signal(SIGBUS, SIG_DFL);

    hex("\nFAULT sig", sig);
    hex(" addr", (unsigned long)si->si_addr);
    hex(" err", u[6]); hex(" cpsr", u[24]); say("\n");
    for (i = 0; i < 16; i++) hex(reg[i], u[8 + i]);
    say("\n stack:");
    for (i = 0; i < 24; i++) hex(i % 6 ? " " : "\n ", sp[i]);
    if (pc >= 0x10000 && pc < 0x40000) hex("\n code at pc", *(unsigned long *)(pc & ~3));
    say("\n");
    _exit(99);
}

void catch_faults(void)
{
    static const int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
    struct sigaction sa;
    unsigned i;

    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO;
    for (i = 0; i < sizeof sigs / sizeof *sigs; i++) sigaction(sigs[i], &sa, 0);
}

/* OABI syscalls: number encoded in the swi instruction (0x900000 + N) */
static const char m[] = "hello from raw syscalls (OABI)\n";

void _start(void){
    register long r0 asm("r0") = 1;            /* fd = stdout */
    register long r1 asm("r1") = (long)m;      /* buf */
    register long r2 asm("r2") = sizeof(m)-1;  /* len */
    asm volatile("swi 0x900004" : "+r"(r0) : "r"(r1), "r"(r2) : "memory", "cc"); /* write */

    register long e0 asm("r0") = 0;            /* exit code */
    asm volatile("swi 0x900001" :: "r"(e0) : "memory", "cc");                     /* exit */
    __builtin_unreachable();
}

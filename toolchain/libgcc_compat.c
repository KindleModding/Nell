/* OABI integer-division helpers for the PXA255 (no hardware divider).
 * Replaces libgcc's __udivsi3/__udivdi3 etc., which are EABI in the modern
 * toolchain.  Pure C, no float, no syscalls — safe for OABI soft-float.
 *
 * 64-bit return convention (r0:r1) and arg passing (r0:r1, r2:r3) are the
 * same in OABI and EABI, so these link cleanly under -mabi=apcs-gnu. */

/* ---- 32-bit ---- */
unsigned __udivsi3(unsigned n, unsigned d){
    unsigned q = 0, r = 0;
    for (int i = 31; i >= 0; i--){
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d){ r -= d; q |= 1u << i; }
    }
    return q;
}
unsigned __umodsi3(unsigned n, unsigned d){
    unsigned r = 0;
    for (int i = 31; i >= 0; i--){
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) r -= d;
    }
    return r;
}
int __divsi3(int n, int d){
    unsigned un = (n < 0) ? (unsigned)(-(n+1)) + 1u : (unsigned)n;
    unsigned ud = (d < 0) ? (unsigned)(-(d+1)) + 1u : (unsigned)d;
    unsigned q = __udivsi3(un, ud);
    return (n < 0) ^ (d < 0) ? -(int)q : (int)q;
}
int __modsi3(int n, int d){
    unsigned un = (n < 0) ? (unsigned)(-(n+1)) + 1u : (unsigned)n;
    unsigned ud = (d < 0) ? (unsigned)(-(d+1)) + 1u : (unsigned)d;
    unsigned r = __umodsi3(un, ud);
    return (n < 0) ? -(int)r : (int)r;
}

/* ---- 64-bit ---- */
typedef unsigned long long u64;
typedef long long s64;

u64 __udivdi3(u64 n, u64 d){
    u64 q = 0, r = 0;
    for (int i = 63; i >= 0; i--){
        r = (r << 1) | ((n >> i) & 1ULL);
        if (r >= d){ r -= d; q |= 1ULL << i; }
    }
    return q;
}
u64 __umoddi3(u64 n, u64 d){
    u64 r = 0;
    for (int i = 63; i >= 0; i--){
        r = (r << 1) | ((n >> i) & 1ULL);
        if (r >= d) r -= d;
    }
    return r;
}
s64 __divdi3(s64 n, s64 d){
    u64 un = (n < 0) ? (u64)(-(n+1)) + 1u : (u64)n;
    u64 ud = (d < 0) ? (u64)(-(d+1)) + 1u : (u64)d;
    u64 q = __udivdi3(un, ud);
    return ((n < 0) ^ (d < 0)) ? -(s64)q : (s64)q;
}
s64 __moddi3(s64 n, s64 d){
    u64 un = (n < 0) ? (u64)(-(n+1)) + 1u : (u64)n;
    u64 ud = (d < 0) ? (u64)(-(d+1)) + 1u : (u64)d;
    u64 r = __umoddi3(un, ud);
    return (n < 0) ? -(s64)r : (s64)r;
}

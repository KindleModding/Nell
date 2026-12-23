/* Integer division for a processor without a divide instruction. The shared version in bin/ always
 * takes 32 steps; this one takes as many as the result has bits. Puzzle generators divide a lot. */
unsigned __udivsi3(unsigned n, unsigned d)
{
    unsigned q = 0;
    int s;
    if (d > n || !d) return 0;
    s = __builtin_clz(d) - __builtin_clz(n);
    d <<= s;
    do { q <<= 1; if (n >= d) { n -= d; q |= 1; } d >>= 1; } while (s--);
    return q;
}
unsigned __umodsi3(unsigned n, unsigned d)
{
    int s;
    if (d > n || !d) return n;
    s = __builtin_clz(d) - __builtin_clz(n);
    d <<= s;
    do { if (n >= d) n -= d; d >>= 1; } while (s--);
    return n;
}
int __divsi3(int n, int d)
{
    unsigned q = __udivsi3(n < 0 ? 0u - n : (unsigned)n, d < 0 ? 0u - d : (unsigned)d);
    return (n ^ d) < 0 ? 0u - q : q;
}
int __modsi3(int n, int d)
{
    unsigned r = __umodsi3(n < 0 ? 0u - n : (unsigned)n, d < 0 ? 0u - d : (unsigned)d);
    return n < 0 ? 0u - r : r;
}

/* two maths functions that uClibc only makes with options we don't use */
double scalbln(double, long), sqrt(double);
double scalbn(double x, int n) { return scalbln(x, n); }
float sqrtf(float x) { return (float)sqrt(x); }

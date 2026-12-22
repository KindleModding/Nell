/* __signbit* — trivial float sign tests normally supplied by libm.
 * uClibc's libm.a isn't part of our static-only build, and these are
 * one-liners, so provide them directly. */
int __signbit(double x);
int __signbitf(float x);
int __signbitl(long double x);

int __signbit(double x) {
    union { double d; unsigned long long u; } u = { x };
    return (int)(u.u >> 63);
}
int __signbitf(float x) {
    union { float f; unsigned int u; } u = { x };
    return (int)(u.u >> 31);
}
int __signbitl(long double x) {
    /* ARM OABI long double == double. */
    return __signbit((double)x);
}

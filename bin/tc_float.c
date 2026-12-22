/* Float smoke test: exercises double + float arithmetic (soft-float libgcc),
 * printf %f/%e/%g (pulls in _fpmaxtostr), and int<->double conversion. */
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    double a = 3.141592653589793, b = 2.718281828459045;

    printf("a = %.15f\n", a);
    printf("a + b = %.15f\n", a + b);
    printf("a * b = %.15f\n", a * b);
    printf("a / b = %.15f\n", a / b);
    printf("a - b = %.15f\n", a - b);

    printf("sci:  %e\n", a + b);
    printf("g:    %g\n", a + b);

    float fa = 1.5f, fb = 2.25f;
    printf("float: %.2f * %.2f = %.4f\n", fa, fb, fa * fb);

    int n = 42;
    double dn = (double)n;            /* __floatsidf */
    printf("(double)42  = %.1f\n", dn);
    int back = (int)(dn + 0.5);       /* __adddf3 + __fixdfsi */
    printf("(int)42.5   = %d\n", back);

    printf("int div still ok: 100/7=%d 100%%7=%d\n", 100 / 7, 100 % 7);
    return 0;
}

/* AI-authored C port of the public-domain Stalin tak.sc. */
#include <stdio.h>

static int tak(int x, int y, int z)
{
    if (!(y < x))
        return z;
    int a = tak(x - 1, y, z);
    int b = tak(y - 1, z, x);
    int c = tak(z - 1, x, y);
    return tak(a, b, c);
}

int main(void)
{
    /* Keep identical arguments at each invocation without hoisting recursion. */
    volatile int x = 18;
    for (int i = 0; i < 1000; ++i)
        printf("%d\n", tak(x, 12, 6));
    return 0;
}

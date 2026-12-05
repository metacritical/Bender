/* AI-authored (agent-generated) C translation of the coro-prime-sieve benchmark (PLB's Python/Lua/Go
 * versions: a daisy chain of generators/filters, one per prime found).  C has no coroutines in the
 * language, so each generator is an explicit stackless state object (a source pointer, a prime and a
 * counter) advanced by a `next` call that pulls from its source: the same pull-based dataflow as the Lua
 * coroutine and Python generator versions, without stack switching.   Usage: sieve N  (prints N primes) */
#include <stdio.h>
#include <stdlib.h>

typedef struct Gen {
    struct Gen *src;   /* NULL for the counting generator */
    int prime;         /* filter: drop multiples of prime */
    int cur;           /* counting generator: next value */
} Gen;

static int gen_next(Gen *g) {
    if (!g->src) return g->cur++;
    for (;;) {
        int i = gen_next(g->src);
        if (i % g->prime != 0) return i;
    }
}

int main(int argc, char **argv) {
    int n = argc > 1 ? atoi(argv[1]) : 1000;
    Gen *ch = calloc(1, sizeof(Gen));
    ch->cur = 2;
    for (int k = 0; k < n; k++) {
        int prime = gen_next(ch);
        printf("%d\n", prime);
        Gen *f = calloc(1, sizeof(Gen));
        f->src = ch;
        f->prime = prime;
        ch = f;
    }
    return 0;
}

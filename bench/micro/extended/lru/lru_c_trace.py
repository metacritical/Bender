"""AI-authored untimed C LRU trace adapter for the bounded stock stream.

The ordinary image is built from exact checked-in source bytes. The separate
trace image reports successful operations and observed list/hash invariants;
its extra walks are diagnostic, not a C implementation or timing comparison.
"""
from hashlib import sha256
from pathlib import Path
import shutil

from qualification_runtime import replace_once, run


SOURCE = Path(__file__).resolve().parent / 'c/lru.c'
SOURCE_SHA256 = 'bd2f1ca0c396a7aee26732164b2bfd07c0179debba4488c4a8d02d6e352320e5'

SUPPORT = r'''
/* AI-authored observer for the benchmark's bounded positive capacities. */
static int trace_evicted;
static uint32_t trace_victim;

static void trace_require(int condition) {
    if (!condition) {
        fputs("C LRU trace invariant failed\n", stderr);
        exit(3);
    }
}

static void trace_state(LRU *l, char op, int i, uint64_t seed, uint32_t key,
                        int present, uint32_t result) {
    E *prev = NULL;
    size_t count = 0, mapped = 0;
    trace_require(l->nb != 0 && (l->nb & (l->nb - 1)) == 0 && l->len <= l->size);
    for (E *e = l->head; e; e = e->next) {
        trace_require(++count <= l->len && e->prev == prev);
        trace_require(e->key < 10 * l->size && e->value == e->key);
        size_t chain = 0, matches = 0;
        for (E *h = *slot(l, e->key); h; h = h->hnext) {
            trace_require(++chain <= l->len);
            if (h->key == e->key) {
                trace_require(h == e);
                ++matches;
            }
        }
        trace_require(matches == 1);
        prev = e;
    }
    trace_require(prev == l->tail && count == l->len);
    for (size_t b = 0; b < l->nb; ++b) {
        for (E *e = l->buckets[b]; e; e = e->hnext) {
            trace_require(++mapped <= l->len);
            trace_require(slot(l, e->key) == &l->buckets[b]);
        }
    }
    trace_require(mapped == count);
    trace_require(op != 'G' || !present || result == key);

    printf("%c %d %" PRIu64 " %" PRIu32 " ", op, i, seed, key);
    if (present) printf("%" PRIu32, result); else putchar('-');
    putchar('|');
    for (E *e = l->head; e; e = e->next) {
        if (e != l->head) putchar(',');
        printf("%" PRIu32, e->key);
    }
    putchar('\n');
}

'''


def diagnostic(source):
    source = replace_once(source, '#include <stdint.h>\n', '#include <stdint.h>\n#include <inttypes.h>\n')
    put = 'static void lru_put(LRU *l, uint32_t key, uint32_t value) {\n'
    source = replace_once(source, put, SUPPORT + put)
    source = replace_once(source, '\t\tE *old = l->head; unlink_(l, old);\n',
                          '\t\tE *old = l->head;\n'
                          '\t\ttrace_require(old != NULL && !trace_evicted);\n'
                          '\t\ttrace_victim = old->key; trace_evicted = 1;\n'
                          '\t\tunlink_(l, old);\n')
    return replace_once(source,
                        '\t\tlru_put(l, n0, n0);\n'
                        '\t\tuint32_t n1 = (uint32_t)(lcg(&s1) % mod), v;\n'
                        '\t\tif (lru_get(l, n1, &v)) hit++; else missed++;\n',
                        '\t\ttrace_evicted = 0;\n'
                        '\t\tlru_put(l, n0, n0);\n'
                        "\t\ttrace_state(l, 'P', i, s0, n0, trace_evicted, trace_victim);\n"
                        '\t\tuint32_t n1 = (uint32_t)(lcg(&s1) % mod), v;\n'
                        '\t\tint got = lru_get(l, n1, &v);\n'
                        '\t\tif (got) hit++; else missed++;\n'
                        "\t\ttrace_state(l, 'G', i, s1, n1, got, got ? v : 0);\n")


def commands(work, env):
    """Build in scratch and return (ordinary argv, trace argv), without launching either."""
    source = SOURCE.read_bytes()
    if sha256(source).hexdigest() != SOURCE_SHA256:
        raise ValueError('C LRU review source drift')
    cc = shutil.which(env.get('CC', 'cc'), path=env.get('PATH', ''))
    if cc is None:
        raise ValueError('C LRU compiler not found; CC must name one executable')
    compiler = Path(cc).absolute()  # preserve compiler dispatch symlink names
    scratch = Path(work).resolve() / 'c-trace'
    scratch.mkdir()
    binaries = []
    for name, data in (('stock', source), ('trace', diagnostic(source.decode('utf-8')).encode('utf-8'))):
        src, app = scratch / f'{name}.c', scratch / name
        src.write_bytes(data)
        result = run([compiler, '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', src, '-o', app],
                     scratch, env, timeout=120)
        if result.returncode or result.stdout or result.stderr or not app.is_file():
            detail = (result.stdout + result.stderr)[-1600:].decode('utf-8', errors='replace')
            raise ValueError(f'C LRU {name}: build failed or emitted diagnostics: {detail}')
        binaries.append([str(app)])
    return tuple(binaries)

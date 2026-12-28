"""AI-authored source transforms for opt-in LRU diagnostics."""

from pathlib import Path
import runpy
import sys

LRU = Path(__file__).resolve().parents[1] / "micro/extended/lru"
sys.path[:0] = [str(LRU), str(LRU.parent)]

from qualification_runtime import replace_once
from lru_c_trace import diagnostic as c_trace
from lru_variants import reuse_node_with_writes_variant

bender_trace = runpy.run_path(str(LRU / "check-workload-trace.py"))["instrument"]

ARMS = {
    "live": (False, False, False),
    "replay": (True, False, False),
    "dense": (True, True, False),
    "reuse": (True, False, True),
    "dense-reuse": (True, True, True),
}
BENDER_ARMS = (*ARMS, "records")


def edit(source, *pairs):
    for old, new in pairs:
        source = replace_once(source, old, new)
    return source


BENDER_KEYS = """  (def put-keys (array/new-filled n))
  (def get-keys (array/new-filled n))
{setup}{start}  (for i 0 n
    (set seed0 (lcg-next seed0))
    (put put-keys i (% seed0 modulus))
    (set seed1 (lcg-next seed1))
    (put get-keys i (% seed1 modulus)){save})
{stop}"""

BENDER_FINAL = """  (print missed)
  (printf "%d %d" seed0 seed1)
  (var node (lru :head))
  (def keys @[])
  (while node
    (assert (< (length keys) size))
    (array/push keys (string (node 0)))
    (set node (node 3)))
  (print (string/join keys ","))"""


def bender_source(stock, arm, *, trace=False, timed=False):
    replay, dense, reuse = ARMS["replay" if arm == "records" else arm]
    source = reuse_node_with_writes_variant(stock) if reuse else stock
    if dense:
        source = edit(source, (":map @{}", ":map (array/new-filled (* size 10))"))
    if trace:
        source = bender_trace(source)
        if dense:
            source = edit(source,
                          ("(table/rawget m (node 0))", "(get m (node 0))"),
                          ("(table/rawget m evicted-key)", "(get m evicted-key)"),
                          ("(assert (= (length keys) (length m)))",
                           "(assert (= (length keys) (count identity m)))"))
    if replay:
        for stream, key in enumerate(("put", "get")):
            read_seed = f"    (set seed{stream} (get {key}-seeds i))\n" if trace else ""
            source = edit(source,
                          (f"    (set seed{stream} (lcg-next seed{stream}))\n"
                           f"    (def n{stream} (% seed{stream} modulus))",
                           read_seed + f"    (def n{stream} (get {key}-keys i))"))
    loop = "  (for i 0 n\n"
    prep = BENDER_KEYS.format(
        setup=("  (def put-seeds (array/new-filled n))\n"
               "  (def get-seeds (array/new-filled n))\n") if trace else "",
        save="\n    (put put-seeds i seed0)\n    (put get-seeds i seed1)" if trace else "",
        start="  (def key-start (os/clock :monotonic))\n" if timed else "",
        stop="  (def key-seconds (- (os/clock :monotonic) key-start))\n" if timed else "",
    ) if replay else "  (def key-seconds 0)\n" if timed else ""
    if prep or timed:
        source = edit(source, (loop, prep + (
            "  (def cache-start (os/clock :monotonic))\n" if timed else "") + loop))
    if timed:
        source = edit(source, ("  (print hit)",
                               '  (printf "%.17g %.17g" key-seconds'
                               ' (- (os/clock :monotonic) cache-start))\n  (print hit)'))
    if not trace:
        source = edit(source, ("  (print missed)", BENDER_FINAL))
    if arm == "records":
        source = edit(source,
                      ("(defn make-lru", "(defrecord Entry [key value prev next])\n\n(defn make-lru"),
                      ("@[key value nil nil]", "(Entry key value nil nil)"),
                      ("(put node 1 value)", "(put node :value value)"),
                      ("(put prev 3 next)", "(put prev :next next)"),
                      ("(put next 2 prev)", "(put next :prev prev)"),
                      ("(put tail 3 node)", "(put tail :next node)"))
        if trace:
            source = edit(source, ("    (assert (= 4 (length node)))\n", ""),
                          ("(def evicted-key (old 0))", "(def evicted-key (old :key))"))
        for index, field in enumerate(("key", "value", "prev", "next")):
            source = source.replace(f"(node {index})", f"(node :{field})")
            source = source.replace(f"(put node {index} ", f"(put node :{field} ")
        source = edit(source, ("(old 0)", "(old :key)"))
    return source


C_KEYS = """\
    uint32_t *put_keys = alloc_keys(n), *get_keys = alloc_keys(n);
{setup}{start}    for (int i = 0; i < n; ++i) {{
        put_keys[i] = (uint32_t)(lcg(&s0) % mod);
        get_keys[i] = (uint32_t)(lcg(&s1) % mod);
{save}    }}
{stop}"""

C_ALLOC = """\
static uint32_t *alloc_keys(int n) {
    uint32_t *keys = malloc((size_t)(n ? n : 1) * sizeof(*keys));
    if (!keys) {
        fputs("LRU profile: key buffer allocation failed\\n", stderr);
        exit(2);
    }
    return keys;
}

"""

C_CLOCK = """\
static double now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        perror("clock_gettime");
        exit(2);
    }
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

"""

C_FINAL = """\
    printf("%llu %llu\\n", (unsigned long long)s0, (unsigned long long)s1);
    size_t count = 0;
    for (E *e = l->head; e; e = e->next) {
        if (++count > l->size) return 3;
        printf("%s%u", count == 1 ? "" : ",", (unsigned)e->key);
    }
    putchar('\\n');
"""


def c_source(stock, arm, *, trace=False, timed=False):
    replay, dense, reuse = ARMS[arm]
    source = c_trace(stock) if trace else stock
    if reuse:
        source = edit(source, ("\t\t*pp = old->hnext; free(old); l->len--;",
                               "\t\t*pp = old->hnext; e = old; l->len--;"),
                      ("\te = malloc(sizeof(E)); e->key = key; e->value = value;",
                       "\tif (!e) e = malloc(sizeof(E));\n\te->key = key; e->value = value;"))
    if dense:
        delete = "e = old;" if reuse else "free(old);"
        source = edit(source,
                      ("l->nb = 1; while (l->nb < size * 2) l->nb <<= 1;", "l->nb = size * 10;"),
                      ("(key * 2654435761u) & (l->nb - 1)", "key"),
                      ("for (E *e = *slot(l, key); e; e = e->hnext) if (e->key == key) return e; return NULL;",
                       "return *slot(l, key);"),
                      ("\t\tE **pp = slot(l, old->key);\n"
                       "\t\twhile (*pp != old) pp = &(*pp)->hnext;\n"
                       f"\t\t*pp = old->hnext; {delete} l->len--;",
                       f"\t\t*slot(l, old->key) = NULL; {delete} l->len--;"),
                      ("e->hnext = *s; *s = e;", "e->hnext = NULL; *s = e;"))
        if trace:
            source = edit(source, ("l->nb != 0 && (l->nb & (l->nb - 1)) == 0",
                                   "l->nb == l->size * 10"))
    if replay:
        source = edit(source, ("int main(", C_ALLOC + "int main("),
                      ("uint32_t n0 = (uint32_t)(lcg(&s0) % mod);", "uint32_t n0 = put_keys[i];"),
                      ("uint32_t n1 = (uint32_t)(lcg(&s1) % mod), v;", "uint32_t n1 = get_keys[i], v;"))
        if trace:
            source = edit(source, ("i, s0, n0,", "i, put_seeds[i], n0,"),
                          ("i, s1, n1,", "i, get_seeds[i], n1,"))
    loop = "\tfor (int i = 0; i < n; i++) {\n"
    prep = C_KEYS.format(
        setup="    uint32_t *put_seeds = alloc_keys(n), *get_seeds = alloc_keys(n);\n" if trace else "",
        save="        put_seeds[i] = (uint32_t)s0;\n        get_seeds[i] = (uint32_t)s1;\n" if trace else "",
        start="    double key_start = now();\n" if timed else "",
        stop="    double key_seconds = now() - key_start;\n" if timed else "",
    ) if replay else "    double key_seconds = 0;\n" if timed else ""
    if prep or timed:
        source = edit(source, (loop, prep + ("    double cache_start = now();\n" if timed else "") + loop))
    totals = '\tprintf("%ld\\n%ld\\n", hit, missed);\n'
    if timed:
        source = '#define _POSIX_C_SOURCE 200809L\n#include <time.h>\n' + source
        source = edit(source, ("int main(", C_CLOCK + "int main("),
                      (totals, '    printf("%.17g %.17g\\n", key_seconds, now() - cache_start);\n' + totals))
    if not trace:
        source = edit(source, (totals, totals + C_FINAL))
    return source

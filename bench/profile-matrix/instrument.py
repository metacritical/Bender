"""AI-authored source instrumentation for the stock matrix-multiply paths."""

from pathlib import Path
import re


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BENDER_SOURCES = ("src/linalg/tensor.ben", "src/linalg/gemm.ben")
BENDER_WORKLOAD = "bench/micro/upstream/bender/perf.ben"
C_SOURCE = "bench/micro/upstream/c/perf.c"


def replace(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"expected one instrumentation anchor: {old}")
    return source.replace(old, new)


def definition(path, header, end):
    source = (ROOT / path).read_text()
    if source.count(header) != 1:
        raise ValueError(f"{path}: expected one definition starting with {header}")
    body, boundary, _ = source.split(header, 1)[1].partition(end)
    if not boundary:
        raise ValueError(f"{path}: missing end of definition starting with {header}")
    return header + body


def bender_sources(out):
    workload = definition(BENDER_WORKLOAD, "(defn randmatmul [n]", "\n\n")
    if workload != """(defn randmatmul [n]
  (def c (linalg/matmul (linalg/rand n n) (linalg/rand n n)))
  (linalg/at c 0 0))""":
        raise ValueError("stock Bender matrix workload changed; review the phase driver")
    tensor, gemm = BENDER_SOURCES
    originals = (
        ("rand", definition(tensor, "(defn linalg/rand\n", "\n\n")),
        ("inner", definition(gemm, "(defn- la-matmul ", "\n\n")),
        ("matmul", definition(gemm, "(defn linalg/matmul\n", "\n\n")),
    )
    rand = replace(originals[0][1], "(defn linalg/rand", "(defn matrix-rand")
    rand = replace(rand, "  (def t (la-new (la-opt-dtype opts) shape :cpu))",
                   """  (matrix-mark (+ matrix-input 1))
  (def t (la-new (la-opt-dtype opts) shape :cpu))
  (matrix-mark (+ matrix-input 2))""")
    rand = replace(rand, "  (rng-fill-uniform!", "  (matrix-mark (+ matrix-input 3))\n  (rng-fill-uniform!")
    rand = replace(rand, "  (if (= dev :cpu) t", "  (matrix-mark (+ matrix-input 4))\n  (if (= dev :cpu) t")

    inner = replace(originals[1][1], "(defn- la-matmul ", "(defn matrix-inner-matmul ")
    inner = replace(inner, "  (def out (la-new dt [m n] (a :device)))",
                    """  (matrix-mark 9)
  (def out (la-new dt [m n] (a :device)))
  (matrix-mark 10)""")
    inner = replace(inner, "  (la-gemm-raw dt", "  (matrix-mark 11)\n  (la-gemm-raw dt")
    inner = replace(inner, "  (if (or gram sq)", "  (matrix-mark 12)\n  (if (or gram sq)")
    matmul = replace(originals[2][1], "(defn linalg/matmul", "(defn matrix-matmul")
    matmul = replace(matmul, "  (la-matmul ", "  (matrix-inner-matmul ")
    for (name, original), traced in zip(originals, (rand, inner, matmul)):
        (out / f"{name}.ben").write_text(original + "\n")
        (out / f"{name}-traced.ben").write_text(traced + "\n")


def c_source(out):
    rand = definition(C_SOURCE, "double *myrand(int n)", "\n}")
    rand = replace(rand, "double *myrand(int n)", "static double *profile_myrand(int n, int point)")
    rand = replace(rand, "    double *d", "    marks[point] = now();\n    double *d")
    rand = replace(rand, "    dsfmt_gv_fill_array_close_open(d, n);",
                   """    marks[point + 1] = now();
    if (!d) fail("input allocation failed");
    marks[point + 2] = now();
    dsfmt_gv_fill_array_close_open(d, n);
    marks[point + 3] = now();""")
    product = definition(C_SOURCE, "double *randmatmul(int n)", "\n}")
    product = replace(product, "double *randmatmul(int n)", "static double *profile_randmatmul(int n)")
    if product.count("myrand(n*n)") != 2:
        raise ValueError("expected two stock input generators")
    calls = iter(("profile_myrand(n*n, 1)", "profile_myrand(n*n, 5)"))
    product = re.sub(r"myrand\(n\*n\)", lambda _: next(calls), product)
    begin = "    cblas_dgemm("
    dgemm = begin + product.split(begin, 1)[1].split(";", 1)[0] + ";"
    product = replace(product, "    double *C", "    marks[9] = now();\n    double *C")
    product = replace(product, dgemm, """    marks[10] = now();
    if (!C) fail("result allocation failed");
    marks[11] = now();
    matrix_dgemm(n, A, B, C);
    marks[12] = now();""")
    (out / "stock-traced.h").write_text(
        "static void matrix_dgemm(int n, const double *A, const double *B, double *C) {\n"
        f"{dgemm}\n}}\n\n{rand}\n}}\n\n{product}\n}}\n"
    )

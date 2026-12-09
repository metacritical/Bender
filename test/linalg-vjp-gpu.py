#!/usr/bin/env python3
"""AI-authored untimed Metal/MPS VJP checks against independent references."""
import math
import os
from fractions import Fraction
from pathlib import Path
import re
import struct
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "bench/micro/extended"))
from qualification_runtime import build_image, regression_cli, run

DEVICES = ("metal", "mps")
EMPTY = ((0, 3, 4), (2, 3, 0), (2, 0, 4), (0, 0, 4),
         (2, 0, 0), (0, 3, 0), (0, 0, 0), (2, 3, 4))
SHAPES = ((3, 4, 5, 11), (1, 19, 3, 17), (17, 5, 7, 23), (7, 31, 9, 31))


def require(ok, message):
    if not ok:
        raise ValueError(message)


def dots(a, b):
    columns = list(zip(*b))
    return [[x*y for x, y in zip(row, col)] for row in a for col in columns]


def values(line):
    require(line is not None, "missing tensor readback")
    result = [float.fromhex(v) for v in line.split()]
    require(all(math.isfinite(v) for v in result), "nonfinite GPU result")
    return result


def flatten(a):
    return [v for row in a for v in row]


def view_cases(dev, read):
    for shared in (False, True):
        for seed in range(4):
            route = "2 0" if dev == "metal" else "0 2"
            label = f"{dev} {'alias' if shared else 'distinct'} {seed} {route}"
            require(read() == label, f"unexpected view label, expected {label}")
            def cell(i, s):
                return (7*i + 11*(i//13) + s) % 23 - 11
            a = [[cell(17+32*i+3*j, seed) for j in range(4)] for i in range(3)]
            b = [[cell(34+2*i+32*j, seed+(0 if shared else 3)) for j in range(5)] for i in range(4)]
            g = [[cell(49+32*i+3*j, seed+(0 if shared else 6)) for j in range(5)] for i in range(3)]
            require(values(read()) == list(map(sum, dots(g, list(zip(*b))))), f"{label}: dA")
            require(values(read()) == list(map(sum, dots(list(zip(*a)), g))), f"{label}: dB")
    return 8


def f32(value):
    return struct.unpack(">f", struct.pack(">f", float(value)))[0]


def input_matrix(m, n, seed):
    def elem(i):
        v = Fraction(8*((47*i + 31*(i//7) + seed) % 103 - 51) + 1, 424)
        return Fraction.from_float(f32(v))
    return [[elem(n*i+j) for j in range(n)] for i in range(m)]


def check_product(actual, terms, label):
    u = Fraction(1, 2**24)
    require(len(actual) == len(terms) and all(f32(x) == x for x in actual), f"{label}: output shape or f32")
    depth = len(terms[0])
    gamma = (2*depth*u) / (1-2*depth*u)
    exact, bounds = list(map(sum, terms)), [gamma*sum(map(abs, row)) for row in terms]
    require(any(f32(v) != v for v in exact), f"{label}: fixture lost inexact dot products")
    errors = [abs(Fraction.from_float(x)-t) for x, t in zip(actual, exact)]
    require(all(e <= b for e, b in zip(errors, bounds)), f"{label}: componentwise f32 bound exceeded")
    return exact, bounds


def fractional_cases(dev, read):
    for m, k, n, seed in SHAPES:
        label = f"{dev} {m} {k} {n} {seed}"
        require(read() == label, f"unexpected fractional label, expected {label}")
        a, b, g = (input_matrix(*s) for s in ((m, k, seed), (k, n, seed+11), (m, n, seed+29)))
        for expected in (a, b, g):
            require(values(read()) == flatten(expected), f"{label}: rounded input bits")
        c, da, db = (values(read()) for _ in range(3))
        check_product(c, dots(a, b), f"{label}: primal")
        aa = check_product(da, dots(g, list(zip(*b))), f"{label}: dA")
        bb = check_product(db, dots(list(zip(*a)), g), f"{label}: dB")
        u = [[Fraction(((i*k+j)*17+5) % 29-14, 16) for j in range(k)] for i in range(m)]
        v = [[Fraction(((i*n+j)*13+7) % 23-11, 16) for j in range(n)] for i in range(k)]
        for direction, forward, y, (ref, bound) in ((u, dots(u, b), da, aa), (v, dots(a, v), db, bb)):
            lhs = sum(x * sum(row) for x, row in zip(flatten(g), forward))
            d = flatten(direction)
            require(lhs == sum(x*z for x, z in zip(d, ref)), f"{label}: adjoint reference")
            rhs = sum(x*Fraction.from_float(z) for x, z in zip(d, y))
            require(abs(lhs-rhs) <= sum(abs(x)*e for x, e in zip(d, bound)), f"{label}: adjoint error")
    return len(SHAPES)


def empty_cases(dev, read):
    for m, k, n in EMPTY:
        counts = ("2 0" if dev == "metal" else "0 2") if m and k and n else "0 0"
        expected = f"{dev} {m} {k} {n} {counts}"
        require(read() == expected, f"unexpected empty case, expected {expected}")
    return len(EMPTY)


def check(bender, native, work, env):
    strict = os.environ.get("REQUIRE_VJP_GPU", "0")
    require(strict in ("0", "1"), "REQUIRE_VJP_GPU must be 0 or 1")
    env["MTL_DEBUG_LAYER"] = "1"
    total = 0
    for name, validate in (("empty", empty_cases), ("views", view_cases), ("fractional", fractional_cases)):
        source = HERE / f"fixtures/linalg-vjp-gpu-{name}.ben"
        image = work / (name + ".img")
        build_image(bender, source, image, work, env, native)
        statuses = []
        for mode, argv in (("VM", [bender, "--no-jit", source]), ("AOT", [image])):
            result = run(argv, work, env)
            label = f"{name} {mode}"
            require(result.returncode == 0, f"{label}: {result.stderr.decode(errors='replace')[-1500:]}")
            require(not result.stderr or re.fullmatch(rb"[^\n]*Metal API Validation Enabled\n", result.stderr),
                    f"{label}: unexpected stderr: {result.stderr[:700]!r}")
            lines = iter(result.stdout.decode().splitlines())
            read = lambda: next(lines, None)
            active = []
            for dev in DEVICES:
                header = read()
                if header is not None and header.startswith(f"SKIP {dev}: "):
                    require(strict == "0", f"{label}: required backend unavailable: {header}")
                    print(f"{label}: {header}")
                else:
                    require(header == f"RUN {dev}", f"{label}: expected capability marker for {dev}")
                    total += validate(dev, read)
                    active.append(dev)
            require(read() is None, f"{label}: trailing output")
            statuses.append(active)
        require(statuses[0] == statuses[1], f"{name}: VM and AOT backend availability differs")
    if total:
        print(f"GPU VJP ({'native' if native else 'plain'} AOT): {total} backend cases checked")
    else:
        print("GPU VJP: SKIP (no backend cases checked)")


if __name__ == "__main__":
    raise SystemExit(regression_cli(__doc__, check))

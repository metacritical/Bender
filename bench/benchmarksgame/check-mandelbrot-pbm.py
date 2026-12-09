#!/usr/bin/env python3
"""AI-authored, untimed PBM check for stock and an isolated capacity variant."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
WIDTHS = (*range(1, 97), 127, 128, 129, 200)
STOCK = "(+ 32 (* n (+ 1 (/ n LINE-BYTES-ALIGN))))"
VARIANT = "(+ 32 (* n (div (+ n (- LINE-BYTES-ALIGN 1)) LINE-BYTES-ALIGN)))"


def pbm_reference(width):
    """Build P4 bytes using separate binary64 operations and post-update escape."""
    pitch = (width + 7) // 8
    rows = bytearray(width * pitch)
    real = [(2.0 * x) / width - 1.5 for x in range(width)]
    for y in range(width):
        ci = (2.0 * y) / width - 1.0
        for x, cr in enumerate(real):
            zr = zi = 0.0
            for _ in range(50):
                zr, zi = (zr * zr - zi * zi) + cr, 2.0 * (zr * zi) + ci
                if zr * zr + zi * zi > 4.0:
                    break
            else:
                rows[y * pitch + x // 8] |= 0x80 >> (x % 8)
    return f"P4\n{width} {width}\n".encode("ascii") + rows


def run(argv, work, env, timeout=60):
    return subprocess.run(
        argv, cwd=work, env=env, stdin=subprocess.DEVNULL,
        capture_output=True, timeout=timeout, check=False,
    )


def build_image(bender, source, image, work, env, native):
    flags = ["--native", "--no-auto-pgo"] if native else []
    result = run([bender, "--aot", source, "--no-jit", *flags, "-o", image],
                 work, env, timeout=240)
    if result.returncode or not image.is_file():
        details = (result.stderr + result.stdout).decode(errors="replace")
        raise ValueError(f"AOT build failed for {source.name}:\n{details[-3000:]}")


def check_pbm(width, output, expected, label):
    header = f"P4\n{width} {width}\n".encode("ascii")
    pitch = (width + 7) // 8
    if not output.startswith(header) or len(output) != len(header) + width * pitch:
        raise ValueError(f"{label}: wrong P4 header or payload size")
    mask = (1 << (8 * pitch - width)) - 1
    if any(value & mask for value in output[len(header) + pitch - 1::pitch]):
        raise ValueError(f"{label}: nonzero row padding")
    if output != expected:
        offset = next(i for i, (a, b) in enumerate(zip(output, expected)) if a != b)
        raise ValueError(f"{label}: first PBM mismatch at byte {offset}")


def check_refusal(result, width, label):
    # Positive bounded widths off the stock 4-pixel alignment have a fractional
    # initial capacity (32 + width + width²/8); reject before writing PBM data.
    message = re.search(
        rb"^error: bad slot #0, expected 32 bit signed integer, got ([0-9.]+)\n"
        rb"[ ]+in buffer/new\b", result.stderr, re.MULTILINE,
    )
    capacity = 32 + width + width * width / 8
    if (result.returncode != 1 or result.stdout or not message
            or float(message[1]) != capacity):
        details = result.stderr.decode(errors="replace")[:500]
        raise ValueError(f"{label}: expected buffer/new to reject {capacity}: {details}")


def check(bender, native, work):
    stock = HERE / "mandelbrot.ben"
    text = stock.read_text(encoding="utf-8")
    if text.count(STOCK) != 1:
        raise ValueError("stock capacity expression changed; review this variant and its rejection checks")
    variant = work / "integer-capacity.ben"
    variant.write_text(text.replace(STOCK, VARIANT), encoding="utf-8")

    env = {k: v for k, v in os.environ.items() if not k.startswith("BENDER_")}
    env.update(LC_ALL="C", BENDER_JIT="off", BENDER_LANES="0", BENDER_NO_PROFILE="1",
               BENDER_TOOLS=str(ROOT / "tools"), BENDER_AOT_TEST_ROOT=str(work / "aot"))
    (work / "aot").mkdir()
    for name in ("HOME", "XDG_CACHE_HOME", "TMPDIR"):
        path = work / name.lower()
        path.mkdir()
        env[name] = str(path)
    stock_image = work / "stock.img"
    variant_image = work / "variant.img"
    build_image(bender, stock, stock_image, ROOT, env, native)
    build_image(bender, variant, variant_image, ROOT, env, native)

    # Guard the independent reference against the checked-in 200px oracle.
    canonical = (HERE / "expected/mandelbrot.200.out").read_bytes()
    exact = refusals = 0
    for width in WIDTHS:
        expected = pbm_reference(width)
        if width == 200 and expected != canonical:
            raise ValueError("independent PBM reference disagrees with checked-in oracle at width 200")
        for kind, cmd in (("variant VM", [bender, "--no-jit", variant]),
                          ("variant AOT", [variant_image]), ("stock AOT", [stock_image])):
            label = f"{kind}, width {width}"
            result = run([*cmd, str(width)], work, env)
            if kind == "stock AOT" and width % 4:
                check_refusal(result, width, label)
                refusals += 1
            else:
                if result.returncode:
                    details = result.stderr.decode(errors="replace")[:500]
                    raise ValueError(f"{label}: exit {result.returncode}: {details}")
                check_pbm(width, result.stdout, expected, label)
                exact += 1
    print(f"Mandelbrot PBM ({'native' if native else 'plain'} AOT): "
          f"{len(WIDTHS)} widths, {exact} exact outputs, {refusals} expected stock rejections")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bender", type=Path, default=ROOT / "build/bender",
                        help="built Bender CLI (default: this checkout's build/bender)")
    parser.add_argument("--native", action="store_true", help="build AOT images with --native")
    args = parser.parse_args()
    if not args.bender.is_file() or not os.access(args.bender, os.X_OK):
        parser.error(f"Bender executable not found: {args.bender}; build this checkout first")
    try:
        with tempfile.TemporaryDirectory(prefix="bender-pbm-") as work:
            check(args.bender.resolve(), args.native, Path(work).resolve())
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        print(f"Mandelbrot PBM check failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

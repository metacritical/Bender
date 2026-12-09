#!/usr/bin/env python3
"""AI-authored binary SHA-256 padding regression for stock and literal masks."""
from hashlib import sha256
import os
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from qualification_runtime import build_image, check_output, regression_cli, replace_once, run

LENGTHS = (0, 1, 7, 8, 31, 32, 53, 54, 55, 56, 57, 62, 63, 64, 65, 66,
           117, 118, 119, 120, 121, 127, 128, 129, 183, 184, 191, 192, 193,
           255, 256, 257, 511, 512, 513, 1015, 1016, 1023, 1024, 1025,
           8183, 8184, 8191, 8192, 8193)
PATTERNS = (bytes(range(256)), b"\0", b"\xff", b"\x80\0\xff\x01\x7f\x10\n\r")
DRIVER = r'''
# AI-authored driver: stdin is an ordered list of filenames, not message data.
(var line (file/read stdin :line))
(while line
  (def raw (slurp (string/trim line)))
  (print (length raw) " " (sha256-hex raw))
  (set line (file/read stdin :line)))
(os/exit 0)
'''
EXPECTED_OPERATIONS = [
    ("rotr", "w15", "7"), ("rotr", "w15", "18"), ("lsr", "w15", "3"),
    ("rotr", "w2", "17"), ("rotr", "w2", "19"), ("lsr", "w2", "10"),
    ("rotr", "e", "6"), ("rotr", "e", "11"), ("rotr", "e", "25"),
    ("rotr", "a", "2"), ("rotr", "a", "13"), ("rotr", "a", "22"),
]


def literal_variant(core):
    start = core.index("(defn process-block")
    stop = core.index("(def hex-digits", start)
    block = core[start:stop]
    pattern = r"\((rotr|lsr) (\w+) (\d+)\)"
    if re.findall(pattern, block) != EXPECTED_OPERATIONS:
        raise ValueError("SHA block source changed; review literal-mask variant")

    def substitute(match):
        op, val, places = match.groups()
        n = int(places)
        shr = f"(band (brshift {val} {n}) {(1 << (32 - n)) - 1})"
        return shr if op == "lsr" else f"(bor {shr} (blshift {val} {32-n}))"

    return replace_once(core, block, re.sub(pattern, substitute, block))


def messages():
    for idx, pattern in enumerate(PATTERNS):
        for length in LENGTHS:
            if idx == 0 or length:
                repeats = (length + len(pattern) - 1) // len(pattern)
                yield (pattern * repeats)[:length]
    yield b"abc"


def check(bender, native, work, env):
    stock = (HERE / "bender/sha256.ben").read_text(encoding="utf-8")
    prefix = "(defn main [&]"
    if stock.count(prefix) != 1:
        raise ValueError("SHA driver anchor changed")
    core = stock.split(prefix, 1)[0]
    payloads = list(messages())
    digests = [sha256(data).hexdigest() for data in payloads]
    if (len(payloads) != 178
            or digests[0] != "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
            or digests[-1] != "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"):
        raise ValueError("SHA fixture/oracle anchor drift")
    inputs = []
    for i, data in enumerate(payloads):
        name = f"msg-{i}.bin"
        (work / name).write_bytes(data)
        inputs.append(name + "\n")
    args = "".join(inputs).encode("ascii")
    expected = "".join(f"{len(v)} {d}\n" for v, d in zip(payloads, digests)).encode("ascii")
    routes = os.environ.get("SHA_ROUTE_PROBE", "0")
    if routes not in ("0", "1") or (routes == "1" and not native):
        raise ValueError("SHA_ROUTE_PROBE must be 0 or 1 and requires --native when set")
    blocks = sum((len(msg) + 72) // 64 for msg in payloads)
    if blocks != 3330:
        raise ValueError("SHA padded block count changed")
    probes = 0
    for literal, body in ((False, core), (True, literal_variant(core))):
        arm = "literal-masks" if literal else "stock"
        source = work / (arm + ".ben")
        image = source.with_suffix(".img")
        source.write_text(body + DRIVER, encoding="utf-8")
        build_image(bender, source, image, work, env, native)
        for mode, cmd in (("VM", [bender, "--no-jit", source]), ("AOT", [image])):
            check_output(run(cmd, work, env, input_bytes=args), expected, f"SHA {arm} {mode}")
        if routes == "1":
            from route_probe import check_routes
            probes += check_routes(bender, source, work, env, literal, args, expected, blocks)
    print(f"SHA-256 ({'native' if native else 'plain'} AOT): {len(payloads)*4} exact digests and lengths")
    if probes:
        print(f"SHA probe: {probes} validated route and budget relinks; {probes*len(payloads)} exact digest rows")


if __name__ == "__main__":
    raise SystemExit(regression_cli(__doc__, check))

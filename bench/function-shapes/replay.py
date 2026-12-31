"""Byte-compare all nine applications and witness three slower paths. AI-authored by OpenAI GPT-6.2 Astra."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

from capture import ENV, GAMES, run


def replay(root, out):
    out.mkdir(parents=True)
    results = {}
    for game in ("fasta", *(g for g in GAMES if g != "fasta")):
        dst = root / game
        n = {"fasta": 1000, "fannkuch": 7, "mandelbrot": 36, "nbody": 100,
             "spectralnorm": 50, "binary-trees": 7}.get(game)
        args = [str(n)] if n else []
        data = b"" if n else (out / "fasta.out").read_bytes()
        commands = {"bender": [dst / "image", *args], "c": [dst / "c-peer", *args]}
        for arm in ("sbcl", "sbcl-best"):
            commands[arm] = ["sbcl", "--noinform", "--no-sysinit", "--no-userinit", "--non-interactive",
                             "--load", dst / (arm + ".fasl"), "--eval", "(game-main " + " ".join(args) + ")"]
        outputs = {}
        for arm, cmd in commands.items():
            p = subprocess.run(cmd, input=data, cwd=out, env=ENV, capture_output=True, timeout=90, check=True)
            outputs[arm] = p.stdout
        if len(set(outputs.values())) != 1:
            raise ValueError(f"{game}: outputs differ: " + str({k: v[:90] for k, v in outputs.items()}))
        (out / (game + ".out")).write_bytes(outputs["bender"])
        results[game] = dict(args=args, size=len(outputs["bender"]),
                             sha256=hashlib.sha256(outputs["bender"]).hexdigest())
    (out / "outputs.json").write_text(json.dumps(results, indent=2) + "\n")
    # Bender stops at a real region entry. For C stop after launch at an
    # instruction in the source loop; a breakpoint at main would prove only startup.
    for game, bender_body, c_body, op in [
            ("fasta", "nx_8", "randomseq", r"msub\s+w"),
            ("k-nucleotide", "nx_2", "count", r"ldrb\s+w"),
            ("fannkuch", "nx_wpo_unboxed_1", "main", r"ldr\s+w\d+, \[x\d+, x\d+, lsl #2\]\n[^\n]*\bldr\s+w")]:
        dst = root / game
        stdin = f"-i '{out / 'fasta.out'}'" if game == "k-nucleotide" else ""
        args = " ".join(results[game]["args"])
        for arm, exe, body in [("bender", "image", bender_body), ("c", "c-peer", c_body)]:
            cmds = ["lldb", "--batch", "-o", "settings set platform.plugin.darwin.ignored-exceptions EXC_BAD_ACCESS",
                    "-o", "process handle SIGBUS SIGSEGV -p true -s false -n false",
                    "-o", "breakpoint set -n " + body, "-o", f"process launch {stdin} -o /dev/null -- {args}"]
            if arm == "c":
                listing = (dst / "c-asm.log").read_text().split(f"<_{body}>:\n")[1].split("\n\n")[0]
                sites = re.findall(r"^([0-9a-f]+):\s+" + op, listing, re.M)
                if not sites:
                    raise ValueError(f"{game}: inspect the new C instruction layout")
                cmds.extend(["-o", "breakpoint disable 1"])
                for address in sites:
                    cmds.extend(["-o", "breakpoint set -a 0x" + address])
                cmds += ["-o", "continue"]
            trace = run(out, game + "-" + arm, [*cmds, "-o", "disassemble -p -c 5", "-o", "bt 4", dst / exe])
            assert re.search(r"stop reason = breakpoint " + (r"(?!1\.)" if arm == "c" else "") + r"\d+\.", trace)
    print("Nine byte-identical four-way replays; six linked breakpoint witnesses.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    replay(args.corpus.resolve(), args.out.resolve())

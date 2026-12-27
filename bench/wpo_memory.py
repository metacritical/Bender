"""AI-authored serial comparison of the two Phase 8.5 compiler changes."""
import argparse
from pathlib import Path
import shutil
import subprocess

from wpo_compile import measure


def compare(source, out, repeats, baseline="4348619c3", gc_pair=False):
    out.mkdir(parents=True)
    variants = ["base", "gc"] if gc_pair else ["base", "cfa", "dom", "both"]
    for variant in variants:
        tools = out / variant / "tools"
        shutil.copytree("tools", tools)
        (tools.parent / "src").symlink_to(Path("src").resolve(), target_is_directory=True)
        runtime = tools.parent / "build"
        runtime.mkdir()
        for item in Path("build").iterdir():
            if item.is_file() and item.suffix in (".h", ".a"):
                shutil.copy2(item, runtime)
        for name, enabled in [("sa-cfa", "cfa"), ("native-tvec-cfg", "dom")]:
            if not gc_pair and variant not in (enabled, "both"):
                data = subprocess.check_output(["git", "show", f"{baseline}:tools/{name}.ben"])
                (tools / f"{name}.ben").write_bytes(data)
    (out / "baseline.txt").write_bytes(subprocess.check_output(["git", "rev-parse", "--verify",
                                                               f"{baseline}^{{commit}}"]))
    for trial in range(repeats):
        for variant in variants[::1 if trial % 2 == 0 else -1]:
            dest = out / variant / str(trial)
            measure(Path("build/bender"), source, dest, dest.parent / "tools", variant == "gc")
            stages = (dest / "stages.tsv").read_text().splitlines()
            if any(line.startswith("pre-cc-gc\t") for line in stages) != (variant == "gc"):
                raise RuntimeError("unexpected pre-cc-gc selection")
            subprocess.run(["diff", "-qr", out / "base/0/app-native", dest / "app-native"],
                           check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--repeats", type=int, default=2)
    parser.add_argument("--gc-pair", action="store_true", help="compare current tools with pre-CC GC off/on")
    parser.add_argument("--baseline", choices=["4348619c3", "3ae15906d"], default="4348619c3",
                        help="4348619c3 compares speed changes; 3ae15906d isolates storage changes")
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("--repeats must be positive")
    compare(args.source, args.out, args.repeats, "HEAD" if args.gc_pair else args.baseline, args.gc_pair)

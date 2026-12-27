"""AI-authored serial comparison of the two Phase 8.5 compiler changes."""
import argparse
from pathlib import Path
import shutil
import subprocess

from wpo_compile import measure


def compare(source, out, repeats):
    out.mkdir(parents=True)
    variants = ["base", "cfa", "dom", "both"]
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
            if variant not in (enabled, "both"):
                data = subprocess.check_output(["git", "show", f"4348619c3:tools/{name}.ben"])
                (tools / f"{name}.ben").write_bytes(data)
    for trial in range(repeats):
        for variant in variants[::1 if trial % 2 == 0 else -1]:
            dest = out / variant / str(trial)
            measure(Path("build/bender"), source, dest, dest.parent / "tools")
            subprocess.run(["diff", "-qr", out / "base/0/app-native", dest / "app-native"],
                           check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--repeats", type=int, default=2)
    args = parser.parse_args()
    compare(args.source, args.out, args.repeats)

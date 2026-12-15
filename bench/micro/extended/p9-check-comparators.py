"""AI-authored check-size SBCL comparator and local Stalin prerequisite probe."""

import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

from suite import verify

EXT = Path(__file__).resolve().parent
ROOT = EXT.parents[2]
sys.path.insert(0, str(ROOT / "bench"))
from panel_scope import SERIAL, extended_panel  # noqa: E402

STOCK_DISPATCH = '(write-line (if (member :sb-thread *features*) (write-to-string (get-thread-count)) "serial"))'


def run(argv, cwd, env):
    result = subprocess.run(argv, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                            capture_output=True, timeout=60)
    if result.returncode != 0:
        diagnostic = (result.stderr or result.stdout).decode(errors="replace").strip()
        raise ValueError(f"{Path(argv[0]).name} exited {result.returncode}: {diagnostic[-1200:]}")
    return result.stdout


def stalin_candidates(explicit):
    if explicit:
        return [explicit.absolute()]
    candidates = [shutil.which(name) for name in ("stalin", "stalin-scheme")]
    candidates.extend(prefix / "stalin" for prefix in (
        Path("/opt/homebrew/bin"), Path("/usr/local/bin"), Path("/opt/local/bin"),
        Path("/usr/local/stalin/bin"), Path.home() / ".local/bin",
        Path.home() / "Development/Projects/stalin",
    ))
    return list(dict.fromkeys(Path(path).absolute() for path in candidates if path and Path(path).exists()))


def check_stalin(explicit, work, env):
    candidates = stalin_candidates(explicit)
    if not candidates:
        print("Stalin Scheme: unavailable (no installed candidate found)")
        return True
    usable = False
    for i, candidate in enumerate(candidates):
        scratch = work / f"stalin-{i}"
        scratch.mkdir()
        try:
            version = run([candidate, "-version"], scratch, env).decode().strip()
            (scratch / "smoke.sc").write_text("(display (+ 19 23))\n(newline)\n", encoding="ascii")
            run([candidate, "smoke"], scratch, env)
            if run([scratch / "smoke"], scratch, env) != b"42\n":
                raise ValueError("Scheme smoke output did not match 42")
        except (OSError, ValueError, subprocess.TimeoutExpired) as err:
            print(f"Stalin Scheme: failed ({candidate}: {err})")
        else:
            print(f"Stalin Scheme: available ({candidate}; {version or 'version stdout empty'}; compile/run PASS)")
            usable = True
    return usable


def check_sbcl_row(sbcl, manifest, entry, arm, policy, work, env):
    benchmark = entry["benchmark"]
    variant = arm == SERIAL
    scratch = work / f"{benchmark}-{arm}"
    scratch.mkdir()
    paths = {"out": scratch, "bin": scratch / "app", "ext": EXT, "src": EXT / entry["src_dir"]}
    paths["srcs"] = entry["srcs"].format(**paths)
    spec = manifest["benchmarks"][benchmark]
    args = spec["check"]
    comparator = entry.get("check_override") or spec["cmp"]
    label = f"{benchmark}/{arm}"
    if not variant and not entry["single_thread"]:
        label += " (threaded; excluded from single-thread panel)"
    try:
        for template in entry["build"]:
            tool, *flags = shlex.split(template)
            if tool != "sbcl":
                raise ValueError(f"unexpected manifest build tool {tool}")
            command = [sbcl, *(flag.format(**paths) for flag in flags)]
            index = command.index("--noinform") + 1
            command[index:index] = ["--no-sysinit", "--no-userinit"]
            if variant:
                index = command.index("--load")
                source = command[index + 1].replace("\\", "\\\\").replace('"', '\\"')
                serial_load = f'(let ((*features* (remove :sb-thread *features*))) (load "{source}"))'
                command[index:index + 2] = ["--eval", serial_load]
            run(command, scratch, env)
        if not os.access(paths["bin"], os.X_OK):
            raise ValueError("manifest build emitted no executable")

        # Stock spectral norm uses sysconf(84) as a worker count. A count
        # outside [1,N] makes its LOOP step nonpositive. Do not run that loop.
        if benchmark == "spectral-norm" and not variant:
            launch = command[:command.index("--load") + 2]
            count = run([*launch, "--eval", STOCK_DISPATCH], scratch, env).decode().strip()
            if count != "serial" and not 1 <= int(count) <= int(args[0]):
                print(f"{label}: BLOCKED after successful build (sysconf(84)={count}; invalid step for N={args[0]})")
                return True

        argv = []
        for token in shlex.split(entry["run"]):
            if token == "{args}":
                argv.extend(args)
            else:
                argv.append(token.format(**paths))
        stdout = run(argv, Path(entry["cwd"].format(**paths)), env)
        if comparator not in ("exact", "numeric", "md5-lines"):
            raise ValueError(f"unsupported comparator {comparator}")
        if not verify(manifest, entry, "check", stdout.decode("utf-8")):
            raise ValueError(f"stdout does not match {spec['expected']['check']} ({comparator}): {stdout[:120]!r}")
    except (OSError, ValueError, subprocess.TimeoutExpired) as err:
        print(f"{label}: FAIL ({err})")
        return False
    print(f"{label}: PASS (check {' '.join(args)}; {comparator}; work policy: {policy})")
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stalin", type=Path, help="probe a specific existing Stalin executable")
    opts = parser.parse_args()
    try:
        reviewed = extended_panel(ROOT)["rows"]
        manifest = json.loads((EXT / "manifest.json").read_bytes())
        entries = [entry for entry in manifest["entries"] if entry["lang"] == "sbcl"]
        if sorted(entry["benchmark"] for entry in entries) != sorted(reviewed):
            raise ValueError("expected exactly one stock SBCL entry per reviewed extended row")
        env = {**os.environ, **manifest["run_policy"]["single_thread_env"], "LC_ALL": "C"}
        with tempfile.TemporaryDirectory(prefix="p9-comparators-") as temporary:
            work = Path(temporary)
            stalin_ok = check_stalin(opts.stalin, work, env)
            sbcl = shutil.which(os.environ.get("SBCL", "sbcl"))
            if sbcl is None:
                raise ValueError("SBCL unavailable; provide it via PATH or SBCL")
            sbcl = Path(sbcl).absolute()
            print(f"{run([sbcl, '--version'], work, env).decode().strip()} ({sbcl})")
            passed = []
            for entry in entries:
                review = reviewed[entry["benchmark"]]["comparators"]
                for arm in ("sbcl", SERIAL):
                    if arm in review:
                        passed.append(check_sbcl_row(sbcl, manifest, entry, arm, review[arm]["classification"],
                                                     work, {**env, **entry["env"]}))
        return 0 if stalin_ok and all(passed) else 1
    except (KeyError, OSError, ValueError, subprocess.TimeoutExpired) as err:
        print(f"p9-check-comparators: {err}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())

"""AI-authored serial Stage 1 integration checks for a disposable macOS ARM64 checkout."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import time


ROOT = Path(__file__).resolve().parents[1]


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path, help="new output directory outside checkout")
    parser.add_argument("--golden-base", help="compare directly with this revision, without the FP patch")
    parser.add_argument("--jit", action="store_true", help="qualify the opt-in loop JIT instead of production")
    args = parser.parse_args()
    out = args.out.resolve()
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        parser.error("requires Apple Silicon with Apple Clang and Rosetta")
    if out == ROOT or ROOT in out.parents or out.exists() or git("status", "--porcelain"):
        parser.error("use a clean checkout and a fresh external directory")
    revision = git("rev-parse", "HEAD")
    short = git("log", "-1", "--format=%h")
    golden = git("rev-parse", "--verify", (args.golden_base or "cfd899cfe") + "^{commit}")
    out.mkdir(parents=True)
    (out / "aot").mkdir()
    (out / "cache").mkdir()
    # Make exports command-line assignments into the recipe environment.
    # ARGS belongs to this driver; a second make would otherwise pass
    # --jit and the qualification output directory to individual runners.
    env = {k: v for k, v in os.environ.items()
           if k not in ("ARGS", "MAKEFLAGS", "MFLAGS", "MAKEOVERRIDES", "GNUMAKEFLAGS",
                        "DIRECT_JIT_LOOPS", "NATIVE_COMMIT_PROBE", "NATIVE_EXECUTORS")
           and not k.startswith(("BENDER_", "JANET_", "WPO_"))}
    env.update(XDG_CACHE_HOME=str(out / "cache"), BENDER_AOT_TEST_ROOT=str(out / "aot"))
    commands = {}
    make = ["make", "NATIVE_EXECUTORS=1"]
    if args.jit:
        make.append("DIRECT_JIT_LOOPS=1")

    def run(label, command, **settings):
        log = out / (label + ".log")
        start = time.monotonic()
        print(label, *command, flush=True)
        with log.open("x") as stream:
            result = subprocess.run(command, cwd=ROOT, env={**env, **settings}, stdout=stream,
                                    stderr=subprocess.STDOUT)
        seconds = round(time.monotonic() - start, 3)
        commands[label] = dict(argv=command, overrides=settings, status=result.returncode, seconds=seconds)
        (out / "commands.json").write_text(json.dumps(commands, indent=2) + "\n")
        print(label, result.returncode, seconds, "s", flush=True)
        if result.returncode:
            print(log.read_text(errors="replace")[-1600:], flush=True)
        return result

    run("clean", [*make, "clean"]).check_returncode()
    if (ROOT / "build").exists():
        raise RuntimeError("incomplete cleanup")
    run("build", [*make, "-j6", "all"]).check_returncode()

    def identity():
        version = subprocess.check_output(["build/bender", "-v"], cwd=ROOT, env=env, text=True).strip()
        if (not version.endswith("-" + short) or git("rev-parse", "HEAD") != revision
                or git("status", "--porcelain")):
            raise RuntimeError("source revision changed, dirty checkout or stale compiler")
        hashes = {name: hashlib.sha256((ROOT / "build" / name).read_bytes()).hexdigest()
                  for name in ("bender", "bender.h", "libbender.a", "libbender-vm.a")}
        return dict(revision=revision, version=version, sha256=hashes, platform=platform.platform())

    before = identity()
    (out / "build.json").write_text(json.dumps(before, indent=2) + "\n")
    if args.jit:
        for target in ("direct-jit-indexed", "direct-jit-capture", "direct-jit-feedback",
                       "direct-jit-vector-update", "direct-jit-copy", "direct-jit-regions", "direct-jit-counted",
                       "direct-jit", "wpo-jit-copy", "wpo-jit-report", "build-profiles",
                       "install-aot", "lane-jit-teardown"):
            run(target, [*make, "-s", "test-" + target])
    else:
        for suite in ("wpo-spec", "native-typed-arrays"):
            run(suite, ["build/bender", "--no-jit", f"test/suite-{suite}.ben"])
        groups = {
            "length": "native-length wpo-early-native wpo-early-live wpo-early-tier "
                      "wpo-unboxed-length wpo-length-write wpo-shared-arrays wpo-unboxed",
            "storage": "wpo-spec wpo-spec-names wpo-s32-flow wpo-f64-flow wpo-table-reuse wpo-bounds "
                       "wpo-vector-index wpo-vector-variants wpo-vector-reuse wpo-induction "
                       "wpo-nested-induction wpo-array-induction wpo-range-decode wpo-array-reuse "
                       "wpo-array-transfer build-profiles wpo-loop-parity native-tvec",
            "docs": "feature-headers bender-doc install-aot aot-clj build-libraries",
            "feedback": "wpo-notes wpo-feedback wpo-profile-v2 wpo-read-feedback wpo-inline-feedback "
                        "wpo-pgo-cycle wpo-jit-report",
            "native": "native-call-resume native-entry-cost native-captured-state native-frame-v2 "
                      "native-registry-matching native-registry-hint-vm native-registry-hint "
                      "native-registry-concurrent native-registry-overflow wpo-aot-forward",
            "machine": "wpo-machine-c wpo-aot-machine wpo-machine-strips wpo-global-call wpo-loop-array "
                       "wpo-aot-arm64 wpo-physical-arm64 wpo-physical-rosetta",
        }
        for label, targets in groups.items():
            run(label, [*make, "-s", "-k", *("test-" + t for t in targets.split())])
        run("game", [*make, "-s", "test-game-knucleotide", "GAME_KNUCLEOTIDE_AOT_FLAGS=--native"],
            KNUCLEOTIDE_TABLE_REUSE="1")
        run("golden", [*make, "-s", "test-callgraph-golden", "CALLGRAPH_GOLDEN_BASE=" + golden,
                       "CALLGRAPH_GOLDEN_FP_FIX=" + ("0" if args.golden_base else "1")])
        run("full", [*make, "-j6", "-k", "test"])
    if before != identity():
        raise RuntimeError("runtime artifacts changed during qualification")
    failed = [name for name, item in commands.items() if item["status"]]
    if failed:
        raise SystemExit(f"{revision}: failed {failed}, see {out}")
    print("PASS", revision, out)


if __name__ == "__main__":
    main()

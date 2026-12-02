"""AI-authored macOS scratch experiment: reuse the run-to-completion scheduler frame."""
import argparse
import itertools
import json
import os
from pathlib import Path
import runpy
import statistics
import subprocess
import time

pi = runpy.run_path(str(Path(__file__).with_name("run.py")))
REPO = pi["REPO"]


def once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"scheduler site changed: {old}")
    return source.replace(old, new)


def fuse(source, bounded=False, isolated=False, same_sections=False):
    start = "BenderFiber *bender_loop1(void) {\n"
    first = source.index(start)
    last = source.index("/* Expire due deadlines and sample ready I/O once", first)
    ordinary = source[first:last]
    source = once(source, start, """
static int pi_fuse_turn;
__attribute__((constructor)) static void pi_select_turn(void) {
    pi_fuse_turn = getenv("PI_FUSE_TURN") != NULL;
}
#ifdef PI_COUNT_TURNS
static uint64_t pi_turn_restarts;
__attribute__((destructor)) static void pi_dump_turns(void) {
    fprintf(stderr, "turn-restarts %llu\\n", (unsigned long long)pi_turn_restarts);
}
#endif
static BenderFiber *pi_run_turns(int drive) {
    int uncontested;
pi_next_turn:
    uncontested = 0;
""")
    schedule = "bender_schedule_signal(task.fiber, bender_wrap_nil(), BENDER_SIGNAL_OK);"
    source = once(source, schedule, "uncontested = bender_vm.spawn.head == bender_vm.spawn.tail;\n            " + schedule)
    end = "/* No fiber was interrupted */\n    return NULL;\n}"
    # After (not instead of) the normal poll epilogue and driver liveness
    # check. Re-enter the complete turn, including its top-of-turn work.
    source = once(source, end, """if (drive && uncontested && !bender_loop_done()) {
#ifdef PI_COUNT_TURNS
        ++pi_turn_restarts;
#endif
        goto pi_next_turn;
    }
    """ + end + "\nBenderFiber *bender_loop1(void) { return pi_run_turns(0); }")
    if bounded:
        source = once(source, 'pi_fuse_turn = getenv("PI_FUSE_TURN") != NULL;',
                      'const char *v = getenv("PI_FUSE_TURN"); pi_fuse_turn = v && !strcmp(v, "1");')
        source = once(source, "static uint64_t pi_turn_restarts;", "static BENDER_THREAD_LOCAL uint64_t pi_turn_restarts;")
        source = once(source, "if (drive && uncontested && !bender_loop_done())",
                      "if (drive > 0 && uncontested && bender_vm.spawn.head != bender_vm.spawn.tail && drive--)")
        # The ordinary worker and public drivers still call the one-turn API.
        # Define this entry in the scratch amalgamation before run.c.
        site = "void bender_loop(void) {\n"
        source = once(source, site, """static void pi_root_driver(void) {
    if (!pi_fuse_turn || bender_vm.fiber || bender_vm.stackn || bender_vm.lane_id != 0) {
        bender_loop();
        return;
    }
    while (!bender_loop_done()) {
        BenderFiber *interrupted = pi_run_turns(8);
        if (interrupted) bender_schedule(interrupted, bender_wrap_nil());
    }
}
""" + site)
        source = once(source, "bender_loop();\n    status = bender_fiber_status(fiber);",
                      "pi_root_driver();\n    status = bender_fiber_status(fiber);")
        if isolated:
            # Generate the prototype's second copy from the original scheduler
            # at build time. Preserve the public function's ordinary code and
            # put just the specialized entry and its caller in a new section.
            attr = '__attribute__((noinline,section("__TEXT,__sched_trial,regular,pure_instructions"))) '
            source = once(source, "static BenderFiber *pi_run_turns(int drive) {",
                          ordinary + attr + "static BenderFiber *pi_run_turns(int drive) {")
            source = once(source, "BenderFiber *bender_loop1(void) { return pi_run_turns(0); }", "")
            source = once(source, "static void pi_root_driver(void) {", attr + "static void pi_root_driver(void) {")
            if same_sections:
                # Both the constructor and a new section add a Mach-O
                # section_64 record, displacing even previously linked app
                # code. Read the switch at root entry and append the two new
                # functions to the existing hot section after its old members.
                start = source.index("static int pi_fuse_turn;")
                end = source.index("#ifdef PI_COUNT_TURNS", start)
                source = source[:start] + source[end:]
                head = source.index(attr + "static BenderFiber *pi_run_turns(")
                end = source.index("/* Expire due deadlines and sample ready I/O once", head)
                turns = source[head:end]
                source = source[:head] + source[end:]
                head = source.index(attr + "static void pi_root_driver(")
                end = source.index("void bender_loop(void) {", head)
                root = source[head:end].replace("if (!pi_fuse_turn ||", 'const char *v = getenv("PI_FUSE_TURN");\n'
                                                '    if (!v || strcmp(v, "1") ||')
                source = source[:head] + "static void pi_root_driver(void);\n" + source[end:]
                source += "\n" + (turns + root).replace("__sched_trial,regular", "__text_hot,regular")
        return source
    return once(source, "BenderFiber *interrupted_fiber = bender_loop1();\n        if",
                "BenderFiber *interrupted_fiber = pi_run_turns(pi_fuse_turn);\n        if")


def run(old, root, bounded=False, isolated=False, same_sections=False):
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    original = REPO / "build/c/bender.c"
    src = root / "fused.c"
    src.write_text(fuse(original.read_text(), bounded, isolated, same_sections))
    commands = []
    hashes = {}
    unit = Path(str(old) + "-native/native.c")
    image = Path(str(old) + ".c")
    for name, source in (("previous", original), ("switch", src), ("witness", src)):
        obj, binary = root / (name + ".o"), root / name
        cc = ["cc", "-O2", "-std=c99", "-fvisibility=hidden", "-fPIC", "-DBENDER_NATIVE_EXECUTORS",
              "-Isrc/include", "-Isrc/conf"]
        if name == "witness":
            cc.append("-DPI_COUNT_TURNS")
        for cmd in [cc + ["-c", source, "-o", obj],
                    ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
                     "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", image, unit, obj, "-lm", "-lpthread", "-o", binary]]:
            subprocess.run(cmd, cwd=REPO, check=True)
            commands.append(list(map(str, cmd)))
        hashes[str(binary)] = pi["digest"](binary)
    for path in (original, src, image, unit):
        hashes[str(path)] = pi["digest"](path)
    env = pi["env"]()
    for key in ("PI_PROFILE", "PI_FUSE_TURN"):
        env.pop(key, None)

    def launch(binary, enabled):
        load = os.getloadavg()[0]
        t = time.perf_counter()
        proc = subprocess.run([root / binary], env=dict(env, **({"PI_FUSE_TURN": "1"} if enabled else {})),
                              text=True, capture_output=True, check=True, timeout=30)
        wall = time.perf_counter() - t
        rows = [s.split() for s in proc.stdout.splitlines() if s.startswith("pi ")]
        if len(rows) != 7 or any(v != pi["EXPECTED"] or not 0 < float(ms) < 60000 for _, v, ms in rows):
            raise ValueError(proc.stdout)
        return dict(ms=[float(ms) for _, _, ms in rows], wall_s=wall, load=load), proc.stderr

    witness = {}
    for active in (False, True):
        _, stderr = launch("witness", active)
        count, = [int(l.split()[1]) for l in stderr.splitlines() if l.startswith("turn-restarts ")]
        if (active and count < (175000 if bounded else 200000)) or (not active and count):
            raise ValueError(f"unexpected fused-turn count {count}")
        witness["fuse" if active else "bounce"] = count
    blocks = []
    for order in list(itertools.permutations(("previous", "bounce", "fuse"))) * 2:
        blocks.append({arm: launch("previous" if arm == "previous" else "switch", arm == "fuse")[0]
                       for arm in order})
    receipt = {"authorship": "AI-authored scratch scheduler experiment", "bounded_root": bounded, "isolated": isolated,
               "same_sections": same_sections, "commands": commands,
               "hashes": hashes, "restarts": witness, "blocks": blocks}
    (root / "results.json").write_text(json.dumps(receipt, indent=2) + "\n")
    for arm in blocks[0]:
        print(arm, statistics.median(statistics.median(b[arm]["ms"]) for b in blocks))


def followup(old, root):
    suite = runpy.run_path(str(Path(__file__).resolve().parents[1] / "vm-pgo/run.py"))
    expected = json.loads((Path(__file__).resolve().parents[1] / "aot/results-2026-12-01.json").read_text())["validation"]["vm"]
    out = root / "followup"
    out.mkdir()
    os.environ.pop("PI_PROFILE", None)
    os.environ.pop("PI_FUSE_TURN", None)
    os.environ["OMP_NUM_THREADS"] = "1"
    env = pi["env"]()
    images = {}
    receipt = {"checks": {}, "blocks": [], "links": {}, "hashes": {}}
    for arm, obj in (("previous", "previous.o"), ("candidate", "switch.o")):
        binary = out / arm
        inputs = [Path(str(old) + ".c"), Path(str(old) + "-native/native.c"), root / obj]
        cmd = ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
               "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", *inputs, "-lm", "-lpthread", "-o", binary]
        subprocess.run(cmd, cwd=REPO, check=True)
        receipt["links"][arm] = list(map(str, cmd))
        receipt["hashes"].update({str(f): pi["digest"](f) for f in [binary, *inputs]})
        images[arm] = ["/usr/bin/env", "PI_FUSE_TURN=1", binary] if arm == "candidate" else [binary]
        dest = out / (arm + ".txt")
        text = subprocess.check_output(images[arm], env=dict(env, BENDER_MICRO_CHECK_FILE=str(dest)), text=True)
        rows = [l.split(",")[1:] for l in text.splitlines() if l.startswith("check,")]
        check = dict(values=dict(rows), print_bytes=dest.stat().st_size, print_sha256=pi["digest"](dest))
        if len(rows) != 8 or check != expected:
            raise ValueError(f"incorrect suite result {arm}: {check}")
        receipt["checks"][arm] = check
    pi["panel"](out, {"julia": pi["commands"](old.parent)["julia"], "previous": [root / "previous"],
                      "candidate": ["/usr/bin/env", "PI_FUSE_TURN=1", root / "switch"]})
    receipt["matched"] = json.loads((out / "panel.json").read_text())
    for i in range(8):
        receipt["blocks"].append({k: suite["run_suite"](images[k], "bender", env)
                                  for k in (images if i % 2 == 0 else reversed(images))})
    (out / "suite.json").write_text(json.dumps(receipt, indent=2) + "\n")


def switch_suite(root):
    """Separate same-executable test of a regression seen after relinking."""
    suite = runpy.run_path(str(Path(__file__).resolve().parents[1] / "vm-pgo/run.py"))
    binary = root / "followup/candidate"
    dest = root / "followup/causal.json"
    if dest.exists():
        raise ValueError(f"comparison already exists: {dest}")
    env = dict(pi["env"](), OMP_NUM_THREADS="1")
    env.pop("PI_FUSE_TURN", None)
    blocks = []
    for i in range(8):
        order = ("fuse", "bounce") if i % 2 else ("bounce", "fuse")
        blocks.append({arm: suite["run_suite"]([binary], "bender", dict(env, PI_FUSE_TURN="1") if arm == "fuse" else env)
                       for arm in order})
    dest.write_text(json.dumps(dict(binary_sha256=pi["digest"](binary), blocks=blocks), indent=2) + "\n")


def compare_three(root):
    """Separate rebuilding from selecting the driver, both within each block."""
    suite = runpy.run_path(str(Path(__file__).resolve().parents[1] / "vm-pgo/run.py"))
    folder = root / "followup"
    saved = json.loads((folder / "suite.json").read_text())
    images = {"previous": folder / "previous", "bounce": folder / "candidate", "fuse": folder / "candidate"}
    hashes = {name: pi["digest"](path) for name, path in images.items()}
    if any(hashes[name] != saved["hashes"][str(path)] for name, path in images.items()):
        raise ValueError("suite binary changed since the rebuilt panel")
    out = folder / "three-arm"
    out.mkdir()
    env = dict(pi["env"](), OMP_NUM_THREADS="1")
    env.pop("PI_FUSE_TURN", None)
    env.pop("BENDER_MICRO_CHECK_FILE", None)
    result = dict(authorship="AI-authored three-arm suite comparison", hashes=hashes, blocks=[])
    for order in itertools.permutations(images):
        block = {}
        for name in order:
            e = dict(env, PI_FUSE_TURN="1") if name == "fuse" else env
            block[name] = suite["run_suite"]([images[name]], "bender", e)
        result["blocks"].append(block)
        (out / "partial.json").write_text(json.dumps(result, indent=2) + "\n")
    (out / "partial.json").rename(out / "results.json")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("previous", type=Path, help="retained native pi image with adjacent C sources")
    parser.add_argument("output", type=Path)
    parser.add_argument("--bounded", action="store_true", help="root-only driver with at most eight restarts per call")
    parser.add_argument("--isolated", action="store_true", help="put a generated copy of the bounded driver in a Mach-O section")
    parser.add_argument("--same-sections", action="store_true", help="append the isolated driver to existing hot code without a constructor")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--followup-suite", type=Path,
                        help="use completed screen objects with prebuilt suite image (pi.jl alongside)")
    group.add_argument("--switch-suite", action="store_true", help="run additional same-binary full-suite pairs")
    group.add_argument("--three-arm", action="store_true", help="balance previous, rebuilt-off and rebuilt-on in the same blocks")
    args = parser.parse_args()
    if args.three_arm:
        compare_three(args.output.resolve())
    elif args.switch_suite:
        switch_suite(args.output.resolve())
    elif args.followup_suite:
        followup(args.followup_suite.resolve(), args.output.resolve())
    else:
        run(args.previous.resolve(), args.output.resolve(), args.bounded or args.isolated or args.same_sections,
            args.isolated or args.same_sections, args.same_sections)

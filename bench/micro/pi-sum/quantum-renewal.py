"""AI-authored closed pi fixture: measure physical host returns vs logical quantum yields."""
import argparse
import json
import os
from pathlib import Path
import runpy
import statistics
import subprocess
import time

HERE = Path(__file__).resolve().parent
pi = runpy.run_path(str(HERE / "run.py"))
once = runpy.run_path(str(HERE / "turn-profile.py"))["replace_once"]


def image(src):
    return "typedef struct BenderFiber BenderFiber;\nextern int pi_private_loop_fiber(BenderFiber *);\n" + src.replace(
        "bender_loop_fiber(", "pi_private_loop_fiber(")


def executor(src):
    import re
    pat = r"if \(bender_native_poll_visible\(&nxss_view_, 1\)\) NX_EXIT\((\d+),BENDER_NATIVE_INTERRUPT\);"
    def tag(m):
        latch = m.group(1)
        return ("if (bender_native_poll_visible(&nxss_view_, 1)) { "
                f"pi_due_edge(f,d,d->bytecode+{latch},*nxss_view_.remaining); NX_EXIT({latch},BENDER_NATIVE_INTERRUPT); }}")
    src, n = re.subn(pat, tag, src)
    if n != 1:
        raise ValueError(f"expected one trusted scalar strip, got {n}")
    return "#include <bender.h>\nextern void pi_due_edge(BenderFiber *, BenderFuncDef *, uint32_t *, int32_t);\n" + src


def runtime(src):
    mark = "BenderFiber *bender_loop1(void) {"
    src = once(src, mark, """
static BENDER_THREAD_LOCAL BenderFiber *pi_target, *pi_selected;
static BENDER_THREAD_LOCAL BenderFuncDef *pi_due_def;
static BENDER_THREAD_LOCAL uint32_t *pi_due_pc;
static BENDER_THREAD_LOCAL int pi_enabled;
static int pi_quiet_resume(BenderFiber *f);
#ifdef PI_RENEW_WITNESS
#include "renew-trace.h"
static uint64_t pi_real, pi_virtual, pi_entries, pi_admitted;
__attribute__((destructor)) static void pi_counts(void) {
    fprintf(stderr, "renew-count %llu %llu %llu %llu\\n", (unsigned long long)pi_real,
        (unsigned long long)pi_virtual, (unsigned long long)pi_entries, (unsigned long long)pi_admitted);
}
#endif
""" + mark)
    resume = "BenderSignal sig = bender_continue_signal(task.fiber, task.value, &res, task.sig);"
    if src.count(resume) != 2:
        raise ValueError("expected integrated public and bounded turns")
    # Grant authority only around a real selection by the private root driver.
    src = src.replace(resume, """
#ifdef BENDER_ROOT_TURN_BODY
        pi_selected = task.fiber == pi_target ? pi_target : NULL;
#endif
        """ + resume + """
#ifdef PI_RENEW_WITNESS
        if (task.fiber == pi_target && sig == BENDER_SIGNAL_INTERRUPT) {
            ++pi_real;
            if (getenv("PI_RENEW_TRACE")) pi_trace_park(task.fiber,sig);
        }
#endif
        pi_selected = NULL;
        pi_due_pc = NULL;""")
    entry = "static BenderSignal run_vm(BenderFiber *fiber, Bender in) {"
    src = once(src, entry, entry + "\n#ifdef PI_RENEW_WITNESS\nif (fiber == pi_target) ++pi_entries;\n#endif\n")
    site = "bender_fiber_set_status(fiber, sig);\n        /* Hand control back"
    src = once(src, site, """bender_fiber_set_status(fiber, sig);
#ifdef PI_RENEW_WITNESS
        if (pi_due_pc && sig == BENDER_SIGNAL_INTERRUPT) ++pi_admitted;
#endif
        if (sig == BENDER_SIGNAL_INTERRUPT && pi_quiet_resume(fiber)) continue;
        /* Hand control back""")
    return src + "\n" + (HERE / "quantum-renewal.inc").read_text()


def run(old, out):
    out.mkdir(parents=True, exist_ok=False, mode=0o700)
    # Work from the pinned installed emitter's outputs, independent of other WIP.
    raw = pi["REPO"] / "build/c/bender.c"
    unit = out / "runtime.c"
    unit.write_text(runtime(raw.read_text()))
    (out / "renew-trace.h").write_text((HERE / "scheduler-turn-trace.h").read_text().replace("PI_TRACE_FILE","PI_RENEW_TRACE"))
    img = out / "pi.c"
    exe = out / "executor.c"
    orig_img, orig_exe = Path(str(old) + ".c"), Path(str(old) + "-native/native.c")
    img.write_text(image(orig_img.read_text()))
    exe.write_text(executor(orig_exe.read_text()))
    commands = []
    for name in ("previous","switch","witness"):
        obj = out / (name + ".o")
        cc = ["cc", "-O2", "-std=c99", "-fPIC", "-fvisibility=hidden", "-DBENDER_NATIVE_EXECUTORS",
              "-DBENDER_ROOT_TURN_REUSE", "-Isrc/include", "-Isrc/conf", "-I", out]
        if name == "witness":
            cc.append("-DPI_RENEW_WITNESS")
        base = name == "previous"
        for cmd in (cc + ["-c", raw if base else unit, "-o", obj],
                    ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
                     "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include", orig_img if base else img,
                     orig_exe if base else exe, obj, "-lm", "-lpthread", "-ldl", "-o", out / name]):
            subprocess.run(cmd, cwd=pi["REPO"], check=True)
            commands.append(list(map(str, cmd)))
    env = dict(pi["env"](), BENDER_ROOT_TURN_REUSE="1")
    env.pop("PI_RENEW", None)
    env.pop("PI_PROFILE", None)
    counts = {}
    for name in ("off", "on"):
        p = subprocess.run([out / "witness"], env=dict(env, PI_RENEW=str(int(name == "on"))),
                           capture_output=True, text=True, check=True)
        line, = [l for l in p.stderr.splitlines() if l.startswith("renew-count ")]
        counts[name] = list(map(int,line.split()[1:]))
    print("counts", counts, flush=True)
    if not counts["on"][1] or counts["off"][1] or sum(counts["on"][:2]) != sum(counts["off"][:2]):
        raise ValueError("expected equal logical turns with successful renewals")
    arms = {"julia":pi["commands"](old.parent)["julia"], "previous":[out / "previous"],
            "renew":[ "/usr/bin/env","PI_RENEW=1",out / "switch"]}
    # pi.panel strips BENDER_*; explicitly give all native commands the same driver setting.
    for arm in ("previous","renew"):
        arms[arm] = ["/usr/bin/env","BENDER_ROOT_TURN_REUSE=1",*arms[arm]]
    pi["panel"](out,arms)
    rows = []
    for i in range(12):
        block = {}
        for mode in ([0,1] if i%2==0 else [1,0]):
            t = time.perf_counter()
            p = subprocess.run([out / "switch"],env=dict(env,PI_RENEW=str(mode)),capture_output=True,text=True,check=True)
            wall = time.perf_counter()-t
            vals = [l.split() for l in p.stdout.splitlines() if l.startswith("pi ")]
            assert len(vals)==7 and all(v==pi["EXPECTED"] and 0<float(ms)<60000 for _,v,ms in vals)
            block[str(mode)] = dict(ms=[float(ms) for _,_,ms in vals],wall_s=wall,load=os.getloadavg()[0])
        rows.append(block)
    hashes = {str(p): pi["digest"](p) for p in (raw,unit,orig_img,orig_exe,img,exe,out/"switch",out/"previous",out/"witness")}
    (out / "results.json").write_text(json.dumps(dict(authorship="AI-authored scratch renewal screen",counts=counts,
          commands=commands,hashes=hashes,blocks=rows,matched=json.loads((out/"panel.json").read_text())),indent=2)+"\n")
    print([statistics.median(statistics.median(b[str(i)]["ms"]) for b in rows) for i in (0,1)])


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("previous",type=Path)
    p.add_argument("out",type=Path)
    args=p.parse_args()
    run(args.previous.resolve(),args.out.resolve())

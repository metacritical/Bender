"""AI-authored unscored injection and counter checks on the closed renewal fixture."""
import argparse
import json
from pathlib import Path
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
q = runpy.run_path(str(HERE / "quantum-renewal.py"))
pi = q["pi"]


def run(root, out):
    out.mkdir()
    src = (root / "runtime.c").read_text()
    site = "static uint64_t pi_real, pi_virtual, pi_entries, pi_admitted;"
    src = q["once"](src, site, site + """
static uint64_t pi_switch_in, pi_switch_out, pi_tramp;
__attribute__((destructor)) static void pi_switch_counts(void) {
    fprintf(stderr,"physical-calls %llu %llu %llu\\n", (unsigned long long)pi_switch_in,
            (unsigned long long)pi_switch_out, (unsigned long long)pi_tramp);
}""")
    site = "bender_fiber_ctx_swap(caller_ctx, &fiber->ctx);"
    src = q["once"](src, site, "if (fiber == pi_target) ++pi_switch_in;\n    " + site)
    site = "bender_fiber_ctx_swap(&fiber->ctx, fiber->resume_ctx);"
    if src.count(site) != 2:
        raise ValueError("unexpected switch-out sites")
    src = src.replace(site, "if (fiber == pi_target) ++pi_switch_out;\n    " + site)
    site = "static BenderNativeStep bender_native_trampoline(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {"
    src = q["once"](src, site, site + "\n    if (f == pi_target) ++pi_tramp;")
    site = "static int pi_quiet_resume(BenderFiber *f) {"
    src = q["once"](src, site, """
static int pi_posted;
static void pi_ack(BenderEVGenericMessage ignored) {
    (void)ignored;
    if (pi_posted != 1 || pi_virtual != 3 || bender_vm.fiber ||
        !bender_atomic_load_relaxed(&bender_vm.auto_suspend) ||
        bender_fiber_status(pi_target) != BENDER_STATUS_USER8) abort();
    pi_posted = 2;
    bender_interpreter_interrupt_handled(NULL);
    fprintf(stderr, "renew-ack host after three renewals\\n");
}
""" + site)
    site = "uint32_t *pc = pi_due_pc;"
    src = q["once"](src, site, site + """
    if (getenv("PI_POST_ON_FOURTH") && pc && pi_virtual == 3 && !pi_posted) {
        BenderEVGenericMessage msg = {0};
        pi_posted = 1;
        bender_interpreter_interrupt(NULL);
        bender_ev_post_event(&bender_vm, pi_ack, msg);
    }""")
    f, o = out/"runtime.c", out/"runtime.o"
    f.write_text(src)
    compile_cmd = ["cc", "-O2", "-std=c99", "-fPIC", "-fvisibility=hidden", "-DBENDER_NATIVE_EXECUTORS",
                   "-DBENDER_ROOT_TURN_REUSE", "-DPI_RENEW_WITNESS", "-Isrc/include", "-Isrc/conf",
                   "-I", root, "-c", f, "-o", o]
    subprocess.run(compile_cmd, cwd=pi["REPO"], check=True)
    unit = out/"census.c"
    unit.write_text((root/"executor.c").read_text() + """
__attribute__((destructor)) static void pi_census(void) {
    fprintf(stderr, "telemetry %llu %llu %llu %llu %llu %llu\\n",
        (unsigned long long)nx_1_entries, (unsigned long long)nx_1_edges,
        (unsigned long long)nx_1_fallbacks, (unsigned long long)nx_1_ops,
        (unsigned long long)nx_1_vmexits, (unsigned long long)nx_1_conts);
    fprintf(stderr, "retired");
    for (unsigned i = 0; i < sizeof(nx_1_retired)/sizeof(*nx_1_retired); ++i) {
        if (nx_1_retired_overflow[i]) abort();
        fprintf(stderr, " %llu", (unsigned long long)nx_1_retired[i]);
    }
    fputc('\\n',stderr);
}
""")
    binary = out/"check"
    link = ["cc", "-O3", "-fwrapv", "-fno-math-errno", "-fno-trapping-math", "-ffp-contract=off",
            "-DBENDER_NATIVE_RETIRE_CENSUS=1", "-DBENDER_AOT_NATIVE_INIT", "-Ibuild", "-Isrc/include",
            root/"pi.c",unit,o,"-lm","-lpthread","-ldl","-o",binary]
    subprocess.run(link,cwd=pi["REPO"],check=True)
    rows = {}
    settings = {"off":{"PI_RENEW":"0"}, "on":{}, "fair_every_turn":{"BENDER_SCHED_FAIRTICK":"1"},
                "public_driver":{"BENDER_ROOT_TURN_REUSE":"0"}, "post_quiesce":{"PI_POST_ON_FOURTH":"1"}}
    for mode, overrides in settings.items():
        env = dict(pi["env"](),PI_RENEW="1",BENDER_ROOT_TURN_REUSE="1")
        for name in ("PI_PROFILE","PI_RENEW_TRACE","PI_POST_ON_FOURTH"):
            env.pop(name,None)
        env.update(overrides)
        p = subprocess.run([binary],env=env,text=True,capture_output=True,check=True,timeout=30)
        values = [s.split()[1] for s in p.stdout.splitlines() if s.startswith("pi ")]
        assert values == [pi["EXPECTED"]]*7
        row = {}
        for k in ("renew-count","physical-calls","telemetry","retired"):
            line, = [s for s in p.stderr.splitlines() if s.startswith(k+" ")]
            row[k] = list(map(int,line.split()[1:]))
        row["host_acknowledged"] = "renew-ack host after three renewals" in p.stderr
        assert row["host_acknowledged"] == (mode == "post_quiesce")
        assert (row["renew-count"][1] > 0) == (mode in ("on","post_quiesce"))
        rows[mode] = row
    for k in ("telemetry","retired"):
        assert rows["off"][k] == rows["on"][k]
    for mode in ("off", "on"):
        enter, leave, tramp = rows[mode]["physical-calls"]
        # The matched driver calls os/exit on the fiber's final entry.
        assert enter == leave + 1 and leave == rows[mode]["renew-count"][0]
        assert tramp >= rows[mode]["telemetry"][0]
    assert len(rows["on"]["retired"]) == 23
    receipt = dict(authorship="AI-authored unscored gates",settings=settings,results=rows,
                   commands=[list(map(str,c)) for c in (compile_cmd,link)],hash=pi["digest"](binary))
    (out/"checks.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print({k:v["renew-count"] for k,v in rows.items()})


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("build",type=Path)
    p.add_argument("--output", type=Path, help="new directory (default: BUILD/interrupt)")
    args = p.parse_args()
    run(args.build.resolve(), (args.output or args.build/"interrupt").resolve())

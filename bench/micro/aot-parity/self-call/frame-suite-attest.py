"""AI-authored LLDB attestation of the actual, unmodified suite binaries."""
import argparse
import json
from pathlib import Path
import re
from statistics import median
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from scratch import ROOT
from timing import sha, write_json

CONTROL = "combined_amortized_mandel"
ACTIVE = CONTROL + "_fib_frame"
ENTRY = "bender_native_fib_frame_execute"


def attest(directory):
    receipt = json.loads((directory / "smoke.json").read_text())
    assert receipt["mode"] == "unscored_smoke" and not receipt["blocks"]
    env = receipt["shared_environment"]
    source = ROOT / "src/core/native_fib_frame.c"
    line, = (i for i, text in enumerate(source.read_text().splitlines(), 1)
             if text.strip() == "s[2] = no;")

    def lldb(arm, commands):
        binary = directory / arm / "suite"
        expected = receipt["builds"][arm]["sha256"]
        assert sha(binary) == expected[str(binary)]
        argv = ["/usr/bin/lldb", "--batch"]
        for command in ["settings set target.disable-aslr false", *commands]:
            argv.extend(("-o", command))
        p = subprocess.run([*argv, binary], cwd=receipt["cwd"], env=env,
                           capture_output=True, text=True, timeout=120)
        (directory / f"{arm}-fib-attest.txt").write_text(p.stdout + p.stderr)
        p.check_returncode()
        return p.stdout

    start = f"breakpoint set -n {ENTRY}"
    frame = "((BenderStackFrame *)(f->data + f->frame - 4))"
    parent = f"((BenderStackFrame *)(f->data + {frame}->prevframe - 4))"
    probe = lldb(ACTIVE, [
        start, f"breakpoint set -f native_fib_frame.c -l {line}", "run",
        "expression -l c -- (const char *)d->name",
        f"expression -l c -- (const char *){parent}->func->def->name",
        f"expression -l c -- {frame}->flags",
        "memory read -f x -s 8 -c 1 `f->data+f->frame`",
        "breakpoint disable 1", "continue", "frame variable arg", "bt 7",
    ])
    before, after = probe.split("(lldb) continue", 1)
    assert f"suite`{ENTRY}" in before and "stop reason = breakpoint 1.1" in before
    assert re.search(r'\$0 = 0x[0-9a-f]+ "fib"', before)
    assert re.search(r'\$1 = 0x[0-9a-f]+ "timeit"', before)
    assert "(int32_t) $2 = 1\n" in before  # BENDER_STACKFRAME_TAILCALL
    assert re.search(r"^0x[0-9a-f]+: 0x4034000000000000$", before, re.M)
    assert "stop reason = breakpoint 2.1" in after and f"suite`{ENTRY}" in after
    assert f"native_fib_frame.c:{line}:" in after
    assert "(double) arg = 19\n" in after and "suite`run_vm" in after
    assembly = subprocess.check_output(
        ["/usr/bin/otool", "-tvV", directory / ACTIVE / "suite"], text=True,
    )
    body = assembly.split(f"\n_{ENTRY}:\n", 1)[1].split(":\n", 1)[0].rsplit("\n", 1)[0]
    calls = [line.split()[-1] for line in body.splitlines() if "\tbl\t" in line]
    assert set(calls) == {"_nff_collect"} and body.count("\tblr\t") == 1  # One TLS lookup.

    control = lldb(CONTROL, [start, "run", "breakpoint list 1"])
    assert "status = 0" in control and "hit count = 0" in control
    assert "stop reason = breakpoint" not in control
    assert "native_init: fib-frame descriptor published" not in control

    a, b = (receipt["suite_checks"][arm] for arm in (CONTROL, ACTIVE))
    assert a["values"] == b["values"] and a["print_sha256"] == b["print_sha256"]
    archive = Path(receipt["cwd"]) / "build/libbender.a"
    assert sha(archive) == receipt["input_sha256"][str(archive)]
    return dict(
        archive_sha256=sha(archive),
        binary_sha256={arm: sha(directory / arm / "suite") for arm in (CONTROL, ACTIVE)},
        literal={"suite_caller": "timeit", "callee": "fib", "box": "0x4034000000000000",
                 "tail_vm_only": True},
        accepted_first_recursive_argument=19, control_breakpoint_hits=0,
        direct_callees=sorted(set(calls)), indirect_calls=1,
        suite_rows_identical=len(b["values"]), print_sha256=b["print_sha256"],
        complete_dgemm_identical_bytes=receipt["dgemm"]["identical_bytes"],
        julia_preflight=True, mandel_differential=True, scored_blocks=0,
    )


def verify_recorded(smoke, scored):
    """Check the two recorded runs against their own archived artifacts."""
    summary = json.loads((HERE / "frame-integrated.json").read_text())
    lldb = json.loads((smoke / "fib-attestation.json").read_text())
    for folder, section, filename in ((smoke, "suite_attestation", "smoke.json"),
                                      (scored, "scored_panel", "results.json")):
        panel = json.loads((folder / filename).read_text())
        record = summary[section]
        archive, = (v for k, v in panel["input_sha256"].items() if Path(k).name == "libbender.a")
        assert archive == record["archive_sha256"]
        for arm in (CONTROL, ACTIVE):
            binary = folder / arm / "suite"
            digest, = (v for k, v in panel["builds"][arm]["sha256"].items()
                       if Path(k).parts[-2:] == (arm, "suite"))
            assert sha(binary) == digest == record["binary_sha256"][arm]
        if section == "suite_attestation":
            assert not panel["blocks"] and not lldb["scored_blocks"]
            assert archive == lldb["archive_sha256"] and record["binary_sha256"] == lldb["binary_sha256"]
        else:
            assert len(panel["blocks"]) == record["blocks"]
            for row, ratio in record["other_rows_median_paired_ratio_3dp"].items():
                pairs = panel["summary"][row]["paired"][f"{ACTIVE}/{CONTROL}"]
                assert round(median(p["ratio"] for p in pairs), 3) == ratio


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("smoke_directory", type=Path)
    p.add_argument("--verify-scored", type=Path, metavar="ARCHIVED_SCORED_DIR",
                   help="verify recorded smoke and scored artifact identities, without rerunning LLDB")
    args = p.parse_args()
    directory = args.smoke_directory.resolve()
    if args.verify_scored:
        verify_recorded(directory, args.verify_scored.resolve())
        print("Verified recorded smoke and scored artifact identities.")
        sys.exit(0)
    result = attest(directory)
    write_json(directory / "fib-attestation.json", result)
    print(json.dumps(result, indent=2))

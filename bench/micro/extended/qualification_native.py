"""AI-authored diagnostic-only native emitter and strict C relink helpers."""
import os
import platform
import re
import shutil

from qualification_runtime import ROOT, run


class NativeProbe:
    """Generate against this checkout and link scoped probe-only source copies."""

    def __init__(self, bender, source, work, env, role_name, *, require_strips=True):
        self.work = work
        cc = shutil.which(env.get("CC", "cc"), path=env.get("PATH"))
        if not cc:
            raise ValueError("route probe needs CC to name one C compiler executable")
        # Absolutize without resolving a compiler-name dispatch symlink.
        self.cc = os.path.abspath(cc)
        self.env = dict(env, CC=self.cc)
        self.include = [f"-I{ROOT/'build'}", f"-I{ROOT/'src/include'}", f"-I{ROOT/'src/conf'}"]
        cap = run([self.cc, *self.include, "-dM", "-E", "-x", "c",
                   ROOT/"test/native-int-ranges-support.h"], work, self.env)
        if cap.returncode:
            raise ValueError(f"checking strip compiler/header support failed: {cap.stderr[-800:]!r}")
        macros = cap.stdout.splitlines()
        if require_strips and b"#define BENDER_TEST_INT_RANGES_SUPPORTED 1" not in macros:
            raise ValueError("requested exact route probe requires ARM64 native loop strip support")
        if not require_strips and not any(re.fullmatch(rb'#define BENDER_NATIVE_EXECUTORS(?: .*)?',line) for line in macros):
            raise ValueError("requested helper route probe requires native executor support")
        base = work/"emit"
        emitted = run([bender, "--no-jit", "--aot", source, "--native", "--no-auto-pgo", "-c", "-o", base],
                      ROOT, self.env, timeout=240)
        if emitted.returncode:
            raise ValueError(f"emitting native probe C failed: {emitted.stderr[-1200:]!r}")
        self.emission = emitted.stdout.decode('utf-8')
        code = work/"emit-native"
        roles = re.findall(rf"^(\d+) {re.escape(role_name)}$", (code/"native-executors.txt").read_text(), re.M)
        if len(roles) != 1:
            raise ValueError(f"expected one executor for {role_name}")
        self.role = roles[0]
        self.text = (code/"native.c").read_text()
        self.image_c = base.with_suffix(".c")

    def link(self, name, generated_c, *, strip_off=False, strip_probe=False):
        # Deliberate historical diagnostic recipe, not the normal CLI's AOT flags.
        flags = ["-std=c99", "-O2", "-fno-fast-math", "-ffp-contract=off",
                 "-DBENDER_AOT_NATIVE_INIT", "-DBENDER_NATIVE_TELEMETRY=0"]
        if strip_off:
            flags.append("-DBENDER_NATIVE_LOOP_STRIPS=0")
        if strip_probe:
            flags.append("-DBENDER_NATIVE_LOOP_STRIP_PROBE")
        libs = ["-lm", "-ldl", "-lpthread"]
        if platform.system() == "Darwin":
            for framework in ("Metal", "Foundation", "MetalPerformanceShaders", "IOSurface"):
                libs.extend(["-framework", framework])
        exe = self.work/name
        probe = self.work/(name+".c")
        probe.write_text(generated_c)
        result = run([self.cc, *flags, *self.include, self.image_c, probe,
                      ROOT/"build/libbender.a", *libs, "-o", exe], ROOT, self.env, timeout=240)
        if result.returncode or not exe.is_file():
            raise ValueError(f"{name} link failed: {result.stderr.decode(errors='replace')[-1600:]}")
        return exe


def strip_bounds(text, role, header, suffix=""):
    function = f"nxls_nx_{role}_{header}{suffix}"
    starts = list(re.finditer(rf"^static .* int32_t {function}\(Bender \*s,", text, re.M))
    if len(starts) != 1:
        raise ValueError(f"expected emitted strip {function}; review route gate")
    start = starts[0].start()
    return start, text.index("#undef NXLS_BYTES", start)


def frame_bounds(text, role):
    start = text.index(f"static BenderNativeStep nx_{role}(")
    return start, text.index(f"static const BenderNativeCode nx_{role}_code", start)

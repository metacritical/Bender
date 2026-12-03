"""AI-authored build adapters for the checked-in JuliaLang benchmark ports."""

import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class Inputs:
    def __init__(self, upstream, out, runtime, env, blas):
        self.src, self.out, self.runtime = upstream, out, runtime
        self.blas = blas
        self.env = {**env, "LDFLAGS": f"-L{blas / 'lib'}",
                    "CGO_LDFLAGS": f"-L{blas / 'lib'} -lopenblas",
                    "LIBRARY_PATH": str(blas / "lib"),
                    "PKG_CONFIG_PATH": str(blas / "lib/pkgconfig"),
                    "GOTOOLCHAIN": "local", "GOFLAGS": "", "GOENV": "off"}
        self.builds = {}
        self.adaptations = {}

    def run(self, name, argv, cwd=None, extra=None):
        argv = list(map(str, argv))
        self.builds.setdefault(name, []).append(argv)
        p = subprocess.run(argv, cwd=cwd, env={**self.env, **(extra or {})},
                           text=True, capture_output=True, timeout=240)
        with (self.out / f"{name}.build.log").open("a") as f:
            f.write(p.stdout + p.stderr)
        if p.returncode:
            raise RuntimeError(f"{argv[0]} exit {p.returncode}: {(p.stderr or p.stdout)[-1800:].strip()}")
        return p.stdout.strip()

    def copy(self, name):
        return Path(shutil.copytree(self.src / name, self.out / name, ignore=shutil.ignore_patterns(
            ".build", "target", "go.mod", "go.sum", "Cargo.lock")))

    def bender(self, native, *, telemetry=False):
        name = "bender-native-audit" if telemetry else ("bender-native" if native else "bender-aot")
        exe = self.out / name
        vm = self.runtime / "build/bender"
        cmd = [vm, "--aot", self.src / "bender/perf.ben", "--no-auto-pgo", "-o", exe]
        if native:
            cmd += ["--native"]
        if telemetry:
            cmd += ["--native-telemetry"]
        self.run(name, cmd, self.runtime, {"BENDER_TOOLS": str(self.runtime / "tools"),
                                          "BENDER_NATIVE_EXECUTORS": "1",
                                          "XDG_CACHE_HOME": str(self.out / "bender-cache")})
        return [exe], {}

    def c(self):
        name = "c"
        dep = self.out / "dsfmt.tar.gz"
        self.run(name, ["curl", "-fLsS", "--max-time", "90",
                        "https://codeload.github.com/MersenneTwister-Lab/dSFMT/tar.gz/refs/tags/v2.2.4",
                        "-o", dep])
        assert sha(dep) == "39682961ecfba621a98dbb6610b6ae2b7d6add450d4f08d8d4edd0e10abd8174"
        self.run(name, ["tar", "-xzf", dep, "-C", self.out])
        exe = self.out / "perf-c"
        self.run(name, ["cc", "-std=c99", "-O2", "-I" + str(self.blas / "include"),
                        "-I" + str(self.out / "dSFMT-2.2.4"), self.src / "c/perf.c",
                        "-L" + str(self.blas / "lib"), "-lopenblas", "-lm", "-lpthread", "-o", exe])
        return [exe], {}

    def fortran(self):
        exe = self.out / "perf-fortran"
        self.run("fortran", ["gfortran", "-O2", "-fexternal-blas", "-fblas-matmul-limit=1",
                             "-static-libgfortran", "-J", self.out, self.src / "fortran/perf.f90",
                             "-L" + str(self.blas / "lib"), "-lopenblas", "-o", exe])
        return [exe], {}

    def go(self):
        cwd = self.copy("go")
        (cwd / "go.mod").write_text(
            "module microbenchmarks\n\ngo 1.24.0\n\nrequire (\n"
            "\tgonum.org/v1/gonum v0.17.0\n\tgonum.org/v1/netlib v0.0.0-20230729102104-8b8060e7531f\n)\n")
        self.run("go", ["go", "mod", "tidy"], cwd)
        exe = self.out / "perf-go"
        self.run("go", ["go", "build", "-trimpath", "-o", exe, "."], cwd)
        return [exe], {}

    def rust(self):
        cwd = self.copy("rust")
        self.run("rust", ["cargo", "generate-lockfile"], cwd)
        self.run("rust", ["cargo", "build", "--release", "--locked"], cwd)
        return [cwd / "target/release/julia-bench"], {}

    def swift(self):
        cwd = self.copy("swift")
        source = cwd / "Sources/perf/main.swift"
        text = source.read_text()
        assert text.count("mrand48()") == 1
        source.write_text(text.replace("mrand48()", "micro_mrand48()") +
                          '\n@_silgen_name("mrand48")\nfunc micro_mrand48() -> Int\n')
        self.adaptations["swift"] = {"description": "call the same Darwin libc mrand48 symbol via a Swift extern",
                                     "sha256": sha(source)}
        self.run("swift", ["swift", "build", "-c", "release", "-Xlinker",
                           "-L" + str(self.blas / "lib")], cwd)
        return [cwd / ".build/release/perf"], {}

    def python(self):
        interpreter = self.out / "python-env/bin/python"
        if not interpreter.exists():
            self.run("python", ["uv", "venv", "--python", "3.12", self.out / "python-env"])
        self.run("python", ["uv", "pip", "install", "--python", interpreter, "numpy==2.2.6", "numba==0.61.2"])
        self.run("python", ["uv", "pip", "freeze", "--python", interpreter])
        return interpreter

    def java(self):
        cwd = self.copy("java")
        jvm = subprocess.run(["java", "-XshowSettings:properties", "-version"],
                             text=True, capture_output=True, check=True, timeout=15)
        home = re.search(r"^\s*java\.home = (.*)$", jvm.stderr, re.M)
        if home is None:
            raise RuntimeError("could not determine JAVA_HOME")
        self.run("java", ["mvn", "-q", "-B", "compile", "dependency:build-classpath",
                          "-Dmdep.outputFile=classpath.txt"], cwd, {"JAVA_HOME": home[1]})
        cp = os.pathsep.join((str(cwd / "target/classes"), (cwd / "classpath.txt").read_text().strip()))
        return ["java", "-ea", "-XX:ActiveProcessorCount=1", "-cp", cp, "PerfBLAS"], {}

    def scala(self):
        cwd = self.copy("scala")
        version = (cwd / "project/build.properties").read_text().strip().split("=", 1)[1]
        jar = self.out / "sbt-launch.jar"
        self.run("scala", ["curl", "-fLsS", "--max-time", "90",
                           f"https://repo.maven.apache.org/maven2/org/scala-sbt/sbt-launch/{version}/sbt-launch-{version}.jar",
                           "-o", jar])
        repos = self.out / "sbt-repositories"
        repos.write_text("[repositories]\nlocal\nmaven-central: https://repo.maven.apache.org/maven2/\n")
        output = self.run("scala", ["java", "-XX:ActiveProcessorCount=2", "-Dsbt.log.noformat=true",
                                   "-Dsbt.override.build.repos=true", f"-Dsbt.repository.config={repos}",
                                   "-jar", jar, "compile", "export Runtime / fullClasspath"], cwd)
        cp = next(line for line in reversed(output.splitlines()) if line.startswith(str(cwd / "target")))
        return ["java", "-ea", "-XX:ActiveProcessorCount=1", "-cp", cp, "Perf"], {}

    def lua(self):
        deps = {"sci": "3fff59405ce1ea6bdee615669b275ce4ccbd02e8",
                "xsys": "aec247aa3a18cdc62338b8eaaec6652fb5127e98"}
        modules = self.out / "lua-modules"
        modules.mkdir()
        for name, rev in deps.items():
            cwd = modules / name
            self.run("lua", ["git", "clone", "--quiet", "--no-checkout", f"https://github.com/stepelu/lua-{name}", cwd])
            self.run("lua", ["git", "-C", cwd, "checkout", "--quiet", "--detach", rev])
        src = self.src / "lua/perf.lua"
        text = src.read_text()
        assert text.count("local CLOCK_MONOTONIC = 1\n") == 1
        script = self.out / "perf.lua"
        script.write_text(text.replace("local CLOCK_MONOTONIC = 1\n", "local CLOCK_MONOTONIC = 6\n"))
        self.adaptations["lua"] = {"description": "Darwin CLOCK_MONOTONIC constant and local lua-sci/xsys",
                                   "sha256": sha(script), "dependencies": deps}
        return ["luajit", script], {
            "LUA_PATH": f"{modules}/?.lua;{modules}/?/init.lua;;", "DYLD_LIBRARY_PATH": str(self.blas / "lib")}

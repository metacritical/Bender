"""Check CLI help and keep compiler switches discoverable as passes change.
AI-authored by OpenAI GPT-6.3 Astra.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/bender"
TOOLS = ROOT / "tools"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("BENDER_", "JANET_"))}
ENV.update(BENDER_TOOLS=str(TOOLS), BENDER_NO_PROFILE="1")


def run(*args, status=0):
    result = subprocess.run([CLI, *args], env=ENV, cwd=work, stdin=subprocess.DEVNULL,
                            capture_output=True, text=True, timeout=20)
    assert result.returncode == status, (args, result)
    return result.stderr if status else result.stdout


def require_options(text, source):
    for flag in set(re.findall(r'"(-[a-zA-Z][-a-zA-Z0-9_]*|--[a-z][-a-z0-9_]*(?:=[a-z0-9_]+)?)"', source)):
        assert re.search(rf"(?<!\S){re.escape(flag)}(?=[\s,]|$)", text), flag


with tempfile.TemporaryDirectory(dir=ROOT / "build") as temp:
    work = Path(temp)
    assert "build --help flags" in run("--help")
    build = run("build", "--help")
    aot = run("--aot", "--help")
    for command, text in [("build", build), ("--aot", aot)]:
        assert "Examples" in text
        assert run(command, "-h") == run(command, "missing.ben", "--help") == text
    assert "--backend c|direct" in build and "--shared-pgo" in build
    assert "--prefix math_api" in build and "archive names in .a" in build
    assert "verified cached evidence" in aot
    assert "run application code automatically" in aot and "BENDER_AUTO_PGO" in aot
    driver = (TOOLS / "wpo/build-profile.ben").read_text()
    require_options(build, driver.split("(defn configure", 1)[1].split("(unless (and source", 1)[0])
    boot = (ROOT / "src/boot/boot.ben").read_text()
    require_options(aot, boot.split("(defn- aot-compile [", 1)[1].split("(when (empty? src)", 1)[0])
    listing = run("build", "--help", "flags")
    keys = re.findall(r"^(BENDER_(?:WPO|NATIVE)_[A-Z0-9_]+)=\S+\n  \S", listing, re.M)
    assert len(keys) == len(set(keys))
    # Direct and indirect lookups both use quoted strings. Exclude C tokens
    # emitted as string literals, which aren't environment variables.
    tokens = {"BENDER_NATIVE_" + name for name in (
        "PRIVATE_LEAF", "PRIVATE_CALLER", "FRAME_VERSION", "FRAME_GC_VERSION", "VM", "INTERRUPT")}
    # The boot driver owns link-only switches. Their build-profile keys
    # can be assembled from a prefix and a suffix in tools/.
    required = set(re.findall(r'"(BENDER_(?:WPO|NATIVE)_[A-Z0-9_]+)"', boot))
    for path in TOOLS.rglob("*.ben"):
        if path.name not in ("help-wpo.ben", "help-native.ben"):
            required.update(re.findall(r'"(BENDER_(?:WPO|NATIVE)_[A-Z0-9_]+)"', path.read_text()))
    assert set(keys) == required - tokens, set(keys) ^ (required - tokens)
    result = run("build", "-h", "flags", "RaNgEs")
    assert "BENDER_WPO_MACHINE_RANGES=1" in result and "BENDER_WPO_NOTES" not in result
    assert "BENDER_NATIVE_SYMBOL_IDENTITY" in run("build", "--help", "flags", "interned symbols")
    site = " ".join(run("build", "--help", "flags", "BENDER_WPO_SITES").split())
    assert "BENDER_WPO_SITES=1 BENDER_NO_PROFILE=1 ./app --work-profile work.json" in site
    assert "No compiler switch" in run("build", "--help", "flags", "nonsense-query", status=2)
    assert "usage:" in run("build", "-h", "flags", "a", "b", status=2)
    assert not list(work.iterdir()), "help produced build artifacts"
    print(f"Build help: application and AOT options, examples and {len(keys)} compiler switches")

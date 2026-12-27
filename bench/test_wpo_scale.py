"""AI-authored generator checks: make -j4 all; python3 -B bench/test_wpo_scale.py.

Requires Python 3, a native-executor build of Bender and a host C compiler.
"""

from collections import defaultdict
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


REPO = Path(__file__).resolve().parent.parent
BENDER = REPO / "build/bender"
GENERATOR = REPO / "bench/wpo_scale.py"


class Scale(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="wpo-scale-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.env = dict(os.environ, LC_ALL="C", BENDER_NO_PROFILE="1", BENDER_JIT="off",
                        BENDER_NATIVE_EXECUTORS="1", XDG_CACHE_HOME=str(self.root / "cache"))
        self.env.pop("BENDER_NATIVE_FORCE_DEOPT", None)

    def run_command(self, *args, cwd=REPO, overrides=None, status=0):
        env = self.env.copy()
        env.update(overrides or {})
        command = subprocess.run(args, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                 capture_output=True, text=True, timeout=180)
        self.assertEqual(command.returncode, status, command.stdout[-4000:] + command.stderr[-4000:])
        return command

    def generate(self, out, definitions, density, **kwargs):
        self.run_command(sys.executable, "-B", GENERATOR, "--out", out,
                         "--definitions", str(definitions), "--density", str(density), **kwargs)
        return out / "main.ben"

    def test_cli_determinism_and_relocation(self):
        first = self.root / "first"
        second = self.root / "relocated"
        first.mkdir()
        self.generate(first, 67, 3, overrides={"PYTHONHASHSEED": "11"})
        entry = self.generate(second, 67, 3, overrides={"PYTHONHASHSEED": "29"})
        self.assertEqual(sorted(p.name for p in first.iterdir()),
                         sorted(p.name for p in second.iterdir()))
        for source in first.iterdir():
            self.assertEqual(source.read_bytes(), (second / source.name).read_bytes())
        self.assertEqual(
            self.run_command(BENDER, "--no-jit", entry, cwd=self.root).stdout,
            "wpo-scale 25769\n",
        )

    def test_density_counts_sites_even_when_targets_repeat(self):
        entry = self.generate(self.root / "dense", 2, 35)
        callers = entry.with_name("callers-0000.ben").read_bytes()
        self.assertEqual(callers.count(b"(kernels/scale-kernel-000000 "), 35)

    def test_cli_rejects_invalid_arguments_and_nonempty_output(self):
        out = self.root / "out"
        for definitions, density in [(0, 2), (4, -1), ("2.5", 1)]:
            with self.subTest(definitions=definitions, density=density):
                self.generate(out, definitions, density, status=2)
                self.assertFalse(out.exists())
        out.mkdir()
        note = out / "existing.txt"
        note.write_bytes(b"existing work\n")
        self.generate(out, 2, 1, status=2)
        self.assertEqual(list(out.iterdir()), [note])
        self.assertEqual(note.read_bytes(), b"existing work\n")

    def test_callgraph_scales_definitions_and_cross_module_edges_independently(self):
        for definitions, density in [(1, 8), (64, 1), (130, 0), (130, 1), (130, 8)]:
            with self.subTest(definitions=definitions, density=density):
                entry = self.generate(self.root / f"{definitions}-{density}", definitions, density)
                graph = self.run_command(BENDER, "--no-jit", REPO / "tools/callgraph.ben", entry).stdout
                self.assertNotIn("\nuncompiled ", "\n" + graph)
                nodes = {}
                edges = []
                for line in graph.splitlines():
                    fields = line.split()
                    if fields and fields[0] == "def":
                        nodes[fields[1]] = fields[2]
                    if fields and fields[0] == "calls":
                        edges.append(tuple(fields[1:]))

                kernels = (definitions + 1) // 2
                callers = definitions // 2
                expected_names = (
                    [f"scale-kernel-{i:06d}" for i in range(kernels)]
                    + [f"scale-caller-{i:06d}" for i in range(callers)]
                )
                self.assertCountEqual(
                    (name for name in nodes.values() if name.startswith("scale-")),
                    expected_names,
                )

                # The graph can list the same edge from the real import and
                # analysis thunk. Count distinct payload endpoints here.
                targets = defaultdict(set)
                for caller_id, callee_id in edges:
                    source = nodes.get(caller_id, "")
                    target = nodes.get(callee_id, "")
                    if source.startswith("scale-caller-") and target.startswith("scale-kernel-"):
                        targets[source].add(target)
                for index in range(callers):
                    start = index // 32 * 32
                    width = min(32, kernels - start)
                    expected = {
                        f"scale-kernel-{start + (index - start + site) % width:06d}"
                        for site in range(density)
                    }
                    self.assertEqual(targets[f"scale-caller-{index:06d}"], expected)

    def test_vm_native_and_forced_fallback(self):
        entry = self.generate(self.root / "source", 66, 3)
        vm = self.run_command(BENDER, "--no-jit", entry).stdout
        self.assertEqual(vm, "wpo-scale 26029\n")

        image = self.root / "app"
        self.run_command(BENDER, "--aot", entry, "--native", "--native-telemetry",
                         "--no-auto-pgo", "--no-jit", "-o", image)
        profile_path = self.root / "work.json"
        self.assertEqual(self.run_command(image, "--work-profile", profile_path).stdout, vm)
        profile = json.loads(profile_path.read_bytes())
        self.assertTrue(any(
            row["name"].startswith("scale-kernel-") and row["entries"] > 0 and row["ops"] > 0
            for row in profile["top_native_ops"]
        ))
        self.assertEqual(self.run_command(image, overrides={"BENDER_NATIVE_FORCE_DEOPT": "1"}).stdout, vm)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""AI-authored protected artifact/near-match/bypass rejection matrix."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

if not __debug__:
    raise SystemExit("Python assertions required; remove -O/PYTHONOPTIMIZE")
repo = Path(__file__).resolve().parents[1]
compiler = Path(sys.argv[1]).resolve(strict=True)
root = Path(tempfile.mkdtemp(prefix="tier-a-rejections-", dir=sys.argv[2]))
env = dict(os.environ, BENDER_LANES="0", BENDER_NO_PROFILE="1")
journal = []

def run(label, args):
    with (root / (label + ".out")).open("wb") as o, (root / (label + ".err")).open("wb") as e:
        p = subprocess.run([str(compiler), *map(str,args)],cwd=repo,env=env,stdout=o,stderr=e)
    journal.append({"label":label,"argv":list(map(str,args)),"exit":p.returncode})
    (root / "commands.json").write_text(json.dumps(journal,indent=2)+"\n")
    return p.returncode

# Use the already tested two-leaf full producer input, preserving its artifacts.
old = Path(sys.argv[3])
source = old / (old.name + ".ben")
full = old / "native/native-protected.jdn.original"
original_names = (old / "native/native-names.txt").read_text()
mutations = {
    "missing": "(merge m {:entries []})",
    "duplicate": "(merge m {:entries [a a]})",
    "extra": "(merge m {:entries [a b a]})",
    "crosswire": "(merge m {:entries [(merge a {:id (b :id)}) b]})",
    "negative-id": "(merge m {:entries [(merge a {:id -1}) b]})",
    "fraction-id": "(merge m {:entries [(merge a {:id 1.5}) b]})",
    "oversized-id": "(merge m {:entries [(merge a {:id 2147483648}) b]})",
    "stale-words": "(merge m {:entries [(merge a {:words [515 515]}) b]})",
    "stale-source": "(merge m {:entries [(merge a {:source \"wrong\"}) b]})",
    "stale-name": "(merge m {:entries [(merge a {:name \"wrong\"}) b]})",
}
try:
    for label,expression in mutations.items():
        folder = root / label
        folder.mkdir()
        (folder / "native-names.txt").write_text(original_names)
        script = folder / "mutate.ben"
        script.write_text('(def m ((parse-all (slurp "'+str(full)+'")) 0))\n'
                          '(def a ((m :entries) 0)) (def b ((m :entries) 1))\n'
                          '(spit "'+str(folder/'native-protected.jdn')+'" (string/format "%j" '+expression+'))\n')
        assert run(label+"-mutate",[script])==0
        assert run(label,[repo/'tools/mkimage.ben',source,folder/'image.c','--native',folder/'native-names.txt'])!=0
        assert not (folder/'image.c').exists(), label
    # Direct and tail callers of the protected root stay boxed. An effectful
    # near-match may remain a legacy native, but never earns this certificate.
    fixture = root / (root.name+'-bypass.ben')
    fixture.write_text('(defn half {:hint {:params [:long :long] :returns :long}} [a b] (div a b))\n'
                       '(defn tail {:hint {:params [:long :long] :returns :long}} [a b] (half a b))\n'
                       '(defn direct {:hint {:params [:long :long] :returns :long}} [a b] (+ 1 (half a b)))\n'
                       '(defn effectful {:hint {:params [:long :long] :returns :long}} [a b] (print :effect) (div a b))\n'
                       '(print (half 7 2) (tail 9 4) (direct 8 2) (effectful 7 2))\n')
    env.pop('BENDER_NO_PROFILE',None)
    env.update(BENDER_PROFILE='1',BENDER_PROFILE_OUT=str(root/'bypass-profile.jdn'))
    assert run('bypass-profile',[fixture])==0
    assert run('bypass-emit',[repo/'tools/callgraph.ben',fixture,'--profile',root/'bypass-profile.jdn','--emit-native-lib',root/'bypass-native'])==0
    code=(root/'bypass-native/native.c').read_text()
    assert code.count('n_guard_1_raw(')==2, 'one definition and wrapper-only call'
    names=(root/'bypass-native/native-names.txt').read_text().splitlines()
    assert 'tail' not in names and 'direct' not in names
    manifest=(root/'bypass-native/native-protected.jdn').read_text()
    assert ':name "half"' in manifest and ':name "effectful"' not in manifest
    print('protected artifact identity and direct/tail exclusions: passed')
finally:
    print('Rejection artifacts:',root)

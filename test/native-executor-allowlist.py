#!/usr/bin/env python3
"""Keep the emitter's whole-definition opcode policy in sync with the verifier.

The emitted descriptor contains the entire definition, including instructions
that exit to the VM before execution. A single opcode missing from the verifier
allowlist silently rejects that entire descriptor at attachment time.
"""

import re
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
# The opcode policy (allowed-op?, base-eligible?) lives in the admission
# module; the emitter driver imports it (checked in emitter_opcodes).
EMITTER = ROOT / "tools/loop-executor-plan.ben"
DRIVER = ROOT / "tools/loop-executor.ben"
VERIFIER = ROOT / "src/core/native_registry.c"
ASSEMBLER = ROOT / "src/core/asm.c"
COMPAT = ROOT / "tools/bytecode-compat.ben"
SHIFTS = {"sl", "slim", "sr", "srim", "sru", "sruim"}
# AI-authored (Phase 3h step 4): the bit immediates are lowered under the
# same descriptor contract as shifts (shift_boundary_contract 2).
BIT_IMMEDIATES = {"borim", "bandim", "bxorim"}
CONTRACT = SHIFTS | BIT_IMMEDIATES


def one(pattern, text, source):
    matches = re.findall(pattern, text, re.DOTALL)
    if len(matches) != 1:
        raise ValueError(f"{source}: expected one match for {pattern!r}, found {len(matches)}")
    return matches[0]


def emitter_opcodes(source, driver=None):
    # The driver must take its admission policy from EMITTER, not define
    # its own; otherwise this check would read a policy nobody uses.
    driver = DRIVER.read_text() if driver is None else driver
    driver_code = re.sub(r"#[^\n]*", "", driver)
    if (len(re.findall(r"\(import \./loop-executor-plan :prefix \"\" :export true\)", driver_code)) != 1 or
            re.search(r"\(defn-?\s+(?:allowed-op\?|base-eligible\?)[\s\[]", driver_code)):
        raise ValueError(f"{DRIVER}: must import allowed-op?/base-eligible? from {EMITTER.name} only")
    policy = one(r"\(defn- allowed-op\? \[op\]\s*(.*?)\s*\(defn-? base-eligible\?", source, EMITTER)
    normalization = "(def op (bc-compat/canonical-op op))"
    if policy.count(normalization) != 1:
        raise ValueError(f"{EMITTER}: expected local canonical-op normalization")
    policy = policy.replace(normalization, "")
    maps = re.findall(r"\(get\s+([\w-]+)\s+op\)", policy)
    singles = re.findall(r"\(=\s+op\s+'([\w-]+)\)", policy)
    remainder = re.sub(r"\(get\s+[\w-]+\s+op\)|\(=\s+op\s+'[\w-]+\)", "", policy)
    if not maps or re.sub(r"[\s()]|\bor\b", "", remainder):
        raise ValueError(f"{EMITTER}: unrecognized allowed-op? expression; review opcode contract")
    admitted = set(singles)
    for name in maps:
        body = one(r"\(def\s+" + re.escape(name) + r"\s+\{(.*?)\}\)", source, EMITTER)
        # These policy maps have literal symbol keys and string/boolean values.
        pairs = re.findall(r"'([\w-]+)\s+(?:true|\"[^\"]*\")", body)
        if not pairs or len(pairs) != len(re.findall(r"'([\w-]+)", body)):
            raise ValueError(f"{EMITTER}: cannot parse all keys in {name}; review opcode contract")
        admitted.update(pairs)
    # Parse the exact bounded canonicalizer, rather than treating arbitrary
    # normalization as permission to extend the native opcode contract.
    compat = re.sub(r"#[^\n]*", "", COMPAT.read_text())
    body = one(r"\(defn canonical-op \[op\]\s*(.*)", compat, COMPAT)
    names = re.findall(r"'([a-z]+)", body)
    if names != ["addd", "add", "subd", "sub", "muld", "mul", "divd", "div"]:
        raise ValueError(f"{COMPAT}: review changed guarded arithmetic aliases")
    for alias, generic in zip(names[::2], names[1::2]):
        if generic not in admitted:
            raise ValueError(f"{EMITTER}: canonical target {generic} not admitted")
        admitted.add(alias)
    return admitted


def verifier_opcodes(source, assembler, contract=False):
    fn = one(r"static int native_structure_matches\(.*?\) \{(.*?)\n\}\s*\n\s*int bender_native_matches", source, VERIFIER)
    cases = one(r"switch \(n->words\[i\] & 0xFF\) \{(.*?)\bdefault:\s*return 0;", fn, VERIFIER)
    opcodes = re.findall(r"\bcase\s+(JOP_[A-Z0-9_]+)\s*:", cases)
    if not opcodes:
        raise ValueError(f"{VERIFIER}: no opcode cases in native_structure_matches")
    names = dict(re.findall(r'\{"([a-z][a-z0-9]*)",\s*(JOP_[A-Z0-9_]+)\}', assembler))
    by_opcode = {opcode: name for name, opcode in names.items()}
    if len(by_opcode) != len(names):
        raise ValueError(f"{ASSEMBLER}: duplicate opcode names in assembly table")
    unknown = set(opcodes) - by_opcode.keys()
    if unknown:
        raise ValueError(f"{ASSEMBLER}: missing mnemonic for {', '.join(sorted(unknown))}")
    admitted = {by_opcode[opcode] for opcode in opcodes}
    # A captured-state leaf may store one upvalue, but this is not an
    # opcode admitted to ordinary loop descriptors. Fail closed if its case
    # is duplicated, grouped with another case, or its exact guard changes.
    uncommented = re.sub(r"/\*.*?\*/|//[^\n]*", "", cases, flags=re.DOTALL)
    store_case = (r"case\s+JOP_SET_UPVALUE\s*:\s*if\s*\(i\s*!=\s*7\s*\|\|\s*"
                  r"!bender_native_captured_state_matches\(d,\s*n\)\)\s*return\s+0\s*;"
                  r"\s*last\s*=\s*NULL\s*;\s*break\s*;")
    if (opcodes.count("JOP_SET_UPVALUE") != 1 or
            not re.search(store_case, uncommented) or
            not re.search(r"(?:\bcase\s+JOP_[A-Z0-9_]+\s*:\s*)+break\s*;\s*case\s+JOP_SET_UPVALUE\s*:", uncommented) or
            re.search(r"case\s+JOP_[A-Z0-9_]+\s*:\s*case\s+JOP_SET_UPVALUE\s*:", uncommented)):
        raise ValueError(f"{VERIFIER}: exact captured-state-only SET_UPVALUE guard required")
    if by_opcode["JOP_SET_UPVALUE"] != "setu":
        raise ValueError(f"{ASSEMBLER}: SET_UPVALUE must map to setu")
    # (General native tier, Step 1: a light-frame descriptor, frame_contract 1,
    # may also lower lds anywhere; the optional first statement below.)
    # LOAD_SELF is likewise not a loop-descriptor opcode: only a VM-self
    # descriptor (array scan or recursive frame) may load its own closure,
    # as the first word of a closure-free definition. Same fail-closed rules.
    self_case = (r"case\s+JOP_LOAD_SELF\s*:\s*(?:if\s*\(n->frame_contract\s*&\s*BENDER_NATIVE_LIGHT_FRAME\)\s*break\s*;\s*)?if\s*\(i\s*!=\s*0\s*\|\|\s*d->environments_length\s*\|\|\s*"
                 r"!\(bender_native_array_scan_vm_self\(n\)\s*\|\|\s*bender_native_rec_vm_self\(n\)\)\)"
                 r"\s*return\s+0\s*;\s*break\s*;")
    if (opcodes.count("JOP_LOAD_SELF") != 1 or
            not re.search(self_case, uncommented) or
            not re.search(r"(?:\A|(?:\bcase\s+JOP_[A-Z0-9_]+\s*:\s*)+break\s*;)\s*case\s+JOP_LOAD_SELF\s*:",
                          uncommented) or
            re.search(r"case\s+JOP_[A-Z0-9_]+\s*:\s*case\s+JOP_LOAD_SELF\s*:", uncommented)):
        raise ValueError(f"{VERIFIER}: exact VM-self-only LOAD_SELF guard required")
    if by_opcode["JOP_LOAD_SELF"] != "lds":
        raise ValueError(f"{ASSEMBLER}: LOAD_SELF must map to lds")
    captured_only = {"setu", "lds"}
    guarded = set()
    for labels in re.findall(r"((?:case JOP_[A-Z0-9_]+:\s*)+)(?:(?!break;).)*?if \(!n->shift_boundary_contract\) return 0;\s*break;", cases, re.DOTALL):
        guarded.update(by_opcode[op] for op in re.findall(r"case (JOP_[A-Z0-9_]+):", labels))
    # AI-authored (Phase 3b): bandim/bxorim are contract-gated too.
    required = {"borim", "bandim", "bxorim", "sl", "slim", "sr", "srim", "sru", "sruim"}
    if guarded != required:
        raise ValueError(f"{VERIFIER}: exact shift_boundary_contract guard required: {guarded}")
    return admitted - captured_only if contract else admitted - guarded - captured_only


def main():
    try:
        emitted = emitter_opcodes(EMITTER.read_text())
        verified = verifier_opcodes(VERIFIER.read_text(), ASSEMBLER.read_text())
        flagged = verifier_opcodes(VERIFIER.read_text(), ASSEMBLER.read_text(), contract=True)
        assert not (verified & (SHIFTS | {"borim", "bandim", "bxorim"}))
        assert flagged - verified == SHIFTS | {"borim", "bandim", "bxorim"}
    except ValueError as exc:
        print(f"native opcode contract: {exc}", file=sys.stderr)
        return 1
    failures = []
    for label, difference in (
        ("unexpected unguarded emitter opcodes", (emitted - verified) - CONTRACT),
        ("missing contract-guarded opcodes", CONTRACT - emitted),
        ("verifier-only (emitter never admits)", verified - emitted),
    ):
        if difference:
            failures.append(f"{label}: {', '.join(sorted(difference))}")
    if failures:
        print("native opcode contract mismatch:\n  " + "\n  ".join(failures), file=sys.stderr)
        return 1
    print(f"native opcode contract: {len(verified)}/{len(emitted)} emitter opcodes admitted; "
          "unflagged shifts/borim/bandim/bxorim refused; descriptor shift_boundary_contract admits boundary-only subset")
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""AI-authored read-only source-order gate; no target compilation/execution.
Run before corrected-path fixtures, never as a baseline crash reproducer.
"""
from pathlib import Path
import re
import sys
if not __debug__ or sys.flags.optimize:
    raise SystemExit('callback refresh source gate requires Python assertions; remove -O/PYTHONOPTIMIZE')
root = Path(__file__).resolve().parent.parent
text = (root / 'src/core/vm.c').read_text()
call = text.split('    VM_OP(JOP_CALL) {', 1)[1].split('    VM_OP(JOP_TAILCALL) {', 1)[0]
tail = text.split('    VM_OP(JOP_TAILCALL) {', 1)[1].split('    VM_OP(JOP_RESUME)', 1)[0]
resolution = re.compile(r'vm_commit\(\);\s*callee = resolve_method\(callee, fiber\);\s*stack = fiber->data \+ fiber->frame;\s*}')
assert len(resolution.findall(call)) == 1, 'CALL must refresh immediately after resolution'
assert len(resolution.findall(tail)) == 1, 'TAILCALL must refresh immediately after resolution'
returned = re.compile(r'vm_commit\(\);\s*Bender ret = call_nonfn\(fiber, callee\);\s*stack = fiber->data \+ fiber->frame;\s*stack\[A\] = ret;\s*vm_pcnext\(\);')
assert len(returned.findall(call)) == 1, 'CALL must hold result, refresh, then store without intervening callback/poll'
assert 'stack[A] = call_nonfn' not in call
assert re.search(r'retreg = call_nonfn\(fiber, callee\);\s*}\s*bender_fiber_popframe\(fiber\);', tail)
assert re.search(r'vm_restore\(\);\s*stack\[A\] = retreg;\s*vm_checkgc_pcnext\(\);', tail)
helper = text.split('static Bender bender_method_invoke(', 1)[1].split('/* Call a non function', 1)[0]
assert 'index < array->count' not in helper, 'correctness branch must not include ARRAY optimization'
fixture = (root / 'test/c/test-vm-callback-refresh.c').read_text()
assert 'bender_fiber_setcapacity(' not in fixture, 'no deliberate backing relocation in ordinary fixture'
assert '--stack-relocation' not in fixture
print('AI-authored corrected callback source-order contract passed')

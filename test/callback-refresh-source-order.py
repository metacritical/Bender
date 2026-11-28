"""AI-authored read-only source-order gate; no target compilation/execution.
Negative checks alter source strings only, never compile or run unsafe variants.
"""
from pathlib import Path
import re
import sys

if not __debug__ or sys.flags.optimize:
    raise SystemExit('callback refresh source gate requires Python assertions; remove -O/PYTHONOPTIMIZE')

resolution = re.compile(r'vm_commit\(\);\s*callee = resolve_method\(callee, fiber\);\s*stack = fiber->data \+ fiber->frame;\s*}')
returned = re.compile(r'vm_commit\(\);\s*Bender ret = call_nonfn\(fiber, callee\);\s*stack = fiber->data \+ fiber->frame;\s*stack\[A\] = ret;\s*vm_pcnext\(\);')
refresh = 'stack = fiber->data + fiber->frame;'


def callback_contract(text):
    call = text.split('    VM_OP(JOP_CALL) {', 1)[1].split('    VM_OP(JOP_TAILCALL) {', 1)[0]
    tail = text.split('    VM_OP(JOP_TAILCALL) {', 1)[1].split('    VM_OP(JOP_RESUME)', 1)[0]
    assert len(resolution.findall(call)) == 1, 'CALL must refresh immediately after resolution'
    assert len(resolution.findall(tail)) == 1, 'TAILCALL must refresh immediately after resolution'
    assert len(returned.findall(call)) == 1, 'CALL must hold result, refresh, then store without intervening callback/poll'
    assert 'stack[A] = call_nonfn' not in call
    assert re.search(r'retreg = call_nonfn\(fiber, callee\);\s*}\s*bender_fiber_popframe\(fiber\);', tail)
    # AI-authored C1: the GC check precedes the caller's lazy-attach probe.
    assert re.search(r'vm_restore\(\);\s*stack\[A\] = retreg;\s*maybe_collect\(\); vm_attach_pcnext\(\);', tail)
    return call, tail


root = Path(__file__).resolve().parent.parent
text = (root / 'src/core/vm.c').read_text()
call, tail = callback_contract(text)
# Each missing-refresh variant must fail the intended assertion, not an unrelated
# helper rule. These strings are never written to disk or executed as VM code.
for region, pattern, expected in (
    (call, resolution, 'CALL must refresh immediately after resolution'),
    (tail, resolution, 'TAILCALL must refresh immediately after resolution'),
    (call, returned, 'CALL must hold result, refresh, then store without intervening callback/poll'),
):
    match = pattern.search(region)
    assert match and match.group().count(refresh) == 1
    damaged_region = region[:match.start()] + match.group().replace(refresh, '', 1) + region[match.end():]
    assert text.count(region) == 1
    damaged = text.replace(region, damaged_region, 1)
    try:
        callback_contract(damaged)
    except AssertionError as error:
        assert str(error) == expected, 'negative check failed for the wrong reason'
    else:
        raise AssertionError('missing refresh was accepted: ' + expected)

# The old no-optimization sentinel described the historical correctness-only
# patch scope. Its replacement locks down the reviewed positive helper contract.
helper = text.split('static Bender bender_method_invoke(', 1)[1].split('/* Call a non function', 1)[0]
receiver = helper.split('case BENDER_TUPLE: {', 1)[1].split('        default:', 1)[0]
expected_receiver = '''
    if (argc != 1) {
        bender_panicf("%v called with %d arguments, possibly expected 1", method, argc);
    }
    if (bender_checktype(method, BENDER_ARRAY) && bender_checkint(argv[0])) {
        int32_t index = bender_unwrap_integer(argv[0]);
        BenderArray *array = bender_unwrap_array(method);
        if (index >= 0 && index < array->count) {
            return array->data[index];
        }
    }
    return bender_in(method, argv[0]);
}
'''
assert re.sub(r'\s+', ' ', receiver).strip() == re.sub(r'\s+', ' ', expected_receiver).strip(), 'ARRAY guard must follow arity, validate before conversion, and fall back once'
assert helper.count('return bender_in(method, argv[0]);') == 1
for name in ('test-vm-callback-refresh.c', 'test-vm-callable-array.c'):
    fixture = (root / 'test/c' / name).read_text()
    assert 'bender_fiber_setcapacity(' not in fixture, 'no deliberate backing relocation in ordinary fixture'
    assert '--stack-relocation' not in fixture
print('AI-authored corrected callback/ARRAY source-order contract and three negative checks passed')

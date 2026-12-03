"""AI-authored experimental AOT lowering of local numeric scan loops.

The compiler specializes *operations and operand relationships*, not a
function. The resulting image contains C bodies with constant slot numbers.
An exact live-word check binds a body to the operations it replaces, even
for VM-only functions. No change to the descriptor verifier/bytecode ABI.
"""

from pathlib import Path

HERE = Path(__file__).resolve().parent
OPS = {"lt": "<", "gt": ">", "lte": "<=", "gte": ">="}


def regions(path):
    defs = {}
    for line in path.read_text().splitlines():
        tag, *args = line.split("\t")
        if tag == "D":
            ident, name = args
            name = bytes.fromhex(name).decode("utf-8", "replace")
            bc = []
            defs[int(ident)] = name, bc
        else:
            pc, word, ins = args
            assert tag == "I" and int(pc) == len(bc)
            op, *operands = ins.split()
            bc.append((op, [int(v) for v in operands], int(word)))
    sites = []
    for ident, (name, bc) in defs.items():
        for k in range(len(bc) - 5):  # also need a real fall-through exit
            (load, r, _), (cmp, c, _), (branch, b, _), (step, u, _), (jump, j, _) = bc[k : k + 5]
            if load != "call1" or cmp not in OPS or branch != "jmpno" or jump != "jmp":
                continue
            elem, array, idx = r
            test, lhs, pivot = c
            if (
                lhs != elem
                or b != [test, 3]
                or j != [-4]
                or step not in ("addim", "subim")
                or u != [idx, idx, 1]
                or len({array, idx, pivot, elem, test}) != 5
            ):
                continue
            sites.append(
                {
                    "id": ident,
                    "function": name,
                    "head": k,
                    "array": array,
                    "idx": idx,
                    "pivot": pivot,
                    "elem": elem,
                    "test": test,
                    "cmp": OPS[cmp],
                    "delta": 1 if step == "addim" else -1,
                    "words": [word for _, _, word in bc[k : k + 5]],
                }
            )
    return sites


def emit(sites):
    template = (HERE / "scan.inc").read_text()
    seen = {}
    bodies = []
    dispatch = []
    for site in sites:
        words = tuple(site["words"])
        if words in seen:
            continue
        n = len(seen)
        seen[words] = n
        body = template
        for key in ("array", "idx", "pivot", "elem", "test", "cmp", "delta"):
            body = body.replace("@" + key + "@", str(site[key]))
        bodies.append(body.replace("@id@", str(n)))
        guard = " && ".join(f"h[{i}] == {w}u" for i, w in enumerate(words))
        last = max(site[k] for k in ("array", "idx", "pivot", "elem", "test"))
        dispatch.append(f"if ({guard} && d->slotcount > {last}) return ascan_{n}(v,d,s,pc,h);")
    return (
        "\n".join(bodies)
        + """
int ascan_try(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    extern const int ascan_enabled;
    if (!ascan_enabled || native_stepping) return 0;
    BenderVM *v = &bender_vm;
    if (v->profile_table || bender_native_force_deopt || f->stack_overflowed ||
        (f->flags & BENDER_FIBER_BREAKPOINT) || f->stacktop != f->stackstart ||
        f->stacktop >= f->maxstack) return 0;
    uint32_t *h = *pc;
    if (d->bytecode_length - (h - d->bytecode) < 6) return 0;
    Bender *s = f->data + f->frame;
    if (bender_stack_frame(s)->func->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
"""
        + "\n".join(dispatch)
        + "\nreturn 0;\n}\n"
    )


def once(s, old, new):
    if s.count(old) != 1:
        raise ValueError("unsupported runtime or emitter: " + old)
    return s.replace(old, new)


def compile_runtime(source, sites):
    anchor = "static BENDER_THREAD_LOCAL int native_stepping;"
    prelude = (HERE / "audit.inc").read_text()
    source = once(source, anchor, anchor + "\n" + prelude + "\n" + emit(sites))
    anchor = "    VM_OP(JOP_CALL_1) \\\n    vm_superop_call(stack[C]);"
    # Keep unrelated fused calls out of the slow guard/whole-window path.
    heads = sorted({s["words"][0] for s in sites})
    first = " || ".join(f"*pc == {w}u" for w in heads) or "0"
    return once(
        source,
        anchor,
        r"""    VM_OP(JOP_CALL_1) { \
      if (@first@) { \
        uint32_t *next_ = pc; int rc_ = ascan_try(fiber, func->def, &next_); \
        if (rc_) { pc = next_; \
            if (rc_ == 2) { fiber->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP; \
                vm_return(BENDER_SIGNAL_INTERRUPT, bender_wrap_nil()); } \
            vm_next(); \
        } \
      } \
      vm_superop_call(stack[C]); \
    }""".replace("@first@", first),
    )


def compile_native(source, sites, enabled):
    # An existing executor dispatches directly to its own C labels. Reuse
    # its normal call ladder on a pre-effect miss. No widened admission.
    for site in sites:
        ident, k = site["id"], site["head"]
        start = f"static BenderNativeStep nx_{ident}(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {{"
        if start not in source:
            continue
        before, body = source.split(start, 1)
        body, tail = body.split(f"static const BenderNativeCode nx_{ident}_code", 1)
        head = f"\nL{k}:;\n"
        hook = f"""{{ uint32_t *scan_pc = d->bytecode + {k};
extern int ascan_try(BenderFiber *, BenderFuncDef *, uint32_t **);
int rc = ascan_try(f,d,&scan_pc);
if (rc == 2) NX_EXIT(scan_pc-d->bytecode,BENDER_NATIVE_INTERRUPT);
if (rc == 1) NX_EXIT(scan_pc-d->bytecode,BENDER_NATIVE_VM);
}}\n"""
        body = once(body, head, head + hook)
        source = before + start + body + f"static const BenderNativeCode nx_{ident}_code" + tail
    return source + f"\nconst int ascan_enabled = {int(enabled)};\n"


def explain(sites):
    ids = {}
    rows = [dict(s, body=ids.setdefault(tuple(s["words"]), len(ids))) for s in sites]
    return {
        "kind": "ahead-of-time plan, not execution counts",
        "sites": rows,
        "proved": "distinct slots; stable pivot/receiver; unit stride; two original polls per continuing iteration",
        "guarded": "live bytecode, observer/stack state, array, numeric pivot and elements, integral in-bounds index",
        "representation": "boxed array elements; raw index and pivot in the scan; original slots visible at exits",
        "fallback": "original instruction before an unhandled effect; writes, recursive calls and other loops unchanged",
    }

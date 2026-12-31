"""Validate closed benchmark functions and emit straight-line CL / TAGBODY peers.

AI-authored by OpenAI GPT-6.2 Astra. Only the typed literal allowlist enters
either reader; captured descriptions, names and source paths are never code.
"""
import math
import struct


class Refusal(ValueError):
    pass


BINARY = {
    "add": "+", "sub": "-", "mul": "*", "div": "/",
    "addd": "+", "subd": "-", "muld": "*", "divd": "/",
    "divf": "peer-div-floor", "mod": "peer-mod", "rem": "peer-rem",
    "sl": "peer-shl", "sr": "peer-shr", "sru": "peer-ushr",
}
ORDER = {"lt": "<", "gt": ">", "lte": "<=", "gte": ">="}
BIT = {"band": "logand", "bor": "logior", "bxor": "logxor"}
LOAD = {"ldn": ":b-nil", "ldt": ":b-true", "ldf": ":b-false"}
BRANCH = {"jmpif": "peer-truthy", "jmpno": "peer-truthy",
          "jmpnn": None, "jmpni": None}
READS = {"len", "in", "get", "inim", "geti"}
PUSH = {"push": "r", "push2": "rr", "push3": "rrr"}
CONSTRUCT = {"mktup": "parens", "mkbtp": "brackets", "mkarr": "array"}
FORMATS = {
    "noop": "", "retn": "", "ret": "r", "ldi": "rs", "ldc": "rc",
    "movn": "rr", "movf": "rr", "bnot": "rr", "len": "rr", "jmp": "j",
    **dict.fromkeys(LOAD, "r"), **dict.fromkeys(BRANCH, "rj"),
    **PUSH, **dict.fromkeys(CONSTRUCT, "r"),
    **dict.fromkeys(set(BINARY) | set(ORDER) | set(BIT) |
                    {"eq", "neq", "cmp", "in", "get"}, "rrr"),
    **dict.fromkeys(("addim", "subim", "mulim", "divim", "ltim", "gtim",
                     "eqim", "neqim", "slim", "srim", "sruim"), "rri"),
    **dict.fromkeys(("bandim", "borim", "bxorim", "inim", "geti"), "rru"),
}


def binary64(value):
    if type(value) not in (int, float, str):
        raise Refusal("invalid number")
    try:
        x = (float.fromhex(value) if isinstance(value, str) and "0x" in value.lower()
             else float(value))
    except (ValueError, OverflowError):
        raise Refusal("invalid or unrepresentable number") from None
    if not math.isfinite(x) or (type(value) is int and x != value):
        raise Refusal("nonfinite or inexact numeric literal")
    return x


def cl_number(x):
    # Construct even subnormals and signed zero from their exact payload.
    hi, lo = struct.unpack(">iI", struct.pack(">d", x))
    return f"#.(sb-kernel:make-double-float {hi} {lo})"


def literal(item):
    if isinstance(item, dict):
        kind, value = item.get("type"), item.get("value")
    else:
        kinds = {int: "number", float: "number", str: "string", bool: "boolean", type(None): "nil"}
        kind, value = kinds.get(type(item)), item
    if kind == "nil":
        return "nil", ":b-nil"
    if kind == "boolean" and type(value) is bool:
        return ("true", ":b-true") if value else ("false", ":b-false")
    if kind == "number":
        if value in ("+inf", "-inf"):
            negative = value == "-inf"
            return ("math/-inf" if negative else "math/inf",
                    "sb-ext:double-float-" + ("negative" if negative else "positive") + "-infinity")
        x = binary64(value)
        return x.hex(), cl_number(x)
    if kind == "tuple":
        syntax, items = item.get("syntax"), item.get("items")
        if syntax not in ("brackets", "parens") or not isinstance(items, list) or len(items) > 128:
            raise Refusal("invalid or oversized tuple constant")
        if any(isinstance(x, dict) and x.get("type") == "tuple" for x in items):
            raise Refusal("nested tuple literal outside flat constant domain")
        fields = [literal(x) for x in items]
        constructor = "tuple" if syntax == "parens" else "tuple/brackets"
        return ("(" + constructor + " " + " ".join(b for b, _ in fields) + ")",
                f"(make-peer-tuple :kind :{syntax} :items (vector " + " ".join(cl for _, cl in fields) + "))")
    if kind in ("keyword", "symbol", "string"):
        try:
            if isinstance(value, dict) and value.get("type") == "string":
                encoding, text = value.get("encoding"), value.get("value")
            else:
                encoding = item.get("encoding") if isinstance(item, dict) else None
                text = value
            if not isinstance(text, str) or encoding not in (None, "hex"):
                raise Refusal("unknown string representation")
            data = bytes.fromhex(text) if encoding == "hex" else text.encode("utf-8")
        except (ValueError, UnicodeError):
            raise Refusal("invalid literal bytes") from None
        if len(data) > 2048:
            raise Refusal("text literal exceeds 2048-byte bound")
        # A sequence of hex escapes is valid for all bytes, including NUL.
        text = '"' + "".join(f"\\x{byte:02x}" for byte in data) + '"'
        ben = text if kind == "string" else f"({kind} {text})"
        octets = " ".join(map(str, data))
        return ben, f"(make-peer-text :kind :{kind} :octets #({octets}))"
    raise Refusal(f"unsupported or ambiguous constant type: {kind!r}")


def check(row):
    arity, slots = row.get("arity"), row.get("slots")
    if type(arity) is not int or not 0 <= arity <= 32:
        raise Refusal("invalid or unsupported arity (0..32)")
    if type(slots) is not int or not arity <= slots <= 256:
        raise Refusal("invalid or unsupported slot count (0..256)")
    for key in ("min_arity", "min-arity", "max_arity", "max-arity"):
        if key in row and row[key] != arity:
            raise Refusal("non-fixed arity")
    if row.get("namedargs") is not None:
        raise Refusal("unsupported named arguments")
    for key in ("vararg", "structarg", "captures", "environments",
                "defs", "children", "environment_count", "capture_count", "child_count"):
        if row.get(key):
            raise Refusal(f"unsupported function metadata: {key}")
    # Public FuncDef flags in src/include/bender.h: allow codegen generation
    # and presence of metadata sections only. In particular an intrinsic tag,
    # an FFI alias or a closure requirement cannot silently become a plain asm.
    metadata_flags = 0x60000000 | 0x00FC0000
    flags = row.get("flags", 0)
    if type(flags) is not int or flags & ~metadata_flags:
        raise Refusal("intrinsic, special-entry or unknown function flags")
    code = row.get("instructions")
    if not isinstance(code, list) or not 0 < len(code) <= 1024:
        raise Refusal("missing instructions or function exceeds 1024 instructions")
    constants = row.get("constants")
    if not isinstance(constants, list) or len(constants) > 256:
        raise Refusal("missing constant pool or pool exceeds 256 entries")
    for pc, ins in enumerate(code):
        if not isinstance(ins, list) or not ins or not isinstance(ins[0], str):
            raise Refusal(f"undecoded instruction at pc {pc}")
        op, *args = ins
        fmt = FORMATS.get(op)
        if fmt is None:
            raise Refusal(f"unsupported opcode: {op}")
        if len(args) != len(fmt) or any(type(x) is not int for x in args):
            raise Refusal(f"invalid operands at pc {pc}")
        ranges = {"r": (0, slots), "s": (-32768, 32768), "i": (-128, 128),
                  "u": (0, 256), "c": (0, len(constants)), "j": (-pc, len(code) - pc)}
        for mode, n in zip(fmt, args):
            low, high = ranges[mode]
            if not low <= n < high:
                raise Refusal(f"{op} operand out of range at pc {pc}")
    if any(ins[0] in PUSH or ins[0] in CONSTRUCT for ins in code):
        if any(ins[0].startswith("jmp") and ins[-1] <= 0 for ins in code):
            raise Refusal("allocation or push on potentially cyclic control flow")
        if sum(ins[0] in CONSTRUCT for ins in code) > 16:
            raise Refusal("constructor count exceeds bounded object domain")
    if code[-1][0] not in ("jmp", "ret", "retn"):
        raise Refusal("instruction stream falls through end")
    words = row.get("words", row.get("bytecode-words"))
    if words is not None and (not isinstance(words, list) or len(words) != len(code)
                              or any(type(x) is not int or not 0 <= x < 2**32 for x in words)):
        raise Refusal("malformed raw bytecode words")
    return [literal(x) for x in constants], words


def statement(pc, ins, literals):
    op, *args = ins
    regs = [f"r{n}" for n in args]
    if op in ("retn", "ret"):
        return f"(return-from result {regs[0] if regs else ':b-nil'})"
    if op == "noop":
        return ""
    if op in PUSH:
        return "(progn " + " ".join(f"(push {r} pending)" for r in regs) + ")"
    if op == "jmp":
        return f"(go pc{pc + args[0]})"
    if op in BRANCH:
        condition = (f"(peer-truthy {regs[0]})" if BRANCH[op]
                     else f"(eq {regs[0]} :b-nil)")
        action = "when" if op in ("jmpif", "jmpni") else "unless"
        return f"({action} {condition} (go pc{pc + args[1]}))"
    dest = regs[0]
    if op in LOAD:
        expr = LOAD[op]
    elif op in CONSTRUCT:
        expr = "(coerce (nreverse (shiftf pending nil)) 'vector)"
        if op != "mkarr":
            expr = f"(make-peer-tuple :kind :{CONSTRUCT[op]} :items {expr})"
    elif op == "ldi":
        expr = f"{args[1]}d0"
    elif op == "ldc":
        expr = literals[args[1]][1]
    elif op == "movn":
        expr = regs[1]
    elif op == "movf":
        expr, dest = regs
    elif op == "bnot":
        expr = f"(float (lognot (peer-i32 {regs[1]})) 1d0)"
    elif op == "len":
        expr = f"(float (length (peer-sequence {regs[1]})) 1d0)"
    else:
        left, right = regs[1:]
        if FORMATS[op][-1] in "iu":
            right = f"{args[2]}d0"
            op = op[:-2] if op.endswith("im") else op[:-1]
        if op in ORDER:
            expr = f"(peer-boolean ({ORDER[op]} {left} {right}))"
        elif op in ("eq", "neq"):
            eq = f"(peer-equal {left} {right})"
            expr = f"(peer-boolean {eq if op == 'eq' else f'(not {eq})'})"
        elif op == "cmp":
            expr = f"(cond ((< {left} {right}) -1d0) ((> {left} {right}) 1d0) (t 0d0))"
        elif op in BIT:
            expr = f"(float ({BIT[op]} (peer-i32 {left}) (peer-i32 {right})) 1d0)"
        elif op in ("in", "get"):
            expr = f"(peer-get {left} {right} {'t' if op == 'in' else 'nil'})"
        else:
            expr = f"({BINARY[op]} {left} {right})"
    return f"(setf {dest} {expr})"


def inputs(row):
    """Choose arguments before executing either side. All cases must succeed."""
    arity = row["arity"]
    if not arity:
        return [[]]
    # Only classify direct, still-unwritten parameters. A wrong inference
    # remains visible as an execution failure, never a discarded sample.
    live = set(range(arity))
    vectors, indices, conditions = set(), set(), set()
    # Straight-line destructuring can read keyword fields instead of array
    # indices. Use only directly reaching literal keys, never descriptions
    # or source text. AI-authored by OpenAI GPT-6.3 Astra.
    fields, keywords = {}, {}
    linear = not any(ins[0].startswith("jmp") for ins in row["instructions"])
    for op, *args in row["instructions"]:
        if op in READS and args[1] in live:
            vectors.add(args[1])
            if linear and op in ("in", "get") and args[2] in keywords:
                keys = fields.setdefault(args[1], [])
                if keywords[args[2]] not in keys:
                    keys.append(keywords[args[2]])
        if op in ("in", "get") and args[2] in live:
            indices.add(args[2])
        if op in BRANCH and args[0] in live:
            conditions.add(args[0])
        if args and op not in BRANCH and op not in PUSH and op not in ("ret", "jmp"):
            dest = args[1] if op == "movf" else args[0]
            live.discard(dest)
            keywords.pop(dest, None)
            if op == "ldc":
                item = row["constants"][args[1]]
                if isinstance(item, dict) and item.get("type") == "keyword":
                    keywords[dest] = item
    params = [1, 3, 7, -2, 4]
    answers = []
    for i in range(len(params)):
        case = []
        for p in range(arity):
            if p in fields:
                case.append({"fields": [[key, params[(p + j + i) % len(params)]]
                                        for j, key in enumerate(fields[p])]})
            elif p in vectors:
                case.append([params[(p + j + i) % len(params)] for j in range(5 + i % 3)])
            elif p in indices:
                case.append((i + p) % 5)
            else:
                case.append(params[(p + i) % len(params)])
        answers.append(case)
    for value in (None, False, True):
        if conditions:
            answers.append([value if p in conditions else arg for p, arg in enumerate(answers[0])])
    ops = {ins[0] for ins in row["instructions"]}
    if not (vectors or indices or any(op.startswith("jmp") for op in ops)):
        if not ops.intersection({op for op in FORMATS if op.startswith(("b", "sl", "sr"))}):
            answers.append([p + 0.5 for p in range(arity)])
    return answers


def arg_text(arg):
    if isinstance(arg, dict):
        fields = [(literal(key), value) for key, value in arg["fields"]]
        return ("@{" + " ".join(f"{b} {x}" for (b, _), x in fields) + "}",
                "(make-peer-record :fields (list " +
                " ".join(f"(cons {cl} {x}d0)" for (_, cl), x in fields) + "))")
    if isinstance(arg, list):
        return ("@[" + " ".join(map(str, arg)) + "]",
                "(vector " + " ".join(f"{x}d0" for x in arg) + ")")
    if arg is None or type(arg) is bool:
        return literal(arg)
    return str(arg), f"{arg}d0"


def generate(row, index, limit):
    literals, words = check(row)
    code, slots, arity = row["instructions"], row["slots"], row["arity"]
    regs = [f"r{i}" for i in range(slots)]
    labels = {pc + ins[-1] for pc, ins in enumerate(code) if ins[0].startswith("jmp")}
    body = []
    for pc, ins in enumerate(code):
        if pc in labels:
            body.append(f"   pc{pc}")
        form = statement(pc, ins, literals)
        if form:
            body.append(f"    {form} ; pc {pc}")
    name = f"generated-peer-{index}"
    cases = inputs(row)
    params = [f"a{i}" for i in range(arity)]
    locals_ = " ".join(f"({r} {params[i] if i < arity else ':b-nil'})" for i, r in enumerate(regs))
    if any(ins[0] in PUSH or ins[0] in CONSTRUCT for ins in code):
        locals_ += " (pending nil)"
    # Declarations only constrain external sample inputs. Bytecode can later
    # write a value of a different type to that parameter's register.
    decls = ["(optimize (speed 2) (safety 2))"]
    for i, a in enumerate(params):
        if all(type(case[i]) in (int, float) for case in cases):
            decls.append(f"(type double-float {a})")
        if all(isinstance(case[i], list) for case in cases):
            decls.append(f"(type simple-vector {a})")
    ben_cases, cl_cases = [], []
    for case in cases:
        args = [arg_text(x) for x in case]
        ben_cases.append("[" + " ".join(b for b, _ in args) + "]")
        cl_cases.append("(list " + " ".join(cl for _, cl in args) + ")")
    cl = (f"(defun {name} ({' '.join(params)})\n (declare {' '.join(decls)})\n"
          f" (let ({locals_})\n  (block result (tagbody\n"
          + "\n".join(body) + "\n  ))))\n"
          + f"(peer-exercise {index} '{name} (list {' '.join(cl_cases)}))\n")
    bytecode = " ".join("(" + " ".join(map(str, ins)) + ")" for ins in code)
    pool = "[" + " ".join(b for b, _ in literals) + "]"
    raw_words = "nil" if words is None else "@[" + " ".join(map(str, words)) + "]"
    ben = (f"(peer-exercise {index} {{:arity {arity} :slotcount {slots} "
           f":constants {pool} :bytecode '@[{bytecode}]}} "
           f"{raw_words} [{' '.join(ben_cases)}] {limit})\n")
    return ben, cl, cases

"""Recount physical Mandelbrot leaf metrics from linked AArch64 disassembly.

AI-authored by OpenAI GPT-6.2 Sol Fast.
"""

import hashlib
import re


INSTRUCTION = re.compile(r"^[ \t]*([0-9a-f]+):[ \t]+(.+)$", re.M)
DIRECT_BRANCH = re.compile(r"b(?:\.[a-z]+)?|(?:cb|tb)n?z")
BRANCH_TARGET = re.compile(r"(?<=[ ,])((?:0x)?[0-9a-f]+)(?: <[^>]+>)?$")
SP_MEMORY = re.compile(r"\[sp(?:,|\])")
SP_WRITEBACK = re.compile(r"\[sp(?:,[^\]]*)?\](?:!|,)")
SP_DESTINATION = re.compile(r"^\S+ w?sp(?:,|$)")


def leaf_instructions(disassembly, target, label):
    start = re.search(rf"^[ \t]*0*{target:x}:", disassembly, re.M)
    leaf = []
    if start:
        for row in INSTRUCTION.finditer(disassembly, start.start()):
            if int(row[1], 16) != target + 4 * len(leaf):
                break
            ins = re.split(r";|//", row[2], maxsplit=1)[0].strip()
            leaf.append(re.sub(r"\s+", " ", ins).replace(", ", ","))
            if leaf[-1] in ("ret", "ret x30"):
                return leaf
    raise RuntimeError(f"{label}: linked ARM64 leaf has no contiguous return")


def immediate(value):
    return rf"#(?:{value}|{value:#x})"


def check_frame(leaf, frame, label):
    updates = [index for index, ins in enumerate(leaf) if SP_DESTINATION.match(ins)]
    valid = updates == ([1, len(leaf) - 2] if frame else [])
    if frame and valid:
        load_frame = rf"movz? x17,{immediate(frame)}(?:,lsl {immediate(0)})?"
        frame_operand = rf"sp,sp,x17(?:,(?:lsl|uxtx)(?: {immediate(0)})?)?"
        valid = (re.fullmatch(load_frame, leaf[0]) and re.fullmatch(load_frame, leaf[-3])
                 and re.fullmatch(f"sub {frame_operand}", leaf[1])
                 and re.fullmatch(f"add {frame_operand}", leaf[-2]))
    if not valid or any(SP_WRITEBACK.search(ins) for ins in leaf):
        raise RuntimeError(f"{label}: linked ARM64 frame does not match frame={frame}")


def guard_instructions(leaf, target, miss, label, *, relative=False):
    """Validate local branches and render target names or leaf-relative indices."""
    for index, ins in enumerate(leaf):
        opcode = ins.split(" ", 1)[0]
        if opcode.startswith(("bl", "br")):
            raise RuntimeError(f"{label}: linked ARM64 leaf contains a call or indirect branch")
        if DIRECT_BRANCH.fullmatch(opcode):
            branch = BRANCH_TARGET.search(ins)
            address = int(branch[1], 16) if branch else -1
            dest, remainder = divmod(address - target, 4)
            if not (0 <= dest < len(leaf) and remainder == 0):
                raise RuntimeError(f"{label}: linked ARM64 branch leaves the physical leaf")
            if relative:
                ins = ins[:branch.start(1)] + f"@{dest}"
            elif dest == miss:
                ins = ins[:branch.start(1)] + "miss"
            elif dest == index + 2:
                ins = ins[:branch.start(1)] + "skip"
        yield ins


def arithmetic_guards(body):
    # Count only checks of an actual FP result or of the divisor used by FDIV.
    # A long guard must skip exactly one instruction on its non-miss path.
    arithmetic = r"(?:^|(?<=;))f(?:add|sub|mul|div) (d\d+),[^;]+;"
    infinity = rf"(?:{immediate(0x7ff0000000000000)}|{immediate(0x7ff0)},lsl {immediate(48)})"
    slow_nan = (rf"fmov x16,\1;and x17,x16,{immediate(0x7fffffffffffffff)};"
                rf"movz? x8,{infinity};cmp x17,x8;b\.ls skip;b miss;")
    fast_nan = r"fcmp \1,\1;(?:b\.vs miss|b\.vc skip;b miss);"
    shift = rf"(?:lsl x16,x16,{immediate(1)}|ubfiz x16,x16,{immediate(1)},{immediate(63)})"
    divide = (rf"(?:^|(?<=;))(?:fmov x16,(d\d+);{shift};cbnz x16,skip;b miss;fdiv d\d+,d\d+,\1"
              r"|fcmp (d\d+),#0(?:\.0+)?;(?:b\.eq miss|b\.ne skip;b miss);fdiv d\d+,d\d+,\2)(?=;)")
    return len(re.findall(arithmetic + f"(?:{slow_nan}|{fast_nan})", body)) + len(re.findall(divide, body))


def verify_leaf_metrics(disassembly, target, expected, label):
    target = int(target, 16)
    leaf = leaf_instructions(disassembly, target, label)
    frame = expected["frame_bytes"]
    check_frame(leaf, frame, label)
    # The emitter puts its miss instruction directly before the shared epilogue.
    miss = len(leaf) - (4 if frame else 2)
    if miss < 0 or leaf[miss] != "fmov d0,xzr":
        raise RuntimeError(f"{label}: linked ARM64 leaf is missing the miss exit")
    stack_ops = [ins.split(" ", 1)[0] for ins in leaf if SP_MEMORY.search(ins)]
    body = ";".join(guard_instructions(leaf, target, miss, label)) + ";"
    counts = dict(
        stack_loads=sum(op.startswith("ld") for op in stack_ops),
        stack_stores=sum(op.startswith("st") for op in stack_ops),
        arithmetic_guards=arithmetic_guards(body),
    )
    for key, count in counts.items():
        if count != expected[key]:
            raise RuntimeError(f"{label}: linked ARM64 {key}={count} does not match generated {key}={expected[key]}")
    if "instruction_count" in expected:
        if len(leaf) != expected["instruction_count"]:
            raise RuntimeError(f"{label}: linked ARM64 instruction count does not match generated count")
        body = "\n".join(guard_instructions(leaf, target, miss, label, relative=True))
        return hashlib.sha256(body.encode()).hexdigest()

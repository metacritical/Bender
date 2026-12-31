"""Generate the offline guide illustrations. AI-authored by OpenAI GPT-6.3 Astra."""
from html import escape
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1] / "docs" / "compiler"

# Each row contains one to three boxes. Explicit edges index adjacent rows.
# A missing edge list represents one-to-many, many-to-one or parallel flows.
def chart(name, title, rows, edges=None):
    width = max(map(len, rows)) * 280
    height = len(rows) * 122 + 12
    def center(i, j):
        return (2*j+1)*width//(2*len(rows[i])), 67 + i*122
    lines = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" role="img" aria-labelledby="title desc">',
             f'<title id="title">{escape(title)}</title>',
             '<desc id="desc">'+escape(". ".join("; ".join(row) for row in rows).replace("|", ", "))+'</desc>',
             '<style>text{font:16px system-ui,sans-serif;fill:#27445a;text-anchor:middle}.label{font-weight:700;font-size:18px;fill:#122c42}.end{fill:white}</style>',
             '<defs><marker id="arr" markerWidth="7" markerHeight="7" refX="6" refY="3" orient="auto"><path d="M0 0L6 3L0 6Z" fill="#436781"/></marker></defs>',
             '<rect width="100%" height="100%" rx="16" fill="#f5f9fc"/>']
    for i, row in enumerate(rows[:-1]):
        n = len(rows[i+1])
        pairs = (edges or {}).get(i)
        if pairs is None:
            assert len(row) == n or min(len(row), n) == 1
            pairs = [(j % len(row), j % n) for j in range(max(len(row), n))]
        for j, k in pairs:
            x, y = center(i, j)
            a, b = center(i+1, k)
            if len(row) == 3 and n == 2:
                a += -48 if x < a else 48
            lines.append(f'<path d="M{x} {y+42}V{y+58}H{a}V{b-44}" fill="none" stroke="#436781" stroke-width="2" marker-end="url(#arr)"/>')
    for i, row in enumerate(rows):
        for j, cell in enumerate(row):
            x, y = center(i, j)
            w = min(width//len(row)-24, 560)
            end = i == len(rows)-1
            fill, stroke = ("#17476a","#17476a") if end else (
                ("#fff4e6","#bd6819") if "libtcc" in cell else
                ("#e0f6f0","#258271") if "ARM64" in cell else ("white","#9ab7cb"))
            lines.append(f'<rect x="{x-w//2}" y="{y-42}" width="{w}" height="84" rx="12" fill="{fill}" stroke="{stroke}" stroke-width="2"/>')
            parts = cell.split("|")
            assert len(parts) <= 3
            for l, text in enumerate(parts):
                cls = ("label" if not l else "") + (" end" if end else "")
                lines.append(f'<text class="{cls}" x="{x}" y="{y+6+22*l-11*(len(parts)-1)}">{escape(text)}</text>')
    result = "\n".join(lines+["</svg>"])+"\n"
    file = ROOT / f"flow-{name}.svg"
    if "--check" in sys.argv:
        if result != file.read_text():
            raise SystemExit(f"stale diagram: {file}")
    else:
        file.write_text(result)

chart("routes", "Three compilation routes and four application builds", [
    ["Source and imports|Expand macros and compile bytecode|Optionally capture semantic SSA"],
    ["Whole-program optimization|Prove types and ranges · Plan guards and recovery|Use profiles to rank candidates"],
    ["Generated C|Clang compiles C objects|Production", "Direct ARM64|Allocate registers and|encode a relocatable object", "Generated C|libtcc compiles C objects|Prototype"],
    ["System linker or LLD|Clang drives the link", "libtcc linker|Prototype with target adaptations"],
    ["Executable and runtime|Dispatch each call using live guards"],
    ["Eligible AOT function|Run the registered executor", "VM fallback|Interpret or JIT eligible hot code"]
], {2: [(0,0),(1,0),(1,1),(2,1)]})
chart("parts", "Parallel compilation of generated C", [
    ["Source and imports|Bytecode and whole-program analysis"],
    ["Launcher|app.c", "Primary unit|app-native/native.c", "Additional units|native-part-1.c through|native-part-3.c"],
    ["launcher.o", "native.o", "native-2.o to native-4.o"],
    ["Link with runtime libraries|Application executable"]
])
chart("bootstrap", "Building Stage 1", [
    ["Runtime C sources|Host C compiler", "Core library|boot.ben"],
    ["Bootstrap interpreter|Serialize the core environment"],
    ["Compile and link|build/c/bender.c and shell"],
    ["Stage 1 compiler|build/bender"]
])
chart("stage2", "Building the experimental Stage 2 compiler", [
    ["Stage 1 reads native-tvec-cfg.ben"],
    ["Isolate helper|Include a restore function", "Analyze module|Emit native.c"],
    ["kernel.a|Unit image and factory", "kernel.c|Select helper descriptor"],
    ["Link shell and one runtime|build/bender-stage2"]
])
chart("guards", "Selecting a native helper", [
    ["Restored or live optimizer function"],
    ["Check eligibility|Enabled, compatible ABI, fixed arity, no captures|Verified bytecode matches the descriptor"],
    ["All checks pass|Attach native executor", "Any check fails|Keep VM bytecode"],
    ["VM bytecode remains available|Resume on native fallback"]
])
chart("application", "Compiling an application using Stage 2", [
    ["Source and imports|Expand macros and compile bytecode"],
    ["Whole-program analysis|Eligible loop analysis calls intersect-indexed"],
    ["Native helper|When verified", "VM helper|Fallback"],
    ["Select application specializations|Emit launcher, bytecode image and native C"],
    ["Host C compiler and linker|Application executable"]
])
chart("dispatch", "Build profiles and runtime dispatch", [
    ["Bender CLI|Run source directly in the VM or build an image"],
    ["Development|Packaged bytecode", "Release|Native by default", "Production|Extra WPO passes"],
    ["Launch image|Native builds include generated C and may link ARM64 objects"],
    ["Verified AOT entry|Check live guards", "VM dispatch|Interpret or JIT hot code"],
    ["On native guard failure|Recover live slots and resume at the required VM PC"]
])
chart("plans", "Proposed shared optimization pipeline", [
    ["Source, imports and build profile|Parse and expand once"],
    ["Executable bytecode|Preserve recovery state", "Early semantic SSA|Infer types and effects"],
    ["Shared plans|Analyze escapes and aliases; rank proven candidates"],
    ["VM lowering", "Native C", "Live JIT"],
    ["Shared guards and recovery|VM, fibers and garbage collection"]
])

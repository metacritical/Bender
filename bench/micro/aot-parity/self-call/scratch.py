"""AI-authored: narrowly admit the fib descriptor in a disposable runtime copy."""
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
SUITE = HERE.parents[1] / "upstream"


def bender_fib():
    suite = (SUITE / "bender/perf.ben").read_text()
    i = suite.index("(defn fib ")
    return suite[i:suite.index("# -----", i)]


def admit_fib_lds(original, witness=False):
    switch = "        switch (n->words[i] & 0xFF) {\n"
    anchor = switch + "            case JOP_NOOP: case JOP_RETURN: case JOP_RETURN_NIL:"
    assert original.count(anchor) == 1
    extra = "                extern const BenderNativeCode *const fib_watch;\n" if witness else ""
    guard = "(n != &fib_code && n != fib_watch)" if witness else "n != &fib_code"
    probe = f"""            case JOP_LOAD_SELF: {{
                extern const BenderNativeCode fib_code;
{extra}                if ({guard} || i != 0 || d->environments_length != 0) return 0;
                break;
            }}
"""
    return original.replace(anchor, anchor.replace(switch, switch + probe))

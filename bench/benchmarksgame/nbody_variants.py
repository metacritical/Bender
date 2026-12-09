"""AI-authored source-only nbody variants for bounded diagnostics."""
from qualification_runtime import replace_once


def reuse_variant(body):
    # Within each group, stores write the opposite index to the cached load.
    for src, target in (("j", "i"), ("i", "j")):
        load = f"(ms {src})"
        if body.count(load) != 3:
            raise ValueError(f"advance source changed: expected three uses of {load}")
        body = body.replace(load, f"mass-{src}")
        first = f"\n      (put vxs {target} "
        body = replace_once(body, first, f"\n      (def mass-{src} {load})" + first)
    return body

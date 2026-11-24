"""Independent structural checker. Neither proves runtime admission."""
import hashlib


def verify(words, cert):
    try:
        if type(words) is not list or not 22 <= len(words) <= 4096:
            return False
        if any(type(w) is not int or w < 0 or w > 0xffffffff or (w & 255) > 88 for w in words):
            return False
        if words[18:21] != [562, 2861, 723509]:
            return False
        incoming = {19: [], 20: []}
        for pc, w in enumerate(words):
            op = w & 255
            # Decode signed offsets without using the producer's target logic.
            dests = []
            if op == 28:
                displacement = (w >> 8) - ((w >> 31) << 24)
                dests.append(pc + displacement)
            elif op in (29, 30, 31, 32):
                displacement = (w >> 16) - ((w >> 31) << 16)
                dests.extend((pc + 1, pc + displacement))
            elif op not in (1, 3, 4, 54):
                dests.append(pc + 1)
            if any(x < 0 or x >= len(words) for x in dests):
                return False
            for dest in incoming:
                if dest in dests:
                    incoming[dest].append(pc)
        if incoming != {19: [18], 20: [19]}:
            return False
        encoded = b''.join(w.to_bytes(4, 'little') for w in words)
        expected = {'schema': 'conditional-call-cfg-v1',
                    'words_sha256_le': hashlib.sha256(encoded).hexdigest(),
                    'pcs': [18, 19, 20, 21], 'site_words': [562, 2861, 723509],
                    'predecessors': [[18], [19]],
                    'external': ['entry-provenance', 'stack-empty-before-push', 'argc-2-live',
                                 'live-callee-and-incarnation', 'source-poll-and-fallback',
                                 'stack-growth-gc', 'return-seam']}
        return type(cert) is dict and cert == expected
    except (TypeError, ValueError, OverflowError):
        return False

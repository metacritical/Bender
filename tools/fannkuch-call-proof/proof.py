"""AI-authored analysis only; not an admission or execution authority."""
import hashlib
import json

SITE = (18, 19, 20, 21)
# Snapshot decoded from reviewed generated nx_2_words, not a source-name identity.
EXPECTED = (562, 2861, 723509)  # push2 2 0; ldu 11 0 0; call 10 11
TERMINAL = {1, 3, 4, 54}


def target(pc, word, bits):
    value = word >> (32 - bits)
    return pc + (value - (1 << bits) if value & (1 << (bits - 1)) else value)


def digest(words):
    return hashlib.sha256(b''.join(w.to_bytes(4, 'little') for w in words)).hexdigest()


def prove(words):
    if type(words) is not list or not 22 <= len(words) <= 4096:
        raise ValueError('word-count')
    pred = [[] for _ in words]
    for pc, word in enumerate(words):
        if type(word) is not int or not 0 <= word <= 0xffffffff:
            raise ValueError('word')
        op = word & 255
        # Refuse debug bit and unknown or future opcodes, never mask bit 7.
        if op > 88:
            raise ValueError('opcode-or-breakpoint')
        if op == 28:
            successors = [target(pc, word, 24)]
        elif 29 <= op <= 32:
            successors = [pc + 1, target(pc, word, 16)]
        elif op in TERMINAL:
            successors = []
        else:
            successors = [pc + 1]
        for dest in set(successors):
            if not 0 <= dest < len(words):
                raise ValueError('out-of-range-edge')
            pred[dest].append(pc)
    if tuple(words[18:21]) != EXPECTED:
        raise ValueError('site-shape')
    if pred[19] != [18] or pred[20] != [19]:
        raise ValueError('side-entry')
    return {'schema': 'conditional-call-cfg-v1', 'words_sha256_le': digest(words),
            'pcs': list(SITE), 'site_words': list(EXPECTED),
            'predecessors': [pred[19], pred[20]],
            'external': ['entry-provenance', 'stack-empty-before-push', 'argc-2-live',
                         'live-callee-and-incarnation', 'source-poll-and-fallback',
                         'stack-growth-gc', 'return-seam']}


def main():
    import sys
    words = json.load(open(sys.argv[1]))
    print(json.dumps(prove(words), sort_keys=True, separators=(',', ':')))


if __name__ == '__main__':
    main()

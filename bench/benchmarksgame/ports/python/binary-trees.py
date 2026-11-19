# AI-authored (agent-generated) Python port of bench/benchmarksgame/binary-trees.ben.
# Same two-slot node shape and allocation/walk pattern as the reference.
# Usage: python3 binary-trees.py N
import sys


def bottom_up_tree(depth):
    if depth == 0:
        return [None, None]
    node = [None, None]
    node[0] = bottom_up_tree(depth - 1)
    node[1] = bottom_up_tree(depth - 1)
    return node


def item_check(tree):
    if tree[0] is not None:
        return 1 + item_check(tree[0]) + item_check(tree[1])
    return 1


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    min_depth = 4
    max_depth = min_depth if min_depth > n else n
    stretch_depth = max_depth + 1

    stretch = bottom_up_tree(stretch_depth)
    print("stretch tree of depth %d\t check: %d" % (stretch_depth, item_check(stretch)))
    stretch = None

    long_lived = bottom_up_tree(max_depth)

    d = min_depth
    while d <= max_depth:
        iterations = 1 << (max_depth - d + min_depth)
        check = 0
        for _ in range(iterations):
            check += item_check(bottom_up_tree(d))
        print("%d\t trees of depth %d\t check: %d" % (iterations, d, check))
        d += 2

    print("long lived tree of depth %d\t check: %d" % (max_depth, item_check(long_lived)))


if __name__ == "__main__":
    main()

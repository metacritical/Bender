/* AI-authored (agent-generated) C translation of the Programming-Language-
 * Benchmarks binarytrees program (bench/algorithm/binarytrees/3.rs / 1.js):
 * same algorithm, output format and depths; one malloc per node, tree freed
 * after each check (like the Rust Rc / GC'd versions drop trees).
 * Usage: binarytrees N */
#include <stdio.h>
#include <stdlib.h>

typedef struct Node { struct Node *l, *r; } Node;

static Node *create(int depth) {
	Node *n = malloc(sizeof(Node));
	if (depth > 0) { n->l = create(depth - 1); n->r = create(depth - 1); }
	else { n->l = n->r = NULL; }
	return n;
}
static int check(const Node *n) { return n->l ? 1 + check(n->l) + check(n->r) : 1; }
static void destroy(Node *n) { if (n->l) { destroy(n->l); destroy(n->r); } free(n); }

int main(int argc, char **argv) {
	int n = argc > 1 ? atoi(argv[1]) : 10;
	int min_depth = 4;
	int max_depth = min_depth + 2 > n ? min_depth + 2 : n;
	{
		int depth = max_depth + 1;
		Node *t = create(depth);
		printf("stretch tree of depth %d\t check: %d\n", depth, check(t));
		destroy(t);
	}
	Node *long_lived = create(max_depth);
	for (int d = min_depth; d <= max_depth; d += 2) {
		int iterations = 1 << (max_depth - d + min_depth);
		int chk = 0;
		for (int i = 0; i < iterations; i++) { Node *a = create(d); chk += check(a); destroy(a); }
		printf("%d\t trees of depth %d\t check: %d\n", iterations, d, chk);
	}
	printf("long lived tree of depth %d\t check: %d\n", max_depth, check(long_lived));
	destroy(long_lived);
	return 0;
}

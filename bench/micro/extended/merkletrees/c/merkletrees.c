/* AI-authored (agent-generated) C translation of the Programming-Language-
 * Benchmarks merkletrees program (bench/algorithm/merkletrees/1.rs): nodes
 * with optional hash/value, hash computed after creation, check validates.
 * Usage: merkletrees N */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct Node {
	bool has_hash, has_value;
	int64_t hash, value;
	struct Node *left, *right;
} Node;

static Node *create(int depth) {
	Node *n = malloc(sizeof(Node));
	n->has_hash = false; n->hash = 0;
	if (depth > 0) {
		n->has_value = false; n->value = 0;
		n->left = create(depth - 1); n->right = create(depth - 1);
	} else {
		n->has_value = true; n->value = 1; n->left = n->right = NULL;
	}
	return n;
}
static int64_t get_hash(const Node *n) { return n->has_hash ? n->hash : -1; }
static void cal_hash(Node *n) {
	if (n->has_hash) return;
	if (n->has_value) { n->hash = n->value; n->has_hash = true; }
	else if (n->left && n->right) {
		cal_hash(n->left); cal_hash(n->right);
		n->hash = get_hash(n->left) + get_hash(n->right); n->has_hash = true;
	}
}
static bool check(const Node *n) {
	if (!n->has_hash) return false;
	if (n->has_value) return true;
	if (n->left && n->right) return check(n->left) && check(n->right);
	return false;
}
static void destroy(Node *n) { if (n->left) destroy(n->left); if (n->right) destroy(n->right); free(n); }

int main(int argc, char **argv) {
	int n = argc > 1 ? atoi(argv[1]) : 10;
	int min_depth = 4;
	int max_depth = min_depth + 2 > n ? min_depth + 2 : n;
	{
		int depth = max_depth + 1;
		Node *t = create(depth);
		cal_hash(t);
		printf("stretch tree of depth %d\t root hash: %lld check: %s\n", depth, (long long)get_hash(t), check(t) ? "true" : "false");
		destroy(t);
	}
	Node *long_lived = create(max_depth);
	for (int d = min_depth; d <= max_depth; d += 2) {
		int iterations = 1 << (max_depth - d + min_depth);
		int64_t sum = 0;
		for (int i = 0; i < iterations; i++) { Node *t = create(d); cal_hash(t); sum += get_hash(t); destroy(t); }
		printf("%d\t trees of depth %d\t root hash sum: %lld\n", iterations, d, (long long)sum);
	}
	cal_hash(long_lived);
	printf("long lived tree of depth %d\t root hash: %lld check: %s\n", max_depth, (long long)get_hash(long_lived), check(long_lived) ? "true" : "false");
	destroy(long_lived);
	return 0;
}

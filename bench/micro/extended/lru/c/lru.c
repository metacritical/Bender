/* AI-authored (agent-generated) C translation of the Programming-Language-
 * Benchmarks LRU benchmark (same workload as bench/algorithm/lru/1.go etc.):
 * chained hash table keyed by int plus an intrusive doubly linked list for
 * recency.  Usage: lru SIZE N */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

typedef struct E { uint32_t key, value; struct E *prev, *next, *hnext; } E;
typedef struct { E **buckets; size_t nb; size_t size, len; E *head, *tail; } LRU;

static LRU *lru_new(size_t size) {
	LRU *l = calloc(1, sizeof(LRU));
	l->nb = 1; while (l->nb < size * 2) l->nb <<= 1;
	l->buckets = calloc(l->nb, sizeof(E *));
	l->size = size;
	return l;
}
static E **slot(LRU *l, uint32_t key) { return &l->buckets[(key * 2654435761u) & (l->nb - 1)]; }
static E *find(LRU *l, uint32_t key) { for (E *e = *slot(l, key); e; e = e->hnext) if (e->key == key) return e; return NULL; }
static void unlink_(LRU *l, E *e) {
	if (e->prev) e->prev->next = e->next; else l->head = e->next;
	if (e->next) e->next->prev = e->prev; else l->tail = e->prev;
}
static void push_back(LRU *l, E *e) {
	e->prev = l->tail; e->next = NULL;
	if (l->tail) l->tail->next = e; else l->head = e;
	l->tail = e;
}
static void touch(LRU *l, E *e) { if (l->tail != e) { unlink_(l, e); push_back(l, e); } }
static int lru_get(LRU *l, uint32_t key, uint32_t *out) {
	E *e = find(l, key); if (!e) return 0;
	touch(l, e); *out = e->value; return 1;
}
static void lru_put(LRU *l, uint32_t key, uint32_t value) {
	E *e = find(l, key);
	if (e) { e->value = value; touch(l, e); return; }
	if (l->len == l->size) {
		E *old = l->head; unlink_(l, old);
		E **pp = slot(l, old->key);
		while (*pp != old) pp = &(*pp)->hnext;
		*pp = old->hnext; free(old); l->len--;
	}
	e = malloc(sizeof(E)); e->key = key; e->value = value;
	E **s = slot(l, key); e->hnext = *s; *s = e;
	push_back(l, e); l->len++;
}

static uint64_t lcg(uint64_t *seed) { *seed = (1103515245ull * *seed + 12345ull) % (1ull << 31); return *seed; }

int main(int argc, char **argv) {
	int size = argc > 1 ? atoi(argv[1]) : 100;
	int n = argc > 2 ? atoi(argv[2]) : 1000;
	uint32_t mod = (uint32_t)size * 10;
	uint64_t s0 = 0, s1 = 1;
	long hit = 0, missed = 0;
	LRU *l = lru_new(size);
	for (int i = 0; i < n; i++) {
		uint32_t n0 = (uint32_t)(lcg(&s0) % mod);
		lru_put(l, n0, n0);
		uint32_t n1 = (uint32_t)(lcg(&s1) % mod), v;
		if (lru_get(l, n1, &v)) hit++; else missed++;
	}
	printf("%ld\n%ld\n", hit, missed);
	return 0;
}

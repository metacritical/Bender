/* AI-authored (agent-generated) driver implementing the sha256 benchmark
 * workload on top of Brad Conte's public-domain SHA-256 (sha256_bcon.c/.h from
 * B-Con/crypto-algorithms).
 *
 * Workload (workload defined by this suite):
 * for ROUNDS rounds, for each line of data.txt, append hex(sha256(line)) to
 * allHash; then print hex(sha256(all lines concatenated)) and
 * hex(sha256(allHash)).   Usage: sha256 ROUNDS   (reads data.txt from cwd) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sha256.h"

static void hex(const BYTE *d, char *out) {
	static const char *h = "0123456789abcdef";
	for (int i = 0; i < 32; i++) { out[2 * i] = h[d[i] >> 4]; out[2 * i + 1] = h[d[i] & 15]; }
}

int main(int argc, char **argv) {
	int rounds = argc > 1 ? atoi(argv[1]) : 2;
	FILE *f = fopen("data.txt", "rb");
	if (!f) { perror("data.txt"); return 1; }
	fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
	char *text = malloc(sz + 1);
	if (fread(text, 1, sz, f) != (size_t)sz) return 1;
	fclose(f); text[sz] = 0;

	/* split into lines */
	int nlines = 0; char **lines = malloc(sizeof(char *) * 1024); size_t *lens = malloc(sizeof(size_t) * 1024);
	char *p = text;
	while (*p) {
		char *e = strchr(p, '\n'); size_t len = e ? (size_t)(e - p) : strlen(p);
		if (len) { lines[nlines] = p; lens[nlines] = len; nlines++; }
		p += len + (e ? 1 : 0);
	}

	size_t cap = (size_t)rounds * nlines * 64;
	char *all = malloc(cap ? cap : 1); size_t alen = 0;
	SHA256_CTX ctx; BYTE digest[32];
	for (int r = 0; r < rounds; r++)
		for (int i = 0; i < nlines; i++) {
			sha256_init(&ctx); sha256_update(&ctx, (const BYTE *)lines[i], lens[i]); sha256_final(&ctx, digest);
			hex(digest, all + alen); alen += 64;
		}
	char out[65]; out[64] = 0;
	sha256_init(&ctx);
	for (int i = 0; i < nlines; i++) sha256_update(&ctx, (const BYTE *)lines[i], lens[i]);
	sha256_final(&ctx, digest); hex(digest, out); puts(out);
	sha256_init(&ctx); sha256_update(&ctx, (const BYTE *)all, alen); sha256_final(&ctx, digest); hex(digest, out); puts(out);
	return 0;
}

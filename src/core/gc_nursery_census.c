/* AI-authored reporting-only physical census. Included in the oracle unit.
 * The lists, not page->live or bump bytes, enumerate occupied identities. */
#if BENDER_NURSERY_COUNT
enum { BN_COVER = 1, BN_SHARED = 2, BN_DISABLED = 4, BN_DEINIT = 8,
       BN_OWNER = 16, BN_DEBT = 32, BN_WEAK = 64,
       BN_UNTRACKED = 128, BN_CURRENT = 256, BN_RETIRED = 512,
       BN_RETIRED_LISTED = 1024, BN_NP_OWNER = 2048 };
typedef struct { BenderSlabPage *page; size_t occupied, marked, first; unsigned blocked; } BNPage;
static size_t bn_page_index(BNPage *pages, size_t cap, BenderSlabPage *p) {
    size_t i = bn_mark_hash(p) & (cap - 1);
    while (pages[i].page && pages[i].page != p) i = (i + 1) & (cap - 1);
    return i;
}
static void bn_census(BNWalk *w) {
    BenderSlabState *ss = bender_vm.slab_state;
    if (!ss) return;
    BNState *s = w->state;
    size_t cap = 0;
    BNPage *pages = NULL;
    size_t page_count = 0;
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++)
        for (BenderSlabPage *p = ss->pages[cls]; p; p = p->next) page_count++;
    if (page_count > SIZE_MAX / 2) { bn_fail(s); return; }
    while (cap < page_count * 2)
        if (!bn_grow(s, (void **)&pages, &cap, sizeof(*pages))) {
            bender_free(pages); return;
        }
    if (cap) memset(pages, 0, cap * sizeof(*pages));
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++)
        for (BenderSlabPage *p = ss->pages[cls]; p; p = p->next)
            pages[bn_page_index(pages, cap, p)].page = p;
    /* Include quarantine and death-migration chains separately. The latter
     * retain live slots after their allocating fiber dies (gc_sweep.c); see
     * the independent physical recount in gc_sweep_heaps.c. Neither debt list
     * is eligible for page reclamation. No owner/sweep filter may omit slots. */
    for (size_t pass = 0; pass < ss->fibers_count + 3; pass++) {
        for (int kind = 0; kind < 3; kind++) {
            BenderGCObject *m = pass == ss->fibers_count + 2 ? bender_vm.sweep_pending[kind] :
                pass == ss->fibers_count + 1 ? bender_vm.gc_quarantine[kind] :
                pass == ss->fibers_count ? (kind == 0 ? bender_vm.blocks :
                    kind == 1 ? bender_vm.string_blocks : bender_vm.weak_blocks) :
                ss->fibers[pass]->heap_lists[kind];
            for (; m; m = m->data.next) {
                int type = m->flags & BENDER_MEM_TYPEBITS;
                if (type >= BENDER_MEMORY_TABLE_WEAKK && !bender_vm.nursery_weak_hazard) {
                    bender_gc_diag_printf("nursery census: missing sticky weak hazard\n"); w->errors++;
                }
                BenderSlabPage *p = bender_slab_page_for(m);
                if (!p) continue;
                BNPage *c = pages + bn_page_index(pages, cap, p);
                c->occupied++;
                c->marked += !!bender_gc_reachable(m);
                if (m->flags & BENDER_MEM_DISABLED) c->blocked |= BN_DISABLED;
                if (type != BENDER_MEMORY_TUPLE && type != BENDER_MEMORY_STRUCT &&
                    type != BENDER_MEMORY_STRING) c->blocked |= BN_DEINIT;
                if (pass >= ss->fibers_count + 1) c->blocked |= BN_DEBT;
            }
        }
    }
#if BENDER_NURSERY_PAGES
    /* AI-authored B5b: unlisted extents are occupied slots too. Collections
     * list them at entry, so this normally finds none; never omit them. */
    for (void *up = ss->nursery_pages.unlisted_head; up;) {
        BenderNurseryPageEntry *ue = bender_np_lookup(&ss->nursery_pages, up);
        BenderSlabPage *p = up;
        BNPage *c = pages + bn_page_index(pages, cap, p);
        for (size_t off = ue->extent_start; ue->extent_slot && off < ue->extent_end; off += ue->extent_slot) {
            BenderGCObject *m = (void *)((char *)BENDER_SLAB_SLOTS(p) + off);
            int type = m->flags & BENDER_MEM_TYPEBITS;
            c->occupied++;
            c->marked += !!bender_gc_reachable(m);
            if (m->flags & BENDER_MEM_DISABLED) c->blocked |= BN_DISABLED;
            if (type != BENDER_MEMORY_TUPLE && type != BENDER_MEMORY_STRUCT &&
                type != BENDER_MEMORY_STRING) c->blocked |= BN_DEINIT;
        }
        up = ue->unlisted_next;
    }
#endif
    /* The first-stamp stream and physical list scan are independent inputs. */
    for (size_t i = 0; i < s->mc; i++) if (s->marks[i].head) {
        BenderSlabPage *p = bender_slab_page_for(s->marks[i].head);
        if (p) pages[bn_page_index(pages, cap, p)].first += s->marks[i].count;
    }
    size_t partition[4] = {0}, occupied = 0, registered = 0;
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++)
        for (BenderSlabPage *p = ss->pages[cls]; p; p = p->next) {
            BNPage *c = pages + bn_page_index(pages, cap, p);
            registered++;
            if (p->live < 0 || c->occupied != (size_t)p->live) {
                c->blocked |= BN_COVER;
                bender_gc_diag_printf("nursery census: coverage mismatch page=%p occupied=%zu live=%d\n",
                        (void *)p, c->occupied, p->live); w->errors++;
            }
            if (c->first != c->marked) {
                bender_gc_diag_printf("nursery census: page first-mark mismatch page=%p first=%zu stamps=%zu\n",
                        (void *)p, c->first, c->marked); w->errors++;
            }
            if (p->mixed || !p->owner) c->blocked |= BN_SHARED;
#if BENDER_NURSERY_PAGES
            if (bender_np_routing()) {
                BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, p);
                if (!e) c->blocked |= BN_UNTRACKED;
                else {
                    #ifndef BENDER_NP_TEST_IGNORE_CURRENT
                    if (e->state == BENDER_NP_OPEN || p->cursor) c->blocked |= BN_CURRENT;
#endif
                    if (e->state == BENDER_NP_RETIRED) c->blocked |= BN_RETIRED;
                    if (e->state == BENDER_NP_RETIRED_LISTED) c->blocked |= BN_RETIRED_LISTED;
                    if (e->owner != p->owner) c->blocked |= BN_NP_OWNER;
                }
            }
#endif
#ifndef BENDER_NURSERY_TEST_OWNER_FILTER
            if (!bender_slab_page_sweepable(p, bender_vm.gc_minor_phase, w->owner)) c->blocked |= BN_OWNER;
#endif
#ifndef BENDER_NURSERY_TEST_IGNORE_WEAK
            if (bender_vm.nursery_weak_hazard) c->blocked |= BN_WEAK;
#endif
#ifdef BENDER_NURSERY_TEST_PAGE_DROP
            if (c->first) c->first--;
#endif
#ifdef BENDER_NURSERY_TEST_PAGE_DUP
            if (c->first) c->first++;
#endif
#if defined(BENDER_NURSERY_TEST_PAGE_DROP) || defined(BENDER_NURSERY_TEST_PAGE_DUP)
            if (c->first != c->marked) {
                bender_gc_diag_printf("nursery census: page first-mark mismatch\n"); w->errors++;
            }
#endif
            int category = c->blocked ? 3 : !c->marked ? 0 : c->marked == c->occupied ? 2 : 1;
            partition[category]++; occupied += c->occupied;
            for (int bit = 0; bit < 12; bit++)
                if (c->blocked & (1u << bit)) s->census_reasons[bit]++;
            bender_gc_diag_printf("nursery census: page=%p occupied=%zu marked=%zu first=%zu class=%s blocked=%s%s%s%s%s%s%s%s%s%s%s%s\n",
                    (void *)p, c->occupied, c->marked, c->first,
                    category == 3 ? "blocked" : category == 0 ? "dead" : category == 1 ? "partial" : "live",
                    c->blocked & BN_COVER ? "coverage," : "", c->blocked & BN_SHARED ? "shared," : "",
                    c->blocked & BN_DISABLED ? "disabled," : "", c->blocked & BN_DEINIT ? "deinit," : "",
                    c->blocked & BN_OWNER ? "non-target," : "", c->blocked & BN_DEBT ? "quarantine," : "",
                    c->blocked & BN_WEAK ? "weak," : "",
                     c->blocked & BN_UNTRACKED ? "untracked," : "",
                     c->blocked & BN_CURRENT ? "current," : "",
                     c->blocked & BN_RETIRED ? "retired," : "",
                     c->blocked & BN_RETIRED_LISTED ? "retired-listed," : "",
                     c->blocked & BN_NP_OWNER ? "nursery-owner," : "");
        }
    if (registered != page_count) {
        bender_gc_diag_printf("nursery census: page registry coverage mismatch\n"); w->errors++;
    }
    bender_gc_diag_printf("nursery census: pages=%zu occupied=%zu dead=%zu partial=%zu live=%zu blocked=%zu entry=%zu capacity=%zu bytes=%zu peak=%zu cap=%zu\n",
            registered, occupied, partition[0], partition[1], partition[2], partition[3],
            sizeof(BNPage), cap, s->stats.bytes, s->stats.peak, s->stats.cap);
    memcpy(s->census_partition, partition, sizeof(partition));
    s->census_occupied = occupied;
    bender_free(pages); s->stats.bytes -= cap * sizeof(*pages);
}
#endif

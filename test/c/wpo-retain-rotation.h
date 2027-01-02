/* Exercise the same writer from callers which keep ordinary int32 banks.
 * Paid work and result must remain private on an insufficient budget,
 * including an invalid destination index in a shorter array.
 * AI-authored by OpenAI GPT-6.3 Astra. */
static void check_staged_writer(void) {
    BenderArray src = {0}, dst = {0};
    int32_t decoded[128] = {0}, cells[128];
    BenderNativePollCache cache = BENDER_NATIVE_POLL_CACHE_INIT;
    src.count = 17;
    for (int i = 1; i <= 16; ++i) decoded[i] = 255 - i;
    bender_vm.quantum = 1;
    bender_vm.quantum_dormant = 0;
    for (int n = 1; n <= 16; ++n) {
        dst.count = n;
        for (int hi = 0; hi <= n; ++hi) {
            decoded[0] = hi;
            int cost = 2 * n + 3 + 3 * ((hi + 1) / 2);
            for (int left = cost; left <= cost + 1; ++left) {
                int32_t spent = -1;
                double result = -1;
                bender_vm.quantum_remaining = left;
                int ok = REVERSE_WRITER(&dst, &src, cells, decoded, &cache, &spent, &result);
                assert(ok == (hi < n && left > cost));
                assert(bender_vm.quantum_remaining == left);
                if (ok) {
                    assert(spent == cost && result == decoded[hi]);
                    for (int i = 0; i < n; ++i) assert(cells[i] == decoded[i > hi ? i : hi - i]);
                } else {
                    assert(spent == -1 && result == -1);
                }
            }
        }
    }
    bender_vm.quantum = bender_vm.quantum_remaining = 0;
}

/* Compare every poll budget across three complete writes. The destination
 * receives the reversed source, then indices 1..n-1 rotate left in place.
 * Check both arrays even when a later writer refuses. AI-authored by
 * OpenAI GPT-6.3 Astra. */
static void check_rotations(BenderTuple pair) {
    check_staged_writer();
    BenderFunction *caller = bender_unwrap_function(pair[0]);
    BenderFunction *leaf = bender_unwrap_function(pair[1]);
    BenderFuncDef *d = caller->def;
    assert(bender_native_register(caller, &CALLER));
    assert(bender_native_register(leaf, &LEAF));
    const uint32_t layout[] = {
        811, 1067, 197931, 84149795, 1115678, 65586, 1837, 460853, 134415110,
        16844883, 67883, 34146083, 395038, 17369605, 167840596, 185139516,
        17369349, 4294965788u, 134349116, 17040389, 4294962972u, 771
    };
    assert(d->slotcount == 12 && d->bytecode_length == 22);
    assert(!memcmp(d->bytecode, layout, sizeof layout));
    uint64_t initial = nx_retained_rotations;
    unsigned cases = 0;
    for (int n = 2; n <= 17; ++n) {
        int writer = 2 * n + 3 + 3 * (n / 2);
        int all = 3 * (writer + 2 * (n - 2) + 2);
        for (int budget = 2; budget <= all + 1; ++budget) {
            int wide = (budget % 7 == 0);
            Bender src[17], dst[17];
            BenderArray *a = bender_array(n), *b = bender_array(n);
            for (int i = 0; i < n; ++i) {
                dst[i] = bender_wrap_integer(-100 - i);
                src[i] = bender_wrap_integer(i == 0 ? n - 1 : i == 1 && wide ? 256 : 255 - i);
                bender_array_push(a, dst[i]);
                bender_array_push(b, src[i]);
            }
            Bender args[] = {bender_wrap_array(a), bender_wrap_array(b), bender_wrap_integer(n - 1)};
            BenderFiber *f = bender_fiber(caller, 256, 3, args);
            bender_gcroot(bender_wrap_fiber(f));
            bender_gcroot(args[0]);
            bender_gcroot(args[1]);
            Bender *s = f->data + f->frame;
            s[3] = s[4] = bender_wrap_integer(0);
            s[5] = bender_wrap_integer(3);
            s[6] = bender_wrap_true();
            for (int i = 7; i < 12; ++i) s[i] = bender_wrap_integer(-77);
            Bender want[12];
            memcpy(want, s, sizeof want);
            int left = budget, at = 5, calls = 0, rotations = 0;
            for (int pass = 0; pass < 3; ++pass) {
                if (left <= writer) break;
                ++calls;
                left -= writer;
                for (int i = 0; i < n; ++i) dst[i] = src[n - i - 1];
                want[7] = pair[1];
                want[8] = dst[0];
                want[3] = bender_wrap_number(bender_unwrap_number(want[3]) + bender_unwrap_number(dst[0]));
                at = 9;
                if (left <= 1) break;
                --left;
                want[8] = src[1];
                want[9] = bender_wrap_integer(1);
                for (int i = 1; i < n - 1; ++i) {
                    want[7] = bender_wrap_true();
                    want[10] = bender_wrap_integer(i + 1);
                    at = 14;
                    if (left <= 1) goto compare;
                    --left;
                    want[11] = src[i] = src[i + 1];
                    want[9] = want[10];
                    at = 17;
                    if (left <= 1) goto compare;
                    --left;
                }
                want[7] = bender_wrap_false();
                src[n - 1] = want[8];
                if (!wide && n > 2 && n <= 16) ++rotations;
                want[4] = bender_wrap_integer(pass + 1);
                at = 20;
                if (left <= 1) break;
                --left;
                want[6] = bender_wrap_boolean(pass < 2);
                at = pass == 2 ? 21 : 5;
            }
compare:;
            uint32_t *pc = bender_fiber_frame(f)->pc = d->bytecode + 5;
            attach(f);
            bender_vm.quantum = 1;
            bender_vm.quantum_dormant = 0;
            bender_vm.quantum_remaining = budget;
            uint64_t old = nx_retained_rotations, commits = nx_retained_calls;
            assert(CALLER.execute(f, d, &pc) == BENDER_NATIVE_VM);
            assert(pc == d->bytecode + at && bender_vm.quantum_remaining == left);
            assert(nx_retained_calls == commits + calls);
#if defined(__aarch64__) && defined(__ARM_NEON) && defined(__clang__) && \
    !defined(__AARCH64EB__) && !defined(BENDER_RETAIN_SCALAR)
            assert(nx_retained_rotations == old + rotations);
#else
            assert(nx_retained_rotations == old);
#endif
            assert(!memcmp(s, want, sizeof want) && f->stackstart == f->stacktop);
            assert(!memcmp(a->data, dst, n * sizeof(Bender)));
            assert(!memcmp(b->data, src, n * sizeof(Bender)));
            f->native_stack = f->native_stack_base = NULL;
            f->native_stack_size = 0;
            bender_vm.fiber = NULL;
            bender_fiber_frame(f)->pc = pc;
            if (at == 20 && calls == 3) {
                d->native_code = leaf->def->native_code = NULL;
                bender_vm.quantum_inherit = 1;
                Bender result;
                assert(bender_continue(f, bender_wrap_nil(), &result) == BENDER_SIGNAL_INTERRUPT);
                assert(bender_fiber_frame(f)->pc == pc);
                bender_putindex(args[1], n - 1, bender_wrap_integer(-93));
                bender_collect();
                bender_vm.quantum = 0;
                assert(bender_continue(f, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
                assert(result.u64 == want[3].u64 && b->data[n - 1].u64 == bender_wrap_integer(-93).u64);
                d->native_code = &CALLER;
                leaf->def->native_code = &LEAF;
            }
            bender_vm.quantum = bender_vm.quantum_remaining = 0;
            bender_gcunroot(args[0]);
            bender_gcunroot(args[1]);
            bender_gcunroot(bender_wrap_fiber(f));
            ++cases;
        }
    }
    printf("PASS retained rotations: %u budgets, %llu vector rotations, both arrays, slots and replay\n",
           cases, (unsigned long long)(nx_retained_rotations - initial));
}

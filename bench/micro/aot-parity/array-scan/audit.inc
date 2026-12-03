/* Research build only: refuse unknown targets rather than guessing at boxed
 * representation, FP mode, poll flags, or debugger instrumentation. */
#if !defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) || !defined(BENDER_USE_COMPUTED_GOTOS) || defined(BENDER_TTFX_SITE_PROFILE)
#error This diagnostic requires the supported native arm64 macOS runtime
#endif
#ifdef ASCAN_AUDIT
static BENDER_THREAD_LOCAL struct { unsigned long long reads,jumps,bounds,slow_cmp,park_read,park_jump; } as_counts[ASCAN_SITES];
#define AS_HIT(I,F) (++as_counts[I].F)
void ascan_report(void) {
    for (unsigned i=0; i<ASCAN_SITES; i++)
        fprintf(stderr,"scan-site %u %llu %llu %llu %llu %llu %llu\n", i,
                as_counts[i].reads, as_counts[i].jumps, as_counts[i].bounds,
                as_counts[i].slow_cmp, as_counts[i].park_read, as_counts[i].park_jump);
}
#else
#define AS_HIT(I,F) ((void)0)
#endif

"""AI-authored source-only synthetic hex warm receipt driver transformations.

These wrappers exercise one warmup and 64 checked source repetitions. The
stderr marker is a literal parser fixture, not a clock or proof of optimized
call retention. The caller must prevalidate inputs for the original drivers.
"""


C = (r'''    uint64_t warm = round_trip(values, count);
    uint64_t measured = round_trip(values, count);
    if (warm != measured) return 3;
    printf("%zu %" PRIu64 "\n", count, measured);
''', r'''    uint64_t warm = round_trip(values, count);
    for (int i = 0; i < 64; ++i) {
        __asm__ volatile("" ::: "memory");
        if (round_trip(values, count) != warm) return 3;
    }
    fprintf(stderr, "hex-warm-v1 synthetic 64 125000 1000000000\n");
    printf("%zu %" PRIu64 "\n", count, warm);
''')

RUST = ('''    let warm=round_trip(std::hint::black_box(&values));
    let measured=round_trip(std::hint::black_box(&values));
    assert_eq!(warm,measured);
    println!("{} {}",values.len(),measured);
''', '''    let warm=round_trip(std::hint::black_box(&values));
    for _ in 0..64 {
        assert_eq!(warm,round_trip(std::hint::black_box(&values)));
    }
    eprintln!("hex-warm-v1 synthetic 64 125000 1000000000");
    println!("{} {}",values.len(),warm);
''')

JULIA = ('''warm = round_trip(values)
measured = round_trip(values)
@assert warm == measured
println(length(values), " ", measured)
''', '''warm = round_trip(values)
for _ in 1:64
    @assert warm == round_trip(values)
end
println(stderr, "hex-warm-v1 synthetic 64 125000 1000000000")
println(length(values), " ", warm)
''')

SBCL = ('''       (warm (round-trip values))
       (measured (round-trip values)))
  (unless (= warm measured) (error "batch mismatch"))
  (format t "~d ~d~%" (length values) measured))
''', '''       (warm (round-trip values)))
  (dotimes (i 64)
    (unless (= warm (round-trip values)) (error "batch mismatch")))
  (format *error-output* "hex-warm-v1 synthetic 64 125 1000000~%")
  (format t "~d ~d~%" (length values) warm))
''')


TRANSFORMS = {'c':C, 'rs':RUST, 'jl':JULIA, 'lisp':SBCL}


def driver(kind, text):
    """Replace exactly one reviewed repeat-and-report block, not the kernel."""
    if kind not in TRANSFORMS:
        raise ValueError(f'unsupported synthetic hex driver: {kind!r}')
    old, new = TRANSFORMS[kind]
    if text.count(old) != 1:
        raise ValueError(f'{kind}: synthetic hex driver anchor must occur exactly once')
    return text.replace(old, new, 1)

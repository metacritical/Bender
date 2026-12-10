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


LATE_C = (r'''    for (int i = 0; i < 64; ++i) {
        __asm__ volatile("" ::: "memory");
        if (round_trip(values, count) != warm) return 3;
    }
''', r'''    if (count == 0 || values[0] != 0) return 2;
    for (int i = 0; i < 64; ++i) {
        if (i == 63) values[0] = 1;
        __asm__ volatile("" ::: "memory");
        if (round_trip(values, count) != warm) {
            if (i != 63) return 2;
            fputs("hex-warm late-repeat rejected\n", stderr);
            return 3;
        }
    }
''')

LATE_RUST = ('''    for _ in 0..64 {
        assert_eq!(warm,round_trip(std::hint::black_box(&values)));
    }
''', '''    if values.first() != Some(&0) { std::process::exit(2); }
    for i in 0..64 {
        if i == 63 { values[0] = 1; }
        let actual = round_trip(std::hint::black_box(&values));
        if warm != actual {
            if i != 63 { std::process::exit(2); }
            eprintln!("hex-warm late-repeat rejected");
            std::process::exit(3);
        }
    }
''')

LATE_JULIA = ('''for _ in 1:64
    @assert warm == round_trip(values)
end
''', '''if isempty(values) || values[1] != UInt32(0)
    exit(2)
end
for i in 1:64
    if i == 64
        values[1] = UInt32(1)
    end
    if warm != round_trip(values)
        i == 64 || exit(2)
        println(stderr, "hex-warm late-repeat rejected")
        exit(3)
    end
end
''')

LATE_SBCL = ('''  (dotimes (i 64)
    (unless (= warm (round-trip values)) (error "batch mismatch")))
''', '''  (unless (and (consp values) (= (first values) 0)) (sb-ext:exit :code 2))
  (dotimes (i 64)
    (when (= i 63) (setf (first values) 1))
    (unless (= warm (round-trip values))
      (unless (= i 63) (sb-ext:exit :code 2))
      (format *error-output* "hex-warm late-repeat rejected~%")
      (finish-output *error-output*)
      (sb-ext:exit :code 3)))
''')

LATE_TRANSFORMS = {'c':LATE_C, 'rs':LATE_RUST, 'jl':LATE_JULIA, 'lisp':LATE_SBCL}


def late_fault_driver(kind, text):
    """Mutate canonical zero input only at the last checked source replay."""
    source = driver(kind, text)
    edits = [LATE_TRANSFORMS[kind]]
    if kind == 'rs':
        binding = '    let values:Vec<u32>=contents.lines().map(|s|s.parse().unwrap()).collect();\n'
        edits.append((binding, binding.replace('let values', 'let mut values', 1)))
    for old, new in edits:
        if source.count(old) != 1:
            raise ValueError(f'{kind}: late-repeat fault anchor must occur exactly once')
        source = source.replace(old, new, 1)
    return source

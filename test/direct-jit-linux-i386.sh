#!/bin/sh
# AI-authored Linux IA-32 runtime qualification under QEMU user mode.
set -eu
exec </dev/null

source=${1:-"$(dirname "$0")/.."}
root=$(CDPATH='' cd "$source" && pwd)
# AI-authored: macOS /bin/sh can end a $(...) substitution at a case
# pattern's ')' even inside a quoted heredoc. Send the script literally;
# consume it in the container before giving the test commands empty stdin.
exec docker run -i --rm --pull=never --cpus=2 \
    --mount "type=bind,src=$root,dst=/source,readonly" \
    ruby:3.4 sh -ec 'script=$(cat); exec sh -ec "$script" </dev/null' <<'CONTAINER'
export LC_ALL=C
export DEBIAN_FRONTEND=noninteractive
work=$(mktemp -d)
timeout 120 apt-get -qq -o APT::Update::Error-Mode=any -o Acquire::Retries=0 \
    -o Acquire::http::Timeout=30 update
set -- qemu-user gcc-i686-linux-gnu libc6-dev-i386-cross python3
timeout -k 5 600 apt-get -q -o Acquire::Retries=0 -o Acquire::http::Timeout=30 \
    install -y --download-only --no-install-recommends "$@"
timeout -k 5 180 apt-get -qq install -y --no-download --no-install-recommends "$@" \
    >"$work/apt-install.log" 2>&1 || {
    status=$?
    tail -60 "$work/apt-install.log" >&2
    exit "$status"
}

cd "$work"
cp -r /source/Makefile /source/src /source/test /source/tools .
flags="-msse2 -mfpmath=sse -ffp-contract=off"
if ! timeout 240 make -j2 "HOSTCC=i686-linux-gnu-gcc $flags" CFLAGS=-O2 \
    NATIVE_EXECUTORS=1 DIRECT_JIT_LOOPS=1 build/bender >build.log 2>&1; then
    tail -100 build.log >&2
    exit 1
fi

i686-linux-gnu-readelf -h build/bender >elf-header
grep -E 'Class: +ELF32$' elf-header
grep -E 'Machine: +Intel 80386$' elf-header
qemu-i386 --version | head -1
i686-linux-gnu-gcc --version | head -1

for math in sse sse+387; do
    printf 'GCC i686 -mfpmath=%s:\n' "$math"
    i686-linux-gnu-gcc -std=c99 -msse2 "-mfpmath=$math" -Isrc/include -Isrc/conf \
        -dM -E -x c -include bender.h /dev/null >compiler-macros
    grep -E '^#define (__SSE2_MATH__|__FLT_EVAL_METHOD__|FLT_EVAL_METHOD|BENDER_DIRECT_X86) ' compiler-macros
    if [ "$math" = sse ]; then
        grep -q '^#define __FLT_EVAL_METHOD__ 0$' compiler-macros
        grep -q '^#define BENDER_DIRECT_X86 ' compiler-macros
    else
        if ! grep -Eq '^#define __FLT_EVAL_METHOD__ (-1|[12])$' compiler-macros; then
            echo 'mixed-mode control did not exercise excess precision' >&2
            exit 1
        fi
        if grep -q '^#define BENDER_DIRECT_X86 ' compiler-macros; then
            echo 'mixed SSE/x87 evaluation admitted the direct backend' >&2
            exit 1
        fi
    fi
done

# AI-authored: same ELF32 ABI, different evaluation mode in the runtime.
# An explicit SSE launcher needs the direct binding; auto may stay boxed.
compile() {
    timeout 30 i686-linux-gnu-gcc $flags -std=c99 -O2 -Isrc/include -Isrc/conf "$@"
}
compile -c test/c/test-direct-jit-link.c -DTEST_EXPLICIT_DIRECT -o explicit.o
compile -c test/c/test-direct-jit-link.c -o auto.o
compile -c src/core/execmem.c -o direct.o
compile -mfpmath=sse+387 -c src/core/execmem.c -o mixed.o
compile explicit.o direct.o -lpthread -o compatible
timeout 30 qemu-i386 -L /usr/i686-linux-gnu ./compatible bound
compile auto.o mixed.o -lpthread -o fallback
timeout 30 qemu-i386 -L /usr/i686-linux-gnu ./fallback unbound
if compile explicit.o mixed.o -lpthread -o mismatch 2>mismatch.log; then
    echo "explicit IA-32 launcher linked with a mixed-mode runtime" >&2
    exit 1
fi
grep 'bender_auto_jit_bind_direct' mismatch.log
echo "IA-32 compatible binding, mixed-mode auto fallback and explicit refusal passed"

export BENDER_NO_PROFILE=1 BENDER_JIT_REPORT=1
for mode in on off; do
    set --
    if [ "$mode" = off ]; then
        set -- --no-jit
    fi
    if ! timeout 30 qemu-i386 -L /usr/i686-linux-gnu build/bender "$@" \
        test/fixtures/auto-jit.ben >"leaf-$mode.out" 2>"leaf-$mode.log"; then
        cat "leaf-$mode.log" >&2
        exit 1
    fi
done
cmp leaf-on.out leaf-off.out
printf '10891264\n' | cmp - leaf-on.out
if ! grep -E '^auto-jit: compiled=1 entries=[1-9][0-9]* guard-misses=2 denied=0 workers=0 worker-entries=0 backend=x86 ' leaf-on.log; then
    cat leaf-on.log >&2
    exit 1
fi
if grep -q '^auto-jit:' leaf-off.log; then
    cat leaf-off.log >&2
    exit 1
fi
printf 'Leaf JIT and --no-jit both produced %s\n' "$(cat leaf-on.out)"

# Generate images with the target CLI itself, including its own registry
# and boxed layout. The host only drives the cross compiler and QEMU.
export BENDER_TOOLS="$work/tools"
run_image() {
    if ! timeout 30 qemu-i386 -L /usr/i686-linux-gnu "$image" >"$1.out" 2>"$1.log" ||
       ! cmp leaf-off.out "$1.out"; then
        cat "$1.log" >&2
        exit 1
    fi
}
for mode in explicit auto off wrong; do
    case "$mode" in
        explicit) policy=--jit=x86 ;;
        auto) policy=--jit=auto ;;
        off) policy=--no-jit ;;
        wrong) policy=--jit=x86_64 ;;
    esac
    image="build/image-$mode"
    timeout 90 qemu-i386 -L /usr/i686-linux-gnu build/bender --aot \
        test/fixtures/auto-jit.ben -c "$policy" -o "$image"
    if [ "$mode" = wrong ]; then
        if compile "$image.c" build/bender.o -lm -lpthread -ldl -o "$image" 2>wrong.log; then
            echo 'ELF32 accepted a generated x86-64 launcher' >&2
            exit 1
        fi
        grep 'Explicit direct JIT backend does not match' wrong.log
        test ! -e "$image"
        continue
    fi
    compile "$image.c" build/bender.o -lm -lpthread -ldl -o "$image"
    i686-linux-gnu-readelf -h "$image" >elf-image
    grep -Eq 'Class: +ELF32$' elf-image
    grep -Eq 'Machine: +Intel 80386$' elf-image
    run_image "$image"
    if [ "$mode" = off ]; then
        grep -q '^#define BENDER_IMAGE_FORBID_JIT 1$' "$image.c"
        if grep -q 'bender-auto-jit.h' "$image.c" || grep -q '^auto-jit:' "$image.log"; then
            echo 'hard-off image included or started the direct backend' >&2
            exit 1
        fi
    else
        if [ "$mode" = explicit ]; then
            grep -q '^#define BENDER_JIT_REQUIRE_X86 1$' "$image.c"
        elif grep -E '^#define BENDER_JIT_(REQUIRE_|C_)' "$image.c"; then
            echo 'automatic ELF32 image forced a specific JIT backend' >&2
            exit 1
        fi
        if ! grep -E '^auto-jit: compiled=1 entries=[1-9][0-9]* guard-misses=2 denied=0 workers=0 worker-entries=0 backend=x86 ' "$image.log"; then
            cat "$image.log" >&2
            exit 1
        fi
        BENDER_JIT=off run_image "$image.off"
        if grep -q '^auto-jit:' "$image.off.log"; then
            echo 'runtime opt-out was ignored by an ELF32 image' >&2
            exit 1
        fi
    fi
    echo "IA-32 AOT image $mode matched the VM"
done

# Use the existing loop comparison with the cross-compiled CLI behind QEMU.
mv build/bender build/bender-i386
cat >build/bender <<'EOF'
#!/bin/sh
exec qemu-i386 -L /usr/i686-linux-gnu "$(dirname "$0")/bender-i386" "$@"
EOF
chmod +x build/bender
timeout 120 python3 -B test/direct-jit-loop.py

for witness in test-auto-jit test-direct-loop; do
    timeout 30 i686-linux-gnu-gcc $flags -O2 -std=c99 -frounding-math \
        -Isrc/include -Isrc/conf "test/c/$witness.c" build/bender.o \
        -lm -lpthread -ldl -o "build/$witness"
    timeout 30 qemu-i386 -L /usr/i686-linux-gnu "build/$witness"
done
CONTAINER

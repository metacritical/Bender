#!/usr/bin/env bash
# AI-authored isolated cross-platform build and reader parity smoke tests.
# Run from the checkout root. No host build outputs or .git data enter Docker.
set -euo pipefail
case "${1:-}" in
  linux-arm64) platform=linux/arm64 ;;
  linux-amd64|windows-amd64) platform=linux/amd64 ;;
  *) echo "usage: bash test/reader-docker.sh linux-arm64|linux-amd64|windows-amd64" >&2; exit 2 ;;
esac
image=${READER_IMAGE:-bender-reader:$1}
if [[ -z ${READER_IMAGE:-} ]]; then
  docker build --platform "$platform" -t "$image" --build-arg TARGET="$1" - <<'EOF'
FROM debian:bookworm-slim
ARG TARGET
RUN set -e; extra=""; if [ "$TARGET" = windows-amd64 ]; then extra="gcc-mingw-w64-x86-64-win32 wine64 wine"; fi; \
    apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends build-essential git python3 file $extra && rm -rf /var/lib/apt/lists/*
EOF
fi
mounts=()
if [[ -n ${SPEC_QEMU_IMAGE:-} ]]; then
  # On ARM64 Docker hosts the default amd64 translation can crash while
  # compiling even a tiny AOT program. Keep the same x86-64 build and
  # run the compiler under a separately supplied Debian ARM64 qemu-user.
  [[ $1 == linux-amd64 && ${SPEC_NATIVE:-0} == 1 ]] || {
    echo "SPEC_QEMU_IMAGE requires linux-amd64 and SPEC_NATIVE=1" >&2
    exit 2
  }
  emulator=$(mktemp -d "${TMPDIR:-/tmp}/spec-qemu.XXXXXXXX")
  trap 'rm -rf "$emulator"' EXIT
  docker run --rm --platform linux/arm64 --user "$(id -u):$(id -g)" \
    -v "$emulator:/emulator" "$SPEC_QEMU_IMAGE" bash -ec '
      cp /usr/bin/qemu-x86_64 /lib/ld-linux-aarch64.so.1 \
        $(ldd /usr/bin/qemu-x86_64 | grep "=> /" | cut -d" " -f3) /emulator/'
  mounts=(-v "$emulator:/emulator:ro")
fi
COPYFILE_DISABLE=1 tar --format=ustar -cf - Makefile src lib tools test | \
  docker run --rm -i ${mounts[@]+"${mounts[@]}"} --platform "$platform" -w /work -e TARGET="$1" -e SPEC_NATIVE="${SPEC_NATIVE:-0}" \
    -e BENDER_NO_PROFILE=1 -e WINEDEBUG=-all -e WINEARCH=win64 "$image" bash -ec '
    tar -xf -
    run=()
    opts=()
    bin=build/bender
    export BENDER_PATH=/work/lib
    if [[ $TARGET = windows-amd64 ]]; then
      opts=(CC=x86_64-w64-mingw32-gcc LD=x86_64-w64-mingw32-gcc UNAME=MINGW RUN=wine)
      run=(wine)
      bin=build/bender.exe
      export BENDER_PATH=Z:/work/lib
      wineboot -u
    fi
    target=$bin
    if [[ $SPEC_NATIVE = 1 ]]; then
      [[ $TARGET != windows-amd64 ]] || { echo "Native runner requires a Linux host toolchain"; exit 2; }
      opts+=(NATIVE_EXECUTORS=1)
      target=all
    fi
    make "${opts[@]}" clean >clean.log 2>&1
    make -j4 "${opts[@]}" "$target" >compile.log 2>&1 || { grep -m12 -E "undefined reference|error:" compile.log || true; tail -12 compile.log; exit 1; }
    file "$bin"
    "${run[@]}" "$bin" -v
    for script in test/suite-spec-*.ben test/suite-{clj-spec,module-namespaces,unified-core,fiber-capture}.ben test/fixtures/aot-clj/spec-namespaces.ben; do
      "${run[@]}" "$bin" "$script" >test.log 2>&1 || { tail -30 test.log; exit 1; }
      tail -1 test.log
    done
    if [[ $SPEC_NATIVE = 1 ]]; then
      if [[ -x /emulator/qemu-x86_64 ]]; then
        mv build/bender build/bender-x86
        printf "#!/bin/sh\nexec /emulator/ld-linux-aarch64.so.1 --library-path /emulator /emulator/qemu-x86_64 /work/build/bender-x86 \"\$@\"\n" >build/bender
        chmod +x build/bender
        build/bender -v
      fi
      for suite in test-spec-permutation-parity test-spec-modes; do
        make "${opts[@]}" "$suite" >native.log 2>&1 || { tail -25 native.log; exit 1; }
        grep -E "matched|Detected" native.log
      done
    fi'

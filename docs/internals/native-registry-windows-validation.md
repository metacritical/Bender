# Native registry Windows validation: local toolchain audit

AI-authored investigation; no packages were installed and no network was used. This is **not Windows compilation or execution validation** of R0. The local host is macOS arm64 (Darwin 25.6.0). The tests below were run against the existing checkout and generated `build/c/bender.c`; they are environment observations, not a statement that no Windows SDK exists anywhere on the machine.

## Inventory

Commands (from the repository root):

```sh
uname -a
for x in clang clang++ x86_64-w64-mingw32-gcc aarch64-w64-mingw32-gcc \
  i686-w64-mingw32-gcc cl clang-cl lld-link wine wine64 cosmocc; do
  printf '%-28s ' "$x"; command -v "$x" || true
done
clang --version
brew list --formula | grep -Ei '^(mingw|wine|llvm|cosmo)' || true
ls -l /opt/homebrew/opt/llvm/bin/{clang,clang-cl,lld-link,llvm-nm}
find -L /opt/homebrew/include /opt/homebrew/opt /usr/local/include /opt \
  -maxdepth 6 \( -name windows.h -o -name synchapi.h -o -name libkernel32.a \
  -o -name kernel32.lib -o -name cosmocc -o -name wine64 \) -print 2>/dev/null
```

Apple clang 21 is on PATH. Homebrew LLVM 23.1.4 provides `clang`, `clang-cl`, and `llvm-nm` at `/opt/homebrew/opt/llvm/bin`; its clang reports x86-64 and AArch64 code-generation targets. No `lld-link` was found there or on PATH. The listed MinGW compilers, MSVC `cl`, Wine, and Cosmopolitan compiler were not on PATH. The ccache `x86_64-w64-mingw32-gcc` entry under its `libexec` is only a symlink to ccache, not evidence of a compiler. Homebrew formula inventory showed `llvm` and `winetricks`, but no Wine or MinGW formula. A `~/.wine` directory exists, not a Wine executable. The bounded search yielded Boost's OS-detection `windows.h`, not a usable SDK; a separate Cellar search also found an hwloc test stub, not an SDK. No relevant Windows SDK or import libraries were found in the searched common locations or repository file inventory.

## Actual target attempts

Using installed Homebrew clang and the current generated runtime, run:

```sh
CC=/opt/homebrew/opt/llvm/bin/clang
for src in src/core/native_registry.c build/c/bender.c; do
  "$CC" --target=x86_64-w64-windows-gnu -std=c11 -DBENDER_NATIVE_EXECUTORS \
    -Isrc/include -Isrc/core -Ibuild -c "$src" -o /tmp/bender-windows-registry-check.o
  "$CC" --target=x86_64-w64-windows-gnu -std=c11 -DBENDER_NATIVE_EXECUTORS \
    -Isrc/include -Isrc/core -Ibuild -E "$src" -o /dev/null
done
```

All four invocations exited 1, before reaching the registry implementation: `src/include/bender.h:409:10: fatal error: 'stdlib.h' file not found`. The target include search (`$CC --target=x86_64-w64-windows-gnu -E -x c -v /dev/null -o /dev/null`) contained only clang's builtin include directory, not a target C library or SDK. `build/c/bender.c` exists and contains the registry section and its SRW call, but this attempt did not establish its freshness or compile it successfully.

Direct SDK probes independently failed for GNU x86-64, MSVC x86-64 and MSVC AArch64 targets:

```sh
for target in x86_64-w64-windows-gnu x86_64-pc-windows-msvc aarch64-pc-windows-msvc; do
  printf '#include <windows.h>\nSRWLOCK lock = SRWLOCK_INIT;\n' |
    /opt/homebrew/opt/llvm/bin/clang --target="$target" -x c -fsyntax-only -
done
```

Each exited 1 with `fatal error: 'windows.h' file not found`. No substitute SRW-only declarations were invented: such a harness would not validate compilation against a real Windows SDK, runtime integration, ABI, linking, or behavior.

## Remaining validation

No Windows object or executable was produced, so there are no object/import symbols to inspect and no matching test to run under Wine. The existing `test/suite-native-registry-matching.sh` builds a runtime and fixture with pthreads and executes it directly; its fixture itself includes `pthread.h`, so Windows use requires an appropriate pthread-capable Windows toolchain and suitable cross-build/test adaptation, rather than assuming the existing host script is Windows-ready. The source uses `SRWLOCK_INIT`, `AcquireSRWLockExclusive`, and `ReleaseSRWLockExclusive`, but source inspection is not symbol or link validation.

R0's Windows platform-complete claim remains **unverified**. The source now fails closed at preprocessing when `BENDER_WINDOWS && BENDER_NATIVE_EXECUTORS` is requested, with the diagnostic `Windows native executors require the verified Windows registry backend`. Defining `BENDER_WINDOWS_REGISTRY_SYNC_VERIFIED` cannot bypass this refusal; it is deliberately not a capability switch. Ordinary Windows interpreter preprocessing remains supported, as do POSIX native builds. The focused `test/windows-native-compile-gate.sh` matrix checks those invariants on the current host and exercises the amalgamated source path. On a provisioned Windows or cross-compile environment, a future verified backend must be implemented and independently reviewed before removing the gate: compile both split and freshly generated amalgamated runtime against genuine Windows SDK/MinGW headers, inspect lock references/imports, link matching tests with a suitable threading implementation, and execute on Windows or compatible Wine. Record compiler/SDK versions, commands, artifacts, and results; independently review afterward.

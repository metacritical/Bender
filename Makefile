# Copyright (c) 2026 Calvin Rose
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to
# deal in the Software without restriction, including without limitation the
# rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
# sell copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
# FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
# IN THE SOFTWARE.

################################
##### Set global variables #####
################################
sinclude config.mk
PREFIX?=/usr/local

BENDERCONF_HEADER?=src/conf/benderconf.h
INCLUDEDIR?=$(PREFIX)/include
BINDIR?=$(PREFIX)/bin
LIBDIR?=$(PREFIX)/lib
BENDER_BUILD?="\"$(shell git log --pretty=format:'%h' -n 1 2> /dev/null || echo local)\""
CLIBS=-lm -lpthread
BENDER_TARGET=build/bender
BENDER_BOOT=build/bender_boot
BENDER_IMPORT_LIB=build/bender.lib
BENDER_LIBRARY_IMPORT_LIB=build/libbender.lib
BENDER_LIBRARY=build/libbender.so
BENDER_STATIC_LIBRARY=build/libbender.a
BENDER_PATH?=$(LIBDIR)/bender
BENDER_CLJ_LIB=core base transducers sequences collections functions reuse syntax spec
# Tool files `bender --aot` needs at run time (see aot-tools-dir in
# src/boot/boot.ben). callgraph and mkimage import ./infer, ./loop-executor and
# ./native-pure-leaf, and both import ./aot-same-file-macros-gate (which loads ./aot-same-file-macros) (callgraph-executors also loads ./native-inline.ben by
# name when the S1-a inliner is enabled); callgraph is split into tools/callgraph-*.ben modules it
# imports from its own directory, and it slurps work-profile-template.c from its own
# directory; profile-merge.ben and profile-divergence.ben are spawned by boot.ben
# (PGO aggregation, and the divergence report for more than one PGO record). The tools
# directory's parent is the AOT root, which must also hold build/bender.h and
# build/libbender.a for the cc link step (installed beside the tools below).
# The modules tools/callgraph.ben imports (docs/internals/callgraph-modules.md).
CALLGRAPH_MODULES=tools/callgraph-state.ben \
	tools/callgraph-cli.ben \
	tools/callgraph-ctypes.ben \
	tools/callgraph-registry.ben \
	tools/callgraph-ffi-census.ben \
	tools/callgraph-hints.ben \
	tools/callgraph-walk.ben \
	tools/callgraph-profile-identity.ben \
	tools/callgraph-units.ben \
	tools/callgraph-graph.ben \
	tools/callgraph-profile.ben \
	tools/callgraph-inference.ben \
	tools/callgraph-superops.ben \
	tools/callgraph-tier-a-ops.ben \
	tools/callgraph-tier-a-flow.ben \
	tools/callgraph-tier-a-deopt.ben \
	tools/callgraph-tier-a.ben \
	tools/callgraph-emit-native.ben \
	tools/callgraph-wrappers.ben \
	tools/callgraph-dce.ben \
	tools/callgraph-dispatch.ben \
	tools/callgraph-ffi-alias.ben \
	tools/callgraph-executors.ben \
	tools/native-fib-frame.ben \
	tools/native-recursive.ben \
	tools/native-recursive-emit.ben \
	tools/native-recursive-i32.ben \
	tools/native-array-regions.ben \
	tools/native-array-scan-types.ben \
	tools/native-array-clip.ben \
	tools/native-array-affine.ben \
	tools/native-fill-primitive.ben \
	tools/callgraph-linkage.ben \
	tools/callgraph-native-lib.ben \
	tools/sa-cfa.ben \
	tools/sa-facts.ben \
	tools/sa-literal-shapes.ben \
	tools/sa-types.ben
BENDER_INSTALLED_TOOLS=$(WPO_TOOLS) tools/callgraph.ben tools/mkimage.ben tools/infer.ben \
	tools/native-backend-arm64-words.ben \
	tools/loop-executor-index-tail.ben \
	tools/loop-executor-read.ben \
	tools/loop-executor-symbol.ben \
	tools/aot-wpo-feedback.ben \
	tools/aot-compile-driver.ben \
	tools/aot-compile-planner.ben \
	tools/aot-compile-objects.ben \
	tools/aot-image-names.ben \
	tools/aot-pe.ben \
	tools/aot-closed.ben \
	tools/aot-compile-cache.ben \
	tools/native-partition.ben \
	tools/native-sealed-guard.ben \
	tools/aot-compile-partition.ben \
	tools/native-known-lexical.ben \
	tools/callgraph-timing.ben \
	tools/native-unboxed-calls.ben tools/native-unboxed-leaf.ben tools/native-unboxed-chain.ben \
	tools/native-unboxed-length.ben tools/native-unboxed-length-cfg.ben tools/native-unboxed-forward.ben \
	tools/native-unboxed-dense.ben \
	tools/native-unboxed-length-write.ben tools/native-unboxed-length-i32.ben \
	tools/native-unboxed-full-write.ben \
	tools/native-aggregate-proof.ben tools/native-aggregate-scalar.ben \
	tools/native-private-recursive.ben tools/bytecode-private-recursive-verify.ben \
	tools/native-mutual-recursive.ben tools/native-mutual-recursive-emit.ben \
	tools/native-captured-state-wpo.ben \
	tools/sa-copy-census.ben \
	tools/bender-doc.ben tools/doc-extract.ben tools/doc-libraries.ben tools/doc-benchmarks.ben tools/doc-markdown.ben tools/doc-html.ben tools/doc-search.ben tools/doc-assets.ben \
	tools/doc-examples.ben tools/doc-highlight.ben tools/doc-mascot.ben tools/doc-theme.ben tools/doc-theme-pages.ben tools/doc-bend.ben tools/doc-chrome.ben tools/doc-home.ben \
	tools/linalg-native-gen.ben tools/linalg-native-roots.ben \
	tools/loop-executor-table-reuse.ben tools/native-table-hit.ben tools/native-slice-hit.ben \
	tools/loop-executor-jit-copy.ben \
	tools/loop-executor-array-transfer.ben \
	tools/native-tvec-loop.ben tools/native-tvec-decode.ben tools/native-tvec-cfg.ben tools/native-tvec-resident.ben tools/native-scalar-strip.ben \
	tools/bytecode-compat.ben tools/bytecode-types.ben tools/bytecode-type-verify.ben tools/bytecode-range-verify.ben tools/bytecode-write-tags.ben tools/bytecode-private-call-verify.ben tools/native-private-call.ben tools/native-numeric-loop.ben tools/native-scalar-loop.ben tools/native-tuple-read.ben tools/native-tuple-dot.ben \
	tools/native-captured-state-leaf.ben tools/native-captured-state-production.ben tools/loop-executor.ben tools/loop-executor-call.ben tools/native-call-edge.ben tools/native-gen.ben tools/native-gen-select.ben tools/native-gen-self.ben tools/native-gen-alloc.ben tools/native-private-rec.ben tools/native-private-i32-region.ben tools/native-gen-record.ben tools/native-record-bindings.ben tools/native-record-sst.ben tools/native-record-facts.ben tools/native-gen-exit.ben tools/native-gen-frame.ben tools/native-gen-ops.ben tools/loop-executor-shift.ben tools/loop-executor-tvec.ben tools/loop-executor-record.ben tools/native-pc0-entry.ben tools/native-known-call.ben tools/native-main-select.ben tools/native-main-region.ben tools/native-mandel-region.ben tools/native-region-proof.ben tools/native-region-core.ben tools/native-region-loop.ben tools/native-region-accumulate.ben tools/native-region-emit.ben tools/native-pure-leaf.ben tools/native-inline.ben tools/native-inline-tree.ben tools/native-spec.ben tools/native-spec-cfun.ben tools/profile-merge.ben tools/aot-same-file-macros.ben tools/aot-same-file-macros-gate.ben \
	tools/loop-executor-plan.ben tools/native-entry-admit.ben tools/native-exact-divide.ben tools/native-helper.ben tools/native-helper-body.ben tools/native-helper-u32.ben tools/profile-divergence.ben tools/work-profile-template.c tools/jit-executor-unit.ben \
	tools/native-loop-strip.ben tools/native-loop-strip-plan.ben tools/native-loop-strip-array.ben \
	tools/native-loop-strip-bytes.ben tools/native-loop-strip-strides.ben tools/native-loop-strip-moves.ben \
	tools/native-loop-strip-fold.ben tools/native-loop-strip-pairs.ben \
	tools/native-loop-strip-call.ben tools/native-loop-strip-call-emit.ben tools/native-loop-strip-nest.ben tools/native-loop-strip-bounds.ben tools/native-loop-strip-recv.ben \
	tools/native-loop-strip-private.ben tools/native-loop-strip-private-emit.ben tools/native-private-bounds.ben \
	tools/native-array-pairs.ben \
	tools/native-format-fusion.ben tools/native-tvec-bounds.ben \
	tools/native-loop-strip-typed.ben tools/native-loop-strip-index.ben tools/native-loop-strip-variants.ben \
	tools/native-loop-strip-reuse.ben tools/native-loop-strip-array-reuse.ben tools/native-loop-strip-induction.ben \
	tools/native-loop-strip-vector.ben tools/native-loop-strip-int.ben tools/native-loop-strip-range.ben tools/native-typed-arrays.ben tools/callgraph-typed-arrays.ben \
	tools/native-loop-strip-record.ben \
	$(CALLGRAPH_MODULES)
BENDER_MANPATH?=$(PREFIX)/share/man/man1/
BENDER_PKG_CONFIG_PATH?=$(LIBDIR)/pkgconfig
BENDER_DIST_DIR?=bender-dist
BENDER_BOOT_FLAGS:=. BENDER_PATH '$(BENDER_PATH)'
BENDER_TARGET_OBJECTS=build/bender.o build/shell.o
# AI-authored: linalg (Bender sources compiled into the core image) and its
# precompiled executors (src/core/linalg_native_gen.c, generated by
# `make linalg-native`; appended to the amalgamation, empty without the
# native executor tier).
CLJ_SOURCES=$(addprefix src/clj/,core.ben maps.ben colls.ben lazy.ben prelude.ben) \
	$(addprefix lib/bender/clj/,base.ben collections.ben core.ben functions.ben reuse.ben sequences.ben syntax.ben transducers.ben)
LINALG_SOURCES=$(addprefix src/linalg/,device.ben rng.ben tensor.ben shape.ben elementwise.ben gemm.ben rmsnorm.ben head_layout.ben training_attention.ben training_projection.ben training_embed.ben training_loss.ben graph.ben batch.ben bprog.ben autodiff.ben training_tree.ben training_adam.ben training_mps_capture.ben training_step.ben training_mps_plan.ben linalg.ben training_frontend.ben training_io.ben)
JPM_TAG?=master
SPORK_TAG?=master
HAS_SHARED?=1
DEBUGGER=gdb
SONAME_SETTER=-Wl,-soname,
STRIPFLAGS=-x -S

# For cross compilation
HOSTCC?=$(CC)
HOSTAR?=$(AR)
# Symbols are (optionally) removed later, keep -g as default!
CFLAGS?=-O2 -g
LDFLAGS?=-rdynamic
LIBBENDER_LDFLAGS?=$(LDFLAGS)
RUN:=$(RUN)

COMMON_CFLAGS:=-std=c99 -Wall -Wextra -Isrc/include -Isrc/conf -fvisibility=hidden -fPIC
BOOT_CFLAGS:=-DBENDER_BOOTSTRAP -DBENDER_BUILD=$(BENDER_BUILD) -O0 $(COMMON_CFLAGS) -g
BUILD_CFLAGS:=$(CFLAGS) $(COMMON_CFLAGS)

# AI-authored: the native executor tier (the runtime half of
# `bender --aot --native`; docs/internals/native-loop-executors.md) is on by
# default, so a plain `make` followed by a plain `bender --aot X --native`
# gives the full native tier. src/include/bender.h defines
# BENDER_NATIVE_EXECUTORS wherever the tier is supported (64-bit
# little-endian POSIX with GCC or clang); elsewhere it compiles to inert
# stubs. Three build modes:
#   (default)            the AOT runtime (build/libbender.a, libbender.so,
#                        linked by --native images and embedders) has the
#                        tier; the CLI interpreter build/bender and plain
#                        (non --native) AOT images use build/bender-vm.o /
#                        build/libbender-vm.a, the same amalgamation compiled
#                        with -DBENDER_NO_NATIVE_EXECUTORS. Compiled-in
#                        executor support costs the bytecode VM 10-18% on
#                        scalar code even when nothing native is attached
#                        (fib, pi_sum, mandel in perf.ben), which ordinary
#                        interpreted programs should not pay.
#   NATIVE_EXECUTORS=1   the CLI interpreter and plain images get the tier
#                        too (in-process native tests, precompiled linalg
#                        kernels in the interpreter).
#   NATIVE_EXECUTORS=0   no executors anywhere (every registration refused,
#                        bender_native_stat reports zeros); also accepted as
#                        no/false/off. build/bender.h then defines
#                        BENDER_NO_NATIVE_EXECUTORS, so embedders and the
#                        `--native` emitter (which probes that header) see it.
# With BENDER_NO_AMALG=1 the CLI shares the runtime's objects.
NATIVE_EXECUTORS_OFF:=$(filter 0 no false off NO FALSE OFF No False Off,$(strip $(NATIVE_EXECUTORS)))
ifneq ($(NATIVE_EXECUTORS_OFF),)
BUILD_CFLAGS+=-DBENDER_NO_NATIVE_EXECUTORS
NATIVE_EXECUTORS_MODE=disabled
NATIVE_RUNTIME=
BENDER_VM_CORE_OBJECT=build/bender.o
else ifeq ($(NATIVE_EXECUTORS),)
NATIVE_EXECUTORS_MODE=runtime
NATIVE_RUNTIME=1
BENDER_VM_CORE_OBJECT=build/bender-vm.o
else
NATIVE_EXECUTORS_MODE=enabled
NATIVE_RUNTIME=1
BENDER_VM_CORE_OBJECT=build/bender.o
endif
ifeq ($(NO_JIT),1)
BUILD_CFLAGS+=-DBENDER_NO_JIT
NATIVE_EXECUTORS_MODE:=$(NATIVE_EXECUTORS_MODE)-no-jit
endif
ifeq ($(DIRECT_JIT_LOOPS),1)
BUILD_CFLAGS+=-DBENDER_JIT_LOOP_PROBE
NATIVE_EXECUTORS_MODE:=$(NATIVE_EXECUTORS_MODE)-jit-loop
endif

# Research-only fast-PUT commit protocol. Normal builds have no hook args,
# callback checks, or counters. This flag does not enable a census reporter.
ifdef NATIVE_COMMIT_PROBE
BUILD_CFLAGS+=-DBENDER_NATIVE_COMMIT_PROBE=1
NATIVE_EXECUTORS_MODE:=$(NATIVE_EXECUTORS_MODE)-commit-probe
endif

# Experimental event-loop root turn reuse, independent of native executors.
ROOT_TURN_REUSE_MODE=disabled
ifeq ($(ROOT_TURN_REUSE), 1)
BUILD_CFLAGS+=-DBENDER_ROOT_TURN_REUSE
ROOT_TURN_REUSE_MODE=enabled
endif

# Disable amalgamated build
BENDER_AMALGAMATION_MODE=amalgam
ifeq ($(BENDER_NO_AMALG), 1)
	BENDER_AMALGAMATION_MODE=image-only
	BENDER_TARGET_OBJECTS+=$(patsubst src/%.c,build/%.bin.o,$(BENDER_CORE_SOURCES)) build/core/linalg_native_gen.bin.o
	BENDER_BOOT_FLAGS+=image-only
	BENDER_VM_CORE_OBJECT=build/bender.o
endif
# The CLI interpreter and build/libbender-vm.a (plain --aot images): the
# runtime objects with the executor-free core object (see NATIVE_EXECUTORS).
BENDER_CLI_OBJECTS=$(patsubst build/bender.o,$(BENDER_VM_CORE_OBJECT),$(BENDER_TARGET_OBJECTS))
BENDER_VM_STATIC_LIBRARY=build/libbender-vm.a

# For installation
LDCONFIG:=ldconfig "$(LIBDIR)"

# Check OS
UNAME?=$(shell uname -s)
ifeq ($(UNAME), Darwin)
	BENDER_METAL_FRAMEWORKS=-framework Metal -framework Foundation -framework MetalPerformanceShaders -framework MetalPerformanceShadersGraph
	CLIBS:=$(CLIBS) -ldl $(BENDER_METAL_FRAMEWORKS)
	BENDER_METAL_CFLAGS=-DBENDER_LINALG_METAL
# Private prototype is never part of a default build. Check compiler target,
# not uname -m, so an x86 or cross build retains the portable stub.
ifeq ($(BENDER_ANE),1)
ifneq ($(filter arm64-apple-darwin% aarch64-apple-darwin%,$(shell $(HOSTCC) $(BUILD_CFLAGS) -dumpmachine)),)
	BENDER_ANE_CFLAGS=-DBENDER_LINALG_ANE
	BENDER_ANE_OBJS=build/core/linalg_ane.o build/core/linalg_ane_model.o
	BENDER_ANE_FRAMEWORKS=-framework IOSurface
	CLIBS:=$(CLIBS) $(BENDER_ANE_FRAMEWORKS)
endif
endif
	SONAME_SETTER:=-Wl,-install_name,
	BENDER_LIBRARY=build/libbender.dylib
	LDCONFIG:=true
else ifeq ($(UNAME), Linux)
	CLIBS:=$(CLIBS) -lrt -ldl
	# AI-authored: use the compiler target for cross builds. ARM EABI
	# needs libatomic for 64-bit counters even on a 64-bit build host.
	LINUX_TARGET:=$(shell $(CC) -dumpmachine 2>/dev/null)
ifneq ($(filter arm%,$(filter-out arm64%,$(LINUX_TARGET))),)
	CLIBS+=-latomic
	# GCC 15 / binutils 2.46 double-count the VM's TLS offset in ARM
	# local-dynamic relocations in PIC amalgamations. Use glibc's TLS
	# descriptors when supported. Keep dynamic loading available.
ifneq ($(findstring linux-gnueabi,$(LINUX_TARGET)),)
	ARM_TLS_FLAGS:=$(shell $(CC) -mtls-dialect=gnu2 -x c -c /dev/null -o /dev/null 2>/dev/null && echo -mtls-dialect=gnu2)
	BOOT_CFLAGS+=$(ARM_TLS_FLAGS)
	BUILD_CFLAGS+=$(ARM_TLS_FLAGS)
endif
endif
ifneq ($(filter s390%,$(LINUX_TARGET)),)
	# musl exposes ucontext_t under X/Open in strict C99, including in
	# bootstrap and generated units that include the public header first.
	BOOT_CFLAGS+=-D_XOPEN_SOURCE=700
	BUILD_CFLAGS+=-D_XOPEN_SOURCE=700
	CLIBS+=$(BENDER_UCONTEXT_LIBS)
endif
else ifeq ($(UNAME), SunOS)
	BUILD_CFLAGS+=-D__EXTENSIONS__ -DBENDER_NO_NANBOX
	BOOT_CFLAGS+=-D__EXTENSIONS__ -DBENDER_NO_NANBOX
	CLIBS:=-lsocket -lm
	STRIPFLAGS=-x
	LDCONFIG:=false
endif

# Optional image slimming: build with `make NODOCSTRINGS=1` and/or
# `make NOSOURCEMAPS=1` to strip docstrings / source maps from the
# embedded core image (smaller libbender for shipped binaries).
# Both feed boot/config via boot.c; the default build keeps everything.
ifdef NODOCSTRINGS
	BOOT_CFLAGS+=-DBENDER_NO_DOCSTRINGS
endif
ifdef NOSOURCEMAPS
	BOOT_CFLAGS+=-DBENDER_NO_SOURCEMAPS
endif

# For other unix likes, add flags here!
ifeq ($(UNAME), Haiku)
	LDCONFIG:=true
	LDFLAGS=-Wl,--export-dynamic
endif
# For Android (termux)
ifeq ($(UNAME), Linux) # uname on Darwin doesn't recognise -o
ifeq ($(shell uname -o), Android)
	CLIBS:=$(CLIBS) -landroid-spawn
endif
endif

# Mingw
MINGW_COMPILER=
ifeq ($(findstring MINGW,$(UNAME)), MINGW)
	MINGW_COMPILER=gcc
	# proc.c uses POSIX locks and worker threads. Keep the bootstrap and
	# installed CLI independent of a separately distributed pthread DLL.
	CLIBS:=-lws2_32 -lpsapi -lwsock32 -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic
	# The CLI owns its import library. Parallel test links must never
	# open that same output. AI-authored by OpenAI GPT-6.3 Astra.
	LDFLAGS:=
	BENDER_CLI_IMPORT_FLAG:=-Wl,--out-implib,$(BENDER_IMPORT_LIB)
	LIBBENDER_LDFLAGS:=-Wl,--out-implib,$(BENDER_LIBRARY_IMPORT_LIB)
	BENDER_TARGET:=$(BENDER_TARGET).exe
	BENDER_BOOT:=$(BENDER_BOOT).exe
	COMPILER_VERSION:=$(shell $(CC) --version)
	ifeq ($(findstring clang,$(COMPILER_VERSION)), clang)
		MINGW_COMPILER=clang
	endif
endif


$(shell mkdir -p build/core build/c build/boot build/mainclient)
all: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
ifeq ($(HAS_SHARED), 1)
all: $(BENDER_LIBRARY)
endif

######################
##### Name Files #####
######################

BENDER_JIT_HEADERS=src/include/bender-auto-jit.h src/include/bender-jit-direct.h src/include/bender-jit-loop.h src/include/bender-jit-counted.h src/include/bender-jit-scalar-loop.h src/include/bender-jit-fill-loop.h src/include/bender-jit-indexed.h src/include/bender-jit-c-leaf.h
BENDER_JIT_HEADERS+=src/include/bender-jit-scan.h src/include/bender-jit-loop-homes.h
BENDER_JIT_HEADERS+=src/include/bender-jit-feedback.h src/include/bender-jit-vector-update.h
BENDER_JIT_HEADERS+=src/include/bender-jit-shared-profile.h
BENDER_JIT_HEADERS+=src/include/bender-jit-array-copy.h
BENDER_HEADERS=src/include/bender.h $(BENDER_JIT_HEADERS) src/include/bender-native-v2.h src/include/bender-native-private.h src/include/bender-native-poll.h src/include/bender-native-inline.h src/include/bender-native-helper.h src/include/bender-native-rec.h src/include/bender-native-known-call.h src/include/bender-native-cfun.h src/include/bender-native-frame.h src/include/bender-native-alloc.h src/include/bender-native-record.h src/include/bender-native-gc-gate.h $(BENDERCONF_HEADER)

BENDER_LOCAL_HEADERS=src/core/linalg_mps_training.h src/core/linalg_mps_training_vm.inc src/core/linalg_rt.h src/core/linalg_metal.h src/core/linalg_ane.h src/core/tvec.h src/core/tvec_layout.h src/core/num_kind.h src/core/tvec_load.h src/core/tvec_store.h src/core/tvec_index.h src/core/tvec_inline.h src/core/tvec_foreign.h src/core/tvec_fast.h src/core/tvec_native.h src/core/vm_tvec.h src/core/tvec_marshal.h src/core/tvec_print.h src/core/pp_tvec.h src/core/pp_record.h src/core/pp_integer.h src/core/tvec_lib.h src/core/native_registry_internal.h \
                   src/core/bender-features.h \
                   src/core/platform_atomic.h \
					src/core/buffer_bulk.h \
					src/core/peg_scan.h \
					src/core/gc_fast.h \
					src/core/gc_gen_barrier.h \
					src/core/util.h \
					src/core/layout.h \
					src/core/state.h \
					src/core/native_redirect.h \
					src/core/gc.h \
					src/core/arena.h \
					src/core/gc_stack_window.h \
                    src/core/array_cells.h \
					src/core/vector.h \
					src/core/fiber.h \
					src/core/regalloc.h \
					src/core/compile.h \
					src/core/gc_slab_classes.h src/core/gc_nursery_pages.h src/core/gc_nursery_ticket.h src/core/gc_nursery_lifecycle.h \
					src/core/gc_internal.h \
					src/core/marsh_decode.h \
					src/core/gc_young.h \
					src/core/gc_young_alloc.h \
					src/core/gc_alloc_fast.h \
					src/core/compile_internal.h \
					src/core/compile_ssa_internal.h \
					src/core/bytecode_internal.h \
					src/core/bytecode_capture_model.h \
					src/core/emit.h \
					src/core/symcache.h \
					src/core/superops.h \
					src/core/vm_gc_gate_impl.h \
					src/core/vm_poll_impl.h src/core/quantum_refill.h src/core/quantum_auto.h src/core/native_fib_frame.h src/core/native_rec_runtime.h \
					src/core/native_array_scan.h \
					src/core/native_fill_primitive.h \
					src/core/native_format_fusion.h \
					src/core/native_leaf_call.h \
					src/core/native_slice_hit.h \
					src/core/gc_charge.h \
					src/core/gc_stats.h \
					src/core/gc_minor_reclaim.h \
					src/core/record_layout.h \
					src/core/record.h \
					src/core/record_fast.h \
					src/core/execmem.h \
					src/core/vm_superops.h \
					src/core/lazyseq.h \
					src/core/vm_lazy.h \
					src/core/fn_multi.h \
					src/core/vm_native_attach.h \
					src/core/native_frame.h \
					src/core/vm_op_labels.h \
					src/core/vm_ushr.h \
					src/core/fp_order.h \
					src/core/vm_int_rem.h

BENDER_EV_TURN_INCLUDES=src/core/ev_turn_body.inc src/core/ev_root_driver.inc

BENDER_CORE_SOURCES=src/core/abstract.c \
				   src/core/arena.c \
				   src/core/array.c \
                   src/core/array_cells.c \
				   src/core/asm.c \
				   src/core/buffer.c \
				   src/core/buffer_bulk.c \
				   src/core/string_bulk.c \
				   src/core/bytecode.c \
				   src/core/bytecode_flow.c \
				   src/core/bytecode_inline.c \
				   src/core/bytecode_inventory.c \
				   src/core/bytecode_capture.c \
				   src/core/bytecode_lvn.c \
				   src/core/bytecode_movopt.c \
				   src/core/bytecode_liveness.c \
				   src/core/bytecode_optimize.c \
				   src/core/capi.c \
				   src/core/cfuns.c \
				   src/core/compile.c \
				   src/core/compile_api.c \
				   src/core/compile_call.c \
				   src/core/compile_funcdef.c \
				   src/core/compile_numeric.c \
				   src/core/compile_ssa.c \
				   src/core/compile_ssa_flow.c \
				   src/core/compile_ssa_cells.c \
				   src/core/compile_selftail.c \
				   src/core/compile_value.c \
				   src/core/corelib.c \
				   src/core/debug.c \
				   src/core/emit.c \
				   src/core/ev.c \
                   src/core/ev_fork.c \
				   src/core/ffi.c \
				   src/core/fiber.c \
				   src/core/filewatch.c \
				   src/core/gc.c \
				   src/core/gc_mark.c \
                   src/core/gc_nursery_pages.c \
                   src/core/gc_nursery_unlisted.c \
                   src/core/gc_nursery.c \
				   src/core/gc_pressure.c \
				   src/core/gc_sweep.c \
				   src/core/gc_slab.c \
				   src/core/gc_stack.c \
				   src/core/gc_stack_shrink.c \
				   src/core/gc_stack_window.c \
				   src/core/gc_owner.c \
				   src/core/gc_alloc.c \
				   src/core/gc_trim.c \
				   src/core/gc_sweep_heaps.c \
				   src/core/gc_census.c \
				   src/core/gc_barrier.c \
				   src/core/gc_roots.c \
				   src/core/gc_verify.c \
				   src/core/gc_collect_scoped.c \
				   src/core/gc_collect.c \
				   src/core/gc_teardown.c \
				   src/core/gc_scratch.c \
				   src/core/inttypes.c \
				   src/core/lazyseq.c \
				   src/core/lazyseq_pull.c \
				   src/core/fn_multi.c \
				   src/core/tvec.c \
				   src/core/jit_vector_update.c \
				   src/core/io.c \
				   src/core/marsh.c \
				   src/core/math.c \
				   src/core/native_link.c \
				   src/core/native_redirect.c \
				   src/core/native_predicates.c \
				   src/core/native_strict_fp.c \
				   src/core/native_divide.c \
				   src/core/native_captured_state.c \
				   src/core/native_captured_add.c \
				   src/core/native_fib_frame.c \
				   src/core/native_fib_rec.c \
				   src/core/native_rec_admit.c \
				   src/core/native_array_scan.c \
				   src/core/native_fill_primitive.c \
				   src/core/native_format_fusion.c \
				   src/core/native_leaf_call.c \
				   src/core/native_slice_hit.c \
				   src/core/gc_charge.c \
				   src/core/execmem.c \
				   src/core/native_jit_copy.c \
				   src/core/native_registry.c \
				   src/core/native_forward.c \
				   src/core/native_work_sites.c \
				   src/core/profile_wpo.c \
                   src/core/native_registry_v2.c \
                   src/core/native_activation_v2.c \
				   src/core/native_return.c \
				   src/core/native_call_edge.c \
				   src/core/native_frame.c \
				   src/core/native_poll_view.c \
				   src/core/native_poll_v2.c \
				   src/core/native_known_call.c src/core/native_cfun.c \
				   src/core/native_private.c \
				   src/core/net.c \
				   src/core/os.c \
				   src/core/parse.c \
				   src/core/peg.c \
				   src/core/pp.c \
				   src/core/proc.c \
				   src/core/regalloc.c \
				   src/core/run.c \
				   src/core/specials.c \
				   src/core/specials_cond.c \
				   src/core/specials_ctlcond.c \
				   src/core/specials_ctlflow.c \
				   src/core/specials_control.c \
				   src/core/specials_def.c \
				   src/core/specials_destructure.c \
				   src/core/specials_fn.c \
				   src/core/specials_recur.c \
				   src/core/specials_table.c \
				   src/core/state.c \
				   src/core/string.c \
				   src/core/strtod.c \
				   src/core/struct.c \
				   src/core/symcache.c \
				   src/core/table.c \
				   src/core/tuple.c \
				   src/core/util.c \
				   src/core/value.c \
				   src/core/signed_zero.c \
				   src/core/marsh_native_original.c \
				   src/core/vector.c \
				   src/core/vm.c \
				   src/core/vm_site_profile.c \
				   src/core/vm_clock.c \
				   src/core/callprof.c \
				   src/core/wrap.c \
				   src/core/callprof_ident.c \
				   src/core/superops.c \
				   src/core/native_inline.c \
				   src/core/native_helper.c \
				   src/core/native_state_call.c \
				   src/core/native_strip_call.c \
				   src/core/native_spec.c \
				   src/core/native_branch_commit.c \
				   src/core/quantum_refill.c \
				   src/core/quantum_auto.c \
				   src/core/linalg_metal_vm.c \
				   src/core/linalg_ane_vm.c \
				   src/core/linalg_rt.c \
				   src/core/linalg_pool.c \
				   src/core/gc_stats.c \
				   src/core/gc_minor_reclaim.c \
				   src/core/record_layout.c \
				   src/core/abstract_record.c \
				   src/core/record_registry.c \
				   src/core/record.c \
				   src/core/gc_record.c \
				   src/core/record_lib.c \
				   src/core/record_marshal.c \
				   src/core/record_fast.c \
				   src/core/record_native.c \
				   src/core/gc_young_record.c \
				   src/core/gc_young_pages.c \
				   src/core/gc_young_sweep.c \
				   src/core/gc_young_verify.c \
				   src/core/gc_remember.c \
				   src/core/gc_gen_verify.c \
				   src/core/gc_gen_old.c

BENDER_BOOT_SOURCES=src/boot/array_test.c \
				   src/boot/boot.c \
				   src/boot/buffer_test.c \
				   src/boot/number_test.c \
				   src/boot/system_test.c \
				   src/boot/table_test.c
BENDER_BOOT_HEADERS=src/boot/tests.h

##########################################################
##### The bootstrap interpreter that creates bender.c #####
##########################################################

BENDER_BOOT_OBJECTS=$(patsubst src/%.c,build/%.boot.o,$(BENDER_CORE_SOURCES) $(BENDER_BOOT_SOURCES))

$(BENDER_BOOT_OBJECTS): $(BENDER_BOOT_HEADERS)

build/%.boot.o: src/%.c $(BENDER_HEADERS) $(BENDER_LOCAL_HEADERS) Makefile
	$(CC) $(BOOT_CFLAGS) -o $@ -c $<

BOOT_CLIBS=$(if $(BENDER_METAL_FRAMEWORKS),$(subst $(BENDER_METAL_FRAMEWORKS),,$(CLIBS)),$(CLIBS))

$(BENDER_BOOT): $(BENDER_BOOT_OBJECTS)
	$(CC) $(BOOT_CFLAGS) -o $@ $(BENDER_BOOT_OBJECTS) $(if $(BENDER_ANE_FRAMEWORKS),$(subst $(BENDER_ANE_FRAMEWORKS),,$(BOOT_CLIBS)),$(BOOT_CLIBS))

# Switching modes changes the contents of bender.c, not just the link inputs.
# Existing generated files may predate this stamp, so first use invalidates
# them too. Wait a second when products exist for make 3.81's timestamp
# resolution.
.PHONY: amalgamation-mode-check
amalgamation-mode-check:

build/.amalgamation-mode: amalgamation-mode-check
	@mode='$(BENDER_AMALGAMATION_MODE)'; stamp=$@; \
	 if test -f "$$stamp" && test "$$(cat "$$stamp")" = "$$mode"; then :; \
	 else \
	   if test -f "$$stamp" || test -f build/c/bender.c; then sleep 1 || exit; fi; \
	   printf '%s\n' "$$mode" > "$$stamp.tmp" && mv -f "$$stamp.tmp" "$$stamp"; \
	 fi

# Now the reason we bootstrap in the first place
build/core/gc_nursery.boot.o build/core/gc_nursery.bin.o: src/core/gc_nursery_walk.c src/core/gc_nursery_census.c
build/core/ev.boot.o build/core/ev.bin.o: $(BENDER_EV_TURN_INCLUDES)
build/c/bender.c: $(BENDER_EV_TURN_INCLUDES) src/core/platform_atomic.h
build/core/proc.boot.o build/core/proc.bin.o build/c/bender.c: src/core/proc_lane_lifecycle.h src/core/marsh_claims.h src/core/proc.h
build/core/marsh.boot.o build/core/marsh.bin.o: src/core/marsh_claims.h
build/core/parse.boot.o build/core/parse.bin.o build/c/bender.c: src/core/parse_dispatch.inc
build/c/bender.c: $(LINALG_SOURCES) $(CLJ_SOURCES) src/core/linalg_native_gen.c src/core/gc_nursery_ticket.h src/core/gc_nursery_unlisted.c src/core/gc_nursery_lifecycle.h src/core/gc_nursery_pages.c src/core/gc_nursery_pages.h src/core/gc_slab_classes.h $(BENDER_BOOT) src/boot/boot.ben src/boot/module-namespaces.ben src/core/native_activation_v2.c src/core/native_atomic_v2.h src/core/native_activation_v2.h src/core/native_registry_v2.h src/core/native_registry_v2.c src/core/native_binding_v2.inc src/core/native_frame_v2.inc src/core/native_recovery_v2.inc src/core/gc_nursery_walk.c src/core/gc_nursery_census.c build/.amalgamation-mode
	$(RUN) $(BENDER_BOOT) $(BENDER_BOOT_FLAGS) > $@
	cksum $@

##################
##### Quicky #####
##################

# Make does not track changes to BUILD_CFLAGS. Check the effective native mode
# on every invocation, changing the stamp only when its value changes; all
# objects compiled with BUILD_CFLAGS must then rebuild in either direction.
# The phony prerequisite runs the check; the stamp recipe is a no-op when
# the value already matches, so same-mode builds remain incremental.
# make 3.81 compares whole-second mtimes, so a stamp written in the same second
# a previous build finished leaves old-mode objects "up to date" (not older than
# the stamp), and deleting them would not help: make has already cached their
# mtimes. On a change, wait out the current second so the stamp is strictly
# newer than every existing product, then write it. Same-mode runs never wait,
# and neither does a missing stamp (fresh tree, `make clean`): nothing stale exists.
.PHONY: native-executors-mode-check
native-executors-mode-check:

build/.native-executors-mode: native-executors-mode-check
	@mode='$(NATIVE_EXECUTORS_MODE)'; stamp=$@; \
	 if test -f "$$stamp" && test "$$(cat "$$stamp")" = "$$mode"; then :; \
	 elif test -f "$$stamp"; then \
	   sleep 1 && printf '%s\n' "$$mode" > "$$stamp.tmp" && mv -f "$$stamp.tmp" "$$stamp"; \
	 else printf '%s\n' "$$mode" > "$$stamp.tmp" && mv -f "$$stamp.tmp" "$$stamp"; fi

# Like the native mode stamp, but independent: toggling reuse rebuilds the
# shipped runtime, not the bootstrap interpreter or the generated C source.
.PHONY: root-turn-reuse-mode-check
root-turn-reuse-mode-check:

build/.root-turn-reuse-mode: root-turn-reuse-mode-check
	@mode='$(ROOT_TURN_REUSE_MODE)'; stamp=$@; \
	 if test -f "$$stamp" && test "$$(cat "$$stamp")" = "$$mode"; then :; \
	 else \
	   if test -f "$$stamp" || test -n '$(wildcard build/bender.o build/shell.o build/core/*.bin.o $(BENDER_STATIC_LIBRARY))'; then sleep 1 || exit; fi; \
	   printf '%s\n' "$$mode" > "$$stamp.tmp" && mv -f "$$stamp.tmp" "$$stamp"; \
	 fi

.PHONY: ane-mode-check
ane-mode-check:

build/.ane-mode: ane-mode-check
	@mode='$(if $(BENDER_ANE_OBJS),enabled,disabled)'; stamp=$@; \
	 if test -f "$$stamp" && test "$$(cat "$$stamp")" = "$$mode"; then :; \
	 else \
	   if test -f "$$stamp" || test -n '$(wildcard build/bender.o build/core/*.bin.o)'; then sleep 1 || exit; fi; \
	   printf '%s\n' "$$mode" > "$$stamp"; \
	 fi

BENDER_BUILD_MODE_STAMPS=build/.native-executors-mode build/.root-turn-reuse-mode build/.ane-mode

build/%.bin.o: src/%.c $(BENDER_HEADERS) $(BENDER_LOCAL_HEADERS) Makefile $(BENDER_BUILD_MODE_STAMPS)
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) $(BENDER_ANE_CFLAGS) -o $@ -c $<

########################
##### Amalgamation #####
########################

ifeq ($(UNAME), Darwin)
SONAME=libbender.1.0.dylib
else
SONAME=libbender.so.1.0
endif

ifeq ($(MINGW_COMPILER), clang)
	SONAME=
	SONAME_SETTER=
endif

build/c/shell.c: src/mainclient/shell.c src/mainclient/repl-syntax.h
	@awk '/^#include "repl-syntax.h"/ {while ((getline line < "src/mainclient/repl-syntax.h") > 0) print line; next} {print}' $< > $@

.PHONY: test-repl-syntax
test-repl-syntax: $(BENDER_TARGET)
	$(PYTHON) -B test/repl-syntax.py ./$(BENDER_TARGET)

build/bender-auto-jit.h: src/include/bender-auto-jit.h
	cp $< $@

build/bender-jit-direct.h: src/include/bender-jit-direct.h
	cp $< $@

build/bender-jit-scan.h: src/include/bender-jit-scan.h
	cp $< $@

build/bender-jit-loop-homes.h: src/include/bender-jit-loop-homes.h
	cp $< $@

build/bender-jit-feedback.h: src/include/bender-jit-feedback.h
	cp $< $@

build/bender-jit-shared-profile.h: src/include/bender-jit-shared-profile.h
	cp $< $@

build/bender-jit-vector-update.h: src/include/bender-jit-vector-update.h
	cp $< $@

build/bender-jit-array-copy.h: src/include/bender-jit-array-copy.h
	cp $< $@

build/bender-jit-loop.h: src/include/bender-jit-loop.h
	cp $< $@

build/bender-jit-counted.h: src/include/bender-jit-counted.h
	cp $< $@

build/bender-jit-scalar-loop.h: src/include/bender-jit-scalar-loop.h
	cp $< $@

build/bender-jit-fill-loop.h: src/include/bender-jit-fill-loop.h
	cp $< $@

build/bender-jit-indexed.h: src/include/bender-jit-indexed.h
	cp $< $@

build/bender-jit-c-leaf.h: src/include/bender-jit-c-leaf.h
	cp $< $@

build/bender-native-poll.h: src/include/bender-native-poll.h
	cp $< $@

# Generated loop launchers reference runtime helpers even with the flags off.
# Refresh both candidate archives on incremental header and runtime builds.
ifeq ($(DIRECT_JIT_LOOPS),1)
build/bender.h: | $(BENDER_STATIC_LIBRARY)
$(BENDER_STATIC_LIBRARY): | $(BENDER_VM_STATIC_LIBRARY)
endif

build/bender.h: $(BENDER_TARGET) src/include/bender.h $(BENDERCONF_HEADER) $(BENDER_JIT_HEADERS:src/include/%=build/%) build/bender-native-poll.h $(BENDER_BUILD_MODE_STAMPS)
	$(RUN) ./$(BENDER_TARGET) tools/patch-header.ben src/include/bender.h $(BENDERCONF_HEADER) $@ $(if $(filter 1,$(NO_JIT)),--no-jit)
ifeq ($(DIRECT_JIT_LOOPS),1)
ifndef NATIVE_COMMIT_PROBE
	{ printf '#ifndef BENDER_JIT_LOOP_PROBE\n#define BENDER_JIT_LOOP_PROBE 1\n#endif\n'; cat $@; } > $@.tmp && mv -f $@.tmp $@
endif
endif
ifneq ($(NATIVE_EXECUTORS_OFF),)
	{ printf '/* make NATIVE_EXECUTORS=0: this runtime has no native executor tier. */\n#ifndef BENDER_NO_NATIVE_EXECUTORS\n#define BENDER_NO_NATIVE_EXECUTORS 1\n#endif\n'; cat $@; } > $@.tmp && mv -f $@.tmp $@
endif

build/benderconf.h: $(BENDERCONF_HEADER)
	cp $< $@

ifeq ($(UNAME), Darwin)
# Preserve direct-object consumers: include the Metal bridge in each core object.
build/bender-core.o: build/c/bender.c $(BENDERCONF_HEADER) src/include/bender.h $(BENDER_BUILD_MODE_STAMPS)
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) $(BENDER_ANE_CFLAGS) -c $< -o $@

build/bender-vm-core.o: build/c/bender.c $(BENDERCONF_HEADER) src/include/bender.h $(BENDER_BUILD_MODE_STAMPS)
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) $(BENDER_ANE_CFLAGS) -DBENDER_NO_NATIVE_EXECUTORS -c $< -o $@

build/bender.o: build/bender-core.o build/core/linalg_metal.o $(BENDER_ANE_OBJS)
	$(HOSTCC) $(BUILD_CFLAGS) -nostdlib -r -Wl,-keep_private_externs -o $@ $^
RECORD_SLOW_OBJS=build/core/linalg_metal.o $(BENDER_ANE_OBJS)

build/bender-vm.o: build/bender-vm-core.o build/core/linalg_metal.o $(BENDER_ANE_OBJS)
	$(HOSTCC) $(BUILD_CFLAGS) -nostdlib -r -Wl,-keep_private_externs -o $@ $^
else
build/bender.o: build/c/bender.c $(BENDERCONF_HEADER) src/include/bender.h $(BENDER_BUILD_MODE_STAMPS)
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) $(BENDER_ANE_CFLAGS) -c $< -o $@

# AI-authored: the executor-free core object of the default build mode.
build/bender-vm.o: build/c/bender.c $(BENDERCONF_HEADER) src/include/bender.h $(BENDER_BUILD_MODE_STAMPS)
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) $(BENDER_ANE_CFLAGS) -DBENDER_NO_NATIVE_EXECUTORS -c $< -o $@
endif

build/core/linalg_metal.o: src/core/linalg_metal.m src/core/linalg_metal.h src/core/linalg_metal_objects.h src/core/linalg_mps_plan.inc src/core/linalg_mps_training_ops.inc src/core/linalg_mps_training_graph.inc src/core/linalg_mps_training_vjp.inc src/core/linalg_mps_training_validate.inc src/core/linalg_mps_training.h Makefile
	@mkdir -p $(@D)
	$(HOSTCC) $(BUILD_CFLAGS) -std=c11 -fobjc-arc -fobjc-arc-exceptions -c $< -o $@

$(BENDER_ANE_OBJS): build/core/%.o: src/core/%.m src/core/linalg_ane.h src/core/linalg_ane_model.h src/core/linalg_ane_stage_name.h Makefile
	@mkdir -p $(@D)
	$(HOSTCC) $(BUILD_CFLAGS) -std=c11 -fobjc-arc -fobjc-arc-exceptions -c $< -o $@

build/shell.o: build/c/shell.c $(BENDERCONF_HEADER) src/include/bender.h $(BENDER_JIT_HEADERS) $(BENDER_BUILD_MODE_STAMPS)
	$(HOSTCC) $(BUILD_CFLAGS) -c $< -o $@

$(BENDER_TARGET): $(BENDER_CLI_OBJECTS)
	$(HOSTCC) $(BENDER_CLI_IMPORT_FLAG) $(LDFLAGS) $(BUILD_CFLAGS) -o $@ $^ $(CLIBS)

$(BENDER_LIBRARY): $(BENDER_TARGET_OBJECTS)
	$(HOSTCC) $(LIBBENDER_LDFLAGS) $(BUILD_CFLAGS) $(SONAME_SETTER)$(SONAME) -shared -o $@ $^ $(CLIBS)

# The mode stamps are real prerequisites: a mode switch always replaces the
# archive, even if a future change decouples the objects from the stamps.
# Start from an empty archive so stale members from another layout (e.g.
# BENDER_NO_AMALG) cannot survive. Use the object list, not $^, so stamps are
# never handed to ar.
$(BENDER_STATIC_LIBRARY): $(BENDER_TARGET_OBJECTS) $(BENDER_BUILD_MODE_STAMPS)
	rm -f $@
	$(HOSTAR) rcs $@ $(BENDER_TARGET_OBJECTS)

# AI-authored: the runtime plain (non --native) AOT images link, without the
# executor tier in the default mode (same objects as the CLI interpreter).
# It also depends on the runtime's objects, so it is never older than the
# sources build/libbender.a was made from (boot.ben's aot-vm-runtime treats a
# libbender-vm.a much older than libbender.a as stale).
$(BENDER_VM_STATIC_LIBRARY): $(BENDER_CLI_OBJECTS) $(BENDER_TARGET_OBJECTS) $(BENDER_BUILD_MODE_STAMPS)
	rm -f $@
	$(HOSTAR) rcs $@ $(BENDER_CLI_OBJECTS)

###################
##### Testing #####
###################

.PHONY: test-minimal-runtime
test-minimal-runtime:
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	meson setup "$$dir" --buildtype=release -Dsingle_threaded=true -Dnanbox=false \
		-Ddynamic_modules=false -Ddocstrings=false -Dnet=false -Dsourcemaps=false \
		-Dpeg=false -Dassembler=false -Dint_types=false -Dreduced_os=true -Dffi=false; \
	ninja -C "$$dir" -t clean; ninja -C "$$dir"; \
	meson test -C "$$dir" --print-errorlogs minimal-runtime

# Testing assumes HOSTCC=CC

TEST_SCRIPTS=$(wildcard test/suite*.ben)
EXAMPLE_SCRIPTS=$(wildcard examples/*.ben)

# AI-authored: `make test` runs each suite/example as its own log-capturing
# job. Suites that must not share the machine with other jobs (timing- or
# CPU-sensitive) are listed in TEST_SERIAL_SUITES and run one at a time after
# the parallel group. Override with TEST_SERIAL_SUITES=.
# suite-pid-directory spawns 100000 procs and asserts the lane registries are
# back to baseline; it failed (0 vs 1) when run beside other CPU-heavy jobs.
# The scoped GC test compares per-minor timings at two process counts.
# Concurrent compiler jobs can distort just one side of its 1.4x bound.
TEST_SERIAL_SUITES ?= suite-pid-directory.ben suite-gc-profile-scoped.ben
TEST_SERIAL_SCRIPTS=$(addprefix test/,$(TEST_SERIAL_SUITES))
TEST_PARALLEL_SCRIPTS=$(filter-out $(TEST_SERIAL_SCRIPTS),$(TEST_SCRIPTS))
TEST_LOG_DIR=build/test-logs
# The longest suites start first so they do not become the tail of the run
# (ordering only; every suite still runs).
TEST_SLOW_SUITES=suite-linalg.ben suite-gc-deep-compile-overflow.ben suite-callgraph.ben suite-lane-code-cache-cleanup.ben suite-lanes.ben suite-aot-multiseed.ben suite-native-loop-strip.ben suite-autopgo.ben suite-pgo-auto.ben
TEST_SLOW_LOGS=$(filter $(patsubst test/%,$(TEST_LOG_DIR)/test/%.log,$(addprefix test/,$(TEST_SLOW_SUITES))),$(TEST_PARALLEL_LOGS))
TEST_PARALLEL_LOGS=$(patsubst test/%,$(TEST_LOG_DIR)/test/%.log,$(TEST_PARALLEL_SCRIPTS))
TEST_EXAMPLE_LOGS=$(patsubst examples/%,$(TEST_LOG_DIR)/examples/%.log,$(EXAMPLE_SCRIPTS))

repl: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET)

debug: $(BENDER_TARGET)
	$(DEBUGGER) ./$(BENDER_TARGET)

# Leak checking needs the full teardown, not the process-exit fast path.
VALGRIND_COMMAND=BENDER_FULL_TEARDOWN=1 $(RUN) valgrind --leak-check=full --quiet
CALLGRIND_COMMAND=$(RUN) valgrind --tool=callgrind

valgrind: $(BENDER_TARGET)
	$(VALGRIND_COMMAND) ./$(BENDER_TARGET)

# Complete standard cross-language suites and detailed Markdown/CSV receipts.
# `make bench ARGS="--list"` inventories ports without running workloads.
.PHONY: bench bench-concurrency test-full-bench test-chez-warm
bench:
	$(PYTHON) -B bench/bench_all.py $(ARGS)

test-parallel-group: test-full-bench
test-full-bench:
	$(PYTHON) -B bench/test_full_bench.py
	$(PYTHON) -B bench/test_wpo_panel.py

test-chez-warm:
	$(PYTHON) -B bench/test_chez_warm.py

# Standalone concurrency comparison.
BENCH_N ?= 1000000
bench-concurrency: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) bench/concurrency.ben
	@echo
	@sh bench/cross-runtime/run.sh $(BENCH_N)

# Only Bender's own micro-benchmarks: no Erlang/Go toolchain needed.
bench-bender: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) bench/concurrency.ben

# Multi-language micro-benchmark panel (AI-authored): builds Bender + every available
# language, runs the suites, prints tables. See bench/micro/panel/README.md.
# `make bench-all ARGS="--langs c,julia,bender --blocks 3"`; bench-all-smoke = one quick run each.
.PHONY: bench-all bench-all-smoke clean-benchmark-builds test-benchmark-build-cleanup
bench-all:
	sh bench/micro/bench-all $(ARGS)

bench-all-smoke:
	sh bench/micro/bench-all --smoke $(ARGS)

clean-benchmark-builds:
	@test -n "$(BENCHMARK_OUT)" || { echo 'Set BENCHMARK_OUT to the panel --out directory.' >&2; exit 1; }
	$(PYTHON) -B bench/micro/panel/clean_builds.py "$(BENCHMARK_OUT)"

test-benchmark-build-cleanup:
	$(PYTHON) -B bench/micro/panel/test_clean_builds.py

# AI-authored code generation and allocation audit; requires macOS ARM64 and SBCL.
.PHONY: bench-spectral-codegen bench-spectral-warmup-pgo
bench-spectral-codegen: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) build/bender.h
	@test -n "$(BENCHMARK_OUT)" || { echo 'Set BENCHMARK_OUT to a new evidence directory.' >&2; exit 1; }
	$(PYTHON) -B bench/micro/desktop-jit/spectral-codegen.py --bender "$(BENDER_TARGET)" "$(BENCHMARK_OUT)"

bench-spectral-warmup-pgo: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) build/bender.h
	@test -n "$(BENCHMARK_OUT)" || { echo 'Set BENCHMARK_OUT to a new evidence directory.' >&2; exit 1; }
	$(PYTHON) -B bench/micro/desktop-jit/spectral-warmup-pgo.py --bender "$(BENDER_TARGET)" "$(BENCHMARK_OUT)"

.PHONY: test-idiomatic-runner check-idiomatic bench-idiomatic
test-idiomatic-runner:
	$(PYTHON) -B bench/micro/extended/test_idiomatic_compare.py
.PHONY: test-panel-pgo bench-panel-pgo-smoke
test-panel-pgo:
	$(PYTHON) -B -m unittest discover -s bench/micro/panel -p test_pgo.py
test-parallel-group: test-idiomatic-runner test-panel-pgo

# This fixture requires an external watchdog to verify natural clean exit.
.PHONY: test-lane-stop
test-lane-stop: $(BENDER_TARGET)
	sh test/suite-lane-stop-straggler.sh

.PHONY: test-lane-ownership test-lane-jit-teardown test-lane-overflow
# The forked overflow checks use the normal runtime. Fault injection and
# direct-JIT teardown separately require their matching library builds.
ifeq ($(strip $(RUN)$(MINGW_COMPILER)),)
ifneq ($(filter Linux Darwin,$(UNAME)),)
test-parallel-group: test-lane-overflow
endif
endif
test-lane-overflow: LANE_TEST_FLAGS=-DBENDER_LANE_OVERFLOW_ONLY
test-lane-ownership: LANE_TEST_FLAGS=-DBENDER_CALLPROF -DBENDER_CALLPROF_TEST
test-lane-jit-teardown: LANE_TEST_FLAGS=-DBENDER_LANE_REQUIRE_JIT
test-lane-ownership test-lane-jit-teardown test-lane-overflow: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) $(LANE_TEST_FLAGS) -UNDEBUG -Isrc/core \
		test/c/test-lane-ownership.c $(BENDER_STATIC_LIBRARY) $(LDFLAGS) $(CLIBS) -o build/$@
	BENDER_LANES=0 BENDER_NO_PROFILE=1 $(PYTHON) -c 'import subprocess; subprocess.run(["./build/$@"], check=True, timeout=35)'

# Full default/off/explicit lane matrix, with per-process watchdogs and logs.
# Select a fresh evidence directory on each run.
# G1a: AddressSanitizer runs in a disposable tree, arena off (the ASan
# default) and on with slab slot poisoning (BENDER_GC_ARENA=1).
.PHONY: asan-arena
asan-arena:
	@sh tools/asan-arena.sh

.PHONY: test-lanes-matrix
test-lanes-matrix: $(BENDER_TARGET)
	python3 tools/check-lanes.py --output build/lane-matrix-$$(date +%Y%m%d-%H%M%S)

# AI-authored ordinary callback regression; normal builds remain build-only.
# Use the same compiler/config/native ABI and compile/link flags as the runtime.
# Keep C/Python assertions enabled and never silently skip unsupported input.
PYTHON?=python3

# AI-authored public extension ownership contract (no private headers).
.PHONY: test-array-cells
test-array-cells: $(BENDER_TARGET) build/bender.h $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG $(LDFLAGS) test/c/test-array-cells.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-array-cells
	BENDER_ARRAY_CELLS=1 $(RUN) ./build/test-array-cells

.PHONY: test-array-cells-fork test-array-cells-poison
test-array-cells-fork: $(BENDER_TARGET) build/bender.h $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG $(LDFLAGS) test/c/test-array-cells-fork.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-array-cells-fork
	BENDER_ARRAY_CELLS=1 $(RUN) ./build/test-array-cells-fork

# Requires an ASan build and compile-time BENDER_ARRAY_CELLS=1.
test-array-cells-poison: build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG $(LDFLAGS) -DARRAY_CELLS_AMALGAMATION='"$(abspath build/c/bender.c)"' test/c/test-array-cells-poison.c $(CLIBS) -o build/test-array-cells-poison
	BENDER_ARRAY_CELLS=1 $(RUN) ./build/test-array-cells-poison

# Stage 1 only: no allocation ledger, timing, or production build dependency.
COMPACT_FOOTPRINT_SOURCES = test/c/test-compact-record-footprint.c \
	test/c/compact_footprint_control.c test/c/compact_record_arena.c
COMPACT_FOOTPRINT_CFLAGS ?=
.PHONY: test-compact-record-footprint
ifeq ($(UNAME),Darwin)
test-compact-record-footprint: $(BENDER_TARGET) build/bender.h build/bender.o
	@mkdir -p build/compact-record-footprint
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -std=c11 -UNDEBUG -Wpedantic -Werror -isystem src/core \
		$(COMPACT_FOOTPRINT_CFLAGS) $(LDFLAGS) $(COMPACT_FOOTPRINT_SOURCES) build/bender.o $(CLIBS) \
		-o build/compact-record-footprint/semantic
	@set -eu; for pair in 'cra dag' 'tuple dag' 'array dag' 'cra deep' 'array deep'; do \
		set -- $$pair; for population in empty populated; do \
			BENDER_LANES=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) build/compact-record-footprint/semantic "$$1" "$$2" "$$population"; \
		done; \
	done; \
	status=0; BENDER_LANES=0 $(RUN) build/compact-record-footprint/semantic tuple deep populated || status=$$?; \
	test "$$status" -eq 2
	BENDER_LANES=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./$(BENDER_TARGET) test/compact-record-footprint-control.ben
else
test-compact-record-footprint:
	@echo 'The Stage 1 semantic control currently requires macOS.' >&2; exit 2
endif

# AI-authored standalone outcome/admission models; no hooks or runtime linked.
COMPACT_LEDGER_TEST_FLAGS ?=
.PHONY: test-compact-ledger-models
test-compact-ledger-models:
	@mkdir -p build/compact-ledger-models
	@set -eu; for fixture in ledger-table alloc-ledger-model; do \
		$(HOSTCC) -std=c11 -O2 $(COMPACT_LEDGER_TEST_FLAGS) -UNDEBUG -DCFA_PURE_MODEL_TEST -Wall -Wextra -Wpedantic -Werror \
			test/c/test-compact-footprint-$$fixture.c test/c/compact_footprint_ledger_table.c \
			-o build/compact-ledger-models/$$fixture; \
		./build/compact-ledger-models/$$fixture; \
	done

# AI-authored pure fake allocator policy: no runtime or interposition linked.
ALLOCATOR_POLICY_TEST_FLAGS ?=
.PHONY: test-allocator-policy-model
test-allocator-policy-model:
	@mkdir -p build/allocator-policy-model
	@set -eu; for fixture in edge_cases model; do \
		$(HOSTCC) $(ALLOCATOR_POLICY_TEST_FLAGS) -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Itest/c \
			test/c/allocator-policy-fixture/$$fixture.c test/c/allocator-policy-fixture/policy.c \
			test/c/compact_footprint_ledger_table.c -o build/allocator-policy-model/$$fixture; \
		$(RUN) ./build/allocator-policy-model/$$fixture; \
	done

# AI-authored paired macOS measurements. See docs/internals/gc-qualification.md.
.PHONY: check-gc-pair
check-gc-pair:
	@test -n "$(GC_BASE)" && test -n "$(GC_OUT)" || { echo "set GC_BASE and GC_OUT" >&2; exit 1; }
	$(PYTHON) -B bench/micro/extended/gc-qualification.py --base "$(GC_BASE)" --out "$(GC_OUT)" $(ARGS)

# AI-authored untimed GC gate checks; synthetic state, no runtime linked.
.PHONY: test-vm-gc-gate-policy
test-vm-gc-gate-policy:
	@mkdir -p build/vm-gc-gate-policy
	$(HOSTCC) -std=c11 -O2 $(GC_GATE_TEST_FLAGS) -Wall -Wextra -Wpedantic -Werror -Isrc/core -Isrc/include \
		test/c/test-vm-gc-gate-policy.c -o build/vm-gc-gate-policy/check
	./build/vm-gc-gate-policy/check

# AI-authored live GC dispatch at a real interpreter call boundary.
.PHONY: test-vm-gc-gate-live
test-vm-gc-gate-live: $(BENDER_STATIC_LIBRARY)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-vm-gc-gate-live requires native work counters' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-vm-gc-gate-live does not support cross-RUN' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) $(GC_GATE_EXPECT_FLAGS) -Isrc/core $(LDFLAGS) test/c/test-vm-gc-gate-live.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-vm-gc-gate-live
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_JIT=off BENDER_NO_PROFILE=1 BENDER_GC_ARENA=$$arena BENDER_GC_SCOPED_FULLROOTS=1 BENDER_GC_SCOPED_MODE=full \
		BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/test-vm-gc-gate-live || exit 1; \
	done

# AI-authored isolated runtime alternatives; correctness only, not an A/B clock.
.PHONY: test-nursery-pacing-variants
test-nursery-pacing-variants:
	@test -z '$(RUN)' || { echo 'test-nursery-pacing-variants does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B bench/micro/extended/check-nursery-pacing.py

# AI-authored threshold policy cross-check; no VM or allocator linked.
.PHONY: test-nursery-pacing-policy
test-nursery-pacing-policy:
	@test -z '$(RUN)' || { echo 'test-nursery-pacing-policy does not support cross-RUN' >&2; exit 1; }
	HOSTCC='$(HOSTCC)' $(PYTHON) -B bench/micro/extended/check-nursery-pacing-policy.py

# AI-authored promotion input/route checks through the real collector.
.PHONY: test-gc-promotion-route
test-gc-promotion-route: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -Isrc/core $(LDFLAGS) test/c/test-gc-promotion-route.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-gc-promotion-route
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_JIT=off BENDER_NO_PROFILE=1 BENDER_GC_MAJOR_LOG=0 BENDER_GC_ARENA=$$arena \
			BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/test-gc-promotion-route || exit 1; \
	done

# AI-authored promotion accounting over real rooted slab occupants.
.PHONY: test-gc-promotion-aging
test-gc-promotion-aging: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -Isrc/core $(LDFLAGS) test/c/test-gc-promotion-aging.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-gc-promotion-aging
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_JIT=off BENDER_NO_PROFILE=1 BENDER_GC_MAJOR_LOG=0 BENDER_GC_ARENA=$$arena \
			BENDER_NURSERY=off BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/test-gc-promotion-aging || exit 1; \
	done

# AI-authored real promotion debt at the interpreter nursery/global boundary.
.PHONY: test-gc-promotion-gate
test-gc-promotion-gate: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -Isrc/core $(LDFLAGS) test/c/test-gc-promotion-gate.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-gc-promotion-gate
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_JIT=off BENDER_NO_PROFILE=1 BENDER_GC_MAJOR_LOG=0 BENDER_GC_ARENA=$$arena \
			BENDER_NURSERY=off BENDER_GC_SCOPED_MODE=full BENDER_GC_SCOPED_FULLROOTS=1 \
			BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/test-gc-promotion-gate || exit 1; \
	done

# AI-authored collection-callback reentrancy regression, both arena modes.
.PHONY: test-gc-reentrant
test-gc-reentrant: $(BENDER_TARGET) build/bender.h $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		test/c/test-gc-reentrant.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-gc-reentrant
	@for arena in 0 1; do for kind in ordinary registry mark fiber process ev resume caught; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
		$(RUN) ./build/test-gc-reentrant $$kind || exit 1; done; done
	@# The Windows CRT exits with 3 on abort; POSIX shells report 128 + SIGABRT.
	@for kind in panic-finalizer panic-mark; do \
		BENDER_LANES=0 $(RUN) ./build/test-gc-reentrant $$kind > build/test-gc-reentrant-$$kind.log 2>&1; status=$$?; \
		test $$status -eq $(if $(MINGW_COMPILER),3,134) || { echo "unexpected $$kind abort status: $$status" >&2; exit 1; }; \
		grep -q 'fatal: collection callback must not raise or signal' build/test-gc-reentrant-$$kind.log || exit 1; done

# AI-authored regression: construction storage stays reachable while abstract
# hash/compare callbacks request collection, both arena modes.
.PHONY: test-gc-construct-hash-collect
test-gc-construct-hash-collect: $(BENDER_TARGET) build/bender.h $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		test/c/test-gc-construct-hash-collect.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-gc-construct-hash-collect
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
		$(RUN) ./build/test-gc-construct-hash-collect all || exit 1; done

.PHONY: test-callback-refresh
test-callback-refresh: $(BENDER_TARGET) build/bender.h $(BENDER_STATIC_LIBRARY) build/c/bender.c
	$(PYTHON) test/callback-refresh-source-order.py
	$(PYTHON) test/callback-refresh-build-check.py
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DCALLBACK_REFRESH_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-vm-callback-refresh.c $(CLIBS) -o build/test-vm-callback-refresh
	BENDER_LANES=0 BENDER_LANE_PAGES=1 $(RUN) ./build/test-vm-callback-refresh

.PHONY: test-loader-compile-gc
test-loader-compile-gc: $(BENDER_STATIC_LIBRARY) build/bender.h
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG $(LDFLAGS) \
		test/c/test-loader-compile-gc.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-loader-compile-gc
	BENDER_LANES=0 $(RUN) ./build/test-loader-compile-gc

# Run with `make test-bytecode-comparator`; uses the standard C toolchain
# and an assembler-enabled static runtime. Also covered by `make test`.
.PHONY: test-bytecode-comparator
test-bytecode-comparator: $(BENDER_STATIC_LIBRARY) build/bender.h
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG $(LDFLAGS) \
		test/c/test-bytecode-comparator.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-bytecode-comparator
	BENDER_LANES=0 $(RUN) ./build/test-bytecode-comparator

# AI-authored locale and snprintf boundary contract (POSIX locale APIs).
.PHONY: test-number-locale
test-number-locale: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) $(LDFLAGS) test/c/test-number-locale.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-number-locale
	$(RUN) ./build/test-number-locale
	$(RUN) ./$(BENDER_TARGET) test/suite-number-locale.ben

# AI-authored POSIX signal callback inheritance regression.
.PHONY: test-fork-signals
test-fork-signals: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -Ibuild -Isrc/include -Isrc/core $(LDFLAGS) \
		test/c/test-fork-signals.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-fork-signals
	BENDER_LANES=0 BENDER_P2_WAKE=1 $(RUN) ./build/test-fork-signals
	BENDER_LANES=0 BENDER_P2_WAKE=0 $(RUN) ./build/test-fork-signals

.PHONY: test-ev-selfpipe-saturation
test-ev-selfpipe-saturation: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -Ibuild -Isrc/include -Isrc/core $(LDFLAGS) \
		test/c/test-ev-selfpipe-saturation.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-ev-selfpipe-saturation
	BENDER_LANES=0 $(RUN) ./build/test-ev-selfpipe-saturation

# AI-authored parked CALL argument marshal regression.
.PHONY: test-fiber-pending-marshal
test-fiber-pending-marshal: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		test/c/test-fiber-pending-marshal.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-fiber-pending-marshal
	$(RUN) ./build/test-fiber-pending-marshal

# AI-authored fiber value-stack tiers: pooled classes, 1 MiB windows, malloc
# past the window, and the parked-stack shrink at majors. Tiers on and off,
# and under the heap verifier (pool slots and windows audited against the
# fiber census at every collection boundary).
.PHONY: test-fiber-stack-tiers
test-fiber-stack-tiers: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		test/c/test-fiber-stack-tiers.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-fiber-stack-tiers
	BENDER_LANES=0 $(RUN) ./build/test-fiber-stack-tiers
	BENDER_LANES=0 BENDER_LANE_PAGES=0 $(RUN) ./build/test-fiber-stack-tiers
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/test-fiber-stack-tiers || exit 1; \
	done

# AI-authored ordinary callable ARRAY regression; reuse matching runtime flags.
# Source gates include callback ordering and safe source-string negative checks.
.PHONY: test-callable-array
test-callable-array: $(BENDER_TARGET) build/bender.h $(BENDER_STATIC_LIBRARY) build/c/bender.c
	$(PYTHON) test/callback-refresh-source-order.py
	$(PYTHON) test/callback-refresh-build-check.py
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DCALLARRAY_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-vm-callable-array.c $(CLIBS) -o build/test-vm-callable-array
	BENDER_LANES=0 BENDER_LANE_PAGES=1 $(RUN) ./build/test-vm-callable-array

# AI-authored bounded allocator validation; reuse the current amalgamation.
# Hooks intercept oversized/failed requests in the fixture, not production.
.PHONY: test-array-ensure
test-array-ensure: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DARRAY_ENSURE_AMALGAMATION='"$(abspath build/c/bender.c)"' -DBENDER_ARRAY_INLINE_MAX=0 \
		test/c/test-array-ensure-validation.c $(CLIBS) -o build/test-array-ensure-validation
	BENDER_LANES=0 $(RUN) ./build/test-array-ensure-validation
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DARRAY_INLINE_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-array-inline.c $(CLIBS) -o build/test-array-inline
	BENDER_LANES=0 $(RUN) ./build/test-array-inline

# AI-authored records step 3 gates (docs/internals/records-design.md section
# 14): the abstract record discriminator over every allocation path (arena
# and malloc slabs, controls init on and off) and the bender_abstract_head
# audit. The fixture needs the full amalgamation's internals.
.PHONY: test-abstract-discriminator test-abstract-head-audit
test-abstract-head-audit:
	sh test/check-abstract-head-audit.sh
ifeq ($(BENDER_NO_AMALG),1)
test-abstract-discriminator:
	@echo "SKIP $@: full-amalgamation fixture unsupported with BENDER_NO_AMALG=1 (not a modular pass)"
else
test-abstract-discriminator: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DDISCRIMINATOR_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-abstract-discriminator.c $(CLIBS) -o build/test-abstract-discriminator
	@for arena in 0 1; do for ctl in 1 0; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_ABSTRACT_CTL_INIT=$$ctl $(RUN) ./build/test-abstract-discriminator || exit 1; \
	done; done
endif

# AI-authored records step 4 gate (docs/internals/records-design.md section
# 14): registry, construction, the record write barrier (old record <- young
# value), malloc-large records and deep chains, in both arena modes. The
# barrier mutant (BENDER_TEST_RECORD_NO_BARRIER) must fail it.
.PHONY: test-record-gc test-record-gc-mutant
ifeq ($(BENDER_NO_AMALG),1)
test-record-gc test-record-gc-mutant:
	@echo "SKIP $@: full-amalgamation fixture unsupported with BENDER_NO_AMALG=1 (not a modular pass)"
else
test-record-gc: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DRECORD_GC_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-record-gc.c $(CLIBS) -o build/test-record-gc
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena $(RUN) ./build/test-record-gc || exit 1; \
	done
test-record-gc-mutant: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) -DBENDER_TEST_RECORD_NO_BARRIER \
		-DRECORD_GC_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-record-gc.c $(CLIBS) -o build/test-record-gc-mutant
	@if BENDER_LANES=0 $(RUN) ./build/test-record-gc-mutant > build/test-record-gc-mutant.out 2>&1; then \
		echo "FAIL: record barrier mutant escaped test-record-gc"; exit 1; \
	else echo "record barrier mutant caught:"; tail -1 build/test-record-gc-mutant.out; fi
endif

# AI-authored records step 9 C1 gate (docs/internals/records-step9-design.md
# section 6): native record binding, guard words and the :value store helper,
# plus the BENDER_TEST_RECORD_SLOW build, where every bind is refused.
.PHONY: test-record-native
ifeq ($(BENDER_NO_AMALG),1)
test-record-native:
	@echo "SKIP $@: full-amalgamation fixture unsupported with BENDER_NO_AMALG=1 (not a modular pass)"
else
test-record-native: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild -Isrc/include $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DRECORD_NATIVE_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-record-native.c $(CLIBS) -o build/test-record-native
	$(HOSTCC) -Ibuild -Isrc/include $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) -DBENDER_TEST_RECORD_SLOW \
		-DRECORD_NATIVE_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-record-native.c $(CLIBS) -o build/test-record-native-slow
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena $(RUN) ./build/test-record-native || exit 1; \
	done
	BENDER_LANES=0 $(RUN) ./build/test-record-native-slow
endif

# AI-authored (G1/G2 nursery Step 1): young pages. The scenarios run with the
# heap verifier on, in both arena modes; each mutant breaks one rule of the
# design (docs/internals/gc-nursery-design.md section 11) and must make the
# same program fail.
YOUNG_PAGES_MUTANTS=RESET_MARKED SKIP_MARK_COUNT DROP_HANDOVER PROMOTE_UNLISTED ZERO_STAMPS SWEEP_LATE KEEP_YOUNG_BIT
.PHONY: test-gc-young-pages
ifeq ($(BENDER_NO_AMALG),1)
test-gc-young-pages:
	@echo "SKIP $@: full-amalgamation fixture unsupported with BENDER_NO_AMALG=1 (not a modular pass)"
else
test-gc-young-pages: $(BENDER_TARGET) build/bender.h build/c/bender.c
	@mkdir -p build/gc-young-pages
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_ALLOC_VERIFY -Isrc/core $(LDFLAGS) \
		-DYOUNG_PAGES_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-young-pages.c $(CLIBS) -o build/gc-young-pages/ok
	@for arena in 0 1; do for log in 1 0; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_GC_STAMP_LOG=$$log BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/gc-young-pages/ok || exit 1; \
	done; done
	@for m in $(YOUNG_PAGES_MUTANTS); do \
		$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) -DBENDER_YOUNG_TEST_$$m \
			-DYOUNG_PAGES_AMALGAMATION='"$(abspath build/c/bender.c)"' \
			test/c/test-gc-young-pages.c $(CLIBS) -o build/gc-young-pages/mutant-$$m || exit 1; \
		if BENDER_LANES=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/gc-young-pages/mutant-$$m > build/gc-young-pages/mutant-$$m.out 2>&1; then \
			echo "FAIL: young pages mutant $$m escaped test-gc-young-pages"; exit 1; \
		else echo "young pages mutant $$m caught"; fi; \
	done
endif

# AI-authored (G1 Step 5, docs/internals/gc-generational-step5-design.md
# section 6): the generational barrier, the remembered log, tenure, the
# generational minors and the verifiers. The program tenures holders with a
# major, stores through every fixed path, runs generational minors over old
# holders, longjmps out of a minor and checks the walker against the marker,
# in both arena modes under the heap and GC verifiers; a pinned-cap build
# runs the overflow rules. Each mutant drops one rule and must make it fail.
# The static check rejects emitted stores into closure environments (design
# 2.4) beyond the reviewed captured-state leaf, which stores a number. The
# generated-text check requires the native scratch-tuple store to log an old
# array and every executor file to carry the native alloc ABI guard.
GEN_BARRIER_MUTANTS=DROP_ARRAY_BARRIER DROP_TABLE_BARRIER DROP_RECORD_BARRIER DROP_SCRATCH DROP_UPVALUE DROP_TOUCH FILTER_DROP_ALL \
	NO_REBUILD WEAK_OLD NO_ROOT_CONTAINER NO_OLD_STOP NO_DETACHED_MAJOR EDGE_DROP NO_LOG_TRACE \
	NO_AGING NO_TENURE_LOG
GEN_BARRIER_CAP_MUTANTS=STALE_REMEMBERED NO_OVERFLOW_MAJOR
.PHONY: test-gc-gen-barrier
ifeq ($(BENDER_NO_AMALG),1)
test-gc-gen-barrier:
	@echo "SKIP $@: full-amalgamation fixture unsupported with BENDER_NO_AMALG=1 (not a modular pass)"
else
test-gc-gen-barrier: $(BENDER_TARGET) build/bender.h build/c/bender.c
	@mkdir -p build/gc-gen-barrier
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DGEN_BARRIER_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-gen-barrier.c $(CLIBS) -o build/gc-gen-barrier/ok
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) -DBENDER_GEN_TEST_REM_CAP=8 \
		-DGEN_BARRIER_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-gen-barrier.c $(CLIBS) -o build/gc-gen-barrier/cap8
	@for arena in 0 1; do for b in ok cap8; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/gc-gen-barrier/$$b || exit 1; \
	done; done
	@for m in $(GEN_BARRIER_MUTANTS) $(GEN_BARRIER_CAP_MUTANTS); do \
		cap=; case " $(GEN_BARRIER_CAP_MUTANTS) " in *" $$m "*) cap=-DBENDER_GEN_TEST_REM_CAP=8;; esac; \
		$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) -DBENDER_GEN_TEST_$$m $$cap \
			-DGEN_BARRIER_AMALGAMATION='"$(abspath build/c/bender.c)"' \
			test/c/test-gc-gen-barrier.c $(CLIBS) -o build/gc-gen-barrier/mutant-$$m || exit 1; \
		if BENDER_LANES=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 $(RUN) ./build/gc-gen-barrier/mutant-$$m > build/gc-gen-barrier/mutant-$$m.out 2>&1; then \
			echo "FAIL: gen barrier mutant $$m escaped test-gc-gen-barrier"; exit 1; \
		else echo "gen barrier mutant $$m caught: $$(tail -1 build/gc-gen-barrier/mutant-$$m.out)"; fi; \
	done
	@$(RUN) ./$(BENDER_TARGET) test/tools/stage0-real-fixture/generate.ben build/gc-gen-barrier/mkscr.c
	@grep -q 'bender_native_gc_remember(nxa_)' build/gc-gen-barrier/mkscr.c || { echo "FAIL: native mkscr does not log an old array"; exit 1; }
	@grep -q '#if BENDER_NATIVE_ALLOC_ABI != 2u' build/gc-gen-barrier/mkscr.c || { echo "FAIL: generated executor lacks the alloc ABI guard"; exit 1; }
	@echo "gen barrier: native mkscr logs old arrays; ABI guard present"
	@if grep -n 'as\.values\[[^]]*\] *= ' tools/*.ben; then echo "FAIL: an emitter stores into a closure environment without a barrier"; exit 1; fi
	@test "$$(grep -c 'v\[[0-9]*\] = ' tools/native-captured-state-leaf.ben)" = 1 && grep -q 'v\[4\] = s\[2\]' tools/native-captured-state-leaf.ben || { echo "FAIL: native-captured-state-leaf.ben stores into its environment beyond the reviewed numeric v[4] = s[2]"; exit 1; }
	@echo "gen barrier: no emitter stores into a closure environment beyond the reviewed numeric leaf"
endif

# AI-authored (G1 Step 5): the native scratch-tuple barrier at run time. A
# native AOT image reuses an old scratch array under the verifiers, and a
# generated-C mutant without the barrier must abort. Needs NATIVE_EXECUTORS=1.
.PHONY: test-gc-gen-native-mkscr
test-gc-gen-native-mkscr: $(BENDER_TARGET)
	@sh test/suite-gc-gen-native-mkscr.sh

# These internal fixtures require a full amalgamation (image-only output has
# no internal definitions). Explicit unsupported skip is NOT modular coverage.
ifeq ($(BENDER_NO_AMALG),1)
.PHONY: test-env-detach test-marsh-lengths test-cc-generated-cleanup
test-env-detach test-marsh-lengths test-cc-generated-cleanup:
	@echo "SKIP $@: full-amalgamation fixture unsupported with BENDER_NO_AMALG=1 (not a modular pass)"
else
# AI-authored benign detach validation and idempotence.
.PHONY: test-env-detach
test-env-detach: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DENV_DETACH_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-env-detach.c $(CLIBS) -o build/test-env-detach
	BENDER_LANES=0 $(RUN) ./build/test-env-detach

# AI-authored isolated inline8 experiment tests; never enable the shipping build.
.PHONY: test-array-inline8
ifeq ($(BENDER_NO_AMALG),1)
test-array-inline8:
	@echo 'test-array-inline8 requires the full amalgamation' >&2; exit 1
else
test-array-inline8: build/c/bender.c
	@test -z '$(RUN)' || { echo 'test-array-inline8 does not support cross-RUN' >&2; exit 1; }
	@mkdir -p build/array-inline8-gate
	@set -eu; for mode in off on; do \
		flags=-UBENDER_EXPERIMENTAL_ARRAY_INLINE8; births=1; \
		if test "$$mode" = on; then flags=-DBENDER_EXPERIMENTAL_ARRAY_INLINE8; births='0 1'; fi; \
		$(HOSTCC) $(BUILD_CFLAGS) $(INLINE8_TEST_FLAGS) -UNDEBUG -UTEST_EXPECT_INLINE8 $$flags -ffp-contract=off -Isrc/core $(LDFLAGS) \
			-DINLINE8_AMALGAMATION='"$(abspath build/c/bender.c)"' test/c/test-array-inline8.c $(CLIBS) -o build/array-inline8-gate/$$mode; \
		for birth in $$births; do for arena in 0 1; do \
			printf 'Inline8 fixture: compiled=%s births=%s arena=%s\n' "$$mode" "$$birth" "$$arena"; \
			BENDER_LANES=0 BENDER_JIT=off BENDER_NO_PROFILE=1 BENDER_ARRAY_INLINE8=$$birth BENDER_GC_ARENA=$$arena \
				BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/array-inline8-gate/$$mode; \
		done; done; \
	done
endif

# AI-authored same-binary compact/classic birth and promotion witness. Its
# births-off arm is the classic-storage control, so the default inline
# small-array layout is compiled out here (BENDER_ARRAY_INLINE_MAX=0);
# test-array-inline-promotion covers that layout with the same cohort.
.PHONY: test-array-inline8-promotion
ifeq ($(BENDER_NO_AMALG),1)
test-array-inline8-promotion:
	@echo 'test-array-inline8-promotion requires the full amalgamation' >&2; exit 1
else
test-array-inline8-promotion: build/c/bender.c
	@test -z '$(RUN)' || { echo 'test-array-inline8-promotion does not support cross-RUN' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_EXPERIMENTAL_ARRAY_INLINE8 -DBENDER_ARRAY_INLINE_MAX=0 -ffp-contract=off -Isrc/core $(LDFLAGS) \
		-DINLINE8_PROMOTION_AMALGAMATION='"$(abspath build/c/bender.c)"' test/c/test-inline8-promotion.c $(CLIBS) -o build/test-inline8-promotion
	@for birth in 0 1; do for arena in 0 1; do for cohort in keep drop; do \
		BENDER_LANES=0 BENDER_JIT=off BENDER_NO_PROFILE=1 BENDER_NURSERY=off BENDER_ARRAY_CELLS=0 \
			BENDER_ARRAY_INLINE8=$$birth BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
			./build/test-inline8-promotion $$birth $$cohort || exit 1; \
	done; done; done
endif

# AI-authored VM birth/promotion witness for inline small arrays: the same
# eight-element cohort with inline storage and with classic separate storage
# (-DBENDER_ARRAY_INLINE_MAX=0). Ported from test-array-inline8-promotion.
.PHONY: test-array-inline-promotion
ifeq ($(BENDER_NO_AMALG),1)
test-array-inline-promotion:
	@echo 'test-array-inline-promotion requires the full amalgamation' >&2; exit 1
else
test-array-inline-promotion: build/c/bender.c
	@test -z '$(RUN)' || { echo 'test-array-inline-promotion does not support cross-RUN' >&2; exit 1; }
	@mkdir -p build/array-inline-promotion
	$(HOSTCC) $(BUILD_CFLAGS) -ffp-contract=off -Isrc/core $(LDFLAGS) \
		-DARRAY_INLINE_PROMOTION_AMALGAMATION='"$(abspath build/c/bender.c)"' test/c/test-array-inline-promotion.c $(CLIBS) -o build/array-inline-promotion/1
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_ARRAY_INLINE_MAX=0 -ffp-contract=off -Isrc/core $(LDFLAGS) \
		-DARRAY_INLINE_PROMOTION_AMALGAMATION='"$(abspath build/c/bender.c)"' test/c/test-array-inline-promotion.c $(CLIBS) -o build/array-inline-promotion/0
	@for birth in 0 1; do for arena in 0 1; do for cohort in keep drop; do \
		BENDER_LANES=0 BENDER_JIT=off BENDER_NO_PROFILE=1 BENDER_NURSERY=off BENDER_ARRAY_CELLS=0 \
			BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 \
			./build/array-inline-promotion/$$birth $$birth $$cohort || exit 1; \
	done; done; done
endif

include test/aot-pe.mk

# AI-authored: exercise OS trim acceptance/refusal without a runtime fault flag.
.PHONY: test-arena-trim-accounting
test-arena-trim-accounting: $(BENDERCONF_HEADER)
	@mkdir -p build
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG test/c/test-arena-trim-accounting.c $(LDFLAGS) $(CLIBS) -o build/test-arena-trim-accounting
	$(RUN) ./build/test-arena-trim-accounting

# AI-authored C4 parity gate: the same amalgamation built with the inline bump
# fast path (default) and without it (-DBENDER_GC_ALLOC_FAST=0) must print
# byte-identical allocation transcripts: headers, filing, page state and
# every allocation counter. Also run under the heap verifier, and as a second
# pair with -DBENDER_ALLOC_COUNT so the work-counter mirror is always checked.
.PHONY: test-gc-alloc-fast-parity
test-gc-alloc-fast-parity: $(BENDER_TARGET) build/bender.h build/c/bender.c
	@# AI-authored: the four independent compiles run concurrently (same commands).
	@rc=0; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_ALLOC_VERIFY -Isrc/core $(LDFLAGS) \
		-DGC_ALLOC_FAST_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-alloc-fast-parity.c $(CLIBS) -o build/test-gc-alloc-fast-parity & p1=$$!; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_ALLOC_VERIFY -DBENDER_GC_ALLOC_FAST=0 -Isrc/core $(LDFLAGS) \
		-DGC_ALLOC_FAST_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-alloc-fast-parity.c $(CLIBS) -o build/test-gc-alloc-slow-parity & p2=$$!; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_ALLOC_VERIFY -DBENDER_ALLOC_COUNT -Isrc/core $(LDFLAGS) \
		-DGC_ALLOC_FAST_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-alloc-fast-parity.c $(CLIBS) -o build/test-gc-alloc-fast-parity-count & p3=$$!; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_ALLOC_VERIFY -DBENDER_ALLOC_COUNT -DBENDER_GC_ALLOC_FAST=0 -Isrc/core $(LDFLAGS) \
		-DGC_ALLOC_FAST_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-alloc-fast-parity.c $(CLIBS) -o build/test-gc-alloc-slow-parity-count & p4=$$!; \
	wait $$p1 || rc=1; wait $$p2 || rc=1; wait $$p3 || rc=1; wait $$p4 || rc=1; exit $$rc
	BENDER_LANES=0 $(RUN) ./build/test-gc-alloc-fast-parity > build/test-gc-alloc-fast-parity.out
	BENDER_LANES=0 $(RUN) ./build/test-gc-alloc-slow-parity > build/test-gc-alloc-slow-parity.out
	cmp build/test-gc-alloc-fast-parity.out build/test-gc-alloc-slow-parity.out
	BENDER_LANES=0 BENDER_HEAP_VERIFY=1 $(RUN) ./build/test-gc-alloc-fast-parity > build/test-gc-alloc-fast-parity.verify.out
	cmp build/test-gc-alloc-fast-parity.out build/test-gc-alloc-fast-parity.verify.out
	BENDER_LANES=0 $(RUN) ./build/test-gc-alloc-fast-parity-count > build/test-gc-alloc-fast-parity-count.out
	BENDER_LANES=0 $(RUN) ./build/test-gc-alloc-slow-parity-count > build/test-gc-alloc-slow-parity-count.out
	cmp build/test-gc-alloc-fast-parity-count.out build/test-gc-alloc-slow-parity-count.out

# AI-authored e1 parity gate (docs/internals/gc-sweep-drain-design.md §4):
# the same amalgamation built with the sweep and drain page cache (default)
# and without it (-DBENDER_GC_SWEEP_PAGE_CACHE=0) must print byte-identical
# transcripts of block_count, the quarantine, every page's state and every
# free list, also under the heap verifier and with the arena off. A second
# pair with -DBENDER_GC_SWEEP_PAGE_COUNT checks the lookup counts.
SWEEP_PAGE_PARITY_SRC = -DSWEEP_PAGE_CACHE_AMALGAMATION='"$(abspath build/c/bender.c)"' \
	test/c/test-gc-sweep-page-cache-parity.c
.PHONY: test-gc-sweep-page-cache-parity
test-gc-sweep-page-cache-parity: $(BENDER_TARGET) build/bender.h build/c/bender.c
	@# AI-authored: the four independent compiles run concurrently (same commands).
	@rc=0; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		$(SWEEP_PAGE_PARITY_SRC) $(CLIBS) -o build/test-gc-sweep-page-cache-on & p1=$$!; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_SWEEP_PAGE_CACHE=0 -Isrc/core $(LDFLAGS) \
		$(SWEEP_PAGE_PARITY_SRC) $(CLIBS) -o build/test-gc-sweep-page-cache-off & p2=$$!; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_SWEEP_PAGE_COUNT -Isrc/core $(LDFLAGS) \
		$(SWEEP_PAGE_PARITY_SRC) $(CLIBS) -o build/test-gc-sweep-page-cache-on-count & p3=$$!; \
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -DBENDER_GC_SWEEP_PAGE_COUNT -DBENDER_GC_SWEEP_PAGE_CACHE=0 -Isrc/core $(LDFLAGS) \
		$(SWEEP_PAGE_PARITY_SRC) $(CLIBS) -o build/test-gc-sweep-page-cache-off-count & p4=$$!; \
	wait $$p1 || rc=1; wait $$p2 || rc=1; wait $$p3 || rc=1; wait $$p4 || rc=1; exit $$rc
	for arena in 1 0; do \
		for v in on off on-count off-count; do \
			BENDER_LANES=0 BENDER_GC_ARENA=$$arena $(RUN) ./build/test-gc-sweep-page-cache-$$v \
				> build/test-gc-sweep-page-cache-$$v.a$$arena.out || exit 1; \
			BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 $(RUN) ./build/test-gc-sweep-page-cache-$$v \
				> build/test-gc-sweep-page-cache-$$v.a$$arena.verify.out || exit 1; \
		done; \
		cmp build/test-gc-sweep-page-cache-on.a$$arena.out build/test-gc-sweep-page-cache-off.a$$arena.out || exit 1; \
		cmp build/test-gc-sweep-page-cache-on.a$$arena.out build/test-gc-sweep-page-cache-on.a$$arena.verify.out || exit 1; \
		cmp build/test-gc-sweep-page-cache-on.a$$arena.out build/test-gc-sweep-page-cache-off.a$$arena.verify.out || exit 1; \
		cmp build/test-gc-sweep-page-cache-on-count.a$$arena.out build/test-gc-sweep-page-cache-off-count.a$$arena.out || exit 1; \
		cmp build/test-gc-sweep-page-cache-on-count.a$$arena.out build/test-gc-sweep-page-cache-off-count.a$$arena.verify.out || exit 1; \
	done

# AI-authored bounded decode allocation checks and sparse metadata compatibility.
.PHONY: test-marsh-lengths
test-marsh-lengths: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DMARSH_LENGTHS_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-marsh-lengths.c $(CLIBS) -o build/test-marsh-lengths
	BENDER_LANES=0 $(RUN) ./build/test-marsh-lengths

# AI-authored normal producer-generated code-cache cleanup compatibility.
.PHONY: test-cc-generated-cleanup
test-cc-generated-cleanup: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DCC_GENERATED_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-cc-generated-cleanup.c $(CLIBS) -o build/test-cc-generated-cleanup
	BENDER_LANES=0 $(RUN) ./build/test-cc-generated-cleanup

endif

# AI-authored durable default regression gate; no timers or destructive inputs.
.PHONY: test-defensive-runtime
test-defensive-runtime: test-env-detach test-marsh-lengths test-cc-generated-cleanup

# AI-authored teardown contract: embedder bender_deinit frees everything,
# bender_deinit_for_exit runs every finalizer (same order) without freeing,
# and BENDER_FULL_TEARDOWN=1 restores the full teardown on the exit path.
# The forced exit mode leaks the heap by design: LeakSanitizer off for it.
.PHONY: test-fast-exit
test-fast-exit: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DFAST_EXIT_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-fast-exit-teardown.c $(CLIBS) -o build/test-fast-exit-teardown
	BENDER_LANES=0 $(RUN) ./build/test-fast-exit-teardown embedder > build/test-fast-exit-embedder.out
	ASAN_OPTIONS="$${ASAN_OPTIONS:+$$ASAN_OPTIONS:}detect_leaks=0" \
		BENDER_LANES=0 $(RUN) ./build/test-fast-exit-teardown exit > build/test-fast-exit-exit.out
	BENDER_LANES=0 $(RUN) ./build/test-fast-exit-teardown exit-full > build/test-fast-exit-exit-full.out
	BENDER_LANES=0 $(RUN) ./build/test-fast-exit-teardown exit-default > build/test-fast-exit-exit-default.out
	cmp build/test-fast-exit-embedder.out build/test-fast-exit-exit.out
	cmp build/test-fast-exit-embedder.out build/test-fast-exit-exit-full.out
	cmp build/test-fast-exit-embedder.out build/test-fast-exit-exit-default.out

# Focused native registrations are POSIX host-only, not Windows/Meson/cross-RUN.
# The shared runner isolates cache/AOT/TMP before its first Make bootstrap.
# Ordinary make remains build-only; CI explicitly invokes these named targets.
.PHONY: test-native-pure-fallback test-native-length
test-native-pure-fallback:
	@test -z '$(RUN)' || { echo 'native pure-fallback does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) test/native-pure-fallback-runner-test.py
	$(PYTHON) test/native-pure-fallback-runner.py --cc='$(HOSTCC)' \
		--cflags='$(CFLAGS)' --ldflags='$(LDFLAGS)' --libs='$(CLIBS)' \
		--config='$(BENDERCONF_HEADER)'

test-native-length:
	@test -z '$(RUN)' || { echo 'native LENGTH does not support cross-RUN' >&2; exit 1; }
	@test '$(BENDERCONF_HEADER)' = 'src/conf/benderconf.h' || { echo 'N1 uses src/conf/benderconf.h; custom headers unsupported' >&2; exit 1; }
	CC='$(HOSTCC)' N1_TEST_CFLAGS='$(CFLAGS)' N1_TEST_LDFLAGS='$(LDFLAGS)' sh test/suite-native-length.sh

# fibertest (defined below) joins `make test` on POSIX hosts. Prerequisite
# lists expand when the rule is read, so this must precede `test:`.
ifeq ($(findstring MINGW,$(UNAME)), MINGW)
FIBERTEST_FOR_TEST=fibertest-not-run
else
FIBERTEST_FOR_TEST=fibertest
endif

# AI-authored read-only placement gate for the page-aligned hot text region
# (src/core/layout.h, docs/internals/code-layout.md).
.PHONY: test-no-fixed-tmp
test-no-fixed-tmp:
	@$(PYTHON) test/test-no-fixed-tmp.py

# AI-authored diagnostic-only parser and output-preservation gate (POSIX).
.PHONY: test-gc-pause-report
test-gc-pause-report:
	@$(PYTHON) test/test-gc-pause-report.py

ifeq ($(findstring MINGW,$(UNAME)),)
test-parallel-group: test-gc-pause-report
endif

# AI-authored private C1 diagnostic contracts; no language API or lowering.
.PHONY: test-capture-analysis
ifeq ($(BENDER_NO_AMALG), 1)
test-capture-analysis: $(BENDER_TARGET) build/bender.h $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		test/c/test-capture-analysis.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-capture-analysis-modular
	BENDER_LANES=0 $(RUN) ./build/test-capture-analysis-modular
else
test-capture-analysis: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DC1_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-capture-analysis.c $(CLIBS) -o build/test-capture-analysis
	BENDER_LANES=0 $(RUN) ./build/test-capture-analysis
endif

# AI-authored ordinary baseline geometry only; no compact runtime path.
.PHONY: test-capture-baseline
test-capture-baseline: $(BENDER_TARGET) build/bender.h build/c/bender.c
	@test '$(BENDER_NO_AMALG)' != 1 || { echo 'capture baseline requires full amalgamation' >&2; exit 1; }
	$(HOSTCC) -Ibuild $(BUILD_CFLAGS) -UNDEBUG -Isrc/core $(LDFLAGS) \
		-DC1_BASELINE_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-capture-baseline.c $(CLIBS) -o build/test-capture-baseline
	BENDER_LANES=0 $(RUN) ./build/test-capture-baseline

.PHONY: test-gc-nursery
# AI-authored recorder fixture and recorder-integrity mutation.
test-gc-nursery: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) -DBENDER_NURSERY_COUNT=1 test/c/test-gc-nursery.c $(CLIBS) -o build/test-gc-nursery
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) -DBENDER_NURSERY_COUNT=1 -DBENDER_NURSERY_TEST_DROP_SHALLOW=1 test/c/test-gc-nursery.c $(CLIBS) -o build/test-gc-nursery-mutant
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=0 ./build/test-gc-nursery off || exit 1; \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery || exit 1; \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery cap || exit 1; \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-mutant; status=$$?; test $$status -eq 2 || exit 1; \
	done

.PHONY: test-gc-nursery-summary-locals
test-gc-nursery-summary-locals: build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -Ibuild -Isrc/core test/c/test-gc-nursery-summary-locals.c $(CLIBS) -o build/test-gc-nursery-summary-locals
	@for arena in 0 1; do BENDER_GC_DIAG_LOG=build/summary-locals.log BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-summary-locals || exit 1; done

.PHONY: test-gc-nursery-summary
test-gc-nursery-summary: build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -Ibuild -Isrc/core test/c/test-gc-nursery-summary.c $(CLIBS) -o build/test-gc-nursery-summary
	@for arena in 0 1; do BENDER_GC_DIAG_LOG=build/summary.log BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-summary || exit 1; done

.PHONY: test-gc-nursery-ticket
test-gc-nursery-ticket: build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -Isrc/core test/c/test-gc-nursery-ticket.c -o build/test-gc-nursery-ticket
	./build/test-gc-nursery-ticket
	@for mutation in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do \
		$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_TICKET_TEST_BYPASS=$$mutation -Isrc/core test/c/test-gc-nursery-ticket.c -o build/test-gc-nursery-ticket-mutant || exit 1; \
		for arena in 0 1; do \
			BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/test-gc-nursery-ticket-mutant >build/ticket-mutant.log 2>&1; status=$$?; \
			test $$status -ne 0 && grep -q 'Assertion failed' build/ticket-mutant.log || exit 1; \
		done; \
	done
	@for count in 0 1; do \
		$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=$$count -Ibuild -Isrc/conf -Isrc/core -Isrc/include test/c/test-gc-nursery-ticket-real.c $(CLIBS) -o build/test-gc-nursery-ticket-real || exit 1; \
		for arena in 0 1; do for on in 0 1; do for full in 0 1; do \
			BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=$$on BENDER_GC_SCOPED_FULLROOTS=$$full ./build/test-gc-nursery-ticket-real || exit 1; \
		done; done; done; \
	done

# AI-authored B3b capability mutations; each must trip a fixture assertion.
.PHONY: test-gc-nursery-ticket-capability
test-gc-nursery-ticket-capability: test-gc-nursery-ticket
	@for mutation in SKIP_CONSUME SKIP_VM IGNORE_DRAIN; do \
		$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_TEST_$$mutation=1 -Isrc/core test/c/test-gc-nursery-ticket.c -o build/test-gc-nursery-capability-mutant || exit 1; \
		./build/test-gc-nursery-capability-mutant >build/ticket-capability.log 2>&1; status=$$?; test $$status -ne 0 && grep -q 'Assertion failed' build/ticket-capability.log || exit 1; \
	done
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -DBENDER_NURSERY_TEST_SKIP_NESTED=1 -Ibuild -Isrc/conf -Isrc/core -Isrc/include test/c/test-gc-nursery-ticket-real.c $(CLIBS) -o build/test-gc-nursery-nested-mutant
	@for arena in 0 1; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-nested-mutant >build/ticket-nested.log 2>&1; status=$$?; test $$status -ne 0 && grep -q 'Assertion failed' build/ticket-nested.log || exit 1; done

.PHONY: test-gc-nursery-walk
# AI-authored independent completeness fixture (focused; no full suite).
test-gc-nursery-walk: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) -DBENDER_NURSERY_COUNT=1 test/c/test-gc-nursery-walk.c $(CLIBS) -o build/test-gc-nursery-walk
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-walk || exit 1; \
	done

.PHONY: test-gc-nursery-census
# AI-authored physical page partition and weak-birth fixture.
test-gc-nursery-census: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) -DBENDER_NURSERY_COUNT=1 test/c/test-gc-nursery-census-real.c $(CLIBS) -o build/test-gc-nursery-census-real
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-census-real || exit 1; \
	done
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) -DBENDER_NURSERY_COUNT=1 test/c/test-gc-nursery-census.c $(CLIBS) -o build/test-gc-nursery-census
	@for arena in 0 1; do \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-census || exit 1; \
	done

.PHONY: test-gc-nursery-ledger
# AI-authored first-stamp omission, duplication and stale-identity probes.
test-gc-nursery-ledger: test-gc-nursery-walk
	@for mutation in DROP_STAMP DUP_STAMP STALE_STAMP; do \
		$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) -DBENDER_NURSERY_COUNT=1 -DBENDER_NURSERY_TEST_$$mutation=1 test/c/test-gc-nursery-walk.c $(CLIBS) -o build/test-gc-nursery-ledger-$$mutation || exit 1; \
		for arena in 0 1; do \
			log=build/ledger-$$mutation-$$arena.log; \
			BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-ledger-$$mutation >$$log 2>&1; status=$$?; \
			test $$status -ne 0 && grep -q 'nursery oracle: ledger' $$log || { cat $$log; exit 1; }; \
		done; \
	done

.PHONY: test-gc-nursery-narrow-global
# AI-authored global-minor regression; CFLAGS may include ASan instrumentation.
test-gc-nursery-narrow-global: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) -DBENDER_NURSERY_COUNT=1 test/c/test-gc-nursery-narrow-global.c $(CLIBS) -o build/test-gc-nursery-narrow-global
	@for arena in 0 1; do \
		log=$$(mktemp); \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_NURSERY_COUNT=1 BENDER_GC_SCOPED_FULLROOTS=0 ./build/test-gc-nursery-narrow-global >$$log 2>&1 || { cat $$log; exit 1; }; \
		test "$$(grep -c 'nursery oracle: INDETERMINATE' $$log)" -eq 2 && grep -q 'narrow global minor OK' $$log && ! grep -q 'nursery oracle: FAIL' $$log || { cat $$log; exit 1; }; \
		echo "narrow global arena=$$arena OK; log=$$log"; \
	done

# AI-authored diagnostic routing regression; the prerequisite checks stderr mode.
.PHONY: test-gc-diag-log
test-gc-diag-log: test-gc-nursery-narrow-global
	@for arena in 0 1; do \
		log=$$(mktemp); err=$$(mktemp); \
		BENDER_GC_DIAG_LOG=$$log BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_NURSERY_COUNT=1 BENDER_GC_SCOPED_FULLROOTS=0 ./build/test-gc-nursery-narrow-global 2>$$err || exit 1; \
		test "$$(grep -c 'nursery oracle: INDETERMINATE' $$log)" -eq 2 && ! grep -q 'nursery oracle:' $$err || exit 1; \
		BENDER_GC_DIAG_LOG=/dev/null/no-such-file BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_NURSERY_COUNT=1 BENDER_GC_SCOPED_FULLROOTS=0 ./build/test-gc-nursery-narrow-global 2>$$err || exit 1; \
		test "$$(grep -c 'gc diagnostics: cannot open log' $$err)" -eq 1 && test "$$(grep -c 'nursery oracle: INDETERMINATE' $$err)" -eq 2 || exit 1; \
	done

# AI-authored C1a pressure regression, including missing-charge mutation.
.PHONY: test-gc-pressure
test-gc-pressure: $(BENDER_TARGET) build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) \
		-DBENDER_GC_PRESSURE_ORACLE=1 -DPRESSURE_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-pressure.c $(CLIBS) -o build/test-gc-pressure
	BENDER_LANES=0 $(RUN) ./build/test-gc-pressure
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Ibuild -Isrc/core -Isrc/include $(LDFLAGS) \
		-DBENDER_GC_PRESSURE_ORACLE=1 -DBENDER_EXPERIMENTAL_ARRAY_INLINE8 \
		-DPRESSURE_AMALGAMATION='"$(abspath build/c/bender.c)"' \
		test/c/test-gc-pressure.c $(CLIBS) -o build/test-gc-pressure-inline
	BENDER_LANES=0 $(RUN) ./build/test-gc-pressure-inline
	$(PYTHON) test/gc-pressure-mutation.py

.PHONY: test-layout
test-layout: $(BENDER_TARGET)
	@if test -n '$(RUN)'; then echo 'layout gate: skipped (cross RUN build)'; else $(PYTHON) test/layout-hot-text.py $(BENDER_TARGET) '$(BUILD_CFLAGS)'; fi

.PHONY: test-run-vm-inline
test-run-vm-inline: $(BENDER_TARGET)
	@if test -n '$(RUN)'; then echo 'run_vm inline gate: skipped (cross RUN build)'; else $(PYTHON) test/run-vm-inline.py $(BENDER_TARGET) '$(BUILD_CFLAGS)' '$(HOSTCC)'; fi

# AI-authored: `make test` runs its gates in parallel. `test` itself only picks
# a job count (see below) and re-invokes make on `test-all`. The fixture
# targets and one log-capturing job per suite/example form the parallel group;
# suites that need exclusive CPU run afterwards, one at a time (the serial
# group, TEST_SERIAL_SUITES). Everything `make test` ran before still runs.
test-parallel-group: test-gc-young-pages test-gc-gen-barrier test-gc-alloc-fast-parity test-gc-sweep-page-cache-parity test-defensive-runtime test-array-ensure $(TEST_SLOW_LOGS) test-abstract-head-audit test-abstract-discriminator test-record-gc test-record-gc-mutant test-record-native test-record-fast test-arena-trim-accounting test-defensive-runtime test-gc-reentrant test-gc-construct-hash-collect test-tvec test-tvec-nan test-native-poll-v2 $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h $(TEST_PARALLEL_LOGS) $(TEST_EXAMPLE_LOGS) test-lane-stop test-callback-refresh test-array-ensure test-gc-alloc-fast-parity test-gc-sweep-page-cache-parity test-fast-exit test-callable-array test-fiber-pending-marshal test-fiber-stack-tiers test-layout test-run-vm-inline test-no-fixed-tmp test-stage-c0 $(FIBERTEST_FOR_TEST)
test-parallel-group: test-loader-compile-gc test-linalg-native-fresh test-linalg-native-identity test-native-compiler-parity test-native-leaf-call test-native-nan-order test-native-small-followups test-native-int-ops test-native-strip-calls test-native-tier-a-deopt test-native-call-edges test-native-general-step1 test-native-loop-nests test-native-int-ranges test-native-strip-reach test-aot-same-file-macros $(TEST_SCRIPTS) $(EXAMPLE_SCRIPTS) test-aot-clj
test-parallel-group: test-feature-headers
test-parallel-group: test-bytecode-comparator

.PHONY: test-feature-headers
test-feature-headers:
	$(CC) -std=c11 -Isrc/core -fsyntax-only test/c/test-feature-headers.c

# (TEST_SERIAL_SUITES, TEST_*_LOGS: defined with TEST_SCRIPTS above.)
# A log is never "up to date": every `make test` reruns every suite.
.PHONY: test-force
test-force:

# AI-authored: AOT suites link the runtime even when the CLI is already
# built. Sibling prerequisites of test-parallel-group can run concurrently.
ifneq ($(MINGW_COMPILER),)
ifneq ($(filter x86_64%,$(shell $(HOSTCC) -dumpmachine)),)
.PHONY: test-windows-fiber-bounds
test-parallel-group: test-windows-fiber-bounds
test-windows-fiber-bounds: test/c/windows-fiber-bounds.c $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) $< $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/$@.exe
	$(RUN) ./build/$@.exe
endif
build/windows-test-timeout.exe: test/c/windows-test-timeout.c
	@mkdir -p build
	$(HOSTCC) $(BUILD_CFLAGS) $< -o $@
build/test-proc-map-saturated.exe: test/c/test-proc-map-saturated.c $(BENDER_STATIC_LIBRARY) src/core/platform_atomic.h
	$(HOSTCC) $(BUILD_CFLAGS) $< $(BENDER_STATIC_LIBRARY) $(CLIBS) -o $@
$(TEST_LOG_DIR)/test/suite-lane-stop-wake.ben.log: build/windows-test-timeout.exe
$(addprefix $(TEST_LOG_DIR)/test/suite-,proc-map-liveness.ben.log proc-map-yield-contract.ben.log quantum-refill.ben.log): build/windows-test-timeout.exe
$(patsubst test/%,$(TEST_LOG_DIR)/test/%.log,$(wildcard test/suite-gc-*.ben test/suite-p2-*.ben) test/suite-spawn-batch-order.ben) test-serial-suites: build/windows-test-timeout.exe
$(TEST_LOG_DIR)/test/suite-proc-map-saturated.ben.log: build/windows-test-timeout.exe build/test-proc-map-saturated.exe
endif
$(TEST_LOG_DIR)/test/%.log: test/% $(BENDER_TARGET) test-force | $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@sh test/run-logged.sh test/$* $@ $(RUN) ./$(BENDER_TARGET) test/$*

$(TEST_LOG_DIR)/examples/%.log: examples/% $(BENDER_TARGET) test-force
	@sh test/run-logged.sh examples/$* $@ $(RUN) ./$(BENDER_TARGET) -k examples/$*

# The serial group waits (order-only) for the whole parallel group.
.PHONY: test-serial-suites test-parallel-group test-all
test-serial-suites: $(BENDER_TARGET) | test-parallel-group
	@for f in $(TEST_SERIAL_SCRIPTS); do \
	  sh test/run-logged.sh $$f $(TEST_LOG_DIR)/$$f.log $(RUN) ./$(BENDER_TARGET) $$f || exit 1; \
	done

test-all: test-parallel-group test-serial-suites

# `make test` chooses its own parallelism: TEST_JOBS (default: the CPU count),
# unless the caller already passed -j (then that wins). TEST_JOBS=1 is serial.
TEST_JOBS ?= $(shell sh test/cpu-count.sh)
test:
	@case "$(MAKEFLAGS)" in \
	  *jobserver*|*-j[0-9]*|*' -j '*|*' -j') $(MAKE) test-all ;; \
	  *) if test '$(TEST_JOBS)' -gt 1; then $(MAKE) -j$(TEST_JOBS) test-all; else $(MAKE) test-all; fi ;; \
	esac

# AI-authored stage-C0 analysis-only suite. Keep this in the ordinary test
# umbrella without selecting any production runtime path.
.PHONY: test-stage-c0
test-stage-c0: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) test/suite-stage-c0.ben

# AI-authored preliminary C1 snapshot checks; not yet independently reviewed.
.PHONY: test-stage-c1 test-stage-c2
test-stage-c1: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) test/stage-c1-snapshot.ben
	$(RUN) ./$(BENDER_TARGET) test/stage-c1-cfg.ben
	$(RUN) ./$(BENDER_TARGET) test/stage-c1-verify.ben
	$(RUN) ./$(BENDER_TARGET) test/stage-c1-cross.ben

# AI-authored C2 analyzer/verifier interoperability checks; outside test umbrella.
test-stage-c2: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) test/stage-c2-cfg.ben
	$(RUN) ./$(BENDER_TARGET) test/stage-c2-verify.ben
	$(RUN) ./$(BENDER_TARGET) test/stage-c2-cross.ben

# AI-authored C3 analyzer/verifier interoperability checks; outside test umbrella.
.PHONY: test-stage-c3
test-stage-c3: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) test/stage-c3-cfg.ben
	$(RUN) ./$(BENDER_TARGET) test/stage-c3-verify.ben
	$(RUN) ./$(BENDER_TARGET) test/stage-c3-cross.ben

# AI-authored: ordinary runs no longer start the VM type profiler, so plain
# `make test` no longer exercises it. This target runs every suite with the
# profiler on (BENDER_PROFILE=1, inherited by the interpreters the suites
# spawn). BENDER_NO_PROFILE is deliberately NOT set: it would also turn off
# AOT-binary auto-PGO in child processes and fail the suites that assert it
# (e.g. suite-aot-profile-env). Instead the development run files these runs
# write go to a fresh private cache root, never the caller's cache. Not part
# of the default `test` target.
.PHONY: test-profiled
test-profiled: $(BENDER_TARGET) $(TEST_SCRIPTS)
	@cache=$$(mktemp -d) && echo "test-profiled cache: $$cache" && \
	 for f in test/suite*.ben; do XDG_CACHE_HOME="$$cache" BENDER_PROFILE=1 $(RUN) ./$(BENDER_TARGET) "$$f" || exit; done

# AI-authored: generated executor code (the runtime's linalg executors and a
# --native image) must not depend on which GCC-compatible compiler builds it;
# a defined(__clang__) guard once compiled the loop strips out under GCC
# silently. Use $(HOSTCC) to probe the target and $(RUN) for fixture C emission.
.PHONY: test-native-compiler-parity
test-native-compiler-parity: $(BENDER_TARGET) build/c/bender.c build/bender.h
	@CC='$(HOSTCC)' BENDER_PARITY_CFLAGS='$(BUILD_CFLAGS)' \
	 sh test/native-compiler-parity.sh $(RUN) ./$(BENDER_TARGET)

# Build-mode transitions run in a disposable source tree, independent of the
# caller's build products and safe alongside other suite processes.
test-build-mode:
	@sh test/native-executor-build-mode.sh

.PHONY: test-plan9-native-gate
test-plan9-native-gate:
	@sh test/plan9-native-compile-gate.sh

.PHONY: test-windows-native-gate
test-windows-native-gate:
	@sh test/windows-native-compile-gate.sh

# AI-authored: installs into a private PREFIX and builds a native AOT program
# with the installed tools from outside the repo. POSIX hosts only.
# The script runs `make install LDCONFIG=` (an empty LDCONFIG skips ldconfig, so
# a temp prefix never touches the system linker cache). Note: because the
# recipe line mentions $(MAKE), `make -n test-install-aot` still executes it.
.PHONY: test-install-aot
test-install-aot: $(BENDER_TARGET) $(BENDER_LIBRARY) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-install-aot does not support cross-RUN' >&2; exit 1; }
	@MAKE='$(MAKE)' sh test/install-aot-tools.sh

.PHONY: test-bender-machine
test-bender-machine: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-bender-machine does not support cross-RUN' >&2; exit 1; }
	BENDER_NO_PROFILE=1 ./$(BENDER_TARGET) --no-jit test/suite-bender-machine.ben </dev/null
	python3 -B test/bender-machine-image.py $(BENDER_TARGET)

.PHONY: test-package-macos
test-package-macos:
	sh scripts/package-macos.sh build/dist

# AI-authored refactoring guard: the working-tree tools/callgraph.ben (and
# every module it loads) must produce byte-identical stdout, stderr, exit
# status and emitted files to the tools of CALLGRAPH_GOLDEN_BASE (default
# HEAD) over test/fixtures inputs in every emission mode. Extra local inputs:
# CALLGRAPH_GOLDEN_EXTRA="/abs/entry.ben[=/abs/profile.jdn] ...". Not part of
# `make test`: an intended output change fails it against an older base.
.PHONY: test-callgraph-golden
# AI-authored: regenerate from the built runtime's linalg function roots.
# The ordinary build uses the checked-in C file, so this is not a clean-build cycle.
.PHONY: linalg-native test-linalg-native-fresh test-linalg-native-identity test-linalg
linalg-native: $(BENDER_TARGET)
	@mkdir -p build/linalg-gen
	$(RUN) ./$(BENDER_TARGET) tools/linalg-native-gen.ben src/core/linalg_native_gen.c build/linalg-gen

test-linalg-native-fresh: $(BENDER_TARGET)
	@mkdir -p build/linalg-fresh
	BENDER_NATIVE_EXECUTORS=0 BENDER_NATIVE_TVEC=0 BENDER_NATIVE_CONT_STATIC=0 \
	 BENDER_WPO_RANGE_DECODE=1 BENDER_WPO_NEST=1 BENDER_WPO_PAIR_COUNT=1 \
	 BENDER_NATIVE_CAPTURED_STATE_LEAF=1 BENDER_NATIVE_S1A=0 BENDER_EXECUTOR_LEAF_MIN_CALLS=0 \
	 $(RUN) ./$(BENDER_TARGET) tools/linalg-native-gen.ben build/linalg-fresh/fresh.c build/linalg-fresh
	cmp build/linalg-fresh/fresh.c src/core/linalg_native_gen.c

test-linalg-native-identity: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) $(LDFLAGS) test/c/test-linalg-native-identity.c $(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-linalg-native-identity
	@BENDER_LANES=0 $(RUN) ./build/test-linalg-native-identity || test $$? -eq 77

test-linalg: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) test/suite-linalg.ben
	$(RUN) ./$(BENDER_TARGET) test/suite-linalg-lazy-device.ben
	$(RUN) ./$(BENDER_TARGET) test/suite-linalg-metal.ben
	$(RUN) ./$(BENDER_TARGET) test/suite-linalg-mps.ben
	$(RUN) ./$(BENDER_TARGET) test/suite-linalg-matmul-vjp.ben
	$(RUN) ./$(BENDER_TARGET) test/suite-linalg-autodiff.ben

# Focused proof of an actual completed Metal command, independent of the VM.
.PHONY: test-linalg-metal-bridge
test-linalg-metal-bridge:
ifeq ($(UNAME), Darwin)
test-linalg-metal-bridge: build/core/linalg_metal.o
	$(HOSTCC) $(BUILD_CFLAGS) $(LDFLAGS) test/c/test-linalg-metal-bridge.c $< $(BENDER_METAL_FRAMEWORKS) -o build/test-linalg-metal-bridge
	@MTL_DEBUG_LAYER=1 $(RUN) ./build/test-linalg-metal-bridge || test $$? -eq 77
else
	@echo 'SKIP: Metal bridge is not built on this platform'
endif

# AI-authored eager VJP correctness gate, separate from scored measurements.
.PHONY: test-linalg-vjp-gpu
test-linalg-vjp-gpu: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-linalg-vjp-gpu does not support cross-RUN' >&2; exit 1; }
	REQUIRE_VJP_GPU='$(or $(REQUIRE_VJP_GPU),0)' $(PYTHON) -B test/linalg-vjp-gpu.py $(VJP_AOT_FLAGS)

# AI-authored real-device transfer probe; hooks exist only in this test image.
.PHONY: test-linalg-vjp-transfers
ifeq ($(UNAME),Darwin)
ifneq ($(BENDER_NO_AMALG),1)
test-linalg-vjp-transfers: build/c/bender.c build/core/linalg_metal.o
	@test -z '$(RUN)' || { echo 'test-linalg-vjp-transfers does not support cross-RUN' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) -Isrc/core $(LDFLAGS) \
		-DVJP_AMALGAMATION='"$(abspath build/c/bender.c)"' test/c/test-linalg-vjp-transfers.c \
		build/core/linalg_metal.o -lm -lpthread -ldl $(BENDER_METAL_FRAMEWORKS) -o build/test-linalg-vjp-transfers
	BENDER_LANES=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 MTL_DEBUG_LAYER=1 ./build/test-linalg-vjp-transfers
else
test-linalg-vjp-transfers:
	@echo 'test-linalg-vjp-transfers requires the full amalgamation' >&2; exit 1
endif
else
test-linalg-vjp-transfers:
	@echo 'test-linalg-vjp-transfers requires Darwin Metal and MPS' >&2; exit 1
endif

test-callgraph-golden: $(BENDER_TARGET)
	@test -z '$(RUN)' || { echo 'test-callgraph-golden does not support cross-RUN' >&2; exit 1; }
	@CALLGRAPH_GOLDEN_BASE='$(CALLGRAPH_GOLDEN_BASE)' CALLGRAPH_GOLDEN_SET='$(CALLGRAPH_GOLDEN_SET)' BENDER_NATIVE_ARRAY_READ=0 sh test/callgraph-golden.sh

# Benchmarks Game suite correctness gate: runs every bench/benchmarksgame
# program at its small reference size, from source and as a plain --aot image,
# and requires exit status 0 and byte-identical output against
# bench/benchmarksgame/expected/. Deliberately not part of `make test`, and
# sized to finish in a few seconds (performance sizes live in run.sh).
.PHONY: test-benchmarksgame
test-benchmarksgame: $(BENDER_TARGET)
	@test -z '$(RUN)' || { echo 'test-benchmarksgame does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	  sh bench/benchmarksgame/test-benchmarksgame.sh $(BENDER_TARGET)

# AI-authored bounded PBM capacity and packing regression (no timing).
.PHONY: test-mandelbrot-pbm
test-mandelbrot-pbm: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-mandelbrot-pbm does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B bench/benchmarksgame/check-mandelbrot-pbm.py $(PBM_AOT_FLAGS)

# AI-authored canonical Mandelbrot and strict FP reference (no timing).
.PHONY: test-game-mandelbrot
test-game-mandelbrot: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-mandelbrot does not support cross-RUN' >&2; exit 1; }
	MANDELBROT_PORTS='$(or $(MANDELBROT_PORTS),0)' $(PYTHON) -B bench/benchmarksgame/check-game-mandelbrot.py $(GAME_MANDELBROT_AOT_FLAGS)

# AI-authored nbody alias regression; optional exact generated-site checks.
.PHONY: test-nbody-alias
test-nbody-alias: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-nbody-alias does not support cross-RUN' >&2; exit 1; }
	NBODY_ROUTE_PROBE='$(or $(NBODY_ROUTE_PROBE),0)' $(PYTHON) -B bench/benchmarksgame/check-nbody-alias.py $(NBODY_AOT_FLAGS)

# AI-authored exact nbody call-edge counters (ARM64; no timing).
.PHONY: test-nbody-edge
test-nbody-edge: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-nbody-edge does not support cross-RUN' >&2; exit 1; }
	NBODY_EDGE_FULL='$(or $(NBODY_EDGE_FULL),0)' $(PYTHON) -B bench/benchmarksgame/check-nbody-edge.py --native

# AI-authored extended nbody mass-cache variant, correctness only.
.PHONY: test-nbody-mass
test-nbody-mass: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-nbody-mass does not support cross-RUN' >&2; exit 1; }
	NBODY_MASS_FULL='$(or $(NBODY_MASS_FULL),0)' NBODY_MASS_SITES='$(or $(NBODY_MASS_SITES),0)' NBODY_MASS_STRICT='$(or $(NBODY_MASS_STRICT),0)' NBODY_MASS_ROUTE='$(or $(NBODY_MASS_ROUTE),0)' $(PYTHON) -B bench/benchmarksgame/check-nbody-mass.py $(NBODY_AOT_FLAGS)

.PHONY: test-nbody-mass-state test-nbody-mass-route-records
test-nbody-mass-state:
	$(PYTHON) -B bench/benchmarksgame/test_nbody_mass_state.py

test-nbody-mass-route-records:
	$(PYTHON) -B bench/benchmarksgame/test_nbody_mass_route.py

# AI-authored Game nbody independent reference and exact energies (no timing).
.PHONY: test-game-nbody
test-game-nbody: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-nbody does not support cross-RUN' >&2; exit 1; }
	GAME_NBODY_PORTS='$(or $(GAME_NBODY_PORTS),0)' GAME_NBODY_FULL='$(or $(GAME_NBODY_FULL),0)' $(PYTHON) -B bench/benchmarksgame/check-game-nbody.py $(GAME_NBODY_AOT_FLAGS)

# AI-authored Game stretch-tree lifetime check (no timing or RSS).
.PHONY: test-game-tree-lifetime
test-game-tree-lifetime: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-tree-lifetime does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B bench/benchmarksgame/check-tree-lifetime.py $(TREE_AOT_FLAGS)

# AI-authored standalone Julia tree identity/GC diagnostics (no timings).
.PHONY: test-game-julia-tree-storage
test-game-julia-tree-storage:
	REQUIRE_JULIA_TREE_COUNTS='$(or $(REQUIRE_JULIA_TREE_COUNTS),0)' $(PYTHON) -B bench/benchmarksgame/check-game-julia-tree.py

# AI-authored portable extended benchmark correctness controls (no timing).
.PHONY: test-extended-regressions
test-extended-regressions: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-extended-regressions does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B bench/micro/extended/lru/check-trace.py $(EXTENDED_AOT_FLAGS)
	SHA_ROUTE_PROBE='$(or $(SHA_ROUTE_PROBE),0)' $(PYTHON) -B bench/micro/extended/sha256/check-padding.py $(EXTENDED_AOT_FLAGS)

# AI-authored LRU workload and LCG regression, independent of timing.
.PHONY: test-lru-workload
test-lru-workload: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-lru-workload does not support cross-RUN' >&2; exit 1; }
	LRU_ROUTE_PROBE='$(or $(LRU_ROUTE_PROBE),0)' LRU_WORKLOAD_FULL='$(or $(LRU_WORKLOAD_FULL),0)' $(PYTHON) -B bench/micro/extended/lru/check-workload.py $(EXTENDED_AOT_FLAGS)

# AI-authored exact per-operation benchmark-stream comparison (no timing).
.PHONY: test-lru-workload-trace
test-lru-workload-trace: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-lru-workload-trace does not support cross-RUN' >&2; exit 1; }
	LRU_TRACE_PORTS='$(or $(LRU_TRACE_PORTS),0)' LRU_TRACE_PORTS_FULL='$(or $(LRU_TRACE_PORTS_FULL),0)' $(PYTHON) -B bench/micro/extended/lru/check-workload-trace.py $(EXTENDED_AOT_FLAGS)

# AI-authored offline LRU factorial design and normalized observation checks.
.PHONY: test-lru-factorial
test-lru-factorial:
	$(PYTHON) -B bench/micro/extended/lru/test_lru_factorial.py
	$(PYTHON) -B bench/micro/extended/lru/test_lru_raw_receipts.py

# AI-authored extended tree root-lifetime correctness controls (no timing or RSS).
.PHONY: test-extended-tree-roots
test-extended-tree-roots: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-extended-tree-roots does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B bench/micro/extended/check-tree-roots.py $(EXTENDED_AOT_FLAGS)

# AI-authored warm quicksort signed-zero regression (no timing).
.PHONY: test-quicksort-signed-zero
test-quicksort-signed-zero: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-quicksort-signed-zero does not support cross-RUN' >&2; exit 1; }
	QUICKSORT_PORTS='$(or $(QUICKSORT_PORTS),0)' $(PYTHON) -B bench/micro/aot-parity/quicksort/check-signed-zero.py $(QUICKSORT_AOT_FLAGS)

# AI-authored Game FASTA input and output oracle (no timing).
.PHONY: test-game-fasta
test-game-fasta: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-fasta does not support cross-RUN' >&2; exit 1; }
	FASTA_PORTS='$(or $(FASTA_PORTS),0)' $(PYTHON) -B bench/benchmarksgame/check-game-fasta.py $(GAME_FASTA_AOT_FLAGS)

# AI-authored Game reverse-complement exact-output checks (no timing).
.PHONY: test-game-revcomp
test-game-revcomp: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-revcomp does not support cross-RUN' >&2; exit 1; }
	REVCOMP_PORTS='$(or $(REVCOMP_PORTS),0)' $(PYTHON) -B bench/benchmarksgame/check-game-revcomp.py $(GAME_REVCOMP_AOT_FLAGS)

# AI-authored Game regex-redux output and overlap semantics (no timing).
.PHONY: test-game-regex-redux
test-game-regex-redux: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-regex-redux does not support cross-RUN' >&2; exit 1; }
	REGEX_REDUX_PORTS='$(or $(REGEX_REDUX_PORTS),0)' $(PYTHON) -B bench/benchmarksgame/check-game-regex.py $(GAME_REGEX_AOT_FLAGS)

# AI-authored Game k-nucleotide output and table-content checks (no timing).
.PHONY: test-game-knucleotide
test-game-knucleotide: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-knucleotide does not support cross-RUN' >&2; exit 1; }
	KNUCLEOTIDE_PORTS='$(or $(KNUCLEOTIDE_PORTS),0)' $(PYTHON) -B bench/benchmarksgame/check-game-knucleotide.py $(GAME_KNUCLEOTIDE_AOT_FLAGS)

# AI-authored Game fannkuch permutation and exact-output checks (no timing).
.PHONY: test-game-fannkuch
test-game-fannkuch: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-fannkuch does not support cross-RUN' >&2; exit 1; }
	FANNKUCH_PORTS='$(or $(FANNKUCH_PORTS),0)' $(PYTHON) -B bench/benchmarksgame/check-game-fannkuch.py $(GAME_FANNKUCH_AOT_FLAGS)

# AI-authored Game spectralnorm arithmetic checks (no timing).
.PHONY: test-game-spectralnorm
test-game-spectralnorm: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-game-spectralnorm does not support cross-RUN' >&2; exit 1; }
	SPECTRALNORM_PORTS='$(or $(SPECTRALNORM_PORTS),0)' SPECTRALNORM_FULL='$(or $(SPECTRALNORM_FULL),0)' $(PYTHON) -B bench/benchmarksgame/check-game-spectralnorm.py $(GAME_SPECTRALNORM_AOT_FLAGS)

# AI-authored narrow bare-hex conversion correctness (no timing).
.PHONY: test-bare-hex-format
test-bare-hex-format: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-bare-hex-format does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B test/check-bare-hex.py $(BARE_HEX_AOT_FLAGS)

# AI-authored Game receipt replay: no builds or benchmark processes.
.PHONY: test-game-receipts
test-game-receipts:
	$(PYTHON) -B bench/benchmarksgame/test_game_receipts.py

# AI-authored sealed Game window replay (synthetic inputs only).
.PHONY: test-game-window-seal
test-game-window-seal:
	$(PYTHON) -B bench/benchmarksgame/test_game_window_seal.py

# AI-authored two-window Game replay; no measurements or score promotion.
.PHONY: test-game-window-pair
test-game-window-pair:
	$(PYTHON) -B bench/benchmarksgame/test_game_window_pair.py

# AI-authored exact Game statistical screens; synthetic, never awards wins.
.PHONY: test-game-threshold-screen
test-game-threshold-screen:
	$(PYTHON) -B bench/benchmarksgame/test_game_threshold_screen.py

# AI-authored Game replacement-preparation verification (synthetic inputs only).
.PHONY: test-game-replacement-intent
test-game-replacement-intent:
	$(PYTHON) -B bench/benchmarksgame/test_game_replacement_intent.py

# AI-authored Game work eligibility checks; no trial data or toolchains needed.
.PHONY: test-game-work-policy
test-game-work-policy:
	$(PYTHON) -B bench/benchmarksgame/test_game_work_policy.py

# AI-authored stock micro, Game, and extended row coverage (no timing).
.PHONY: test-local-capture-audit
test-local-capture-audit: $(BENDER_TARGET) build/bender.h
	@test "$(UNAME)" = Darwin && test -z "$(RUN)" || { echo 'requires a macOS host build' >&2; exit 1; }
	$(HOSTCC) -std=c99 -O2 -Wall -Wextra -Werror -bundle -undefined dynamic_lookup \
		-Ibuild tools/local-capture-audit.c -o build/local-capture-audit.so
	@for script in test/suite-local-captures.ben test/local-capture-census.ben; do \
		BENDER_NO_PROFILE=1 BENDER_LOCAL_CAPTURE_AUDIT="$(CURDIR)/build/local-capture-audit.so" \
			./$(BENDER_TARGET) $$script </dev/null || exit 1; \
	done

.PHONY: test-panel-clang-pgo check-panel-clang-pgo
test-panel-clang-pgo:
	$(PYTHON) -B -m unittest discover -s bench/micro/panel -p clang_pgo_test.py

PGO_PROBE_OUT?=build/clang-pgo-fresh
check-panel-clang-pgo: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	$(PYTHON) -B bench/micro/panel/clang_pgo.py --repo "$(CURDIR)" --fresh-p8 --out "$(PGO_PROBE_OUT)"

.PHONY: check-p9-comparators
check-p9-comparators:
	$(PYTHON) -B bench/micro/extended/p9-check-comparators.py $(ARGS)

.PHONY: test-panel-scope
test-panel-scope:
	$(PYTHON) -B bench/test_panel_scope.py

# AI-authored normalized warm-hex clock receipt replay (synthetic data only).
.PHONY: test-hex-warm-receipts
test-hex-warm-receipts:
	$(PYTHON) -B bench/micro/test_hex_warm_receipt.py

# AI-authored normalized warm-hex batch correctness (no timing).
.PHONY: test-hex-warm-batch
test-hex-warm-batch: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-hex-warm-batch does not support cross-RUN' >&2; exit 1; }
	HEX_WARM_PORTS='$(or $(HEX_WARM_PORTS),0)' $(PYTHON) -B test/check-hex-warm-batch.py $(HEX_WARM_AOT_FLAGS)

# AI-authored synthetic repetition fixture (no workload clock).
.PHONY: test-hex-warm-synthetic
test-hex-warm-synthetic: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-hex-warm-synthetic does not support cross-RUN' >&2; exit 1; }
	HEX_WARM_PORTS='$(or $(HEX_WARM_PORTS),0)' $(PYTHON) -B test/check-hex-warm-synthetic.py $(HEX_WARM_AOT_FLAGS)

# AI-authored clock API diagnostics, separate from the workload runner.
.PHONY: test-hex-clock-probe test-hex-clock-probe-records
test-hex-clock-probe: $(BENDER_TARGET)
	@test -z '$(RUN)' || { echo 'test-hex-clock-probe does not support cross-RUN' >&2; exit 1; }
	HEX_WARM_PORTS='$(or $(HEX_WARM_PORTS),0)' $(PYTHON) -B test/check-hex-clock-probe.py

test-hex-clock-probe-records:
	$(PYTHON) -B bench/micro/test_hex_clock_probe.py

# AI-authored opt-in matrix-fill differential checks (no timing).
.PHONY: test-matrix-fill
test-matrix-fill: $(BENDER_TARGET)
	BENDER_NO_PROFILE=1 $(RUN) ./$(BENDER_TARGET) test/matrix-fill.ben
	$(PYTHON) test/test_matrix_fill.py

# The native executor suite is a shell script, so `make test` (which globs
# test/suite*.ben) never runs it. It asserts real executor entry counts and
# therefore REQUIRES the native executor runtime (the default; a
# NATIVE_EXECUTORS=0 build fails on inert counters rather than on a defect).
# Run it explicitly:
#   make test-executors
# Use the same NATIVE_EXECUTORS value as the build: mode switches rebuild.
# NATIVE_TEST_RUNTIME is the runtime products every native fixture needs (the
# AOT images link build/libbender.a and include build/bender.h), so the
# targets below rebuild them in the requested mode instead of trusting a
# leftover archive from another mode.
NATIVE_TEST_RUNTIME=$(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h

bench-panel-pgo-smoke: $(NATIVE_TEST_RUNTIME)
	sh bench/micro/bench-all --suites extended --smoke --no-build-bender \
		--langs bender-aot-native,bender-aot-native-pgo $(ARGS)

check-idiomatic bench-idiomatic: $(NATIVE_TEST_RUNTIME)
	$(PYTHON) -B bench/micro/extended/idiomatic-compare.py "$(CURDIR)" \
		$(if $(filter check-idiomatic,$@),check,bench) $(ARGS)

# AI-authored I1 profile and S3 diagnostic panel, without AOT or timings.
S3_BENDER ?= $(BENDER_TARGET)
.PHONY: check-sa-copy-census
check-sa-copy-census: $(S3_BENDER)
	$(PYTHON) -B bench/micro/extended/sa-copy-panel.py "$(S3_BENDER)" $(ARGS)

# The per-op cost differential fixtures below are a prerequisite of this target,
# so one invocation covers both suites (test/suite-native-op-cost.sh's header
# says the same, and CI would otherwise run the new matrix twice).
# AI-authored: test-fast-exit and suite-fast-exit-aot.ben also run here, so
# the process-exit teardown and the AOT exit-time work/telemetry reports are
# checked against the native executor runtime (the suite then requires
# native executor entries).
.PHONY: test-gc-proc-minor-no-candidates
test-gc-proc-minor-no-candidates: build/c/bender.c
	BENDER_AOT_TEST_ROOT="$${TMPDIR:-/tmp}" CC="$(HOSTCC)" sh test/suite-gc-proc-minor-no-candidates.sh

test-executors: test-gc-proc-minor-no-candidates $(NATIVE_TEST_RUNTIME) test-native-registry-hint test-native-captured-state test-build-mode test-forced-quantum test-native-op-cost test-native-diff test-native-weighted-loop test-native-numeric-source test-native-scalar-loop test-native-scalar-strip test-native-scalar-audit test-native-pc0-entry test-native-private-registration test-native-registry-overflow test-native-entry-cost test-native-helper test-native-inline-helpers test-native-int-ops test-native-strip-calls test-native-call-edges test-native-general-step1 test-native-call-resume test-native-divide test-native-cfun-contained test-native-tvec test-native-recursive-loops test-fast-exit test-native-record test-native-kernel-executor
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-native-executor.sh
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 $(RUN) ./$(BENDER_TARGET) test/suite-fast-exit-aot.ben

# AI-authored gate: Tier-A kernels and frame executors in one image. mkimage's
# kernel rewrites must keep the image thunk's slots, or every executor's
# registration is refused at startup (test/suite-native-kernel-executor.sh).
.PHONY: test-native-kernel-executor
test-native-kernel-executor: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-kernel-executor requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-kernel-executor does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-native-kernel-executor.sh

# AI-authored exact captured-state integration and selection gate.
.PHONY: test-native-captured-state
test-native-captured-state: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-captured-state requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@sh test/suite-native-captured-state.sh

# AI-authored native-vs-VM differential fixtures for the per-op cost work on
# executor code (inline NaN-box helpers, telemetry counters, call ladder).
# Needs the native executor runtime (default; not NATIVE_EXECUTORS=0):
#   make test-native-op-cost
.PHONY: test-native-op-cost
test-native-op-cost: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-op-cost requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-op-cost does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-op-cost.sh

	@# AI-authored explicit alias and same-output AOT artifact gates.
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-array-alias.sh
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-array-artifact.sh

include test/native-pc0-entry.mk test/io-batches.mk

# AI-authored gate for same-file macros in AOT images: interpreter, plain
# --aot and --native output parity, and fail-closed refusals
# (tools/aot-same-file-macros.ben, test/fixtures/aot-same-file-macros).
.PHONY: test-aot-same-file-macros
test-aot-same-file-macros: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' || { echo 'test-aot-same-file-macros does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 NATIVE_RUNTIME='$(NATIVE_RUNTIME)' CC='$(HOSTCC)' sh test/suite-aot-same-file-macros.sh
include tools/wpo/targets.mk

# AI-authored AOT parity gate for the Clojure-style library: interpreter,
# --aot and --aot --native print the same (test/fixtures/aot-clj).
.PHONY: test-aot-clj
test-aot-clj: $(NATIVE_TEST_RUNTIME)
	@test -z '$(RUN)' || { echo 'test-aot-clj does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 NATIVE_RUNTIME='$(NATIVE_RUNTIME)' CC='$(HOSTCC)' sh test/suite-aot-clj.sh

# Unchanged files from the pinned upstream Clojure suite. An optional directory
# holds the original test files for offline runs.
.PHONY: test-clojure-compat
test-clojure-compat: $(BENDER_TARGET)
	@test -z '$(RUN)' || { echo 'test-clojure-compat does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B test/clojure-compat/run.py ./$(BENDER_TARGET) $(if $(CLOJURE_TEST_FILES),"$(CLOJURE_TEST_FILES)")

# AI-authored gate for the --native regression fixes: region-entry cost
# model, unit-thunk slot analysis and native/interpreter output parity.
.PHONY: test-native-entry-cost
test-native-entry-cost: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-entry-cost requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-entry-cost does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-entry-cost.sh

# AI-authored Phase 3b gate: statically resolved helper calls from executors,
# exact native division/mod/rem and arithmetic, and their fallback paths.
.PHONY: test-native-helper
test-native-helper: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-helper requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-helper does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-helper.sh

# AI-authored Phase 3e gate: leaf core C function calls from native
# executors, the default string/format + buffer/push-string fusion and `err`
# inside executor loops (test/suite-native-leaf-call.sh).
.PHONY: test-native-leaf-call
test-native-leaf-call: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-leaf-call requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-leaf-call does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-leaf-call.sh

# AI-authored Phase 3g gate: two NaN operands give the first operand's NaN
# and constant -1 operands keep a NaN's sign, in the interpreter and in
# --native code built with the same compiler (src/core/fp_order.h).
.PHONY: test-native-nan-order
test-native-nan-order: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-nan-order requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-nan-order does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-nan-order.sh

# AI-authored gate: distinct Tier-A C names for operator-only name
# differences, and exact NaN constants (NXTA_BITS) in Tier-A kernels.
.PHONY: test-native-small-followups
test-native-small-followups: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-small-followups requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-small-followups does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-small-followups.sh

# AI-authored gate: Tier-A kernels deopt on out-of-domain inputs (no abort);
# the boxed original raises the VM's error with the VM's frames, also when
# called through dynamic sites and C callers (test/suite-native-tier-a-deopt.sh).
.PHONY: test-native-tier-a-deopt
test-native-tier-a-deopt: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-tier-a-deopt requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-tier-a-deopt does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-tier-a-deopt.sh

# AI-authored Phase 3d gate: generated recursive executors with loops, array
# element reads and writes, immediate shifts and exact-int32 index slots.
.PHONY: test-native-recursive-loops
test-native-recursive-loops: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-recursive-loops requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-recursive-loops does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-recursive-loops.sh

# AI-authored Phase 3h step 4 gate: integer and bit ops (bit immediates,
# shifts, mod, exact integer rem) and buffer/string receivers in loop strips,
# generic executors and helper bodies, differential against the interpreter
# over edge values, errors and error PCs (test/suite-native-int-ops.sh).
.PHONY: test-native-int-ops
test-native-int-ops: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-int-ops requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-int-ops does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-int-ops.sh

# AI-authored Phase 3h step 5 gate: calls inlined into unboxed loop strips
# (Bender callees, `not`, core math cfunctions, Tier-A kernels), differential
# against the interpreter over results, errors and their frames, rebinding,
# an ev quantum interleaving, refill 0, the GC verifiers and forced deopt
# (test/suite-native-strip-calls.sh).
.PHONY: test-native-strip-calls
test-native-strip-calls: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-strip-calls requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-strip-calls does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-strip-calls.sh

# AI-authored Phase 3h step 6 gate: direct native-to-native call edges
# (executor -> executor without a VM round trip), differential against the
# interpreter over results, errors and their frames, stack overflow,
# breakpoints and stepping, redefinition, an ev quantum interleaving,
# refill 0, the GC verifiers, forced deopt and the kill switches
# (test/suite-native-call-edges.sh).
.PHONY: test-native-call-edges
test-native-call-edges: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-call-edges requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-call-edges does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-call-edges.sh

# AI-authored gate for the general native tier, Step 1 (light-frame calls,
# lds admission, tail-call lowering, depth cap): VM-versus-native differential
# over test/native-general-step1.ben under refill 0, the GC verifiers, forced
# deopt, kill switches, a quantum-budget-1 runtime and ASan/UBSan, plus the
# micro benchmark programs and the census (test/suite-native-general-step1.sh).
.PHONY: test-native-general-step1
test-native-general-step1: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-general-step1 requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-general-step1 does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-general-step1.sh

# AI-authored gate: a native executor re-enters at the return PC of a call to
# an interpreted Bender function when native work (a helper call) follows it,
# differential against the interpreter over normal returns, fiber yields,
# errors and their frames, a mid-loop callee swap, GC, a breakpoint and an ev
# timeslice interleaving (test/suite-native-call-resume.sh).
.PHONY: test-native-call-resume
test-native-call-resume: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-call-resume requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-call-resume does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-call-resume.sh

# AI-authored Phase 3h step 7 gate: whole loop nests as unboxed loop strips
# (inner loops, their polls, eq/neq and calli reads), differential against
# the interpreter over results, errors and their frames at every poisoned
# position, aliasing, an ev quantum interleaving, refill 0, the GC verifiers
# and forced deopt (test/suite-native-loop-nests.sh).
.PHONY: test-native-loop-nests
test-native-loop-nests: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-loop-nests requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-loop-nests does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-loop-nests.sh

# AI-authored whole-nest regions step 1 gate: every loop strip with body
# polls reserves them at its latch crossings and checks the read call
# condition at entry; images match the interpreter over IEEE bits, errors and
# frames, aliasing, early exits and an ev interleaving with a mutating task,
# refill 0, the GC verifiers and forced deopt (test/suite-native-strip-reach.sh).
.PHONY: test-native-strip-reach
test-native-strip-reach: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-strip-reach requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-strip-reach does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-strip-reach.sh

# AI-authored Phase 3h step 8 gate: integer range facts in loop strips
# (exact integer arithmetic on int64 shadows, mod/divf/rem by constants,
# speculative header facts and division with a generic variant), differential
# against the interpreter at the int32, uint32 and 2^53 edges, -0.0, NaN and
# infinities, errors and their frames, an ev interleaving, refill 0, the GC
# verifiers and forced deopt (test/suite-native-int-ranges.sh).
.PHONY: test-native-int-ranges
test-native-int-ranges: $(NATIVE_TEST_RUNTIME)
	@if test -n '$(RUN)'; then echo 'SKIP native int ranges: cross-RUN'; \
	else BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' BENDER_INT_RANGES_CFLAGS='$(BUILD_CFLAGS)' sh test/suite-native-int-ranges.sh; fi

# AI-authored mixed integer/fractional carry and route witness.
.PHONY: test-native-mixed-range
test-native-mixed-range: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test -z '$(RUN)' || { echo 'test-native-mixed-range does not support cross-RUN' >&2; exit 1; }
	$(PYTHON) -B test/check-native-mixed-range.py $(MIXED_RANGE_AOT_FLAGS)

# AI-authored Phase 3h gate: inline executor helpers (borrowed-view polls,
# inline array/buffer stores and buffer reads) against the interpreter,
# including an ev quantum interleaving and the GC verifiers.
.PHONY: test-native-inline-helpers
test-native-inline-helpers: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-inline-helpers requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-inline-helpers does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-inline-helpers.sh

# AI-authored Track N3 gates. Direct C calls remain deliberately contained.
# Ordinary Tier-B executors lower division exactly since Phase 3b
# (tools/native-exact-divide.ben); the opt-in main-region path stays quarantined.
.PHONY: test-native-divide test-native-cfun-contained
test-native-divide: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-divide requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-divide does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-divide.sh

test-native-cfun-contained: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-cfun-contained requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-cfun-contained does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-cfun-contained.sh

# AI-authored opt-in weighted-loop state/materialization differential matrix.
.PHONY: test-native-weighted-loop
test-native-weighted-loop: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-weighted-loop requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-weighted-loop does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-weighted-loop.sh

# AI-authored ordinary-source resident eligibility and pipeline activation.
.PHONY: test-native-numeric-source
test-native-numeric-source: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-numeric-source requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-numeric-source does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-numeric-source.sh

# AI-authored verified scalar CFG residency and exact-state differential.
.PHONY: test-native-scalar-loop
test-native-scalar-loop: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-scalar-loop requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-scalar-loop does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-scalar-loop.sh

.PHONY: test-native-scalar-strip
test-native-scalar-strip: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-scalar-strip requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-scalar-strip does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-scalar-strip.sh

# AI-authored scalar value materialization audit (not a pointer-root proof).
.PHONY: test-native-scalar-audit
test-native-scalar-audit: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-scalar-audit requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-scalar-audit does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-scalar-audit.sh


# AI-authored bounded immutable tuple fold exact-state matrix.
.PHONY: test-native-tuple-read
test-native-tuple-read: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-tuple-read requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-tuple-read does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-tuple-read.sh

# AI-authored exact two-tuple dot product and frontier matrix.
.PHONY: test-native-tuple-dot
test-native-tuple-dot: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-tuple-dot requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-tuple-dot does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-tuple-dot.sh

# AI-authored independently verified finite-increment proof/clone differential.
.PHONY: test-native-scalar-range
test-native-scalar-range: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-scalar-range requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-scalar-range does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-scalar-range.sh

# AI-authored conditional successful-write materialization differential.
.PHONY: test-native-scalar-write-tags
test-native-scalar-write-tags: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-scalar-write-tags requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-scalar-write-tags does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-scalar-write-tags.sh

# AI-authored actual collector/finalizer saved-PC parity regression.
.PHONY: test-native-return-gc
test-native-return-gc: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-return-gc requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-return-gc does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-return-gc.sh

# AI-authored real private-call packet/GC/frontier differential.
.PHONY: test-native-private-call
test-native-private-call: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-private-call requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-private-call does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-private-call.sh

.PHONY: test-direct-jit test-direct-jit-i386 test-direct-jit-loop test-direct-jit-counted test-direct-jit-regions test-direct-jit-indexed
# With a fresh build, use `make -j2 DIRECT_JIT_LOOPS=1 NATIVE_EXECUTORS=0 test-direct-jit-loop`
# to exercise debugger admission in the direct JIT without the AOT executor.
test-direct-jit-loop: $(BENDER_TARGET)
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1" >&2; exit 1; }
	$(PYTHON) -B test/direct-jit-loop.py $(ARGS)

test-direct-jit-counted: $(BENDER_TARGET)
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	$(PYTHON) -B bench/micro/pi-sum/direct-loop.py $(ARGS)

test-direct-jit-regions: $(BENDER_TARGET)
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	$(PYTHON) -B test/direct-jit-regions.py $(ARGS)

.PHONY: test-direct-jit-vector-update
test-direct-jit-vector-update: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) build/bender.h
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -ffp-contract=off -frounding-math test/c/test-jit-vector-update.c \
		$(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-jit-vector-update
	$(PYTHON) -B test/direct-jit-vector-update.py --vm "$(BENDER_TARGET)" --guard-test build/test-jit-vector-update

.PHONY: test-direct-jit-copy
test-direct-jit-copy: $(NATIVE_TEST_RUNTIME) $(BENDER_VM_STATIC_LIBRARY)
	@test "$(DIRECT_JIT_LOOPS)" = 1 && test -z '$(RUN)' || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -ffp-contract=off -frounding-math test/c/test-copy-interrupt.c \
		$(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-copy-interrupt
	./build/test-copy-interrupt
	$(PYTHON) -B test/direct-jit-copy.py --vm "$(BENDER_TARGET)"

.PHONY: test-direct-jit-capture
test-direct-jit-capture: $(NATIVE_TEST_RUNTIME)
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	$(PYTHON) -B test/direct-jit-capture.py --vm "$(BENDER_TARGET)"

.PHONY: test-shared-dev-feedback
test-shared-dev-feedback: $(NATIVE_TEST_RUNTIME)
	CC='$(HOSTCC)' $(PYTHON) -B test/shared-dev-feedback.py

.PHONY: test-direct-jit-feedback
test-direct-jit-feedback: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	$(PYTHON) -I test/direct-jit-feedback.py

.PHONY: test-direct-jit-commit-fallback
test-direct-jit-commit-fallback: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	@test "$(NATIVE_COMMIT_PROBE)" = 1 || { echo "requires NATIVE_COMMIT_PROBE=1" >&2; exit 1; }
	$(PYTHON) -I test/direct-jit-feedback.py --commit-fallback

test-direct-jit-indexed: $(NATIVE_TEST_RUNTIME)
	@test "$(DIRECT_JIT_LOOPS)" = 1 || { echo "requires DIRECT_JIT_LOOPS=1 on macOS ARM64" >&2; exit 1; }
	@test -z '$(RUN)' || { echo "test-direct-jit-indexed does not support cross-RUN" >&2; exit 1; }
	CC='$(HOSTCC)' $(PYTHON) -I test/indexed-divide-policy.py
	$(HOSTCC) $(BUILD_CFLAGS) -ffp-contract=off -frounding-math test/c/test-indexed-interrupt.c \
		$(BENDER_STATIC_LIBRARY) $(CLIBS) -o build/test-indexed-interrupt
	@for quantum in 0 10000; do for stage in 1 2 3; do \
		BENDER_NO_PROFILE=1 ./build/test-indexed-interrupt $$stage $$quantum || exit; \
	done; done
	$(PYTHON) -B test/direct-jit-indexed.py --vm "$(BENDER_TARGET)" $(ARGS)

test-direct-jit: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.h
	CC="$(HOSTCC)" $(PYTHON) -B test/auto-jit-policy.py

# Standalone Darwin ABI checks. On Apple Silicon, x86_64 requires Rosetta.
.PHONY: test-jit-scan-arm64 test-jit-scan-x86_64
test-jit-scan-arm64 test-jit-scan-x86_64:
	@mkdir -p build
	$(HOSTCC) -arch $(subst test-jit-scan-,,$@) -std=c99 -O2 -ffp-contract=off -frounding-math \
		-DBENDER_NO_NATIVE_EXECUTORS -Isrc/include -Isrc/conf -Wl,-dead_strip \
		test/c/test-auto-jit.c src/core/execmem.c src/core/state.c src/core/wrap.c src/core/capi.c -o build/$@
	./build/$@

test-direct-jit-i386:
	CC="$(HOSTCC)" $(PYTHON) -B test/direct-jit-i386.py

.PHONY: test-direct-jit-linux-i386
test-direct-jit-linux-i386:
	sh test/direct-jit-linux-i386.sh

# AI-authored offline C/LLVM/ARM64 prototype gate; Darwin arm64 only.
# Explicit target, not a portable default-suite dependency or production backend.
.PHONY: test-native-backend-prototype
test-native-backend-prototype: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-backend-prototype requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-backend-prototype does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-native-backend-prototype.sh

# AI-authored read-only ARM64 array-scan prototype; not a shipping backend.
.PHONY: test-native-array-scan-words
test-native-array-scan-words: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'test-native-array-scan-words requires a local native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-array-scan-words.sh

# AI-authored native-vs-VM differential fixtures for executor fast paths
# (identity-hashed table keys, puti). Needs the native executor runtime:
#   make test-native-diff
.PHONY: test-native-diff
test-native-diff: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-diff requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-diff does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-diff.sh
	@CC='$(HOSTCC)' sh test/suite-native-puti-policy.sh "$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)}/puti-policy"

# AI-authored regression: private (defn-) functions of an imported module get
# their executor descriptor from the real loaded function (tools/callgraph.ben
# register-real-import-functions). Needs the native executor runtime:
#   make test-native-private-registration
.PHONY: test-native-private-registration
test-native-private-registration: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-private-registration requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-private-registration does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-private-registration.sh

# AI-authored: descriptor registry overflow is counted, not only warned about.
# Fills the registry with synthetic descriptors; needs the native executor runtime:
#   make test-native-registry-overflow
.PHONY: test-native-registry-overflow
test-native-registry-overflow: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-registry-overflow requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-registry-overflow does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' N_BUILD_CFLAGS='$(BUILD_CFLAGS)' N_LDFLAGS='$(LDFLAGS)' N_CLIBS='$(CLIBS)' \
	 sh test/suite-native-registry-overflow.sh

# AI-authored POSIX registry concurrency stress (also supports sanitizer flags).
.PHONY: test-native-registry-concurrent
test-native-registry-concurrent: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-registry-concurrent requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' N_BUILD_CFLAGS='$(BUILD_CFLAGS)' N_LDFLAGS='$(LDFLAGS)' N_CLIBS='$(CLIBS)' \
	 sh test/suite-native-registry-concurrent.sh

# AI-authored isolated matching/wrap tests; TSAN instruments the whole runtime.
.PHONY: test-native-registry-hint
test-native-registry-hint: test-native-registry-matching test-native-registry-hint-vm

# AI-authored VM integration tests with an isolated native runtime.
.PHONY: test-native-registry-hint-vm
test-native-registry-hint-vm:
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} CC='$(HOSTCC)' sh test/suite-native-registry-hint-vm.sh

.PHONY: test-native-registry-matching test-native-registry-matching-tsan
test-native-registry-hint-vm test-native-registry-matching test-native-registry-matching-tsan: export REGISTRY_TEST_CLIBS = $(CLIBS)
test-native-registry-matching:
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} CC='$(HOSTCC)' sh test/suite-native-registry-matching.sh

test-native-registry-matching-tsan:
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} CC='$(HOSTCC)' REGISTRY_TEST_CFLAGS='-O1 -g -fsanitize=thread -fno-omit-frame-pointer' REGISTRY_TEST_LDFLAGS='-fsanitize=thread' sh test/suite-native-registry-matching.sh
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} CC='$(HOSTCC)' REGISTRY_TEST_CFLAGS='-O1 -g -fsanitize=thread -fno-omit-frame-pointer' REGISTRY_TEST_LDFLAGS='-fsanitize=thread' sh test/suite-native-registry-hint-vm.sh

# Keep the probe-only runtime and fixture under /tmp, without touching the
# caller's ordinary build products. The script builds both ABI modes.
.PHONY: test-native-commit-probe
test-native-commit-probe: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-commit-probe requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-commit-probe does not support cross-RUN' >&2; exit 1; }
	@CC='$(HOSTCC)' sh test/native-commit-probe.sh

# Explicit native opt-in must be on this same make invocation.
test-forced-quantum: $(NATIVE_TEST_RUNTIME)
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-forced-quantum.sh

# Phase 1.1b: C call-chain suspension proof (tools/fiber-c-test.c).
# Builds against the static library and runs the embedder assertions.
# AI-authored: part of `make test` on POSIX hosts. It runs twice, with the
# warm fiber stack cache on and with BENDER_FIBER_STACK_CACHE=0, and uses
# the runtime's own compile/link flags so sanitizer builds link and
# native-executor builds agree on the BenderVM layout (state.h). Windows/
# MinGW builds say explicitly that it is not run (fork, pipes, POSIX
# signals).
.PHONY: fibertest fibertest-not-run
fibertest: $(BENDER_TARGET) $(BENDER_STATIC_LIBRARY) build/bender.h
	$(CC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core tools/fiber-c-test.c $(BENDER_STATIC_LIBRARY) $(LDFLAGS) $(CLIBS) -o build/fiber-c-test
	$(RUN) ./build/fiber-c-test
	BENDER_FIBER_STACK_CACHE=0 $(RUN) ./build/fiber-c-test

fibertest-not-run:
	@echo "fibertest not run: tools/fiber-c-test.c needs fork, pipes and POSIX signals (Windows/MinGW build)"


valtest: $(BENDER_TARGET) $(TEST_SCRIPTS) $(EXAMPLE_SCRIPTS)
	for f in test/suite*.ben; do $(VALGRIND_COMMAND) ./$(BENDER_TARGET) "$$f" || exit; done
	for f in examples/*.ben; do $(VALGRIND_COMMAND) ./$(BENDER_TARGET) -k "$$f"; done

callgrind: $(BENDER_TARGET)
	$(CALLGRIND_COMMAND) ./$(BENDER_TARGET)

calltest: $(BENDER_TARGET) $(TEST_SCRIPTS) $(EXAMPLE_SCRIPTS)
	for f in test/suite*.ben; do $(CALLGRIND_COMMAND) ./$(BENDER_TARGET) "$$f" || exit; done
	for f in examples/*.ben; do $(CALLGRIND_COMMAND) ./$(BENDER_TARGET) -k "$$f"; done

########################
##### Distribution #####
########################

dist: build/bender-dist.tar.gz

build/bender-%.tar.gz: $(BENDER_TARGET) \
	build/bender.h \
	bender.1 LICENSE CONTRIBUTING.md $(BENDER_STATIC_LIBRARY) \
	README.md build/c/bender.c build/c/shell.c
	mkdir -p build/$(BENDER_DIST_DIR)/bin
	cp $(BENDER_TARGET) build/$(BENDER_DIST_DIR)/bin/
	strip $(STRIPFLAGS) 'build/$(BENDER_DIST_DIR)/bin/bender'
	mkdir -p build/$(BENDER_DIST_DIR)/include
	cp $(BENDER_JIT_HEADERS) build/$(BENDER_DIST_DIR)/include/
	cp build/bender.h src/include/bender-native-v2.h src/include/bender-native-private.h src/include/bender-native-poll.h src/include/bender-native-inline.h src/include/bender-native-helper.h src/include/bender-native-rec.h src/include/bender-native-known-call.h src/include/bender-native-cfun.h src/include/bender-native-frame.h src/include/bender-native-alloc.h src/include/bender-native-record.h src/include/bender-native-gc-gate.h build/$(BENDER_DIST_DIR)/include/
	mkdir -p build/$(BENDER_DIST_DIR)/lib/
	cp $(BENDER_STATIC_LIBRARY) build/$(BENDER_DIST_DIR)/lib/
	cp $(BENDER_LIBRARY) build/$(BENDER_DIST_DIR)/lib/ || true
	mkdir -p build/$(BENDER_DIST_DIR)/man/man1/
	cp bender.1 build/$(BENDER_DIST_DIR)/man/man1/bender.1
	mkdir -p build/$(BENDER_DIST_DIR)/src/
	cp build/c/bender.c build/c/shell.c build/$(BENDER_DIST_DIR)/src/
	cp CONTRIBUTING.md LICENSE README.md build/$(BENDER_DIST_DIR)/
	cd build && tar -czvf ../$@ ./$(BENDER_DIST_DIR)
ifeq ($(HAS_SHARED), 1)
build/bender-%.tar.gz: $(BENDER_LIBRARY)
endif

#########################
##### Documentation #####
#########################

# AI-authored: `make docs` builds the static HTML documentation site (core API
# from the live environment plus docs/*.md) with `bender doc` into $(DOCS_OUT).
# `make docs DOCS_FLAGS='--internals --source-url URL'` passes options through;
# `build/doc.html` is the older single-page dump from tools/gendoc.ben.
DOCS_OUT?=build/site
DOCS_FLAGS?=
.PHONY: docs cheatsheet docs-legacy test-bender-doc test-cheatsheet
.PHONY: test-version-policy
test-version-policy:
	python3 -B test/version-policy.py

docs: $(BENDER_TARGET)
	$(RUN) ./$(BENDER_TARGET) doc -o $(DOCS_OUT) $(DOCS_FLAGS)
	$(PYTHON) -B tools/book-site.py "$(DOCS_OUT)"

cheatsheet: $(BENDER_TARGET)
	sh tools/build-cheatsheet.sh

test-cheatsheet: $(BENDER_TARGET)
	sh tools/build-cheatsheet.sh build/test-cheatsheet.pdf
	swift test/check-cheatsheet.swift build/test-cheatsheet.pdf

docs-legacy: build/doc.html

.PHONY: test-spec-permutation-parity
test-spec-permutation-parity: all
	python3 test/spec-permutation-parity.py

.PHONY: test-spec-modes bench-spec-tester bench-spec-lisp-panel
test-spec-modes: all
	python3 test/spec-modes.py

bench-spec-tester: all
	python3 bench/spec-tester/run.py

bench-spec-lisp-panel: all
	python3 bench/spec-lisp-panel/run.py

.PHONY: test-panel-lowering
test-panel-lowering: all build/bender.h
	python3 -B bench/spec-lisp-panel/check_lowering.py $(ARGS)

.PHONY: test-symbol-identity
test-symbol-identity: all build/bender.h
	python3 -B bench/function-shapes/symbols.py --out "$${TMPDIR:-/tmp}/bender-symbols-$$(date +%s)-$$$$"

.PHONY: bench-spec-lisp-loops
bench-spec-lisp-loops: all
	python3 bench/spec_lisp_loops.py

.PHONY: test-doc-sources
test-parallel-group: test-doc-sources
test-doc-sources:
	$(PYTHON) -B test/doc-sources.py

test-bender-doc: $(BENDER_TARGET) test-doc-sources
	$(RUN) ./$(BENDER_TARGET) test/suite-bender-doc.ben

.PHONY: test-ways
test-ways: all
	$(PYTHON) -B test/ways.py ./$(BENDER_TARGET)
	$(PYTHON) -B test/ml-book.py ./$(BENDER_TARGET)
	$(PYTHON) -B test/book-plots.py ./$(BENDER_TARGET)

build/doc.html: $(BENDER_TARGET) tools/gendoc.ben tools/doc-markdown.ben tools/doc-bend.ben \
	tools/doc-highlight.ben tools/doc-theme.ben tools/doc-mascot.ben
	$(RUN) $(BENDER_TARGET) tools/gendoc.ben > build/doc.html

########################
##### Installation #####
########################

.INTERMEDIATE: build/bender.pc
build/bender.pc: $(BENDER_TARGET)
	echo 'prefix=$(PREFIX)' > $@
	echo 'exec_prefix=$${prefix}' >> $@
	echo 'includedir=$(INCLUDEDIR)/bender' >> $@
	echo 'libdir=$(LIBDIR)' >> $@
	echo "" >> $@
	echo "Name: bender" >> $@
	echo "Url: https://bender-lang.org" >> $@
	echo "Description: Library for the Bender programming language." >> $@
	$(RUN) $(BENDER_TARGET) -e '(print "Version: " bender/version)' >> $@
	echo 'Cflags: -I$${includedir}' >> $@
	echo 'Libs: -L$${libdir} -lbender' >> $@
	echo 'Libs.private: $(CLIBS)' >> $@

install: $(BENDER_TARGET) $(BENDER_LIBRARY) $(BENDER_STATIC_LIBRARY) $(BENDER_VM_STATIC_LIBRARY) build/bender.pc build/bender.h
	$(eval BENDER_VERSION := $(shell $(BENDER_TARGET) -e '(print bender/version)'))
	mkdir -p '$(DESTDIR)$(BINDIR)'
	cp $(BENDER_TARGET) '$(DESTDIR)$(BINDIR)/bender'
	strip $(STRIPFLAGS) '$(DESTDIR)$(BINDIR)/bender'
	mkdir -p '$(DESTDIR)$(INCLUDEDIR)/bender'
	cp -r build/bender.h '$(DESTDIR)$(INCLUDEDIR)/bender'
	cp $(BENDER_JIT_HEADERS) '$(DESTDIR)$(INCLUDEDIR)/bender/'
	cp src/include/bender-native-v2.h src/include/bender-native-private.h src/include/bender-native-poll.h src/include/bender-native-inline.h src/include/bender-native-helper.h src/include/bender-native-rec.h src/include/bender-native-known-call.h src/include/bender-native-cfun.h src/include/bender-native-frame.h src/include/bender-native-alloc.h src/include/bender-native-record.h src/include/bender-native-gc-gate.h '$(DESTDIR)$(INCLUDEDIR)/bender/'
	ln -sf ./bender/bender.h '$(DESTDIR)$(INCLUDEDIR)/bender.h'
	mkdir -p '$(DESTDIR)$(BENDER_PATH)'
	mkdir -p '$(DESTDIR)$(BENDER_PATH)/bender'
	mkdir -p '$(DESTDIR)$(BENDER_PATH)/bender/clj' '$(DESTDIR)$(BENDER_PATH)/bender/math'
	cp $(addprefix lib/bender/clj/,$(addsuffix .ben,$(BENDER_CLJ_LIB))) '$(DESTDIR)$(BENDER_PATH)/bender/clj/'
	mkdir -p '$(DESTDIR)$(BENDER_PATH)/bender/clj/spec'
	cp lib/bender/clj/spec/regex.ben '$(DESTDIR)$(BENDER_PATH)/bender/clj/spec/'
	mkdir -p '$(DESTDIR)$(BENDER_PATH)/bender/spec'
	cp lib/bender/spec/tester.ben lib/bender/spec/fixture-rows.ben lib/bender/spec/vector-fixtures.ben '$(DESTDIR)$(BENDER_PATH)/bender/spec/'
	cp lib/bender/spec/tree-fixtures.ben lib/bender/spec/structured.ben lib/bender/spec/shrinking.ben lib/bender/spec/stateful.ben lib/bender/spec/modes.ben '$(DESTDIR)$(BENDER_PATH)/bender/spec/'
	cp lib/bender/ml.ben lib/bender/ui.ben lib/bender/reader.ben '$(DESTDIR)$(BENDER_PATH)/bender/'
	cp lib/bender/plot.ben lib/bender/csv.ben '$(DESTDIR)$(BENDER_PATH)/bender/'
	mkdir -p '$(DESTDIR)$(BENDER_PATH)/bender/ml' '$(DESTDIR)$(BENDER_PATH)/bender/dl'
	cp lib/bender/dl.ben '$(DESTDIR)$(BENDER_PATH)/bender/'
	cp lib/bender/dl/tardigrad.ben lib/bender/dl/layers.ben lib/bender/dl/mlp.ben '$(DESTDIR)$(BENDER_PATH)/bender/dl/'
	cp lib/bender/dl/vision.ben lib/bender/dl/cnn.ben lib/bender/dl/rnn.ben '$(DESTDIR)$(BENDER_PATH)/bender/dl/'
	cp lib/bender/dl/transformer.ben lib/bender/dl/optim.ben '$(DESTDIR)$(BENDER_PATH)/bender/dl/'
	cp lib/bender/dl/attention.ben '$(DESTDIR)$(BENDER_PATH)/bender/dl/'
	cp lib/bender/dl/encoder.ben lib/bender/dl/moe.ben '$(DESTDIR)$(BENDER_PATH)/bender/dl/'
	cp lib/bender/dl/gated.ben lib/bender/dl/recurrence.ben '$(DESTDIR)$(BENDER_PATH)/bender/dl/'
	cp lib/bender/dl/parallel.ben '$(DESTDIR)$(BENDER_PATH)/bender/dl/'
	cp lib/bender/ml/*.ben '$(DESTDIR)$(BENDER_PATH)/bender/ml/'
	cp lib/bender/math/linalg.ben '$(DESTDIR)$(BENDER_PATH)/bender/math/linalg.ben'
	mkdir -p '$(DESTDIR)$(LIBDIR)'
	if test $(UNAME) = Darwin ; then \
		cp $(BENDER_LIBRARY) '$(DESTDIR)$(LIBDIR)/libbender.$(BENDER_VERSION).dylib' ; \
		ln -sf $(SONAME) '$(DESTDIR)$(LIBDIR)/libbender.dylib' ; \
		ln -sf libbender.$(BENDER_VERSION).dylib $(DESTDIR)$(LIBDIR)/$(SONAME) ; \
	else \
		cp $(BENDER_LIBRARY) '$(DESTDIR)$(LIBDIR)/libbender.so.$(BENDER_VERSION)' ; \
		ln -sf $(SONAME) '$(DESTDIR)$(LIBDIR)/libbender.so' ; \
		ln -sf libbender.so.$(BENDER_VERSION) $(DESTDIR)$(LIBDIR)/$(SONAME) ; \
	fi
	cp $(BENDER_STATIC_LIBRARY) '$(DESTDIR)$(LIBDIR)/libbender.a'
	mkdir -p '$(DESTDIR)$(BENDER_MANPATH)'
	cp bender.1 '$(DESTDIR)$(BENDER_MANPATH)'
	$(install_wpo_tools)
	cp $(filter-out $(WPO_TOOLS),$(BENDER_INSTALLED_TOOLS)) src/core/tvec_layout.h src/core/num_kind.h src/core/tvec_load.h src/core/tvec_index.h src/core/tvec_store.h src/core/tvec_inline.h '$(DESTDIR)$(LIBDIR)/bender/tools'
	mkdir -p '$(DESTDIR)$(LIBDIR)/bender/build'
	cp build/bender.h '$(DESTDIR)$(LIBDIR)/bender/build/bender.h'
	cp $(BENDER_JIT_HEADERS) '$(DESTDIR)$(LIBDIR)/bender/build/'
	cp src/include/bender-native-v2.h src/include/bender-native-private.h src/include/bender-native-poll.h src/include/bender-native-inline.h src/include/bender-native-helper.h src/include/bender-native-rec.h src/include/bender-native-known-call.h src/include/bender-native-cfun.h src/include/bender-native-frame.h src/include/bender-native-alloc.h src/include/bender-native-record.h src/include/bender-native-gc-gate.h '$(DESTDIR)$(LIBDIR)/bender/build/'
	cp $(BENDER_STATIC_LIBRARY) '$(DESTDIR)$(LIBDIR)/bender/build/libbender.a'
	cp $(BENDER_VM_STATIC_LIBRARY) '$(DESTDIR)$(LIBDIR)/bender/build/libbender-vm.a'
	mkdir -p '$(DESTDIR)$(BENDER_PKG_CONFIG_PATH)'
	cp build/bender.pc '$(DESTDIR)$(BENDER_PKG_CONFIG_PATH)/bender.pc'
	cp '$(BENDER_IMPORT_LIB)' '$(DESTDIR)$(LIBDIR)' || echo 'no import lib to install (mingw only)'
	cp '$(BENDER_LIBRARY_IMPORT_LIB)' '$(DESTDIR)$(LIBDIR)' || echo 'no import lib to install (mingw only)'
	[ -z '$(DESTDIR)' ] && [ -n '$(LDCONFIG)' ] && eval '$(LDCONFIG)' || echo "You can ignore this error for non-Linux systems or local installs"

install-jpm-git: $(BENDER_TARGET)
	mkdir -p build
	rm -rf build/jpm
	git clone --depth=1 --branch='$(JPM_TAG)' https://github.com/bender-lang/jpm.git build/jpm
	cd build/jpm && PREFIX='$(PREFIX)' \
		DESTDIR=$(DESTDIR) \
		BENDER_MANPATH='$(BENDER_MANPATH)' \
		BENDER_HEADERPATH='$(INCLUDEDIR)/bender' \
		BENDER_BINPATH='$(BINDIR)' \
		BENDER_LIBPATH='$(LIBDIR)' \
		$(RUN) ../../$(BENDER_TARGET) ./bootstrap.ben

install-spork-git: $(BENDER_TARGET)
	mkdir -p build
	rm -rf build/spork
	git clone --depth=1 --branch='$(SPORK_TAG)' https://github.com/bender-lang/spork.git build/spork
	$(BENDER_TARGET) -e '(bundle/install "build/spork")'

uninstall:
	-rm '$(DESTDIR)$(BINDIR)/bender'
	-rm -rf '$(DESTDIR)$(INCLUDEDIR)/bender'
	-rm -rf '$(DESTDIR)$(INCLUDEDIR)/bender.h'
	-rm -rf '$(DESTDIR)$(LIBDIR)'/libbender.*
	-rm '$(DESTDIR)$(BENDER_PKG_CONFIG_PATH)/bender.pc'
	-rm '$(DESTDIR)$(BENDER_MANPATH)/bender.1'
	-rm -rf '$(DESTDIR)$(LIBDIR)/bender/tools'
	-rm -f $(foreach file,$(BENDER_CLJ_LIB),'$(DESTDIR)$(BENDER_PATH)/bender/clj/$(file).ben')
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/clj/spec/regex.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/spec/tester.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/spec/fixture-rows.ben' '$(DESTDIR)$(BENDER_PATH)/bender/spec/vector-fixtures.ben'
	-rm -f $(foreach name,tree-fixtures structured shrinking stateful modes,'$(DESTDIR)$(BENDER_PATH)/bender/spec/$(name).ben')
	-rmdir '$(DESTDIR)$(BENDER_PATH)/bender/spec'
	-rmdir '$(DESTDIR)$(BENDER_PATH)/bender/clj/spec'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/ml.ben' '$(DESTDIR)$(BENDER_PATH)/bender/ui.ben' '$(DESTDIR)$(BENDER_PATH)/bender/reader.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/plot.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/csv.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/math/linalg.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/ml/linear.ben' '$(DESTDIR)$(BENDER_PATH)/bender/ml/metrics.ben' '$(DESTDIR)$(BENDER_PATH)/bender/ml/preprocessing.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/ml/regression.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/ml/classification.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/ml/text.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl.ben' '$(DESTDIR)$(BENDER_PATH)/bender/dl/tardigrad.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/layers.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/mlp.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/vision.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/cnn.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/rnn.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/transformer.ben' '$(DESTDIR)$(BENDER_PATH)/bender/dl/optim.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/attention.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/encoder.ben' '$(DESTDIR)$(BENDER_PATH)/bender/dl/moe.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/gated.ben' '$(DESTDIR)$(BENDER_PATH)/bender/dl/recurrence.ben'
	-rm -f '$(DESTDIR)$(BENDER_PATH)/bender/dl/parallel.ben'
	-rmdir '$(DESTDIR)$(BENDER_PATH)/bender/dl'
	-rmdir '$(DESTDIR)$(BENDER_PATH)/bender/ml'
	-rmdir '$(DESTDIR)$(BENDER_PATH)/bender/clj'
	-rmdir '$(DESTDIR)$(BENDER_PATH)/bender/math'
	-rmdir '$(DESTDIR)$(BENDER_PATH)/bender'
	-rm -f '$(DESTDIR)$(LIBDIR)/bender/build/bender.h' '$(DESTDIR)$(LIBDIR)/bender/build/bender-native-private.h' '$(DESTDIR)$(LIBDIR)/bender/build/libbender.a' '$(DESTDIR)$(LIBDIR)/bender/build/libbender-vm.a'
	-rmdir '$(DESTDIR)$(LIBDIR)/bender/build'
	# -rm -rf '$(DESTDIR)$(BENDER_PATH)'/* - err on the side of correctness here

#################
##### Other #####
#################

format:
	sh tools/format.sh

grammar: build/bender.tmLanguage
build/bender.tmLanguage: tools/tm_lang_gen.ben $(BENDER_TARGET)
	$(RUN) $(BENDER_TARGET) $< > $@

grammar-linguist: grammar/syntaxes/bender.tmLanguage.json
grammar/syntaxes/bender.tmLanguage.json: tools/linguist_grammar.ben $(BENDER_TARGET)
	$(RUN) $(BENDER_TARGET) $< > $@

# AI-authored isolated SBCL code generation evidence.
.PHONY: sbcl-codegen
sbcl-codegen:
	python3 tools/sbcl-codegen/capture.py --out '$(if $(OUT),$(OUT),docs/internals/sbcl-codegen-evidence)'

compile-commands:
	# Requires pip install compiledb
	compiledb make

clean:
	-rm -rf build vgcore.* callgrind.*
	-rm -rf test/install/build test/install/modpath

help:
	@echo
	@echo 'Bender: A Dynamic Language & Bytecode VM'
	@echo
	@echo Usage:
	@echo '   make            Build Bender'
	@echo '   make ROOT_TURN_REUSE=1  Build with experimental event-loop root turn reuse'
	@echo '   make repl       Start a REPL from a built Bender'
	@echo
	@echo '   make test       Test a built Bender'
	@echo '   make test-profiled  Run the suites with the VM type profiler on'
	@echo '   make test-build-mode  Test plain/native build transitions in isolation'
	@echo '   make test-executors  Test native executors and build mode'
	@echo '   make valgrind   Assess Bender with Valgrind'
	@echo '   make callgrind  Assess Bender with Valgrind, using Callgrind'
	@echo '   make valtest    Run the test suite and examples with Valgrind to check for memory leaks'
	@echo '   make calltest   Run the test suite and examples with Callgrind'
	@echo '   make dist       Create a distribution tarball'
	@echo '   make docs       Generate documentation'
	@echo '   make cheatsheet Regenerate the printable reference (Pandoc + WeasyPrint)'
	@echo '   make debug      Run bender with GDB or LLDB'
	@echo '   make install    Install into the current filesystem'
	@echo '   make uninstall  Uninstall from the current filesystem'
	@echo '   make clean      Clean intermediate build artifacts'
	@echo "   make format     Format Bender's own source files"
	@echo '   make grammar    Generate a TextMate language grammar'
	@echo
	@echo '   make install-jpm-git   Install jpm into the current filesystem'
	@echo '   make install-spork-git Install spork into the current filesystem'
	@echo

.PHONY: clean install install-jpm-git install-spork-git repl debug valgrind test \
	test-build-mode test-executors valtest callgrind callgrind-test dist uninstall docs grammar grammar-linguist format help compile-commands

# AI-authored: standalone fail-closed strict-FP skeleton qualification.
.PHONY: test-native-strict-fp
test-native-strict-fp:
	CC='$(CC)' sh test/suite-native-strict-fp.sh

# AI-authored focused scaffold test; it uses enabled instrumentation only here.
.PHONY: test-callprof-admission
test-callprof-admission:
	@mkdir -p build
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_CALLPROF -DBENDER_CALLPROF_TEST -UNDEBUG -Isrc/core \
		test/c/test-callprof-admission.c src/core/callprof.c -pthread -o build/test-callprof-admission
	./build/test-callprof-admission
	@echo "For VM integration, build with CFLAGS including -DBENDER_CALLPROF, then run test-callprof-runtime. Proc-level tests alone do not exercise launch hooks."

.PHONY: test-callprof-runtime
test-callprof-runtime: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_CALLPROF -DCALLPROF_RUNTIME_TEST -UNDEBUG -Isrc/core \
		test/c/test-callprof-admission.c $(BENDER_STATIC_LIBRARY) $(LDFLAGS) $(CLIBS) -o build/test-callprof-runtime
	./build/test-callprof-runtime

# AI-authored test-only runtime routes; requires a BENDER_CALLPROF_TEST build.
.PHONY: test-callprof-routes
test-callprof-routes: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_CALLPROF -DBENDER_CALLPROF_TEST -UNDEBUG -Isrc/core \
		test/c/test-callprof-routes.c $(BENDER_STATIC_LIBRARY) $(LDFLAGS) $(CLIBS) -o build/test-callprof-routes
	./build/test-callprof-routes

.PHONY: test-callprof-disabled
test-callprof-disabled:
	@mkdir -p build
	$(HOSTCC) $(BUILD_CFLAGS) -UBENDER_CALLPROF -UNDEBUG -Isrc/core test/c/test-callprof-disabled.c -o build/test-callprof-disabled
	./build/test-callprof-disabled
	$(HOSTCC) $(BUILD_CFLAGS) -UBENDER_CALLPROF -Isrc/core -c src/core/callprof.c -o build/callprof-disabled.o
	@if nm build/callprof-disabled.o | grep -E '[[:space:]]_?callprof_' >/dev/null; then echo 'unexpected callprof symbol' >&2; exit 1; fi

# AI-authored standalone identity fixture; no VM instrumentation.
.PHONY: test-callprof-ident test-callprof
test-callprof-ident:
	@mkdir -p build
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_CALLPROF -UNDEBUG -Isrc/core test/c/test-callprof-ident.c src/core/callprof_ident.c -o build/test-callprof-ident
	./build/test-callprof-ident
	python3 test/callprof-ident-mutation.py

test-callprof: test-callprof-admission test-callprof-disabled test-callprof-ident
	@if test -f $(BENDER_STATIC_LIBRARY) && nm $(BENDER_STATIC_LIBRARY) 2>/dev/null | grep -q 'callprof_test_before_create'; then $(MAKE) test-callprof-routes test-callprof-runtime; else echo 'ERROR: build library with BENDER_CALLPROF and BENDER_CALLPROF_TEST to run routes' >&2; exit 1; fi

# AI-authored necessary-only inspection: intentionally fails until full admission exists.
.PHONY: verify-native-divide
verify-native-divide:
	@test -n '$(NATIVE_DIVIDE_ARTIFACTS)' || { echo 'set NATIVE_DIVIDE_ARTIFACTS to unstripped linked images' >&2; exit 1; }
	python3 tools/native-divide-verify.py $(NATIVE_DIVIDE_ARTIFACTS)

# AI-authored opt-in old-VM differential; native execution is experimental.
.PHONY: test-native-divide-shared
test-native-divide-shared: $(BENDER_TARGET)
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} CC='$(HOSTCC)' sh test/suite-native-divide-shared.sh

.PHONY: test-vm-clock
test-vm-clock:
	@mkdir -p build
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_CLOCK_TEST -UNDEBUG -Isrc/core test/c/test-vm-clock.c src/core/vm_clock.c -pthread -o build/test-vm-clock
	./build/test-vm-clock
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_CLOCK_TEST -DBENDER_CLOCK_TEST_POSIX -UNDEBUG -Isrc/core test/c/test-vm-clock.c src/core/vm_clock.c -pthread -o build/test-vm-clock-posix
	./build/test-vm-clock-posix
	$(HOSTCC) $(BUILD_CFLAGS) -UBENDER_CLOCK_TEST -Isrc/core -c src/core/vm_clock.c -o build/vm-clock-default.o
	@if nm build/vm-clock-default.o | grep -E '[[:space:]]_?bender_clock_test_' >/dev/null; then echo 'unexpected fake-clock symbol' >&2; exit 1; fi

# AI-authored: use a separate executable, never replace the normal build.
.PHONY: test-shift-ubsan
test-shift-ubsan: build/c/bender.c build/bender.h
	$(HOSTCC) $(BUILD_CFLAGS) -fsanitize=undefined -fno-sanitize-recover=undefined -Ibuild $(LDFLAGS) -o build/bender-shift-ubsan build/c/bender.c src/mainclient/shell.c $(CLIBS)
	UBSAN_OPTIONS=halt_on_error=1 ./build/bender-shift-ubsan test/suite-shift-semantics.ben
	UBSAN_OPTIONS=halt_on_error=1 ./build/bender-shift-ubsan test/suite-shift-semantics-64.ben

# AI-authored restored-frame refusal (EXTRA_TEST_FLAGS accepts ASan).
.PHONY: test-native-unmarshal-v2
test-native-unmarshal-v2: $(BENDER_STATIC_LIBRARY)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) $(EXTRA_TEST_FLAGS) -DBENDER_NATIVE_V2_TEST -c build/c/bender.c -o build/native-unmarshal-v2-test.o
	$(HOSTCC) $(BUILD_CFLAGS) $(EXTRA_TEST_FLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-unmarshal-v2.c build/native-unmarshal-v2-test.o $(LDFLAGS) $(CLIBS) -o build/test-native-unmarshal-v2
	BENDER_LANES=0 BENDER_GC_ARENA=0 $(RUN) ./build/test-native-unmarshal-v2
	BENDER_LANES=0 BENDER_GC_ARENA=1 $(RUN) ./build/test-native-unmarshal-v2

# AI-authored negative control: restored frames must not receive a census.
.PHONY: test-native-unmarshal-v2-mutant
test-native-unmarshal-v2-mutant: test-native-unmarshal-v2
	$(HOSTCC) $(BUILD_CFLAGS) $(EXTRA_TEST_FLAGS) -DBENDER_NATIVE_V2_TEST -DBENDER_NATIVE_UNMARSHAL_MUTATE_ADMIT -UNDEBUG -Isrc/include test/c/test-native-unmarshal-v2.c build/native-unmarshal-v2-test.o $(LDFLAGS) $(CLIBS) -o build/test-native-unmarshal-v2-mutant
	@for arena in 0 1; do \
	  if BENDER_LANES=0 BENDER_GC_ARENA=$$arena $(RUN) ./build/test-native-unmarshal-v2-mutant >build/native-unmarshal-mutant-$$arena.log 2>&1; then echo "survived arena $$arena"; exit 1; fi; \
	  grep -Fx 'restored frame unexpectedly has native v2 identity' build/native-unmarshal-mutant-$$arena.log >/dev/null || { cat build/native-unmarshal-mutant-$$arena.log; exit 1; }; \
	  echo "rejected restored-frame admission arena $$arena"; \
	done

# AI-authored focused frame transactions (EXTRA_TEST_FLAGS accepts ASan).
.PHONY: test-native-frame-v2
test-native-frame-v2: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) $(EXTRA_TEST_FLAGS) -DBENDER_NATIVE_V2_TEST -c build/c/bender.c -o build/native-frame-v2-test.o
	$(HOSTCC) $(BUILD_CFLAGS) $(EXTRA_TEST_FLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-frame-v2.c build/native-frame-v2-test.o $(LDFLAGS) $(CLIBS) -o build/test-native-frame-v2
	BENDER_LANES=0 BENDER_GC_ARENA=0 $(RUN) ./build/test-native-frame-v2
	BENDER_LANES=0 BENDER_GC_ARENA=1 $(RUN) ./build/test-native-frame-v2

# AI-authored frame negative controls.
.PHONY: test-native-frame-v2-mutants
test-native-frame-v2-mutants: $(BENDER_STATIC_LIBRARY)
	@for family in REUSE EARLY ABORT TAIL; do \
	  $(HOSTCC) $(BUILD_CFLAGS) $(EXTRA_TEST_FLAGS) -DBENDER_NATIVE_V2_TEST -DBENDER_NATIVE_FRAME_MUTATE_$$family -c build/c/bender.c -o build/native-frame-mutant.o || exit 1; \
	  $(HOSTCC) $(BUILD_CFLAGS) $(EXTRA_TEST_FLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-frame-v2.c build/native-frame-mutant.o $(LDFLAGS) $(CLIBS) -o build/test-native-frame-mutant || exit 1; \
	  for arena in 0 1; do \
	    if BENDER_LANES=0 BENDER_GC_ARENA=$$arena ./build/test-native-frame-mutant >build/native-frame-mutant-$$family-$$arena.log 2>&1; then echo "survived: $$family arena $$arena"; exit 1; fi; \
	    echo "rejected: $$family arena $$arena"; \
	  done; \
	done

# AI-authored dormant runtime-owned binding checks.
.PHONY: test-native-binding-v2
test-native-binding-v2: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -include test/c/native-v2-hot-traps.h -c build/c/bender.c -o build/native-v2-binding-test.o
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-binding-v2.c build/native-v2-binding-test.o $(LDFLAGS) $(CLIBS) -o build/test-native-binding-v2
	BENDER_LANES=0 BENDER_GC_ARENA=0 $(RUN) ./build/test-native-binding-v2
	BENDER_LANES=0 BENDER_GC_ARENA=1 $(RUN) ./build/test-native-binding-v2

# AI-authored negative controls: each defective family must be rejected.
.PHONY: test-native-binding-v2-mutants
test-native-binding-v2-mutants: test-native-binding-v2
	@for family in CACHE LOCK ALLOC COLLECT CALLBACK FAILURE LIFETIME; do \
	  $(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -include test/c/native-v2-hot-traps.h -DBENDER_NATIVE_V2_MUTATE_$$family -c build/c/bender.c -o build/native-v2-mutant.o || exit 1; \
	  $(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-binding-v2.c build/native-v2-mutant.o $(LDFLAGS) $(CLIBS) -o build/test-native-v2-mutant || exit 1; \
	  for arena in 0 1; do \
	    if BENDER_LANES=0 BENDER_GC_ARENA=$$arena ./build/test-native-v2-mutant >build/native-v2-mutant-$$family-$$arena.log 2>&1; then echo "survived: $$family arena $$arena"; exit 1; fi; \
	    echo "rejected: $$family arena $$arena"; \
	  done; \
	done

# AI-authored synthetic activation checks; no executor dispatch.
.PHONY: test-native-activation-v2
test-native-activation-v2: $(BENDER_STATIC_LIBRARY) test-native-activation-v2-real test-native-activation-v2-parking
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-activation-v2 requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -c build/c/bender.c -o build/native-v2-test.o
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-activation-v2.c build/native-v2-test.o $(LDFLAGS) $(CLIBS) -o build/test-native-activation-v2
	BENDER_LANES=0 BENDER_GC_ARENA=0 $(RUN) ./build/test-native-activation-v2
	BENDER_LANES=0 BENDER_GC_ARENA=1 $(RUN) ./build/test-native-activation-v2

# AI-authored independent review probes.
.PHONY: test-native-activation-v2-real
test-native-activation-v2-real: $(BENDER_STATIC_LIBRARY)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-activation-v2-real requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -c build/c/bender.c -o build/native-v2-test.o
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-activation-v2-real.c build/native-v2-test.o $(LDFLAGS) $(CLIBS) -o build/test-native-activation-v2-real
	BENDER_LANES=0 BENDER_GC_ARENA=0 $(RUN) ./build/test-native-activation-v2-real
	BENDER_LANES=0 BENDER_GC_ARENA=1 $(RUN) ./build/test-native-activation-v2-real

# AI-authored independent parking probes.
.PHONY: test-native-activation-v2-parking
test-native-activation-v2-parking: $(BENDER_STATIC_LIBRARY)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-activation-v2-parking requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -c build/c/bender.c -o build/native-v2-parking-test.o
	$(HOSTCC) $(BUILD_CFLAGS) -DBENDER_NATIVE_V2_TEST -UNDEBUG -Isrc/include test/c/test-native-activation-v2-parking.c build/native-v2-parking-test.o $(LDFLAGS) $(CLIBS) -o build/test-native-activation-v2-parking
	BENDER_LANES=0 BENDER_GC_ARENA=0 $(RUN) ./build/test-native-activation-v2-parking
	BENDER_LANES=0 BENDER_GC_ARENA=1 $(RUN) ./build/test-native-activation-v2-parking

# AI-authored admission-only major-2 registry checks.
.PHONY: test-native-registration-v2
test-native-registration-v2: $(BENDER_STATIC_LIBRARY)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-registration-v2 requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/include test/c/test-native-registration-v2.c $(BENDER_STATIC_LIBRARY) $(LDFLAGS) $(CLIBS) -o build/test-native-registration-v2
	BENDER_LANES=0 BENDER_GC_ARENA=0 $(RUN) ./build/test-native-registration-v2
	BENDER_LANES=0 BENDER_GC_ARENA=1 $(RUN) ./build/test-native-registration-v2

# AI-authored isolated internal poll scaffold checks.
.PHONY: test-native-poll-v2
test-native-poll-v2: $(BENDER_STATIC_LIBRARY)
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -Isrc/core test/c/test-native-poll-v2.c $(BENDER_STATIC_LIBRARY) $(LDFLAGS) $(CLIBS) -o build/test-native-poll-v2
	BENDER_LANES=0 $(RUN) ./build/test-native-poll-v2
	@if grep -R -n -E 'bender_poll_v2_(open|check)[[:space:]]*\(' src --include='*.c' --include='*.h' | grep -v '^src/core/native_poll_v2.[ch]:'; then echo 'unexpected runtime v2 caller' >&2; exit 1; fi

# AI-authored: inject foreign NaN bits into the private tvec payload.
.PHONY: test-tvec-nan
test-tvec-nan: $(BENDER_TARGET)
	$(CC) $(BUILD_CFLAGS) test/c/test-tvec-nan.c $(CLIBS) -o build/test-tvec-nan
	$(RUN) ./build/test-tvec-nan

# AI-authored (records step 7): the VM record fast paths against the
# generic path. A private -DBENDER_TEST_RECORD_SLOW interpreter (every
# record probe misses) must print exactly what build/bender prints for
# test/record-fast-transcript.ben. It never replaces build/bender.
.PHONY: test-record-fast
ifeq ($(BENDER_NO_AMALG), 1)
test-record-fast:
	@echo "SKIP $@: needs the full amalgamation (not a modular pass)"
else
test-record-fast: $(BENDER_TARGET) build/c/bender.c build/shell.o $(RECORD_SLOW_OBJS)
	sh test/record-fast-runner.sh
	$(HOSTCC) $(BUILD_CFLAGS) $(BENDER_METAL_CFLAGS) $(BENDER_ANE_CFLAGS) -DBENDER_TEST_RECORD_SLOW \
		$(if $(filter build/bender-vm.o,$(BENDER_VM_CORE_OBJECT)),-DBENDER_NO_NATIVE_EXECUTORS) \
		-c build/c/bender.c -o build/test-record-slow.o
	$(HOSTCC) $(LDFLAGS) $(BUILD_CFLAGS) -o build/bender-record-slow build/test-record-slow.o \
		$(RECORD_SLOW_OBJS) build/shell.o $(CLIBS)
	sh test/record-fast-differential.sh ./$(BENDER_TARGET) ./build/bender-record-slow$(if $(MINGW_COMPILER),.exe) $(RUN)
endif

.PHONY: test-native-tvec
test-native-tvec: $(NATIVE_TEST_RUNTIME)
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-tvec requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-tvec does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-native-tvec.sh

# AI-authored: profiled inline tail-entry collection and stack-capacity parity.
.PHONY: test-native-index-tail
test-native-index-tail: $(if $(BENDER_RUNTIME_BUILD),,$(NATIVE_TEST_RUNTIME))
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'requires host native executors' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$(CURDIR)/build} \
	 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_RUNTIME_BUILD='$(BENDER_RUNTIME_BUILD)' \
	 CC='$(HOSTCC)' sh test/suite-native-index-tail.sh </dev/null

.PHONY: test-native-record-tail-capacity
test-native-record-tail-capacity: $(if $(BENDER_RUNTIME_BUILD),,$(NATIVE_TEST_RUNTIME))
	@test -n '$(NATIVE_RUNTIME)' && test -z '$(RUN)' || { echo 'test-native-record-tail-capacity requires a local native executor runtime' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 BENDER_RUNTIME_BUILD='$(BENDER_RUNTIME_BUILD)' CC='$(HOSTCC)' sh test/suite-native-record-tail-capacity.sh </dev/null

# AI-authored (records step 8): record field access in native executors;
# suite-native-record-frame.sh: records in function-level (light) code.
.PHONY: test-native-record
test-native-record: $(NATIVE_TEST_RUNTIME) test-native-record-tail-capacity
	@test -n '$(NATIVE_RUNTIME)' || { echo 'test-native-record requires the native executor runtime (not NATIVE_EXECUTORS=0)' >&2; exit 1; }
	@test -z '$(RUN)' || { echo 'test-native-record does not support cross-RUN' >&2; exit 1; }
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-native-record.sh
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-native-record-frame.sh
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 XDG_CACHE_HOME=$${XDG_CACHE_HOME:-$$(mktemp -d)} \
	 sh test/suite-native-record-sst.sh
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-record-strip.sh </dev/null
	@BENDER_AOT_TEST_ROOT=$${BENDER_AOT_TEST_ROOT:-$$(mktemp -d)} \
	 CC='$(HOSTCC)' sh test/suite-native-record-light-gc.sh </dev/null

.PHONY: test-tvec
test-tvec: $(BENDER_TARGET)
	$(CC) $(BUILD_CFLAGS) test/c/test-tvec.c $(CLIBS) -o build/test-tvec
	$(RUN) ./build/test-tvec

# AI-authored f32 print/scan round-trip stress over random bit patterns.
# Slow, so it is not part of `make test`; run it after changing number or
# tvec formatting.
# AI-authored focused side-table fixture; CFLAGS may include ASan.
.PHONY: test-gc-nursery-pages
test-gc-nursery-pages: build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -Ibuild -Isrc/core test/c/test-gc-nursery-pages.c $(CLIBS) -o build/test-gc-nursery-pages
	@for arena in 0 1; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena ./build/test-gc-nursery-pages || exit 1; done

.PHONY: test-gc-nursery-state
test-gc-nursery-state: build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -Ibuild -Isrc/core test/c/test-gc-nursery-state.c $(CLIBS) -o build/test-gc-nursery-state
	@for arena in 0 1; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-state || exit 1; done

# AI-authored census mutation: current pages must never be candidates.
.PHONY: test-gc-nursery-state-mutant
test-gc-nursery-state-mutant: test-gc-nursery-state
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -DBENDER_NP_TEST_IGNORE_CURRENT=1 -Ibuild -Isrc/core test/c/test-gc-nursery-state.c $(CLIBS) -o build/test-gc-nursery-state-mutant
	@BENDER_LANES=0 BENDER_GC_ARENA=0 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-state-mutant >build/nursery-state-mutant.log 2>&1; status=$$?; test $$status -ne 0

# AI-authored routing mutation checks: each binary must reject its defect.
.PHONY: test-gc-nursery-routing-mutants
test-gc-nursery-routing-mutants: test-gc-nursery-pages
	@for mutation in NO_ROUTE UNPIN_ALTERNATE NO_SEAL NO_RETIRE LEAK_PIN NO_MIXED_EXIT REUSE_GENERATION SKIP_EXIT_BUMP ACCEPT_STALE OMIT_REGISTRY; do \
		$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NP_TEST_$$mutation=1 -Ibuild -Isrc/core test/c/test-gc-nursery-pages.c $(CLIBS) -o build/test-gc-nursery-routing-mutant || exit 1; \
		BENDER_LANES=0 BENDER_GC_ARENA=1 ./build/test-gc-nursery-routing-mutant >build/nursery-mutant.log 2>&1; status=$$?; \
		test $$status -ne 0 || exit 1; \
		if test "$$mutation" = LEAK_PIN; then grep -q 'pages flagged cursor' build/nursery-mutant.log || exit 1; fi; \
		echo "$$mutation: caught"; \
	done

# AI-authored bounded real-sweep regression and reuse mutation oracle.
.PHONY: test-gc-nursery-real-sweep
test-gc-nursery-real-sweep: build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -Ibuild -Isrc/core test/c/test-gc-nursery-real-sweep.c $(CLIBS) -o build/test-gc-nursery-real-sweep
	@for arena in 0 1; do for mode in on off; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/test-gc-nursery-real-sweep $$(test $$mode = off && echo off) || exit 1; done; done
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NP_TEST_NO_REUSE=1 -Ibuild -Isrc/core test/c/test-gc-nursery-real-sweep.c $(CLIBS) -o build/test-gc-nursery-no-reuse
	@BENDER_LANES=0 BENDER_GC_ARENA=0 ./build/test-gc-nursery-no-reuse >build/nursery-no-reuse.log 2>&1; status=$$?; test $$status -ne 0

.PHONY: test-tvec-format-random
test-tvec-format-random: $(BENDER_TARGET)
	$(CC) $(BUILD_CFLAGS) test/c/test-tvec-format-random.c $(CLIBS) -o build/test-tvec-format-random
	$(RUN) ./build/test-tvec-format-random

# AI-authored B3c extent corruption and missing-verifier regression gates.
.PHONY: test-gc-nursery-extent
test-gc-nursery-extent: test-gc-nursery-real-sweep test-gc-nursery-ticket
	@for mutation in WRONG_COUNT HIDDEN_HOLE; do \
		$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NP_TEST_$$mutation=1 -Ibuild -Isrc/core test/c/test-gc-nursery-real-sweep.c $(CLIBS) -o build/test-gc-nursery-extent-mutant || exit 1; \
		for arena in 0 1; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 ./build/test-gc-nursery-extent-mutant >build/extent-mutant.log 2>&1; status=$$?; test $$status -eq 134 || exit 1; done; \
	done
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NP_TEST_WRONG_COUNT=1 -DBENDER_NP_TEST_SKIP_EXTENT_VERIFY=1 -Ibuild -Isrc/core test/c/test-gc-nursery-real-sweep.c $(CLIBS) -o build/test-gc-nursery-extent-skip
	@for arena in 0 1; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 ./build/test-gc-nursery-extent-skip >build/extent-skip.log 2>&1; status=$$?; test $$status -eq 42 || exit 1; done

# AI-authored B4 synthetic lifecycle tests; no production unlisted births.
.PHONY: test-gc-nursery-lifecycle
test-gc-nursery-lifecycle: build/bender.h build/c/bender.c
	$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -Ibuild -Isrc/core test/c/test-gc-nursery-lifecycle.c $(CLIBS) -o build/test-gc-nursery-lifecycle
	@for arena in 0 1; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-lifecycle || exit 1; done
	@for mutation in CURSOR OWNER_CURRENT OWNER_ALTERNATE GLOBAL HYBRID FIBER QUARANTINE DEATH PENDING LINK MIXED UNLINK UNLISTED; do \
		$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -DBENDER_NP_TEST_LIFE_$$mutation=1 -Ibuild -Isrc/core test/c/test-gc-nursery-lifecycle.c $(CLIBS) -o build/test-gc-nursery-lifecycle-mutant || exit 1; \
		for arena in 0 1; do BENDER_LANES=0 BENDER_GC_ARENA=$$arena BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1 ./build/test-gc-nursery-lifecycle-mutant >build/lifecycle-mutant.log 2>&1; status=$$?; test $$status -eq 134 && grep -q 'Assertion failed' build/lifecycle-mutant.log || exit 1; done; \
	done

# AI-authored B5b: real unlisted births (BENDER_NURSERY_UNLISTED=1) and the
# seams that list them. Each mutant must be detected by the named mode.
UNLISTED_CC=$(HOSTCC) $(BUILD_CFLAGS) -UNDEBUG -DBENDER_NURSERY_PAGES=1 -DBENDER_NURSERY_COUNT=1 -Ibuild -Isrc/core
UNLISTED_RUN=BENDER_LANES=0 BENDER_HEAP_VERIFY=1 BENDER_GC_VERIFY=1 BENDER_NURSERY_COUNT=1
.PHONY: test-gc-nursery-unlisted
test-gc-nursery-unlisted: build/bender.h build/c/bender.c
	$(UNLISTED_CC) test/c/test-gc-nursery-unlisted.c $(CLIBS) -o build/test-gc-nursery-unlisted
	@for arena in 0 1; do for mode in full off mixed teardown; do \
		$(UNLISTED_RUN) BENDER_GC_ARENA=$$arena ./build/test-gc-nursery-unlisted $$mode || exit 1; done; \
		BENDER_LANES=0 BENDER_GC_ARENA=$$arena ./build/test-gc-nursery-unlisted || exit 1; \
		for mode in double hole; do $(UNLISTED_RUN) BENDER_GC_ARENA=$$arena ./build/test-gc-nursery-unlisted $$mode >build/unlisted-$$mode.log 2>&1; \
			status=$$?; test $$status -eq 134 && grep -q 'unlisted nursery page' build/unlisted-$$mode.log || { cat build/unlisted-$$mode.log; exit 1; }; done; \
	done
	@for case in MARK_SKIP:full SWEEP_LIVE:full SKIP_ENTRY_LIST:full SKIP_DEATH_LIST:full SKIP_MIXED_LIST:mixed SKIP_TEARDOWN_LIST,SKIP_DEATH_LIST:teardown; do \
		flags=$$(echo $${case%%:*} | sed 's/\([A-Z_]*\)/-DBENDER_NP_TEST_\1=1/g; s/,/ /g'); mode=$${case##*:}; \
		$(UNLISTED_CC) $$flags test/c/test-gc-nursery-unlisted.c $(CLIBS) -o build/test-gc-nursery-unlisted-mutant || exit 1; \
		for arena in 0 1; do $(UNLISTED_RUN) BENDER_GC_ARENA=$$arena ./build/test-gc-nursery-unlisted-mutant $$mode >build/unlisted-mutant.log 2>&1; \
			status=$$?; test $$status -eq 134 || { echo "mutant $$case survived ($$status)"; exit 1; }; done; \
	done
	$(UNLISTED_CC) -DBENDER_NP_TEST_VERIFY_IGNORE_UNLISTED=1 test/c/test-gc-nursery-unlisted.c $(CLIBS) -o build/test-gc-nursery-unlisted-mutant
	@for arena in 0 1; do $(UNLISTED_RUN) BENDER_GC_ARENA=$$arena ./build/test-gc-nursery-unlisted-mutant hole >build/unlisted-mutant.log 2>&1; \
		status=$$?; test $$status -eq 42 || { echo "verifier mutant survived ($$status)"; exit 1; }; done

include tools/desktop-jit/targets.mk

# The Python driver sends progress/table to stderr and one JSON receipt to stdout.
WAVE_HOPS ?= 1000000
WAVE_JOBS ?= 6
.PHONY: bench-trampoline-wave
.PHONY: test-wave-refresh
test-wave-refresh:
	$(PYTHON) -B bench/cross-runtime/test-wave-refresh.py

.PHONY: test-ruby-native-panel
test-parallel-group: test-ruby-native-panel
test-ruby-native-panel:
	$(PYTHON) -B bench/micro/panel/test_ruby_native.py
	$(PYTHON) -B bench/micro/panel/test_peer_micros.py

bench-trampoline-wave:
	@python3 -I bench/micro/trampoline-wave-screen/modes.py --references --table \
	  --size "$(WAVE_HOPS)" --jobs "$(WAVE_JOBS)" \
	  $(if $(WAVE_BLOCKS),--blocks "$(WAVE_BLOCKS)") \
	  $(if $(WAVE_OUT),--out "$(WAVE_OUT)") \
	  $(if $(WAVE_RUNTIME),--runtime "$(WAVE_RUNTIME)") \
	  $(if $(WAVE_TINYCC),--tinycc "$(WAVE_TINYCC)")

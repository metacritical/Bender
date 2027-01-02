# Copyright (c) 2026 Calvin Rose and contributors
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

project('bender', 'c',
  default_options : ['c_std=c99', 'build.c_std=c99', 'b_lundef=false', 'default_library=both'],
  version : '1.0.0')

# Global settings
bender_path = join_paths(get_option('prefix'), get_option('libdir'), 'bender')
header_path = join_paths(get_option('prefix'), get_option('includedir'), 'bender')

# Compilers
cc = meson.get_compiler('c')
native_cc = meson.get_compiler('c', native : true)

# MSVC's c99 option leaves it in the default C mode, without _Static_assert.
# The bootstrap reverse map and the runtime both use C function addresses
# as keys. Keep identical stubs distinct. AI-authored by OpenAI GPT-6.3 Astra.
if cc.get_id() == 'msvc'
  add_project_arguments('/std:c11', language : 'c', native : false)
  add_project_link_arguments('/OPT:NOICF', language : 'c', native : false)
endif
# bender-boot is a native:true target even in a non-cross build. Meson
# keeps its project arguments separate from the host runtime's arguments.
if native_cc.get_id() == 'msvc'
  add_project_arguments('/std:c11', language : 'c', native : true)
  add_project_link_arguments('/OPT:NOICF', language : 'c', native : true)
endif

# MSVC x64 uses the same COFF context switch object in the bootstrap and
# finished runtimes. Clang and MinGW provide the switch from C inline asm.
win64_context = []
native_win64_context = []
msvc_win64 = cc.get_id() == 'msvc' and host_machine.cpu_family() == 'x86_64'
native_msvc_win64 = native_cc.get_id() == 'msvc' and build_machine.cpu_family() == 'x86_64'
if msvc_win64 or native_msvc_win64
  ml64 = find_program('ml64', native : native_msvc_win64)
  win64_context_obj = custom_target('fiber-win64',
    input : 'src/core/fiber_win64.asm',
    output : 'fiber_win64.obj',
    command : [ml64, '/nologo', '/c', '/Fo@OUTPUT@', '@INPUT@'])
  if msvc_win64
    win64_context = [win64_context_obj]
  endif
  if native_msvc_win64
    native_win64_context = [win64_context_obj]
  endif
endif

# Native deps
native_m_dep = native_cc.find_library('m', required : false)
native_dl_dep = native_cc.find_library('dl', required : false)
native_android_spawn_dep = native_cc.find_library('android-spawn', required : false)
native_thread_dep = dependency('threads', native : true)

# Deps
m_dep = cc.find_library('m', required : false)
dl_dep = cc.find_library('dl', required : false)

# for MINGW/MSYS2
native_ws2_dep = native_cc.find_library('ws2_32', required: false)
native_psapi_dep = native_cc.find_library('psapi', required: false)
native_wsock_dep = native_cc.find_library('wsock32', required: false)
ws2_dep = cc.find_library('ws2_32', required: false)
psapi_dep = cc.find_library('psapi', required: false)
wsock_dep = cc.find_library('wsock32', required: false)

android_spawn_dep = cc.find_library('android-spawn', required : false)
thread_dep = dependency('threads')

# Link options
if get_option('default_library') != 'static' and build_machine.system() != 'windows'
    add_project_link_arguments('-rdynamic', language : 'c')
endif

# Generate custom benderconf.h
conf = configuration_data()
version_parts = meson.project_version().split('.')
last_parts = version_parts[2].split('-')
if last_parts.length() > 1
  conf.set_quoted('BENDER_VERSION_EXTRA', '-' + meson.project_version().split('-')[1])
else
  conf.set_quoted('BENDER_VERSION_EXTRA', '')
endif
conf.set('BENDER_VERSION_MAJOR', version_parts[0].to_int())
conf.set('BENDER_VERSION_MINOR', version_parts[1].to_int())
conf.set('BENDER_VERSION_PATCH', last_parts[0].to_int())
conf.set_quoted('BENDER_VERSION', meson.project_version())
# Use options
conf.set_quoted('BENDER_BUILD', get_option('git_hash'))
conf.set('BENDER_NO_NANBOX', not get_option('nanbox'))
if get_option('nanbox_pointer_shift') != -1 # -1 is auto-detect
  conf.set('BENDER_NANBOX_64_POINTER_SHIFT', get_option('nanbox_pointer_shift'))
endif
conf.set('BENDER_SINGLE_THREADED', get_option('single_threaded'))
conf.set('BENDER_NO_DYNAMIC_MODULES', not get_option('dynamic_modules'))
conf.set('BENDER_NO_DOCSTRINGS', not get_option('docstrings'))
conf.set('BENDER_NO_SOURCEMAPS', not get_option('sourcemaps'))
conf.set('BENDER_NO_ASSEMBLER', not get_option('assembler'))
conf.set('BENDER_NO_PEG', not get_option('peg'))
conf.set('BENDER_NO_NET', not get_option('net'))
conf.set('BENDER_NO_IPV6', not get_option('ipv6'))
conf.set('BENDER_NO_EV', not get_option('ev') or get_option('single_threaded'))
conf.set('BENDER_REDUCED_OS', get_option('reduced_os'))
conf.set('BENDER_NO_INT_TYPES', not get_option('int_types'))
conf.set('BENDER_PRF', get_option('prf'))
conf.set('BENDER_RECURSION_GUARD', get_option('recursion_guard'))
conf.set('BENDER_MAX_PROTO_DEPTH', get_option('max_proto_depth'))
conf.set('BENDER_MAX_MACRO_EXPAND', get_option('max_macro_expand'))
conf.set('BENDER_STACK_MAX', get_option('stack_max'))
conf.set('BENDER_NO_UMASK', not get_option('umask'))
conf.set('BENDER_NO_REALPATH', not get_option('realpath'))
conf.set('BENDER_NO_PROCESSES', not get_option('processes'))
conf.set('BENDER_SIMPLE_GETLINE', get_option('simple_getline'))
conf.set('BENDER_EV_NO_EPOLL', not get_option('epoll'))
conf.set('BENDER_EV_NO_KQUEUE', not get_option('kqueue'))
conf.set('BENDER_NO_INTERPRETER_INTERRUPT', not get_option('interpreter_interrupt'))
conf.set('BENDER_NO_FFI', not get_option('ffi'))
conf.set('BENDER_NO_FFI_JIT', not get_option('ffi_jit'))
conf.set('BENDER_NO_JIT', not get_option('jit'))
conf.set('BENDER_NO_NATIVE_EXECUTORS', not get_option('native_executors'))
conf.set('BENDER_NO_FILEWATCH', not get_option('filewatch'))
conf.set('BENDER_NO_CRYPTORAND', not get_option('cryptorand'))
if get_option('os_name') != ''
  conf.set('BENDER_OS_NAME', get_option('os_name'))
endif
if get_option('arch_name') != ''
  conf.set('BENDER_ARCH_NAME', get_option('arch_name'))
endif
if get_option('thread_local_prefix') != ''
  conf.set('BENDER_THREAD_LOCAL', get_option('thread_local_prefix'))
endif
jconf = configure_file(output : 'benderconf.h',
  configuration : conf)

# Include directories
incdir = include_directories(['src/include', '.'])

# Order is important here, as some headers
# depend on other headers for the amalg target
core_headers = [
  'src/core/bender-features.h',
  'src/core/util.h',
  'src/core/layout.h',
  'src/core/state.h',
  'src/core/gc.h',
  'src/core/gc_fast.h',
  'src/core/gc_gen_barrier.h',
  'src/core/tvec.h',
  'src/core/tvec_fast.h',
  'src/core/tvec_layout.h',
  'src/core/num_kind.h',
  'src/core/tvec_foreign.h',
  'src/core/tvec_load.h',
  'src/core/tvec_index.h',
  'src/core/tvec_inline.h',
  'src/core/tvec_store.h',
  'src/core/tvec_native.h',
  'src/core/linalg_rt.h',
  'src/core/linalg_metal.h',
  'src/core/linalg_ane.h',
  'src/core/vm_tvec.h',
  'src/core/tvec_lib.h',
  'src/core/tvec_marshal.h',
  'src/core/tvec_print.h',
  'src/core/pp_tvec.h',
  'src/core/pp_record.h',
  'src/core/peg_scan.h',
  'src/core/pp_integer.h',
  'src/core/vector.h',
  'src/core/fiber.h',
  'src/core/regalloc.h',
  'src/core/compile.h',
  'src/core/gc_slab_classes.h',
  'src/core/gc_nursery_pages.h',
  'src/core/gc_stack_window.h',
  'src/core/gc_internal.h',
  'src/core/marsh_decode.h',
  'src/core/gc_stats.h',
  'src/core/gc_minor_reclaim.h',
  'src/core/record_layout.h',
  'src/core/record.h',
  'src/core/record_fast.h',
  'src/core/array_cells.h',
  'src/core/gc_young.h',
  'src/core/gc_young_alloc.h',
  'src/core/gc_alloc_fast.h',
  'src/core/compile_internal.h',
  'src/core/vm_clock.h',
  'src/core/callprof.h',
  'src/core/callprof_ident.h',
  'src/core/bytecode_internal.h',
  'src/core/bytecode_capture_model.h',
  'src/core/native_strict_fp.h',
  'src/core/native_slice_hit.h',
  'src/core/native_divide.h',
  'src/core/native_redirect.h',
  'src/core/emit.h',
  'src/core/symcache.h',
  'src/core/superops.h',
  'src/include/bender-native-gc-gate.h',
  'src/core/vm_gc_gate_impl.h',
  'src/core/vm_superops.h',
  'src/core/lazyseq.h',
  'src/core/vm_lazy.h',
  'src/core/fn_multi.h',
  'src/core/vm_native_attach.h',
  'src/core/native_frame.h',
  'src/core/vm_op_labels.h',
  'src/core/vm_ushr.h',
  'src/core/fp_order.h',
  'src/core/vm_int_rem.h'
]

core_src = [
  'src/core/abstract.c',
  'src/core/arena.c',
  'src/core/array.c',
  'src/core/array_cells.c',
  'src/core/asm.c',
  'src/core/buffer.c',
  'src/core/buffer_bulk.c',
  'src/core/string_bulk.c',
  'src/core/bytecode.c',
  'src/core/bytecode_flow.c',
  'src/core/bytecode_inline.c',
  'src/core/bytecode_inventory.c',
  'src/core/bytecode_capture.c',
  'src/core/bytecode_lvn.c',
  'src/core/bytecode_movopt.c',
  'src/core/bytecode_liveness.c',
  'src/core/bytecode_optimize.c',
  'src/core/capi.c',
  'src/core/cfuns.c',
  'src/core/compile.c',
  'src/core/compile_api.c',
  'src/core/compile_call.c',
  'src/core/compile_funcdef.c',
  'src/core/compile_numeric.c',
  'src/core/compile_ssa.c',
  'src/core/compile_ssa_flow.c',
  'src/core/compile_ssa_cells.c',
  'src/core/compile_selftail.c',
  'src/core/compile_value.c',
  'src/core/corelib.c',
  'src/core/debug.c',
  'src/core/emit.c',
  'src/core/ev.c',
  'src/core/ev_fork.c',
  'src/core/ffi.c',
  'src/core/fiber.c',
  'src/core/filewatch.c',
  'src/core/gc.c',
  'src/core/gc_mark.c',
  'src/core/gc_nursery_pages.c',
  'src/core/gc_nursery_unlisted.c',
  'src/core/gc_nursery.c',
  'src/core/gc_pressure.c',
  'src/core/gc_sweep.c',
  'src/core/gc_slab.c',
  'src/core/gc_stack.c',
  'src/core/gc_stack_shrink.c',
  'src/core/gc_stack_window.c',
  'src/core/gc_owner.c',
  'src/core/gc_alloc.c',
  'src/core/gc_trim.c',
  'src/core/gc_sweep_heaps.c',
  'src/core/gc_census.c',
  'src/core/gc_barrier.c',
  'src/core/gc_roots.c',
  'src/core/gc_verify.c',
  'src/core/gc_collect_scoped.c',
  'src/core/gc_collect.c',
  'src/core/gc_teardown.c',
  'src/core/gc_scratch.c',
  'src/core/inttypes.c',
  'src/core/lazyseq.c',
  'src/core/lazyseq_pull.c',
  'src/core/fn_multi.c',
  'src/core/tvec.c',
  'src/core/jit_vector_update.c',
  'src/core/io.c',
  'src/core/marsh.c',
  'src/core/math.c',
  'src/core/native_link.c',
  'src/core/native_redirect.c',
  'src/core/native_predicates.c',
  'src/core/native_strict_fp.c',
  'src/core/native_divide.c',
  'src/core/native_captured_state.c',
  'src/core/native_captured_add.c',
  'src/core/native_fib_frame.c',
  'src/core/native_fib_rec.c',
  'src/core/native_rec_admit.c',
  'src/core/native_array_scan.c',
  'src/core/native_fill_primitive.c',
  'src/core/native_format_fusion.c',
  'src/core/native_leaf_call.c',
  'src/core/native_slice_hit.c',
  'src/core/gc_charge.c',
  'src/core/gc_stats.c',
  'src/core/gc_minor_reclaim.c',
  'src/core/record_layout.c',
  'src/core/abstract_record.c',
  'src/core/record_registry.c',
  'src/core/record.c',
  'src/core/gc_record.c',
  'src/core/record_lib.c',
  'src/core/record_marshal.c',
  'src/core/record_fast.c',
  'src/core/record_native.c',
  'src/core/gc_young_record.c',
  'src/core/gc_young_pages.c',
  'src/core/gc_young_sweep.c',
  'src/core/gc_young_verify.c',
  'src/core/gc_remember.c',
  'src/core/gc_gen_verify.c',
  'src/core/gc_gen_old.c',
  'src/core/execmem.c',
  'src/core/native_jit_copy.c',
  'src/core/native_registry.c',
  'src/core/native_forward.c',
  'src/core/native_work_sites.c',
  'src/core/profile_wpo.c',
  'src/core/native_registry_v2.c',
  'src/core/native_activation_v2.c',
  'src/core/native_return.c',
  'src/core/native_call_edge.c',
  'src/core/native_frame.c',
  'src/core/native_poll_view.c',
  'src/core/native_poll_v2.c',
  'src/core/native_known_call.c', 'src/core/native_cfun.c',
  'src/core/native_private.c',
  'src/core/net.c',
  'src/core/os.c',
  'src/core/parse.c',
  'src/core/peg.c',
  'src/core/pp.c',
  'src/core/proc.c',
  'src/core/regalloc.c',
  'src/core/run.c',
  'src/core/specials.c',
  'src/core/specials_cond.c',
  'src/core/specials_ctlcond.c',
  'src/core/specials_ctlflow.c',
  'src/core/specials_control.c',
  'src/core/specials_def.c',
  'src/core/specials_destructure.c',
  'src/core/specials_fn.c',
  'src/core/specials_recur.c',
  'src/core/specials_table.c',
  'src/core/state.c',
  'src/core/string.c',
  'src/core/strtod.c',
  'src/core/struct.c',
  'src/core/symcache.c',
  'src/core/table.c',
  'src/core/tuple.c',
  'src/core/util.c',
  'src/core/value.c',
  'src/core/signed_zero.c',
  'src/core/marsh_native_original.c',
  'src/core/vector.c',
  'src/core/vm.c',
  'src/core/vm_site_profile.c',
  'src/core/vm_clock.c',
  'src/core/callprof.c',
  'src/core/wrap.c',
  'src/core/superops.c',
  'src/core/callprof_ident.c',
  'src/core/native_inline.c',
  'src/core/native_helper.c',
  'src/core/native_state_call.c',
  'src/core/native_strip_call.c',
  'src/core/native_spec.c',
  'src/core/native_branch_commit.c',
  'src/core/quantum_refill.c',
  'src/core/quantum_auto.c',
  'src/core/linalg_rt.c',
  'src/core/linalg_metal_vm.c',
  'src/core/linalg_ane_vm.c',
  'src/core/linalg_pool.c',
  'src/core/linalg_native_gen.c'
]

boot_src = [
  'src/boot/array_test.c',
  'src/boot/boot.c',
  'src/boot/buffer_test.c',
  'src/boot/number_test.c',
  'src/boot/system_test.c',
  'src/boot/table_test.c',
]

mainclient_src = [
  'src/mainclient/shell.c'
]

bender_dependencies = [m_dep, dl_dep, android_spawn_dep, ws2_dep, psapi_dep, wsock_dep]
bender_native_dependencies = [native_m_dep, native_dl_dep, native_android_spawn_dep, native_ws2_dep, native_psapi_dep, native_wsock_dep]
if not get_option('single_threaded')
  bender_dependencies += thread_dep
  bender_native_dependencies += native_thread_dep
endif

# Supply a separate Objective-C TU only to finished macOS runtimes. The C
# bootstrap runs on the build machine and always registers portable stubs.
metal_src = []
metal_cflags = []
if host_machine.system() == 'darwin'
  add_languages('objc', native : false)
  metal_src = files('src/core/linalg_metal.m')
  metal_cflags = ['-DBENDER_LINALG_METAL']
  bender_dependencies += dependency('appleframeworks', modules : ['Metal', 'Foundation', 'MetalPerformanceShaders', 'MetalPerformanceShadersGraph'])
endif
ane_src = []
ane_cflags = []
if get_option('ane_prototype') and host_machine.system() == 'darwin' and host_machine.cpu_family() == 'aarch64'
  ane_src = files('src/core/linalg_ane.m', 'src/core/linalg_ane_model.m')
  ane_cflags = ['-DBENDER_LINALG_ANE']
  bender_dependencies += dependency('appleframeworks', modules : ['IOSurface'])
endif
metal_objcflags = ['-std=c11', '-fobjc-arc', '-fobjc-arc-exceptions', '-fvisibility=hidden']

# Build boot binary
bender_boot = executable('bender-boot', core_src, boot_src, native_win64_context,
  include_directories : incdir,
  c_args : '-DBENDER_BOOTSTRAP',
  dependencies : bender_native_dependencies,
  native : true)

# Build bender.c
benderc = custom_target('benderc',
  input : [bender_boot, 'src/boot/boot.ben'],
  depend_files : ['src/core/platform_atomic.h', 'src/core/native_binding_v2.inc', 'src/core/native_registry_v2.h',
                  'src/core/native_recovery_v2.inc', 'src/core/native_frame_v2.inc', 'src/core/native_atomic_v2.h', 'src/core/native_activation_v2.h',
                  'src/core/ev_turn_body.inc', 'src/core/ev_root_driver.inc',
                  'src/core/parse_dispatch.inc',
                  'src/core/proc_lane_lifecycle.h', 'src/core/marsh_claims.h', 'src/core/proc.h',
                   'src/boot/module-namespaces.ben',
                   'src/clj/core.ben', 'src/clj/maps.ben', 'src/clj/colls.ben', 'src/clj/lazy.ben',
                   'src/clj/prelude.ben', 'lib/bender/clj/base.ben', 'lib/bender/clj/collections.ben',
                   'lib/bender/clj/core.ben', 'lib/bender/clj/functions.ben', 'lib/bender/clj/reuse.ben',
                   'lib/bender/clj/sequences.ben', 'lib/bender/clj/syntax.ben', 'lib/bender/clj/transducers.ben',
                  'src/linalg/device.ben', 'src/linalg/rng.ben',
                  'src/linalg/tensor.ben', 'src/linalg/shape.ben',
                  'src/linalg/elementwise.ben', 'src/linalg/gemm.ben',
                  'src/linalg/rmsnorm.ben', 'src/linalg/head_layout.ben', 'src/linalg/training_attention.ben', 'src/linalg/training_projection.ben', 'src/linalg/training_embed.ben', 'src/linalg/training_loss.ben', 'src/linalg/graph.ben', 'src/linalg/batch.ben',
                  'src/linalg/bprog.ben', 'src/linalg/autodiff.ben', 'src/linalg/training_tree.ben', 'src/linalg/training_adam.ben', 'src/linalg/training_mps_capture.ben', 'src/linalg/training_step.ben', 'src/linalg/training_mps_plan.ben', 'src/linalg/linalg.ben', 'src/linalg/training_frontend.ben', 'src/linalg/training_io.ben',
                  'src/core/linalg_metal.h', 'src/core/linalg_metal_vm.c',
                  'src/core/linalg_mps_training.h', 'src/core/linalg_mps_training_vm.inc',
                  'src/core/linalg_ane.h', 'src/core/linalg_ane_vm.c',
                  'src/core/linalg_native_gen.c'],
  output : 'bender.c',
  capture : true,
  command : [
    bender_boot, meson.current_source_dir(),
    'BENDER_PATH', bender_path
  ])

# Keep the bootstrap interpreter unchanged; opt in on the finished runtimes.
root_turn_cflags = []
if get_option('root_turn_reuse')
  root_turn_cflags += ['-DBENDER_ROOT_TURN_REUSE']
endif

# Allow building with no shared library
if cc.has_argument('-fvisibility=hidden')
  lib_cflags = ['-fvisibility=hidden'] + root_turn_cflags
else
  lib_cflags = root_turn_cflags
endif
lib_cflags += metal_cflags + ane_cflags
if get_option('shared')
  libbender = library('bender', benderc, metal_src, ane_src, win64_context,
    include_directories : incdir,
    dependencies : bender_dependencies,
    version: meson.project_version(),
    soversion: version_parts[0] + '.' + version_parts[1],
    c_args : lib_cflags, objc_args : metal_objcflags,
    install : true)
# Extra c flags - adding -fvisibility=hidden matches the Makefile and
# shaves off about 10k on linux x64, likely similar on other platforms.
  if cc.has_argument('-fvisibility=hidden')
    extra_cflags = ['-fvisibility=hidden', '-DBENDER_DLL_IMPORT']
  else
    extra_cflags = ['-DBENDER_DLL_IMPORT']
  endif
  bender_mainclient = executable('bender', mainclient_src,
    include_directories : incdir,
    dependencies : bender_dependencies,
    link_with: [libbender],
    c_args : extra_cflags,
    # This client must resolve its runtime calls at link time.
    override_options : ['b_lundef=true'],
    install : true)
else
  # No shared library
  bender_mainclient = executable('bender', mainclient_src, benderc, metal_src, ane_src, win64_context,
    include_directories : incdir,
    dependencies : bender_dependencies,
    c_args : lib_cflags, objc_args : metal_objcflags,
    install : true)
endif

if meson.is_cross_build()
  native_cc = meson.get_compiler('c', native: true)
  if native_cc.has_argument('-fvisibility=hidden')
    extra_native_cflags = ['-fvisibility=hidden']
  else
    extra_native_cflags = []
  endif
  native_metal_src = []
  native_metal_cflags = []
  if build_machine.system() == 'darwin'
    add_languages('objc', native : true)
    native_metal_src = files('src/core/linalg_metal.m')
    native_metal_cflags = ['-DBENDER_LINALG_METAL']
    bender_native_dependencies += dependency('appleframeworks', modules : ['Metal', 'Foundation', 'MetalPerformanceShaders', 'MetalPerformanceShadersGraph'], native : true)
  endif
  bender_nativeclient = executable('bender-native', benderc, mainclient_src, native_metal_src, native_win64_context,
    include_directories : incdir,
    dependencies : bender_native_dependencies,
    c_args : extra_native_cflags + root_turn_cflags + native_metal_cflags,
    objc_args : metal_objcflags,
    native : true)
else
  bender_nativeclient = bender_mainclient
endif

# Explicit regeneration, not a dependency of the runtime that supplies roots.
linalg_native_gen = join_paths(meson.current_source_dir(), 'tools/linalg-native-gen.ben')
run_target('linalg-native',
  command : [bender_nativeclient, linalg_native_gen,
             join_paths(meson.current_source_dir(), 'src/core/linalg_native_gen.c'),
             join_paths(meson.current_build_dir(), 'linalg-gen')],
  env : {'BENDER_LINALG_SOURCE_ROOT' : meson.current_source_dir()})

# Link the C probe with the generated runtime so the descriptor accessor
# stays hidden in the installed shared library.
if not meson.is_cross_build()
  linalg_identity = executable('test-linalg-native-identity', benderc, metal_src, ane_src, win64_context,
    'test/c/test-linalg-native-identity.c',
    include_directories : incdir,
    dependencies : bender_dependencies,
    c_args : lib_cflags, objc_args : metal_objcflags,
    build_by_default : false)
  test('linalg-native-identity', linalg_identity, env : {'BENDER_LANES' : '0'})
  if metal_src.length() > 0
    linalg_metal_bridge_test = executable('test-linalg-metal-bridge',
      'test/c/test-linalg-metal-bridge.c', metal_src,
      dependencies : bender_dependencies, objc_args : metal_objcflags,
      build_by_default : false)
    test('linalg-metal-bridge', linalg_metal_bridge_test, env : {'MTL_DEBUG_LAYER' : '1'})
  endif
endif

# Documentation
docs = custom_target('docs',
  input : ['tools/gendoc.ben'],
  output : ['doc.html'],
  capture : true,
  command : [bender_nativeclient, '@INPUT@'])

# Tests
if get_option('single_threaded') and get_option('reduced_os')
  test('minimal-runtime', bender_nativeclient, args : files('test/minimal-runtime.ben'))
endif
test_files = [
  'test/suite-array.ben',
  'test/suite-asm.ben',
  'test/suite-boot.ben',
  'test/suite-buffer.ben',
  'test/suite-bundle.ben',
  'test/suite-capi.ben',
  'test/suite-cfuns.ben',
  'test/suite-compile.ben',
  'test/suite-corelib.ben',
  'test/suite-debug.ben',
  'test/suite-ev.ben',
  'test/suite-ev2.ben',
  'test/suite-ffi.ben',
  'test/suite-ffi-gcmark.ben',
  'test/suite-filewatch.ben',
  'test/suite-inttypes.ben',
  'test/suite-tvec.ben',
  'test/suite-linalg-metal.ben',
  'test/suite-linalg-mps.ben',
  'test/suite-linalg-matmul-vjp.ben',
  'test/suite-linalg-autodiff.ben',
  'test/suite-training-frontend.ben',
  'test/suite-training-mps-plan.ben',
  'test/suite-training-mps-full.ben',
  'test/suite-training-device.ben',
  'test/suite-training-feed-ir.ben',
  'test/suite-training-capture.ben',
  'test/suite-keyword-lookup.ben',
  'test/suite-training-tree.ben',
  'test/suite-training-adam.ben',
  'test/suite-training-specimen.ben',
  'test/suite-training-io.ben',
  'test/suite-training-attention.ben',
  'test/suite-io.ben',
  'test/suite-marsh.ben',
  'test/suite-math.ben',
  'test/suite-net.ben',
  'test/suite-os.ben',
  'test/suite-parse.ben',
  'test/suite-peg.ben',
  'test/suite-pp.ben',
  'test/suite-specials.ben',
  'test/suite-stage-c0.ben',
  'test/stage-c1-snapshot.ben',
  'test/stage-c1-cfg.ben',
  'test/stage-c1-verify.ben',
  'test/stage-c1-cross.ben',
  'test/stage-c2-cfg.ben',
  'test/stage-c2-verify.ben',
  'test/stage-c2-cross.ben',
  'test/stage-c3-cfg.ben',
  'test/stage-c3-verify.ben',
  'test/stage-c3-cross.ben',
  'test/suite-string.ben',
  'test/suite-strtod.ben',
  'test/suite-struct.ben',
  'test/suite-symcache.ben',
  'test/suite-table.ben',
  'test/suite-tuple.ben',
  'test/suite-unknown.ben',
  'test/suite-value.ben',
  'test/suite-vm.ben'
]
foreach t : test_files
  test(t, bender_nativeclient, args : files([t]), workdir : meson.current_source_dir())
endforeach

# Repl
run_target('repl', command : [bender_nativeclient])

# For use as meson subproject (wrap)
if get_option('shared')
  bender_dep = declare_dependency(include_directories : incdir,
    link_with : libbender)
# pkgconfig
  pkg = import('pkgconfig')
  pkg.generate(libbender,
    subdirs: 'bender',
    description: 'Library for the Bender programming language.')
endif

# Installation
install_data(
  'lib/bender/clj/core.ben', 'lib/bender/clj/base.ben',
  'lib/bender/clj/transducers.ben', 'lib/bender/clj/sequences.ben',
  'lib/bender/clj/collections.ben', 'lib/bender/clj/functions.ben',
  'lib/bender/clj/reuse.ben', 'lib/bender/clj/syntax.ben', 'lib/bender/clj/spec.ben',
  install_dir : join_paths(bender_path, 'bender', 'clj'))
install_data('lib/bender/clj/spec/regex.ben',
  install_dir : join_paths(bender_path, 'bender', 'clj', 'spec'))
install_data('lib/bender/spec/tester.ben', 'lib/bender/spec/fixture-rows.ben',
             'lib/bender/spec/tree-fixtures.ben', 'lib/bender/spec/structured.ben',
             'lib/bender/spec/shrinking.ben', 'lib/bender/spec/stateful.ben', 'lib/bender/spec/modes.ben',
             'lib/bender/spec/vector-fixtures.ben', install_dir : join_paths(bender_path, 'bender', 'spec'))
install_data('lib/bender/ml.ben', 'lib/bender/ui.ben', 'lib/bender/reader.ben', install_dir : join_paths(bender_path, 'bender'))
install_data('lib/bender/plot.ben', 'lib/bender/csv.ben', install_dir : join_paths(bender_path, 'bender'))
install_data('lib/bender/math/linalg.ben', install_dir : join_paths(bender_path, 'bender', 'math'))
install_data('lib/bender/dl.ben', install_dir : join_paths(bender_path, 'bender'))
install_data('lib/bender/dl/tardigrad.ben', 'lib/bender/dl/layers.ben', 'lib/bender/dl/mlp.ben', install_dir : join_paths(bender_path, 'bender', 'dl'))
install_data('lib/bender/dl/vision.ben', 'lib/bender/dl/cnn.ben', 'lib/bender/dl/rnn.ben', install_dir : join_paths(bender_path, 'bender', 'dl'))
install_data('lib/bender/dl/transformer.ben', 'lib/bender/dl/optim.ben', install_dir : join_paths(bender_path, 'bender', 'dl'))
install_data('lib/bender/dl/attention.ben', install_dir : join_paths(bender_path, 'bender', 'dl'))
install_data('lib/bender/dl/encoder.ben', 'lib/bender/dl/moe.ben', install_dir : join_paths(bender_path, 'bender', 'dl'))
install_data('lib/bender/dl/gated.ben', 'lib/bender/dl/recurrence.ben', install_dir : join_paths(bender_path, 'bender', 'dl'))
install_data('lib/bender/dl/parallel.ben', install_dir : join_paths(bender_path, 'bender', 'dl'))
install_data('lib/bender/ml/linear.ben',
             'lib/bender/ml/regression.ben',
             'lib/bender/ml/classification.ben',
             'lib/bender/ml/text.ben',
             'lib/bender/ml/metrics.ben', 'lib/bender/ml/preprocessing.ben',
             install_dir : join_paths(bender_path, 'bender', 'ml'))
install_man('bender.1')
install_headers('src/include/bender-jit-loop-homes.h', subdir: 'bender')
install_headers('src/include/bender-jit-feedback.h', subdir: 'bender')
install_headers('src/include/bender-jit-shared-profile.h', subdir: 'bender')
install_headers('src/include/bender-jit-vector-update.h', subdir: 'bender')
install_headers('src/include/bender-jit-array-copy.h', subdir: 'bender')
install_headers('src/include/bender-jit-scan.h', 'src/include/bender-auto-jit.h', 'src/include/bender-jit-direct.h', 'src/include/bender-jit-loop.h', 'src/include/bender-jit-counted.h', 'src/include/bender-jit-scalar-loop.h', 'src/include/bender-jit-fill-loop.h', 'src/include/bender-jit-indexed.h', 'src/include/bender-jit-c-leaf.h', 'src/include/bender-native-v2.h', 'src/include/bender-native-private.h', 'src/include/bender-native-poll.h', 'src/include/bender-native-inline.h', 'src/include/bender-native-helper.h', 'src/include/bender-native-rec.h', 'src/include/bender-native-known-call.h', 'src/include/bender-native-cfun.h', 'src/include/bender-native-frame.h', 'src/include/bender-native-alloc.h', 'src/include/bender-native-record.h', 'src/include/bender-native-gc-gate.h', subdir: 'bender')
install_data(sources : ['tools/.keep'], install_dir : join_paths(get_option('libdir'), 'bender'))
# Complete Make BENDER_INSTALLED_TOOLS closure and executor headers.
install_data(
  'tools/wpo/driver.ben', 'tools/wpo/report.ben', 'tools/wpo/cfg.ben',
  'tools/wpo/notes.ben',
  'tools/wpo/profile-notes.ben',
  'tools/wpo/ssa.ben', 'tools/wpo/identity.ben',
  'tools/wpo/effects.ben', 'tools/wpo/call-targets.ben', 'tools/wpo/summaries.ben',
  'tools/wpo/provenance.ben', 'tools/wpo/captures.ben', 'tools/wpo/cross-vector.ben',
  'tools/wpo/escape.ben',
  'tools/wpo/stack-heights.ben',
  'tools/wpo/array-transfer.ben',
  'tools/wpo/cache.ben',
  'tools/wpo/incremental-summary.ben',
  'tools/wpo/seal.ben',
  'tools/wpo/early-compare.ben',
  'tools/wpo/early-verify.ben',
  'tools/wpo/early-shadow.ben',
  'tools/wpo/early-worklist.ben',
  'tools/wpo/early-facts.ben',
  'tools/wpo/early-escape.ben',
  'tools/wpo/early-inference.ben',
  'tools/wpo/early-inter-flow.ben',
  'tools/wpo/early-inter-index.ben',
  'tools/wpo/early-inter-worklist.ben',
  'tools/wpo/early-budget.ben',
  'tools/wpo/early-inline.ben',
  'tools/wpo/early-inline-tail.ben',
  'tools/wpo/early-fold.ben',
  'tools/wpo/early-optimize.ben',
  'tools/wpo/early-pair.ben',
  'tools/wpo/early-pair-joins.ben',
  'tools/wpo/early-join-bytecode.ben',
  'tools/wpo/early-join-entry.ben',
  'tools/wpo/early-text-length-proof.ben',
  'tools/wpo/early-text-length-entry.ben',
  'tools/wpo/early-lower.ben',
  'tools/wpo/early-copies.ben',
  'tools/wpo/early-loop-entry.ben',
  'tools/wpo/early-loop-proof.ben',
  'tools/wpo/early-loop-proof-cfg.ben',
  'tools/wpo/early-global-storage.ben',
  'tools/wpo/early-global-storage-proof.ben',
  'tools/wpo/early-global-storage-cut.ben',
  'tools/wpo/early-guarded-calls.ben',
  'tools/wpo/early-local-numbers.ben',
  'tools/wpo/early-loop-numbers.ben',
  'tools/wpo/early-global-predicates.ben',
  'tools/wpo/early-global-i32.ben',
  'tools/wpo/early-global-arrays.ben',
  'tools/wpo/shared-array-storage.ben',
  'tools/wpo/result-region.ben',
  'tools/wpo/array-math.ben',
  'tools/wpo/array-dense.ben',
  'tools/wpo/array-captures.ben',
  'tools/wpo/early-indexed-origins.ben',
  'tools/wpo/early-machine-i32.ben',
  'tools/wpo/i32-decode.ben',
  'tools/wpo/early-admit.ben',
  'tools/wpo/early-bytecode.ben',
  'tools/wpo/early-c-emit.ben',
  'tools/wpo/early-representation.ben',
  'tools/wpo/early-representation-cut.ben',
  'tools/wpo/slot-types.ben',
  'tools/wpo/slot-storage.ben',
  'tools/wpo/slot-storage-i32.ben',
  'tools/wpo/slot-induction-bounds.ben',
  'tools/wpo/packed-reverse.ben',
  'tools/wpo/fold-differences.ben',
  'tools/wpo/fold-rows.ben',
  'tools/wpo/physical-scan.ben',
  'tools/wpo/early-machine.ben',
  'tools/wpo/early-machine-contract.ben',
  'tools/wpo/early-machine-live.ben',
  'tools/wpo/physical-cfg.ben',
  'tools/wpo/early-machine-region.ben',
  'tools/wpo/early-private-abi.ben',
  'tools/wpo/early-call-dispatch.ben',
  'tools/wpo/early-machine-branches.ben',
  'tools/wpo/early-branch-text.ben',
  'tools/wpo/early-machine-chain.ben',
  'tools/wpo/early-machine-chain-vm.ben',
  'tools/wpo/early-call-representation.ben',
  'tools/wpo/early-call-tokens.ben',
  'tools/wpo/early-machine-entry.ben',
  'tools/wpo/early-machine-tail.ben',
  'tools/wpo/early-machine-tail-entry.ben',
  'tools/wpo/physical-arm64.ben',
  'tools/wpo/physical-arm64-asm.ben',
  'tools/wpo/physical-arm64-encode.ben',
  'tools/wpo/arm64-object.ben',
  'tools/wpo/physical-arm64-recovery.ben',
  'tools/wpo/physical-sysv.ben',
  'tools/wpo/physical-sysv-asm.ben',
  'tools/wpo/early-physical-entry.ben',
  'tools/wpo/loop-array.ben',
  'tools/wpo/loop-array-proof.ben',
  'tools/wpo/loop-array-indices.ben',
  'tools/wpo/inline-feedback.ben',
  'tools/wpo/early-machine-c.ben',
  'tools/wpo/early-machine-nan.ben',
  'tools/wpo/early-machine-ranges.ben',
  'tools/wpo/early-machine-double.ben',
  'tools/wpo/state-u32.ben', 'tools/wpo/state-carry.ben',
  'tools/wpo/state-call.ben', 'tools/wpo/retain-i32.ben',
  'tools/wpo/retain-batches.ben',
  'tools/wpo/packed-banks.ben',
  'tools/wpo/packed-runs.ben',
  'tools/wpo/rotation-traces.ben',
  'tools/wpo/packed-lookahead.ben',
  'tools/wpo/state-chain.ben', 'tools/wpo/state-repeat.ben', 'tools/wpo/state-first-match.ben',
  'tools/wpo/early-machine-predicates.ben',
  'tools/wpo/early-machine-copies.ben',
  'tools/wpo/aot-machine-frame.ben',
  'tools/wpo/aot-join-frame.ben',
  'tools/wpo/early-pair-count.ben',
  'tools/wpo/aot-pair-count.ben',
  'tools/wpo/aot-forward-plan.ben',
  'tools/wpo/aot-forward-executor.ben',
  'tools/wpo/aot-machine-plan.ben',
  'tools/wpo/aot-machine-captures.ben',
  'tools/wpo/aot-machine-span.ben',
  'tools/wpo/aot-machine-regions.ben',
  'tools/wpo/aot-local-numbers.ben',
  'tools/wpo/aot-region-cost.ben',
  'tools/wpo/aot-machine-strips.ben',
  'tools/wpo/aot-machine-helper.ben',
  'tools/wpo/aot-machine-arm64.ben',
  'tools/wpo/aot-machine-recovery.ben',
  'tools/wpo/aot-machine-recovery-values.ben',
  'tools/wpo/early-machine-c-check.ben',
  'tools/wpo/early-profile-weights.ben',
  'tools/wpo/early-pc-weights.ben',
  'tools/wpo/early-lifetime.ben',
  'tools/wpo/early-lifetime-arguments.ben',
  'tools/wpo/early-tail-arguments.ben',
  'tools/wpo/early-lifetime-cfg.ben',
  'tools/wpo/recursive-components.ben',
  'tools/wpo/early-c-pair.ben',
  'tools/wpo/early-native.ben',
  'tools/wpo/early-plan.ben',
  'tools/wpo/early-live.ben',
  'tools/wpo/early-tier.ben',
  'tools/wpo/unit-compile.ben',
  'tools/wpo/unit-graph.ben',
  'tools/wpo/unit-emit.ben',
  'tools/wpo/unit-build.ben',
  'tools/wpo/unit-runtime.h',
  'tools/wpo/unit-runtime.c',
  'tools/wpo/unit-objects.ben',
  'tools/wpo/unit-archive.ben',
  'tools/wpo/unit-static.ben',
  'tools/wpo/unit-abi.ben',
  'tools/wpo/build-profile.ben',
  'tools/wpo/build-help.ben', 'tools/wpo/help-wpo.ben', 'tools/wpo/help-native.ben',
  'tools/wpo/spec-candidates.ben',
  'tools/wpo/unit-shared.ben',
  'tools/wpo/unit-library.ben',
  'tools/wpo/observations.ben', 'tools/wpo/budget.ben',
  'tools/wpo/profile-v2.ben',
  install_dir : join_paths(get_option('libdir'), 'bender', 'tools', 'wpo')
)
install_data(
  'tools/bender-doc.ben',
  'tools/doc-extract.ben',
  'tools/doc-libraries.ben',
  'tools/doc-benchmarks.ben',
  'tools/doc-markdown.ben',
  'tools/doc-html.ben',
  'tools/doc-search.ben',
  'tools/doc-assets.ben',
  'tools/doc-examples.ben',
  'tools/doc-highlight.ben',
  'tools/doc-mascot.ben',
  'tools/doc-theme.ben',
  'tools/doc-theme-pages.ben',
  'tools/doc-bend.ben',
  'tools/doc-chrome.ben',
  'tools/doc-home.ben',
  'tools/bytecode-private-call-verify.ben',
  'tools/callgraph-cli.ben',
  'tools/callgraph-dce.ben',
  'tools/callgraph-dispatch.ben',
  'tools/callgraph-emit-native.ben',
  'tools/callgraph-ffi-alias.ben',
  'tools/callgraph-ffi-census.ben',
  'tools/callgraph-graph.ben',
  'tools/callgraph-hints.ben',
  'tools/callgraph-inference.ben',
  'tools/callgraph-linkage.ben',
  'tools/callgraph-native-lib.ben',
  'tools/callgraph-profile-identity.ben',
  'tools/callgraph-profile.ben',
  'tools/callgraph-registry.ben',
  'tools/callgraph-superops.ben',
  'tools/callgraph-tier-a-deopt.ben',
  'tools/callgraph-tier-a-flow.ben',
  'tools/callgraph-tier-a.ben',
  'tools/callgraph-units.ben',
  'tools/callgraph-walk.ben',
  'tools/callgraph-wrappers.ben',
  'tools/sa-cfa.ben',
  'tools/sa-copy-census.ben',
  'tools/sa-facts.ben',
  'tools/sa-literal-shapes.ben',
  'tools/sa-types.ben',
  'tools/callgraph.ben',
  'tools/mkimage.ben',
  'tools/aot-wpo-feedback.ben',
  'tools/aot-compile-driver.ben',
  'tools/aot-compile-planner.ben',
  'tools/aot-compile-objects.ben',
  'tools/aot-image-names.ben',
  'tools/aot-pe.ben',
  'tools/aot-closed.ben',
  'tools/aot-compile-cache.ben',
  'tools/native-partition.ben',
  'tools/native-sealed-guard.ben',
  'tools/aot-compile-partition.ben',
  'tools/native-captured-state-leaf.ben',
  'tools/native-captured-state-production.ben',
  'tools/native-private-call.ben',
  'tools/native-pure-leaf.ben',
  'tools/aot-same-file-macros.ben',
  'tools/aot-same-file-macros-gate.ben',
  'tools/native-spec.ben',
  'tools/profile-divergence.ben',
  'tools/profile-merge.ben',
  'tools/work-profile-template.c',

  'tools/jit-executor-unit.ben',
  'tools/linalg-native-gen.ben',
  'tools/linalg-native-roots.ben',
  'tools/callgraph-executors.ben',
  'tools/native-inline.ben',
  'tools/native-inline-tree.ben',
  'tools/native-spec-cfun.ben',
  'tools/callgraph-tier-a-ops.ben',
  'tools/infer.ben',
  'tools/callgraph-ctypes.ben',
  'tools/callgraph-state.ben',
  'tools/native-fib-frame.ben',
  'tools/native-recursive.ben',
  'tools/native-recursive-emit.ben',
  'tools/native-recursive-i32.ben',
  'tools/native-array-regions.ben',
  'tools/native-array-scan-types.ben',
  'tools/native-backend-arm64-words.ben',
  'tools/native-array-clip.ben',
  'tools/native-array-affine.ben',
  'tools/native-fill-primitive.ben',
  'tools/bytecode-compat.ben',
  'tools/loop-executor.ben',
  'tools/loop-executor-plan.ben',
  'tools/native-entry-admit.ben',
  'tools/native-exact-divide.ben',
  'tools/native-helper.ben',
  'tools/native-helper-body.ben', 'tools/native-helper-u32.ben',
  'tools/loop-executor-call.ben',
  'tools/loop-executor-table-reuse.ben',
  'tools/native-table-hit.ben',
  'tools/native-slice-hit.ben',
  'tools/loop-executor-jit-copy.ben',
  'tools/loop-executor-array-transfer.ben',
  'tools/native-call-edge.ben',
  'tools/native-gen.ben',
  'tools/native-gen-select.ben',
  'tools/native-gen-self.ben',
  'tools/native-gen-alloc.ben',
  'tools/native-private-rec.ben',
  'tools/native-private-i32-region.ben',
  'tools/native-gen-record.ben',
  'tools/native-record-bindings.ben',
  'tools/native-record-sst.ben',
  'tools/native-record-facts.ben',
  'tools/native-gen-exit.ben',
  'tools/native-gen-frame.ben',
  'tools/native-gen-ops.ben',
  'tools/loop-executor-shift.ben',
  'tools/loop-executor-tvec.ben',
  'tools/loop-executor-record.ben',
  'tools/loop-executor-index-tail.ben',
  'tools/loop-executor-read.ben',
  'tools/loop-executor-symbol.ben',
  'tools/native-main-select.ben',
  'tools/native-numeric-loop.ben',
  'tools/native-tuple-read.ben',
  'tools/native-tuple-dot.ben',
  'tools/native-scalar-strip.ben',
  'tools/native-tvec-loop.ben',
  'tools/native-loop-strip.ben',
  'tools/native-loop-strip-plan.ben',
  'tools/native-loop-strip-array.ben',
  'tools/native-loop-strip-bytes.ben', 'tools/native-loop-strip-strides.ben',
  'tools/native-loop-strip-moves.ben',
  'tools/native-loop-strip-fold.ben',
  'tools/native-loop-strip-pairs.ben',
  'tools/native-loop-strip-call.ben',
  'tools/native-loop-strip-call-emit.ben',
  'tools/native-loop-strip-private.ben',
  'tools/native-loop-strip-private-emit.ben',
  'tools/native-private-bounds.ben',
  'tools/native-array-pairs.ben',
  'tools/native-loop-strip-nest.ben',
  'tools/native-loop-strip-bounds.ben',
  'tools/native-loop-strip-recv.ben',
  'tools/native-format-fusion.ben',
  'tools/native-tvec-bounds.ben',
  'tools/bytecode-range-verify.ben',
  'tools/bytecode-type-verify.ben',
  'tools/bytecode-types.ben',
  'tools/bytecode-write-tags.ben',
  'tools/native-known-call.ben',
  'tools/native-known-lexical.ben',
  'tools/callgraph-timing.ben',
  'tools/native-aggregate-proof.ben', 'tools/native-aggregate-scalar.ben',
  'tools/native-private-recursive.ben', 'tools/bytecode-private-recursive-verify.ben',
  'tools/native-mutual-recursive.ben', 'tools/native-mutual-recursive-emit.ben',
  'tools/native-unboxed-calls.ben', 'tools/native-unboxed-leaf.ben', 'tools/native-unboxed-chain.ben',
  'tools/native-unboxed-length.ben',
  'tools/native-unboxed-forward.ben',
  'tools/native-unboxed-length-cfg.ben',
  'tools/native-unboxed-dense.ben',
  'tools/native-unboxed-length-write.ben',
  'tools/native-unboxed-length-i32.ben',
  'tools/native-unboxed-full-write.ben',
  'tools/native-captured-state-wpo.ben',
  'tools/native-main-region.ben',
  'tools/native-mandel-region.ben',
  'tools/native-pc0-entry.ben',
  'tools/native-region-accumulate.ben',
  'tools/native-region-core.ben',
  'tools/native-region-emit.ben',
  'tools/native-region-loop.ben',
  'tools/native-region-proof.ben',
  'tools/native-scalar-loop.ben',
  'tools/native-tvec-resident.ben',
  'tools/native-loop-strip-typed.ben',
  'tools/native-loop-strip-index.ben',
  'tools/native-loop-strip-variants.ben',
  'tools/native-loop-strip-reuse.ben',
  'tools/native-loop-strip-array-reuse.ben',
  'tools/native-loop-strip-induction.ben',
  'tools/native-loop-strip-record.ben',
  'tools/native-loop-strip-vector.ben',
  'tools/native-loop-strip-int.ben',
  'tools/native-loop-strip-range.ben',
  'tools/native-typed-arrays.ben',
  'tools/callgraph-typed-arrays.ben',
  'tools/native-tvec-decode.ben',
  'tools/native-tvec-cfg.ben',
  'src/core/tvec_layout.h',
  'src/core/num_kind.h',
  'src/core/tvec_index.h',
  'src/core/tvec_load.h',
  'src/core/tvec_store.h',
  'src/core/tvec_inline.h',
  install_dir : join_paths(get_option('libdir'), 'bender', 'tools')
)
patched_bender = custom_target('patched-benderh',
  input : ['tools/patch-header.ben', 'src/include/bender.h', jconf],
  install : true,
  install_dir : join_paths(get_option('includedir'), 'bender'),
  build_by_default : true,
  output : ['bender_' + meson.project_version() + '.h'],
  command : [bender_nativeclient, '@INPUT@', '@OUTPUT@'])

# Create a version of the bender.h header that matches what jpm often expects
if meson.version().version_compare('>=0.61')
  install_symlink('bender.h', pointing_to: 'bender/bender_' + meson.project_version() + '.h', install_dir: get_option('includedir'))
  install_symlink('bender.h', pointing_to: 'bender_' + meson.project_version() + '.h', install_dir: join_paths(get_option('includedir'), 'bender'))
endif

# AOT's root is the parent of tools and has a private build/ layout.
aot_install_build = join_paths(get_option('libdir'), 'bender', 'build')
install_data(jconf, install_dir : aot_install_build)
install_data('src/include/bender-jit-loop-homes.h', install_dir : aot_install_build)
install_data('src/include/bender-jit-feedback.h', install_dir : aot_install_build)
install_data('src/include/bender-jit-shared-profile.h', install_dir : aot_install_build)
install_data('src/include/bender-jit-vector-update.h', install_dir : aot_install_build)
install_data('src/include/bender-jit-array-copy.h', install_dir : aot_install_build)
install_data(
  'src/include/bender-jit-scan.h', 'src/include/bender-auto-jit.h', 'src/include/bender-jit-direct.h', 'src/include/bender-jit-loop.h', 'src/include/bender-jit-counted.h', 'src/include/bender-jit-scalar-loop.h', 'src/include/bender-jit-fill-loop.h', 'src/include/bender-jit-indexed.h', 'src/include/bender-jit-c-leaf.h',
  'src/include/bender-native-v2.h', 'src/include/bender-native-private.h',
  'src/include/bender-native-poll.h', 'src/include/bender-native-inline.h',
  'src/include/bender-native-helper.h', 'src/include/bender-native-rec.h',
  'src/include/bender-native-known-call.h', 'src/include/bender-native-cfun.h', 'src/include/bender-native-frame.h', 'src/include/bender-native-alloc.h', 'src/include/bender-native-record.h', 'src/include/bender-native-gc-gate.h',
  install_dir : aot_install_build)
subdir('aot-build')

# Check that the independent Make and Meson install manifests cannot drift.
python3 = import('python').find_installation('python3', required : false)
if python3.found()
  test('aot-installed-tools-parity', python3,
    args : files('test/meson-aot-manifest.py'))
endif

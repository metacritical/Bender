# Private AOT archives live in a separate build subdirectory from the public
# shared/static library, even when both use the same archive basename.
static_library('bender', benderc, metal_src, ane_src, win64_context,
  include_directories : incdir, dependencies : bender_dependencies,
  c_args : lib_cflags, objc_args : metal_objcflags, install : true, install_dir : aot_install_build)
subdir('vm')

custom_target('aot-benderh',
  input : [files('../tools/patch-header.ben'), files('../src/include/bender.h'), jconf],
  output : 'bender.h',
  command : [bender_nativeclient, '@INPUT@', '@OUTPUT@'],
  install : true, install_dir : aot_install_build, build_by_default : true)

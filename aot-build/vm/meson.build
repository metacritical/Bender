# The generated Meson config may explicitly #undef the command-line macro.
# Prepare an isolated config for this archive, leaving the public config intact.
configure_file(input : 'benderconf.h.in', output : 'benderconf.h',
  copy : true)
static_library('bender-vm', benderc, metal_src, ane_src, win64_context,
  include_directories : [include_directories('.'), incdir],
  dependencies : bender_dependencies, c_args : lib_cflags, objc_args : metal_objcflags,
  install : true, install_dir : aot_install_build)

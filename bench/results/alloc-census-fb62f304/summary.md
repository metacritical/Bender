### compile-boot

- GC allocations 894.0K (65.94MB requested); payload malloc 1.44M / calloc 3.1K / realloc 600.3K calls, 215.96MB; collections {'global_minors': 0, 'majors': 5, 'scoped': 4, 'site_overflow': 0, 'stale': 0}
- top types: tuple 50.4%, function 8.9%, string 8.1%, table 8.0%, array 5.4%, buffer 5.4%
- top op/type: CALL/tuple 31.2%, MAKE_TUPLE/tuple 13.7%, CLOSURE/function 7.8%, CALL/string 6.8%, RETURN/table 6.8%, CALL/buffer 5.4%
- short-lived (freed before surviving a global collection): 90.27% of sampled objects, 91.4% of bytes; live at exit/teardown 3.25%; survived a major 5.09%
- G3a ctor tuples/structs: 14.56% of allocs, 15.55% of bytes, 97.7% of them short-lived; vararg rest packing 6.1% (99.34% short); closures (fn+env) 10.82%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 4.3% of allocs, 1.86% of bytes; MAKE_ARRAY arrays 4.12% of allocs (99.41% short); `tuple` fn 3.48%
- G0 upper bound (C-allocated, short-lived, not compiling): 25.52% of allocs, 23.37% of bytes; top entries: bender_parser_consume 183.5K, bender_fiber_funcframe 17.5K, cfun_fiber_new 8.9K, bender_compile_lint 8.9K, cfun_compile 8.7K, run_vm 632
- payload lifetime (sampled): transient C free 50.66%, ended by realloc 27.8%, freed with owner 19.43%; top payload sites: bender_srealloc 389.1K, bender_smalloc 350.7K, bender_bytecode_movopt_full 238.7K, benderc_regalloc_clone 102.4K, bender_bytecode_optimize_for_analysis 86.8K, benderc_pop_funcdef 75.3K
- GC large (>512 B, malloc path): 5.7K allocs, 3.47MB

### strings

- GC allocations 428.0K (23.00MB requested); payload malloc 204.9K / calloc 20.8K / realloc 219.7K calls, 37.72MB; collections {'global_minors': 0, 'majors': 4, 'scoped': 7, 'site_overflow': 0, 'stale': 0}
- top types: string 47.2%, buffer 23.4%, tuple 4.9%, table 4.9%, function 4.8%, fiber 4.7%
- top op/type: CALL/string 46.7%, CALL/buffer 18.7%, MAKE_TUPLE/tuple 4.7%, CLOSURE/function 4.7%, CLOSURE/funcenv 4.7%, CALL/array 4.7%
- short-lived (freed before surviving a global collection): 86.02% of sampled objects, 82.13% of bytes; live at exit/teardown 13.96%; survived a major 0.01%
- G3a ctor tuples/structs: 4.69% of allocs, 4.2% of bytes, 79.73% of them short-lived; vararg rest packing 0.0% (100.0% short); closures (fn+env) 9.36%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 18.46% of allocs, 10.99% of bytes; MAKE_ARRAY arrays 0.0% of allocs (0.0% short); `tuple` fn 0.0%
- G0 upper bound (C-allocated, short-lived, not compiling): 68.19% of allocs, 70.48% of bytes; top entries: run_vm 106.5K, cfun_string_split 70.2K, cfun_string_format 34.5K, cfun_fiber_new 31.9K, cfun_string_repeat 17.6K, cfun_string_join 15.7K
- payload lifetime (sampled): transient C free 0.44%, ended by realloc 44.32%, freed with owner 43.03%; top payload sites: bender_buffer_extra 169.6K, bender_buffer_ensure 79.5K, bender_memalloc_empty 21.6K, bender_array_push 21.6K, bender_fiber 20.3K, bender_env_detach 20.2K
- GC large (>512 B, malloc path): 67 allocs, 61.8KB

### tests

- GC allocations 4.22M (177.09MB requested); payload malloc 2.03M / calloc 58.4K / realloc 984.8K calls, 328746.85MB; collections {'global_minors': 5, 'majors': 112, 'scoped': 789, 'site_overflow': 0, 'stale': 0}
- top types: function 29.8%, funcenv 28.6%, tuple 17.0%, string 8.6%, buffer 5.4%, symbol 5.0%
- top op/type: CLOSURE/function 28.9%, CLOSURE/funcenv 28.6%, TAILCALL/tuple 14.4%, CALL/buffer 5.3%, CALL/string 5.3%, (none)/symbol 4.6%
- short-lived (freed before surviving a global collection): 61.5% of sampled objects, 52.37% of bytes; live at exit/teardown 16.56%; survived a major 21.89%
- G3a ctor tuples/structs: 0.42% of allocs, 0.91% of bytes, 53.58% of them short-lived; vararg rest packing 0.09% (36.08% short); closures (fn+env) 57.5%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 5.27% of allocs, 4.02% of bytes; MAKE_ARRAY arrays 0.09% of allocs (38.35% short); `tuple` fn 14.22%
- G0 upper bound (C-allocated, short-lived, not compiling): 21.15% of allocs, 20.78% of bytes; top entries: run_vm 813.0K, cfun_array_new 40.1K, bender_parser_consume 13.0K, cfun_debug_stack 12.3K, unmarshal_one 3.1K, cfun_string_format 3.0K
- payload lifetime (sampled): transient C free 8.41%, ended by realloc 13.25%, freed with owner 58.42%; top payload sites: bender_env_detach 1.21M, unmarshal_def_body 251.2K, bender_buffer_ensure 212.1K, bender_memalloc_empty 188.0K, bender_buffer_init_impl 108.2K, bender_buffer_extra 96.4K
- GC large (>512 B, malloc path): 5.5K allocs, 5.15MB

### tests-lazy-only

- GC allocations 3.01M (106.38MB requested); payload malloc 1.21M / calloc 831 / realloc 442.6K calls, 328589.72MB; collections {'global_minors': 0, 'majors': 3, 'scoped': 5, 'site_overflow': 0, 'stale': 0}
- top types: function 39.9%, funcenv 39.9%, tuple 20.0%, symbol 0.1%, string 0.1%, table 0.0%
- top op/type: CLOSURE/function 39.9%, CLOSURE/funcenv 39.9%, TAILCALL/tuple 19.9%, (none)/symbol 0.1%, (none)/string 0.1%, (none)/tuple 0.0%
- short-lived (freed before surviving a global collection): 69.18% of sampled objects, 69.0% of bytes; live at exit/teardown 0.26%; survived a major 30.55%
- G3a ctor tuples/structs: 0.01% of allocs, 0.02% of bytes, 97.22% of them short-lived; vararg rest packing 0.0% (100.0% short); closures (fn+env) 79.74%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 0.0% of allocs, 0.0% of bytes; MAKE_ARRAY arrays 0.0% of allocs (100.0% short); `tuple` fn 19.92%
- G0 upper bound (C-allocated, short-lived, not compiling): 13.85% of allocs, 18.84% of bytes; top entries: run_vm 415.9K, bender_parser_consume 568, cfun_debug_stack 304, cfun_compile 96, cfun_tuple_sourcemap 96, cfun_string_format 88
- payload lifetime (sampled): transient C free 0.44%, ended by realloc 14.74%, freed with owner 84.48%; top payload sites: bender_env_detach 1.20M, bender_drain_env_queue 207.8K, bender_memalloc_empty 3.6K, unmarshal_def_body 3.6K, bender_smalloc 2.2K, bender_srealloc 1.8K
- GC large (>512 B, malloc path): 68 allocs, 62.3KB

### tests-nolazy

- GC allocations 1.20M (70.70MB requested); payload malloc 823.7K / calloc 57.6K / realloc 541.9K calls, 167.30MB; collections {'global_minors': 5, 'majors': 109, 'scoped': 785, 'site_overflow': 0, 'stale': 0}
- top types: string 30.1%, buffer 19.0%, symbol 17.1%, tuple 9.4%, table 7.9%, array 5.1%
- top op/type: CALL/buffer 18.5%, CALL/string 18.4%, (none)/symbol 15.8%, (none)/string 11.2%, (none)/tuple 5.2%, (none)/table 5.0%
- short-lived (freed before surviving a global collection): 42.44% of sampled objects, 27.53% of bytes; live at exit/teardown 56.95%; survived a major 0.43%
- G3a ctor tuples/structs: 1.43% of allocs, 2.25% of bytes, 52.24% of them short-lived; vararg rest packing 0.32% (35.25% short); closures (fn+env) 1.91%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 18.71% of allocs, 10.2% of bytes; MAKE_ARRAY arrays 0.3% of allocs (36.93% short); `tuple` fn 0.15%
- G0 upper bound (C-allocated, short-lived, not compiling): 40.11% of allocs, 24.48% of bytes; top entries: run_vm 402.8K, cfun_array_new 40.1K, bender_parser_consume 13.6K, cfun_debug_stack 13.1K, cfun_string_format 3.1K, unmarshal_one 2.5K
- payload lifetime (sampled): transient C free 23.55%, ended by realloc 11.58%, freed with owner 19.6%; top payload sites: unmarshal_def_body 249.8K, bender_memalloc_empty 236.9K, bender_buffer_ensure 209.2K, bender_srealloc 62.7K, bender_smalloc 59.0K, bender_array_impl 51.1K
- GC large (>512 B, malloc path): 5.4K allocs, 5.09MB

### ttfx-decrypt

- GC allocations 4.50M (180.22MB requested); payload malloc 4.46M / calloc 1.1K / realloc 129.7K calls, 403.33MB; collections {'global_minors': 0, 'majors': 4, 'scoped': 6, 'site_overflow': 0, 'stale': 0}
- top types: array 96.2%, tuple 1.8%, buffer 0.6%, string 0.6%, table 0.4%, function 0.1%
- top op/type: MAKE_ARRAY/array 96.2%, MAKE_TUPLE/tuple 1.1%, CALL/tuple 0.6%, TAILCALL/string 0.4%, TAILCALL/buffer 0.4%, MAKE_TABLE/table 0.3%
- short-lived (freed before surviving a global collection): 94.62% of sampled objects, 82.06% of bytes; live at exit/teardown 5.36%; survived a major 0.02%
- G3a ctor tuples/structs: 1.13% of allocs, 1.45% of bytes, 87.16% of them short-lived; vararg rest packing 0.15% (100.0% short); closures (fn+env) 0.13%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 0.56% of allocs, 0.45% of bytes; MAKE_ARRAY arrays 96.16% of allocs (95.97% short); `tuple` fn 0.03%
- G0 upper bound (C-allocated, short-lived, not compiling): 0.85% of allocs, 6.44% of bytes; top entries: bender_parser_consume 18.0K, run_vm 11.2K, bender_fiber_funcframe 4.2K, cfun_array_slice 1.6K, cfun_compile 696, bender_compile_lint 680
- payload lifetime (sampled): transient C free 1.61%, ended by realloc 2.01%, freed with owner 91.7%; top payload sites: run_vm 4.33M, cfun_array_push 50.0K, bender_srealloc 36.6K, bender_memalloc_empty 25.5K, bender_smalloc 20.1K, bender_bytecode_movopt_full 16.1K
- GC large (>512 B, malloc path): 1.7K allocs, 32.86MB

### ttfx-scattered

- GC allocations 441.3K (24.72MB requested); payload malloc 250.7K / calloc 1.1K / realloc 102.5K calls, 48.85MB; collections {'global_minors': 0, 'majors': 2, 'scoped': 2, 'site_overflow': 0, 'stale': 0}
- top types: tuple 53.9%, array 27.0%, buffer 5.3%, string 5.3%, table 4.4%, function 1.3%
- top op/type: MAKE_TUPLE/tuple 47.4%, MAKE_ARRAY/array 26.1%, CALL/tuple 5.7%, MAKE_TABLE/table 3.1%, CALL/buffer 2.7%, TAILCALL/string 2.6%
- short-lived (freed before surviving a global collection): 66.33% of sampled objects, 57.28% of bytes; live at exit/teardown 33.52%; survived a major 0.15%
- G3a ctor tuples/structs: 47.38% of allocs, 41.43% of bytes, 73.71% of them short-lived; vararg rest packing 1.48% (98.78% short); closures (fn+env) 1.36%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 5.37% of allocs, 3.07% of bytes; MAKE_ARRAY arrays 26.15% of allocs (63.64% short); `tuple` fn 0.28%
- G0 upper bound (C-allocated, short-lived, not compiling): 9.86% of allocs, 8.65% of bytes; top entries: bender_parser_consume 19.2K, run_vm 15.7K, bender_fiber_funcframe 4.0K, cfun_array_slice 1.3K, cfun_tuple_sourcemap 720, cfun_compile 704
- payload lifetime (sampled): transient C free 28.0%, ended by realloc 18.54%, freed with owner 30.97%; top payload sites: run_vm 114.3K, bender_smalloc 49.1K, bender_srealloc 30.9K, bender_memalloc_empty 25.1K, cfun_array_push 18.5K, bender_bytecode_movopt_full 15.8K
- GC large (>512 B, malloc path): 307 allocs, 4.56MB

### wave100k-lanes0

- GC allocations 708.0K (100.59MB requested); payload malloc 406.7K / calloc 100.8K / realloc 412.84M calls, 3381.76MB; collections {'global_minors': 0, 'majors': 2, 'scoped': 8251, 'site_overflow': 0, 'stale': 0}
- top types: abstract 28.2%, tuple 14.3%, table 14.3%, function 14.2%, funcenv 14.1%, fiber 14.1%
- top op/type: CALL/abstract 28.2%, CLOSURE/function 14.1%, CALL/table 14.1%, CLOSURE/funcenv 14.1%, CALL/fiber 14.1%, TAILCALL/tuple 14.1%
- short-lived (freed before surviving a global collection): 0.02% of sampled objects, 0.01% of bytes; live at exit/teardown 99.98%; survived a major 0.0%
- G3a ctor tuples/structs: 0.0% of allocs, 0.0% of bytes, 0.0% of them short-lived; vararg rest packing 0.0% (0.0% short); closures (fn+env) 28.26%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 0.0% of allocs, 0.0% of bytes; MAKE_ARRAY arrays 0.0% of allocs (0.0% short); `tuple` fn 0.0%
- G0 upper bound (C-allocated, short-lived, not compiling): 0.01% of allocs, 0.01% of bytes; top entries: cfun_tuple_sourcemap 24, bender_parser_consume 16, bender_compile_lint 8, run_vm 8, cfun_fiber_new 8, unmarshal_one 0
- payload lifetime (sampled): transient C free 0.07%, ended by realloc 57.79%, freed with owner 0.0%; top payload sites: bender_drain_env_queue 699.3K, bender_env_detach 102.0K, bender_memalloc_empty 101.7K, bender_mb_ensure 100.6K, bender_q_maybe_resize 99.9K, bender_fiber 99.3K
- GC large (>512 B, malloc path): 67 allocs, 61.8KB

### wave100k-lanes4

- GC allocations 1.31M (159.02MB requested); payload malloc 1.53M / calloc 100.9K / realloc 696.3K calls, 191.76MB; collections {'global_minors': 3, 'majors': 7, 'scoped': 8277, 'site_overflow': 0, 'stale': 0}
- top types: abstract 30.6%, tuple 23.0%, function 15.3%, funcenv 15.3%, table 7.7%, fiber 7.6%
- top op/type: CALL/abstract 30.6%, CALL/tuple 15.3%, CLOSURE/function 7.6%, CLOSURE/funcenv 7.6%, CALL/table 7.6%, CALL/fiber 7.6%
- short-lived (freed before surviving a global collection): 35.56% of sampled objects, 22.58% of bytes; live at exit/teardown 64.43%; survived a major 0.0%
- G3a ctor tuples/structs: 0.0% of allocs, 0.0% of bytes, 0.0% of them short-lived; vararg rest packing 0.0% (0.0% short); closures (fn+env) 15.29%
- G0 concrete temp GC buffers (string/symbol/describe/format builders): 0.0% of allocs, 0.0% of bytes; MAKE_ARRAY arrays 0.0% of allocs (0.0% short); `tuple` fn 0.0%
- G0 upper bound (C-allocated, short-lived, not compiling): 20.84% of allocs, 18.75% of bytes; top entries: bender_proc_spawn_routed 193.8K, unmarshal_one 78.9K, unmarshal_def_body 0, bender_core_cfuns_ext 0, bender_parser_consume 0, cfun_fiber_new 0
- payload lifetime (sampled): transient C free 15.91%, ended by realloc 54.54%, freed with owner 3.58%; top payload sites: bender_smalloc 756.4K, bender_buffer_init_impl 685.9K, bender_srealloc 378.3K, bender_buffer_extra 129.7K, bender_memalloc_empty 114.2K, unmarshal_one_env 101.0K
- GC large (>512 B, malloc path): 67 allocs, 61.8KB


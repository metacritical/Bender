/* AI-authored shared runtime policy for the automatic tier and executable
 * FFI memory. Startup denial is monotone; sandbox restrictions are VM-local. */
#ifndef BENDER_EXECMEM_H
#define BENDER_EXECMEM_H
void bender_execmem_init_vm(void);
int bender_execmem_permitted(void);
BENDER_API void bender_execmem_forbid(void);
BENDER_API int bender_execmem_seal(void *, size_t);
#endif

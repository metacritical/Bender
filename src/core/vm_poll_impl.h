/* The interpreter and the private frame executor use exactly the same
 * short-circuiting debit. Callers own publication and interrupt delivery. */
#ifndef BENDER_VM_POLL_IMPL_H
#define BENDER_VM_POLL_IMPL_H
#define vm_poll_at(V, COND) ((COND) && (bender_atomic_load_relaxed(&(V)->auto_suspend) || \
            ((V)->quantum && --(V)->quantum_remaining <= 0)))
#endif

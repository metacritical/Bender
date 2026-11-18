#pragma STDC FP_CONTRACT OFF
static BENDER_THREAD_LOCAL uint64_t nx_900_entries, nx_900_edges, nx_900_fallbacks, nx_900_ops, nx_900_vmexits, nx_900_conts;
static const uint32_t nx_900_words[] = {555,811,16909347,328734,33555771,84083462,16908805,4294966044,771};
static const BenderNativeConstant nx_900_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_900_mask[] = {0x00000000000001ff};
static BenderNativeStep nx_900(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
(nx_900_entries++);
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
case 2: goto L2;
case 3: goto L3;
case 4: goto L4;
case 5: goto L5;
case 6: goto L6;
case 7: goto L7;
case 8: goto L8;
default: return BENDER_NATIVE_VM; }
L0:;
(nxl_ops_++);
s[2] = bender_wrap_integer(0); ((void)0);
L1:;
(nxl_ops_++);
s[3] = bender_wrap_integer(0); ((void)0);
L2:;
(nxl_ops_++);
do { if (!bender_checktype(s[2], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (2); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[1], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (2); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[2]) < bender_unwrap_number(s[1]));
L3:;
(nxl_ops_++);
if (!bender_truthy(s[4])) {
goto L8;
}
L4:;
(nxl_ops_++);
{ Bender nxds_ = s[0]; Bender nxkey_ = s[2];
  if (bender_checktype(nxds_, BENDER_ARRAY)) {
    BenderArray *nxa_ = bender_unwrap_array(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[5] = ((uint32_t)nxi_ < (uint32_t)nxa_->count) ? nxa_->data[nxi_] : bender_wrap_nil();
    } else s[5] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_TUPLE)) {
    const Bender *nxt_ = bender_unwrap_tuple(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[5] = ((uint32_t)nxi_ < (uint32_t)bender_tuple_length(nxt_)) ? nxt_[nxi_] : bender_wrap_nil();
    } else s[5] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_BUFFER)) {
    BenderBuffer *nxb_ = bender_unwrap_buffer(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[5] = ((uint32_t)nxi_ < (uint32_t)nxb_->count) ? bender_wrap_integer(nxb_->data[nxi_]) : bender_wrap_nil();
    } else s[5] = bender_wrap_nil();
  } else {
    Bender nxout_;
    if (bender_native_table_get_fast(nxds_, nxkey_, &nxout_)) s[5] = nxout_;
    else do { (nxl_vmexits_++); do { *pc = d->bytecode + (4); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
  } }
L5:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (5); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[5], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (5); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[5]));
L6:;
(nxl_ops_++);
do { if (!bender_checktype(s[2], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (6); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + (double)(1));
L7:;
(nxl_ops_++);
(nxl_edges_++); if (bender_native_poll(1)) do { *pc = d->bytecode + (7); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_INTERRUPT); } while (0);
goto L2;
L8:;
do { (nxl_vmexits_++); do { *pc = d->bytecode + (8); do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
}
static const BenderNativeCode nx_900_code = {nx_900,nx_900_words,nx_900_constants,nx_900_mask,9,6,2,2,2,1625030656,0,1};

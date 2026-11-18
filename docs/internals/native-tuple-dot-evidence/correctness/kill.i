#pragma STDC FP_CONTRACT OFF
static BENDER_THREAD_LOCAL uint64_t nx_920_entries, nx_920_edges, nx_920_fallbacks, nx_920_ops, nx_920_vmexits, nx_920_conts;
static const uint32_t nx_920_words[] = {811,1067,33752355,460062,50333243,50399035,117835786,134480902,16974597,4294965532,1027};
static const BenderNativeConstant nx_920_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_920_mask[] = {0x00000000000007ff};
static BenderNativeStep nx_920(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
(nx_920_entries++);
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
case 9: goto L9;
case 10: goto L10;
default: return BENDER_NATIVE_VM; }
L0:;
(nxl_ops_++);
s[3] = bender_wrap_integer(0); ((void)0);
L1:;
(nxl_ops_++);
s[4] = bender_wrap_integer(0); ((void)0);
L2:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (2); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[2], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (2); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[2]));
L3:;
(nxl_ops_++);
if (!bender_truthy(s[5])) {
goto L10;
}
L4:;
(nxl_ops_++);
{ Bender nxds_ = s[0]; Bender nxkey_ = s[3];
  if (bender_checktype(nxds_, BENDER_ARRAY)) {
    BenderArray *nxa_ = bender_unwrap_array(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[6] = ((uint32_t)nxi_ < (uint32_t)nxa_->count) ? nxa_->data[nxi_] : bender_wrap_nil();
    } else s[6] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_TUPLE)) {
    const Bender *nxt_ = bender_unwrap_tuple(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[6] = ((uint32_t)nxi_ < (uint32_t)bender_tuple_length(nxt_)) ? nxt_[nxi_] : bender_wrap_nil();
    } else s[6] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_BUFFER)) {
    BenderBuffer *nxb_ = bender_unwrap_buffer(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[6] = ((uint32_t)nxi_ < (uint32_t)nxb_->count) ? bender_wrap_integer(nxb_->data[nxi_]) : bender_wrap_nil();
    } else s[6] = bender_wrap_nil();
  } else {
    Bender nxout_;
    if (bender_native_table_get_fast(nxds_, nxkey_, &nxout_)) s[6] = nxout_;
    else do { (nxl_vmexits_++); do { *pc = d->bytecode + (4); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
  } }
L5:;
(nxl_ops_++);
{ Bender nxds_ = s[1]; Bender nxkey_ = s[3];
  if (bender_checktype(nxds_, BENDER_ARRAY)) {
    BenderArray *nxa_ = bender_unwrap_array(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[7] = ((uint32_t)nxi_ < (uint32_t)nxa_->count) ? nxa_->data[nxi_] : bender_wrap_nil();
    } else s[7] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_TUPLE)) {
    const Bender *nxt_ = bender_unwrap_tuple(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[7] = ((uint32_t)nxi_ < (uint32_t)bender_tuple_length(nxt_)) ? nxt_[nxi_] : bender_wrap_nil();
    } else s[7] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_BUFFER)) {
    BenderBuffer *nxb_ = bender_unwrap_buffer(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[7] = ((uint32_t)nxi_ < (uint32_t)nxb_->count) ? bender_wrap_integer(nxb_->data[nxi_]) : bender_wrap_nil();
    } else s[7] = bender_wrap_nil();
  } else {
    Bender nxout_;
    if (bender_native_table_get_fast(nxds_, nxkey_, &nxout_)) s[7] = nxout_;
    else do { (nxl_vmexits_++); do { *pc = d->bytecode + (5); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
  } }
L6:;
(nxl_ops_++);
do { if (!bender_checktype(s[6], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (6); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[7], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (6); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[8] = bender_wrap_number(bender_unwrap_number(s[6]) * bender_unwrap_number(s[7]));
L7:;
(nxl_ops_++);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (7); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[8], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (7); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[8]));
L8:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (8); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L9:;
(nxl_ops_++);
(nxl_edges_++); if (bender_native_poll(1)) do { *pc = d->bytecode + (9); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_INTERRUPT); } while (0);
goto L2;
L10:;
do { (nxl_vmexits_++); do { *pc = d->bytecode + (10); do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
}
static const BenderNativeCode nx_920_code = {nx_920,nx_920_words,nx_920_constants,nx_920_mask,11,9,3,3,3,1625030656,0,1};

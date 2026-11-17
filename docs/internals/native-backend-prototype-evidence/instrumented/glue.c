/* AI-authored generated trusted glue; exact freshly verified metadata. */
#include "native-backend-state.h"
#include <float.h>
#define BACKEND_OBSERVE 1
static int prepare(int k, const Bender *s, BenderNativeBackendState *st) {
memset(st,0,sizeof *st); switch(k) {
case 0:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
return 1;
case 1:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
if (!bender_checktype(s[4],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[4]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
st->n[4] = bender_unwrap_number(s[4]); st->tag[4] = 1;
return 1;
case 2:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
if (!bender_checktype(s[4],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[4]))) return 0;
if (!bender_checktype(s[5],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[5]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
st->n[4] = bender_unwrap_number(s[4]); st->tag[4] = 1;
st->n[5] = bender_unwrap_number(s[5]); st->tag[5] = 1;
return 1;
case 3:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[4],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[4]))) return 0;
if (!bender_checktype(s[5],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[5]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[4] = bender_unwrap_number(s[4]); st->tag[4] = 1;
st->n[5] = bender_unwrap_number(s[5]); st->tag[5] = 1;
return 1;
case 4:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
return 1;
case 5:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
return 1;
case 6:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
return 1;
case 7:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
return 1;
case 8:
if (!bender_checktype(s[0],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[0]))) return 0;
if (!bender_checktype(s[1],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[1]))) return 0;
if (!bender_checktype(s[2],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[2]))) return 0;
if (!bender_checktype(s[3],BENDER_NUMBER) || !isfinite(bender_unwrap_number(s[3]))) return 0;
st->n[0] = bender_unwrap_number(s[0]); st->tag[0] = 1;
st->n[1] = bender_unwrap_number(s[1]); st->tag[1] = 1;
st->n[2] = bender_unwrap_number(s[2]); st->tag[2] = 1;
st->n[3] = bender_unwrap_number(s[3]); st->tag[3] = 1;
return 1;
default: assert(0); return 0; }}
static void flush(int k, Bender *s, const BenderNativeBackendState *st) { switch(k) {
case 0:
if(st->dirty[2]) { switch(st->tag[2]) {case 1: s[2]=bender_wrap_number(st->n[2]); break; case 2: assert(st->b[2]<=1); s[2]=bender_wrap_boolean(st->b[2]); break; case 3: s[2]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[4]) { switch(st->tag[4]) {case 1: s[4]=bender_wrap_number(st->n[4]); break; case 2: assert(st->b[4]<=1); s[4]=bender_wrap_boolean(st->b[4]); break; case 3: s[4]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[5]) { switch(st->tag[5]) {case 1: s[5]=bender_wrap_number(st->n[5]); break; case 2: assert(st->b[5]<=1); s[5]=bender_wrap_boolean(st->b[5]); break; case 3: s[5]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[6]) { switch(st->tag[6]) {case 1: s[6]=bender_wrap_number(st->n[6]); break; case 2: assert(st->b[6]<=1); s[6]=bender_wrap_boolean(st->b[6]); break; case 3: s[6]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 1:
if(st->dirty[2]) { switch(st->tag[2]) {case 1: s[2]=bender_wrap_number(st->n[2]); break; case 2: assert(st->b[2]<=1); s[2]=bender_wrap_boolean(st->b[2]); break; case 3: s[2]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[4]) { switch(st->tag[4]) {case 1: s[4]=bender_wrap_number(st->n[4]); break; case 2: assert(st->b[4]<=1); s[4]=bender_wrap_boolean(st->b[4]); break; case 3: s[4]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[5]) { switch(st->tag[5]) {case 1: s[5]=bender_wrap_number(st->n[5]); break; case 2: assert(st->b[5]<=1); s[5]=bender_wrap_boolean(st->b[5]); break; case 3: s[5]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[6]) { switch(st->tag[6]) {case 1: s[6]=bender_wrap_number(st->n[6]); break; case 2: assert(st->b[6]<=1); s[6]=bender_wrap_boolean(st->b[6]); break; case 3: s[6]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[7]) { switch(st->tag[7]) {case 1: s[7]=bender_wrap_number(st->n[7]); break; case 2: assert(st->b[7]<=1); s[7]=bender_wrap_boolean(st->b[7]); break; case 3: s[7]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 2:
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[4]) { switch(st->tag[4]) {case 1: s[4]=bender_wrap_number(st->n[4]); break; case 2: assert(st->b[4]<=1); s[4]=bender_wrap_boolean(st->b[4]); break; case 3: s[4]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[5]) { switch(st->tag[5]) {case 1: s[5]=bender_wrap_number(st->n[5]); break; case 2: assert(st->b[5]<=1); s[5]=bender_wrap_boolean(st->b[5]); break; case 3: s[5]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[6]) { switch(st->tag[6]) {case 1: s[6]=bender_wrap_number(st->n[6]); break; case 2: assert(st->b[6]<=1); s[6]=bender_wrap_boolean(st->b[6]); break; case 3: s[6]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[7]) { switch(st->tag[7]) {case 1: s[7]=bender_wrap_number(st->n[7]); break; case 2: assert(st->b[7]<=1); s[7]=bender_wrap_boolean(st->b[7]); break; case 3: s[7]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[8]) { switch(st->tag[8]) {case 1: s[8]=bender_wrap_number(st->n[8]); break; case 2: assert(st->b[8]<=1); s[8]=bender_wrap_boolean(st->b[8]); break; case 3: s[8]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[9]) { switch(st->tag[9]) {case 1: s[9]=bender_wrap_number(st->n[9]); break; case 2: assert(st->b[9]<=1); s[9]=bender_wrap_boolean(st->b[9]); break; case 3: s[9]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 3:
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[4]) { switch(st->tag[4]) {case 1: s[4]=bender_wrap_number(st->n[4]); break; case 2: assert(st->b[4]<=1); s[4]=bender_wrap_boolean(st->b[4]); break; case 3: s[4]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[5]) { switch(st->tag[5]) {case 1: s[5]=bender_wrap_number(st->n[5]); break; case 2: assert(st->b[5]<=1); s[5]=bender_wrap_boolean(st->b[5]); break; case 3: s[5]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[6]) { switch(st->tag[6]) {case 1: s[6]=bender_wrap_number(st->n[6]); break; case 2: assert(st->b[6]<=1); s[6]=bender_wrap_boolean(st->b[6]); break; case 3: s[6]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[7]) { switch(st->tag[7]) {case 1: s[7]=bender_wrap_number(st->n[7]); break; case 2: assert(st->b[7]<=1); s[7]=bender_wrap_boolean(st->b[7]); break; case 3: s[7]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 4:
if(st->dirty[2]) { switch(st->tag[2]) {case 1: s[2]=bender_wrap_number(st->n[2]); break; case 2: assert(st->b[2]<=1); s[2]=bender_wrap_boolean(st->b[2]); break; case 3: s[2]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[5]) { switch(st->tag[5]) {case 1: s[5]=bender_wrap_number(st->n[5]); break; case 2: assert(st->b[5]<=1); s[5]=bender_wrap_boolean(st->b[5]); break; case 3: s[5]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[6]) { switch(st->tag[6]) {case 1: s[6]=bender_wrap_number(st->n[6]); break; case 2: assert(st->b[6]<=1); s[6]=bender_wrap_boolean(st->b[6]); break; case 3: s[6]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[7]) { switch(st->tag[7]) {case 1: s[7]=bender_wrap_number(st->n[7]); break; case 2: assert(st->b[7]<=1); s[7]=bender_wrap_boolean(st->b[7]); break; case 3: s[7]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[8]) { switch(st->tag[8]) {case 1: s[8]=bender_wrap_number(st->n[8]); break; case 2: assert(st->b[8]<=1); s[8]=bender_wrap_boolean(st->b[8]); break; case 3: s[8]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 5:
if(st->dirty[2]) { switch(st->tag[2]) {case 1: s[2]=bender_wrap_number(st->n[2]); break; case 2: assert(st->b[2]<=1); s[2]=bender_wrap_boolean(st->b[2]); break; case 3: s[2]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[6]) { switch(st->tag[6]) {case 1: s[6]=bender_wrap_number(st->n[6]); break; case 2: assert(st->b[6]<=1); s[6]=bender_wrap_boolean(st->b[6]); break; case 3: s[6]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[7]) { switch(st->tag[7]) {case 1: s[7]=bender_wrap_number(st->n[7]); break; case 2: assert(st->b[7]<=1); s[7]=bender_wrap_boolean(st->b[7]); break; case 3: s[7]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[8]) { switch(st->tag[8]) {case 1: s[8]=bender_wrap_number(st->n[8]); break; case 2: assert(st->b[8]<=1); s[8]=bender_wrap_boolean(st->b[8]); break; case 3: s[8]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 6:
if(st->dirty[2]) { switch(st->tag[2]) {case 1: s[2]=bender_wrap_number(st->n[2]); break; case 2: assert(st->b[2]<=1); s[2]=bender_wrap_boolean(st->b[2]); break; case 3: s[2]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[4]) { switch(st->tag[4]) {case 1: s[4]=bender_wrap_number(st->n[4]); break; case 2: assert(st->b[4]<=1); s[4]=bender_wrap_boolean(st->b[4]); break; case 3: s[4]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 7:
if(st->dirty[2]) { switch(st->tag[2]) {case 1: s[2]=bender_wrap_number(st->n[2]); break; case 2: assert(st->b[2]<=1); s[2]=bender_wrap_boolean(st->b[2]); break; case 3: s[2]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[4]) { switch(st->tag[4]) {case 1: s[4]=bender_wrap_number(st->n[4]); break; case 2: assert(st->b[4]<=1); s[4]=bender_wrap_boolean(st->b[4]); break; case 3: s[4]=bender_wrap_nil(); break; default: assert(0); }}
break;
case 8:
if(st->dirty[2]) { switch(st->tag[2]) {case 1: s[2]=bender_wrap_number(st->n[2]); break; case 2: assert(st->b[2]<=1); s[2]=bender_wrap_boolean(st->b[2]); break; case 3: s[2]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[3]) { switch(st->tag[3]) {case 1: s[3]=bender_wrap_number(st->n[3]); break; case 2: assert(st->b[3]<=1); s[3]=bender_wrap_boolean(st->b[3]); break; case 3: s[3]=bender_wrap_nil(); break; default: assert(0); }}
if(st->dirty[4]) { switch(st->tag[4]) {case 1: s[4]=bender_wrap_number(st->n[4]); break; case 2: assert(st->b[4]<=1); s[4]=bender_wrap_boolean(st->b[4]); break; case 3: s[4]=bender_wrap_nil(); break; default: assert(0); }}
break;
default: assert(0); }}
extern void backend_c_0(BenderNativeBackendState *);
extern void backend_llvm_0(BenderNativeBackendState *);
extern void backend_arm_0(BenderNativeBackendState *);
static void reference_0(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h2_generic_;
#endif
double nxsl_n_[7] = {0};
int nxsl_b_[7] = {0};
int nxsl_tag_[7] = {0};
int nxsl_dirty_[7] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(2);
#endif
goto nxsl_h2_p2_;
nxsl_h2_p2_: { /* original PC 2 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h2_p3_;
}
nxsl_h2_p3_: { /* original PC 3 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
goto L13;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h2_p4_;
}
nxsl_h2_p4_: { /* original PC 4 */
nxsl_b_[5] = nxsl_n_[3] < (double)(3);
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h2_p5_;
}
nxsl_h2_p5_: { /* original PC 5 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_p9_;
}
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_p6_;
}
nxsl_h2_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
goto L6;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h2_p7_;
}
nxsl_h2_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[6];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
goto L7;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h2_p8_;
}
nxsl_h2_p8_: { /* original PC 8 */
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h2_p11_;
}
nxsl_h2_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
goto L9;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h2_p10_;
}
nxsl_h2_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[6];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
goto L10;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h2_p11_;
}
nxsl_h2_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h2_p12_;
}
nxsl_h2_p12_: { /* original PC 12 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
NX_EXIT(12, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h2_p2_;
}
}
nxsl_h2_generic_:;
#endif

goto L2;
L0: obs->resume=0; obs->status=0; return;
L1: obs->resume=1; obs->status=0; return;
L2: obs->resume=2; obs->status=1; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=1; return;
L6: obs->resume=6; obs->status=1; return;
L7: obs->resume=7; obs->status=1; return;
L8: obs->resume=8; obs->status=1; return;
L9: obs->resume=9; obs->status=1; return;
L10: obs->resume=10; obs->status=1; return;
L11: obs->resume=11; obs->status=1; return;
L12: obs->resume=12; obs->status=1; return;
L13: obs->resume=13; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_600_entries, nx_600_edges, nx_600_fallbacks, nx_600_ops, nx_600_vmexits, nx_600_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_600_retired[14];
static BENDER_THREAD_LOCAL uint8_t nx_600_retired_overflow[14];
#endif
static const uint32_t nx_600_words[] = {555,811,197667,656414,50529572,263454,16975370,100794886,796,16975370,100794888,16974597,4294964764,515};
static const BenderNativeConstant nx_600_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_600_mask[] = {0x0000000000003fff};
static BenderNativeStep nx_600(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_600_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_600_edges += nxl_edges_; nx_600_fallbacks += nxl_fallbacks_; nx_600_ops += nxl_ops_; nx_600_vmexits += nxl_vmexits_; nx_600_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_600_retired[K] == UINT64_MAX) nx_600_retired_overflow[K] = 1; else nx_600_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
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
case 11: goto L11;
case 12: goto L12;
case 13: goto L13;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
NX_NUM(0,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L13;
}
L4:;
NX_TICK();
NX_NUM(3,4);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(3));
L5:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L9;
}
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(1,6);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(6,7);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[6]));
L8:;
NX_TICK();
goto L11;
L9:;
NX_TICK();
NX_NUM(3,9);
NX_NUM(1,9);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L10:;
NX_TICK();
NX_NUM(2,10);
NX_NUM(6,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[6]));
L11:;
NX_TICK();
NX_NUM(3,11);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L12:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(12,BENDER_NATIVE_INTERRUPT);
goto L2;
L13:;
NX_BOUNDARY(13);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_600_code = {nx_600,nx_600_words,nx_600_constants,nx_600_mask,14,7,2,2,2,1625030656,0,1};

extern void backend_c_1(BenderNativeBackendState *);
extern void backend_llvm_1(BenderNativeBackendState *);
extern void backend_arm_1(BenderNativeBackendState *);
static void reference_1(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h3_generic_;
#endif
double nxsl_n_[8] = {0};
int nxsl_b_[8] = {0};
int nxsl_tag_[8] = {0};
int nxsl_dirty_[8] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[4] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(3);
#endif
goto nxsl_h3_p3_;
nxsl_h3_p3_: { /* original PC 3 */
nxsl_b_[5] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_p4_;
}
nxsl_h3_p4_: { /* original PC 4 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L16;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
nxsl_b_[6] = nxsl_n_[3] < (double)(3);
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: { /* original PC 6 */
NX_TICK();
if (!(nxsl_b_[6])) {
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p11_;
}
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L7;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L8;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[3];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L9;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_p10_;
}
nxsl_h3_p10_: { /* original PC 10 */
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
double nxsl_result_ = nxsl_n_[4] - nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L12;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p13_;
}
nxsl_h3_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[3];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L13;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p14_: { /* original PC 14 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L14;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_p15_;
}
nxsl_h3_p15_: { /* original PC 15 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
NX_EXIT(15, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(15);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(15);
#endif
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
#endif

goto L3;
L0: obs->resume=0; obs->status=0; return;
L1: obs->resume=1; obs->status=0; return;
L2: obs->resume=2; obs->status=0; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=1; return;
L6: obs->resume=6; obs->status=1; return;
L7: obs->resume=7; obs->status=1; return;
L8: obs->resume=8; obs->status=1; return;
L9: obs->resume=9; obs->status=1; return;
L10: obs->resume=10; obs->status=1; return;
L11: obs->resume=11; obs->status=1; return;
L12: obs->resume=12; obs->status=1; return;
L13: obs->resume=13; obs->status=1; return;
L14: obs->resume=14; obs->status=1; return;
L15: obs->resume=15; obs->status=1; return;
L16: obs->resume=16; obs->status=0; return;
L17: obs->resume=17; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_601_entries, nx_601_edges, nx_601_fallbacks, nx_601_ops, nx_601_vmexits, nx_601_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_601_retired[18];
static BENDER_THREAD_LOCAL uint8_t nx_601_retired_overflow[18];
#endif
static const uint32_t nx_601_words[] = {555,811,1067,197923,787742,50529828,329246,16975626,117703686,50463238,1052,16975626,117703688,50463240,16974597,4294964252,33817862,1283};
static const BenderNativeConstant nx_601_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_601_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_601(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_601_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_601_edges += nxl_edges_; nx_601_fallbacks += nxl_fallbacks_; nx_601_ops += nxl_ops_; nx_601_vmexits += nxl_vmexits_; nx_601_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_601_retired[K] == UINT64_MAX) nx_601_retired_overflow[K] = 1; else nx_601_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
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
case 11: goto L11;
case 12: goto L12;
case 13: goto L13;
case 14: goto L14;
case 15: goto L15;
case 16: goto L16;
case 17: goto L17;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(3,3);
NX_NUM(0,3);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L16;
}
L5:;
NX_TICK();
NX_NUM(3,5);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(3));
L6:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L11;
}
L7:;
NX_TICK();
NX_NUM(3,7);
NX_NUM(1,7);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L8:;
NX_TICK();
NX_NUM(4,8);
NX_NUM(7,8);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[7]));
L9:;
NX_TICK();
NX_NUM(2,9);
NX_NUM(3,9);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[3]));
L10:;
NX_TICK();
goto L14;
L11:;
NX_TICK();
NX_NUM(3,11);
NX_NUM(1,11);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L12:;
NX_TICK();
NX_NUM(4,12);
NX_NUM(7,12);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) - bender_unwrap_number(s[7]));
L13:;
NX_TICK();
NX_NUM(2,13);
NX_NUM(3,13);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[3]));
L14:;
NX_TICK();
NX_NUM(3,14);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L15:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(15,BENDER_NATIVE_INTERRUPT);
goto L3;
L16:;
NX_TICK();
NX_NUM(4,16);
NX_NUM(2,16);
s[5] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[2]));
L17:;
NX_BOUNDARY(17);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_601_code = {nx_601,nx_601_words,nx_601_constants,nx_601_mask,18,8,2,2,2,1625030656,0,1};

extern void backend_c_2(BenderNativeBackendState *);
extern void backend_llvm_2(BenderNativeBackendState *);
extern void backend_arm_2(BenderNativeBackendState *);
static void reference_2(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h3_generic_;
#endif
double nxsl_n_[10] = {0};
int nxsl_b_[10] = {0};
int nxsl_tag_[10] = {0};
int nxsl_dirty_[10] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[5], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[4] = 1;
nxsl_n_[5] = bender_unwrap_number(s[5]);
if (!isfinite(nxsl_n_[5])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[5] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(3);
#endif
goto nxsl_h3_p3_;
nxsl_h3_p3_: { /* original PC 3 */
nxsl_b_[6] = nxsl_n_[5] < nxsl_n_[0];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_p4_;
}
nxsl_h3_p4_: { /* original PC 4 */
NX_TICK();
if (!(nxsl_b_[6])) {
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L15;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
double nxsl_result_ = nxsl_n_[5] * nxsl_n_[3];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L5;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: { /* original PC 6 */
nxsl_n_[8] = nxsl_n_[7];
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: { /* original PC 7 */
nxsl_b_[9] = nxsl_n_[5] < nxsl_n_[2];
nxsl_tag_[9] = 2;
nxsl_dirty_[9] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
NX_TICK();
if (!(nxsl_b_[9])) {
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p11_;
}
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[8];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L9;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_p10_;
}
nxsl_h3_p10_: { /* original PC 10 */
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[4] - nxsl_n_[8];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
nxsl_n_[3] = nxsl_n_[1];
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p13_;
}
nxsl_h3_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L13;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p14_: { /* original PC 14 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
NX_EXIT(14, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
#endif

goto L3;
L0: obs->resume=0; obs->status=0; return;
L1: obs->resume=1; obs->status=0; return;
L2: obs->resume=2; obs->status=0; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=1; return;
L6: obs->resume=6; obs->status=1; return;
L7: obs->resume=7; obs->status=1; return;
L8: obs->resume=8; obs->status=1; return;
L9: obs->resume=9; obs->status=1; return;
L10: obs->resume=10; obs->status=1; return;
L11: obs->resume=11; obs->status=1; return;
L12: obs->resume=12; obs->status=1; return;
L13: obs->resume=13; obs->status=1; return;
L14: obs->resume=14; obs->status=1; return;
L15: obs->resume=15; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_602_entries, nx_602_edges, nx_602_fallbacks, nx_602_ops, nx_602_vmexits, nx_602_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_602_retired[16];
static BENDER_THREAD_LOCAL uint8_t nx_602_retired_overflow[16];
#endif
static const uint32_t nx_602_words[] = {66331,1067,1323,329251,722462,50661130,460827,33884451,198942,134480902,540,134480904,66331,17106181,4294964508,1027};
static const BenderNativeConstant nx_602_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_602_mask[] = {0x000000000000ffff};
static BenderNativeStep nx_602(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_602_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_602_edges += nxl_edges_; nx_602_fallbacks += nxl_fallbacks_; nx_602_ops += nxl_ops_; nx_602_vmexits += nxl_vmexits_; nx_602_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_602_retired[K] == UINT64_MAX) nx_602_retired_overflow[K] = 1; else nx_602_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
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
case 11: goto L11;
case 12: goto L12;
case 13: goto L13;
case 14: goto L14;
case 15: goto L15;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[3] = s[1]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(5,3);
NX_NUM(0,3);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L15;
}
L5:;
NX_TICK();
NX_NUM(5,5);
NX_NUM(3,5);
s[7] = bender_wrap_number(bender_unwrap_number(s[5]) * bender_unwrap_number(s[3]));
L6:;
NX_TICK();
s[8] = s[7]; NX_RETIRE(6);
L7:;
NX_TICK();
NX_NUM(5,7);
NX_NUM(2,7);
s[9] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[2]));
L8:;
NX_TICK();
if (!bender_truthy(s[9])) {
goto L11;
}
L9:;
NX_TICK();
NX_NUM(4,9);
NX_NUM(8,9);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[8]));
L10:;
NX_TICK();
goto L12;
L11:;
NX_TICK();
NX_NUM(4,11);
NX_NUM(8,11);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) - bender_unwrap_number(s[8]));
L12:;
NX_TICK();
s[3] = s[1]; NX_RETIRE(12);
L13:;
NX_TICK();
NX_NUM(5,13);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L14:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(14,BENDER_NATIVE_INTERRUPT);
goto L3;
L15:;
NX_BOUNDARY(15);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_602_code = {nx_602,nx_602_words,nx_602_constants,nx_602_mask,16,10,3,3,3,1625030656,0,1};

extern void backend_c_3(BenderNativeBackendState *);
extern void backend_llvm_3(BenderNativeBackendState *);
extern void backend_arm_3(BenderNativeBackendState *);
static void reference_3(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h3_generic_;
#endif
double nxsl_n_[8] = {0};
int nxsl_b_[8] = {0};
int nxsl_tag_[8] = {0};
int nxsl_dirty_[8] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[5], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[4] = 1;
nxsl_n_[5] = bender_unwrap_number(s[5]);
if (!isfinite(nxsl_n_[5])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[5] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(3);
#endif
goto nxsl_h3_p3_;
nxsl_h3_p3_: { /* original PC 3 */
nxsl_b_[6] = nxsl_n_[4] < nxsl_n_[0];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_p4_;
}
nxsl_h3_p4_: { /* original PC 4 */
NX_TICK();
if (!(nxsl_b_[6])) {
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L13;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
nxsl_b_[7] = nxsl_n_[4] < (double)(3);
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: { /* original PC 6 */
NX_TICK();
if (!(nxsl_b_[7])) {
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p10_;
}
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L7;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[5] + nxsl_n_[4];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L8;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_p11_;
}
nxsl_h3_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[5] - nxsl_n_[4];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L10;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_p11_;
}
nxsl_h3_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[4] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
NX_EXIT(12, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
#endif

goto L3;
L0: obs->resume=0; obs->status=0; return;
L1: obs->resume=1; obs->status=0; return;
L2: obs->resume=2; obs->status=0; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=1; return;
L6: obs->resume=6; obs->status=1; return;
L7: obs->resume=7; obs->status=1; return;
L8: obs->resume=8; obs->status=1; return;
L9: obs->resume=9; obs->status=1; return;
L10: obs->resume=10; obs->status=1; return;
L11: obs->resume=11; obs->status=1; return;
L12: obs->resume=12; obs->status=1; return;
L13: obs->resume=13; obs->status=0; return;
L14: obs->resume=14; obs->status=0; return;
L15: obs->resume=15; obs->status=0; return;
L16: obs->resume=16; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_603_entries, nx_603_edges, nx_603_fallbacks, nx_603_ops, nx_603_vmexits, nx_603_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_603_retired[17];
static BENDER_THREAD_LOCAL uint8_t nx_603_retired_overflow[17];
#endif
static const uint32_t nx_603_words[] = {131867,1067,1323,263715,591390,50595620,263966,17040138,67437830,540,67437832,17040389,4294965020,1572,132638,771,1283};
static const BenderNativeConstant nx_603_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_603_mask[] = {0x0000000000001fff};
static BenderNativeStep nx_603(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_603_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_603_edges += nxl_edges_; nx_603_fallbacks += nxl_fallbacks_; nx_603_ops += nxl_ops_; nx_603_vmexits += nxl_vmexits_; nx_603_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_603_retired[K] == UINT64_MAX) nx_603_retired_overflow[K] = 1; else nx_603_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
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
case 11: goto L11;
case 12: goto L12;
case 13: goto L13;
case 14: goto L14;
case 15: goto L15;
case 16: goto L16;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[3] = s[2]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(4,3);
NX_NUM(0,3);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L13;
}
L5:;
NX_TICK();
NX_NUM(4,5);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[4]) < (double)(3));
L6:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L10;
}
L7:;
NX_TICK();
NX_NUM(4,7);
NX_NUM(1,7);
s[3] = bender_wrap_number(bender_unwrap_number(s[4]) * bender_unwrap_number(s[1]));
L8:;
NX_TICK();
NX_NUM(5,8);
NX_NUM(4,8);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + bender_unwrap_number(s[4]));
L9:;
NX_TICK();
goto L11;
L10:;
NX_TICK();
NX_NUM(5,10);
NX_NUM(4,10);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) - bender_unwrap_number(s[4]));
L11:;
NX_TICK();
NX_NUM(4,11);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L12:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(12,BENDER_NATIVE_INTERRUPT);
goto L3;
L13:;
NX_TICK();
NX_NUM(0,13);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[0]) < (double)(0));
L14:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L16;
}
L15:;
NX_BOUNDARY(15);
L16:;
NX_BOUNDARY(16);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_603_code = {nx_603,nx_603_words,nx_603_constants,nx_603_mask,17,8,3,3,3,1625030656,0,1};

extern void backend_c_4(BenderNativeBackendState *);
extern void backend_llvm_4(BenderNativeBackendState *);
extern void backend_arm_4(BenderNativeBackendState *);
static void reference_4(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[9] = {0};
int nxsl_b_[9] = {0};
int nxsl_tag_[9] = {0};
int nxsl_dirty_[9] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
goto nxsl_h0_p0_;
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[8])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L10;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
nxsl_n_[6] = nxsl_n_[1];
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
nxsl_n_[7] = nxsl_n_[6];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
nxsl_n_[7] = nxsl_n_[7];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p5_;
}
nxsl_h0_p5_: { /* original PC 5 */
nxsl_n_[7] = nxsl_n_[7];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_p6_;
}
nxsl_h0_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L6;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h0_p7_;
}
nxsl_h0_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[5];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L7;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h0_p8_;
}
nxsl_h0_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L8;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h0_p9_;
}
nxsl_h0_p9_: { /* original PC 9 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
NX_EXIT(9, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

goto L0;
L0: obs->resume=0; obs->status=1; return;
L1: obs->resume=1; obs->status=1; return;
L2: obs->resume=2; obs->status=1; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=1; return;
L6: obs->resume=6; obs->status=1; return;
L7: obs->resume=7; obs->status=1; return;
L8: obs->resume=8; obs->status=1; return;
L9: obs->resume=9; obs->status=1; return;
L10: obs->resume=10; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_604_entries, nx_604_edges, nx_604_fallbacks, nx_604_ops, nx_604_vmexits, nx_604_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_604_retired[11];
static BENDER_THREAD_LOCAL uint8_t nx_604_retired_overflow[11];
#endif
static const uint32_t nx_604_words[] = {198691,591902,393498,395035,460570,460571,117638410,84017670,16974597,4294965020,515};
static const BenderNativeConstant nx_604_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_604_mask[] = {0x00000000000007ff};
static BenderNativeStep nx_604(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_604_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_604_edges += nxl_edges_; nx_604_fallbacks += nxl_fallbacks_; nx_604_ops += nxl_ops_; nx_604_vmexits += nxl_vmexits_; nx_604_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_604_retired[K] == UINT64_MAX) nx_604_retired_overflow[K] = 1; else nx_604_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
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
NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L10;
}
L2:;
NX_TICK();
s[6] = s[1]; NX_RETIRE(2);
L3:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(3);
L4:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(4);
L5:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(5);
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(7,6);
s[5] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[7]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(5,7);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[5]));
L8:;
NX_TICK();
NX_NUM(3,8);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L9:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(9,BENDER_NATIVE_INTERRUPT);
goto L0;
L10:;
NX_BOUNDARY(10);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_604_code = {nx_604,nx_604_words,nx_604_constants,nx_604_mask,11,9,2,2,2,0,0,1};

extern void backend_c_5(BenderNativeBackendState *);
extern void backend_llvm_5(BenderNativeBackendState *);
extern void backend_arm_5(BenderNativeBackendState *);
static void reference_5(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[9] = {0};
int nxsl_b_[9] = {0};
int nxsl_tag_[9] = {0};
int nxsl_dirty_[9] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
goto nxsl_h0_p0_;
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[8])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L14;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
nxsl_b_[6] = 1;
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
NX_TICK();
if (0) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
nxsl_tag_[6] = 3;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p5_;
}
nxsl_h0_p5_: { /* original PC 5 */
NX_TICK();
if (0) {
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_p6_;
}
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_p6_;
}
nxsl_h0_p6_: { /* original PC 6 */
nxsl_tag_[7] = 3;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h0_p7_;
}
nxsl_h0_p7_: { /* original PC 7 */
nxsl_tag_[7] = 3;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h0_p8_;
}
nxsl_h0_p8_: { /* original PC 8 */
nxsl_b_[6] = 1;
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h0_p9_;
}
nxsl_h0_p9_: { /* original PC 9 */
nxsl_b_[7] = nxsl_b_[6];
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h0_p10_;
}
nxsl_h0_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L10;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h0_p11_;
}
nxsl_h0_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h0_p12_;
}
nxsl_h0_p12_: { /* original PC 12 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h0_p13_;
}
nxsl_h0_p13_: { /* original PC 13 */
NX_TICK();
if (nxsl_b_[8]) {
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
NX_EXIT(13, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h0_p0_;
}
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
goto L14;
}
}
nxsl_h0_generic_:;
#endif

goto L0;
L0: obs->resume=0; obs->status=1; return;
L1: obs->resume=1; obs->status=1; return;
L2: obs->resume=2; obs->status=1; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=1; return;
L6: obs->resume=6; obs->status=1; return;
L7: obs->resume=7; obs->status=1; return;
L8: obs->resume=8; obs->status=1; return;
L9: obs->resume=9; obs->status=1; return;
L10: obs->resume=10; obs->status=1; return;
L11: obs->resume=11; obs->status=1; return;
L12: obs->resume=12; obs->status=1; return;
L13: obs->resume=13; obs->status=1; return;
L14: obs->resume=14; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_605_entries, nx_605_edges, nx_605_fallbacks, nx_605_ops, nx_605_vmexits, nx_605_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_605_retired[15];
static BENDER_THREAD_LOCAL uint8_t nx_605_retired_overflow[15];
#endif
static const uint32_t nx_605_words[] = {198691,854046,1577,67103,1576,67104,395035,460570,1577,395035,16908806,16974597,198691,4294117405,515};
static const BenderNativeConstant nx_605_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_605_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_605(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_605_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_605_edges += nxl_edges_; nx_605_fallbacks += nxl_fallbacks_; nx_605_ops += nxl_ops_; nx_605_vmexits += nxl_vmexits_; nx_605_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_605_retired[K] == UINT64_MAX) nx_605_retired_overflow[K] = 1; else nx_605_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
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
case 11: goto L11;
case 12: goto L12;
case 13: goto L13;
case 14: goto L14;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L14;
}
L2:;
NX_TICK();
s[6] = bender_wrap_true(); NX_RETIRE(2);
L3:;
NX_TICK();
if (bender_checktype(s[6], BENDER_NIL)) {
goto L4;
}
L4:;
NX_TICK();
s[6] = bender_wrap_nil(); NX_RETIRE(4);
L5:;
NX_TICK();
if (!bender_checktype(s[6], BENDER_NIL)) {
goto L6;
}
L6:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(6);
L7:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(7);
L8:;
NX_TICK();
s[6] = bender_wrap_true(); NX_RETIRE(8);
L9:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(9);
L10:;
NX_TICK();
NX_NUM(2,10);
NX_NUM(1,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L11:;
NX_TICK();
NX_NUM(3,11);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L12:;
NX_TICK();
NX_NUM(3,12);
NX_NUM(0,12);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L13:;
NX_TICK();
if (bender_truthy(s[8])) {
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(13,BENDER_NATIVE_INTERRUPT);
goto L0;
}
L14:;
NX_BOUNDARY(14);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_605_code = {nx_605,nx_605_words,nx_605_constants,nx_605_mask,15,9,2,2,2,0,0,1};

extern void backend_c_6(BenderNativeBackendState *);
extern void backend_llvm_6(BenderNativeBackendState *);
extern void backend_arm_6(BenderNativeBackendState *);
static void reference_6(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[5] = {0};
int nxsl_b_[5] = {0};
int nxsl_tag_[5] = {0};
int nxsl_dirty_[5] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
goto nxsl_h0_p0_;
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L3;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

goto L0;
L0: obs->resume=0; obs->status=1; return;
L1: obs->resume=1; obs->status=1; return;
L2: obs->resume=2; obs->status=1; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_606_entries, nx_606_edges, nx_606_fallbacks, nx_606_ops, nx_606_vmexits, nx_606_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_606_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_606_retired_overflow[6];
#endif
static const uint32_t nx_606_words[] = {197667,263198,16908806,16974597,4294966300,515};
static const BenderNativeConstant nx_606_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_606_mask[] = {0x000000000000003f};
static BenderNativeStep nx_606(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_606_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_606_edges += nxl_edges_; nx_606_fallbacks += nxl_fallbacks_; nx_606_ops += nxl_ops_; nx_606_vmexits += nxl_vmexits_; nx_606_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_606_retired[K] == UINT64_MAX) nx_606_retired_overflow[K] = 1; else nx_606_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
case 2: goto L2;
case 3: goto L3;
case 4: goto L4;
case 5: goto L5;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
L5:;
NX_BOUNDARY(5);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_606_code = {nx_606,nx_606_words,nx_606_constants,nx_606_mask,6,5,2,2,2,0,0,1};

extern void backend_c_7(BenderNativeBackendState *);
extern void backend_llvm_7(BenderNativeBackendState *);
extern void backend_arm_7(BenderNativeBackendState *);
static void reference_7(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[5] = {0};
int nxsl_b_[5] = {0};
int nxsl_tag_[5] = {0};
int nxsl_dirty_[5] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
goto nxsl_h0_p0_;
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L3;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

goto L0;
L0: obs->resume=0; obs->status=1; return;
L1: obs->resume=1; obs->status=1; return;
L2: obs->resume=2; obs->status=1; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_607_entries, nx_607_edges, nx_607_fallbacks, nx_607_ops, nx_607_vmexits, nx_607_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_607_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_607_retired_overflow[6];
#endif
static const uint32_t nx_607_words[] = {197667,263198,16908808,16974597,4294966300,515};
static const BenderNativeConstant nx_607_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_607_mask[] = {0x000000000000003f};
static BenderNativeStep nx_607(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_607_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_607_edges += nxl_edges_; nx_607_fallbacks += nxl_fallbacks_; nx_607_ops += nxl_ops_; nx_607_vmexits += nxl_vmexits_; nx_607_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_607_retired[K] == UINT64_MAX) nx_607_retired_overflow[K] = 1; else nx_607_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
case 2: goto L2;
case 3: goto L3;
case 4: goto L4;
case 5: goto L5;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
L5:;
NX_BOUNDARY(5);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_607_code = {nx_607,nx_607_words,nx_607_constants,nx_607_mask,6,5,2,2,2,0,0,1};

extern void backend_c_8(BenderNativeBackendState *);
extern void backend_llvm_8(BenderNativeBackendState *);
extern void backend_arm_8(BenderNativeBackendState *);
static void reference_8(Bender *s, BenderNativeBackendState *obs) {
#define NX_TICK() (obs->ticks++)
#define NX_EDGE() (obs->edges++)
#define NX_RETIRE(pc) (obs->retired[pc]++)
#define NX_FALLBACK() ((void)0)
#define NX_EXIT(pc,why) do { obs->resume=(pc); obs->status=BENDER_NATIVE_BACKEND_INTERRUPT; return; } while(0)
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[5] = {0};
int nxsl_b_[5] = {0};
int nxsl_tag_[5] = {0};
int nxsl_dirty_[5] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
goto nxsl_h0_p0_;
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
goto L3;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

goto L0;
L0: obs->resume=0; obs->status=1; return;
L1: obs->resume=1; obs->status=1; return;
L2: obs->resume=2; obs->status=1; return;
L3: obs->resume=3; obs->status=1; return;
L4: obs->resume=4; obs->status=1; return;
L5: obs->resume=5; obs->status=0; return;
#undef NX_TICK
#undef NX_EDGE
#undef NX_RETIRE
#undef NX_FALLBACK
#undef NX_EXIT
}
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_608_entries, nx_608_edges, nx_608_fallbacks, nx_608_ops, nx_608_vmexits, nx_608_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_608_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_608_retired_overflow[6];
#endif
static const uint32_t nx_608_words[] = {197667,263198,16908810,16974597,4294966300,515};
static const BenderNativeConstant nx_608_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_608_mask[] = {0x000000000000003f};
static BenderNativeStep nx_608(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_608_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_608_edges += nxl_edges_; nx_608_fallbacks += nxl_fallbacks_; nx_608_ops += nxl_ops_; nx_608_vmexits += nxl_vmexits_; nx_608_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_608_retired[K] == UINT64_MAX) nx_608_retired_overflow[K] = 1; else nx_608_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
case 2: goto L2;
case 3: goto L3;
case 4: goto L4;
case 5: goto L5;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
L5:;
NX_BOUNDARY(5);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_608_code = {nx_608,nx_608_words,nx_608_constants,nx_608_mask,6,5,2,2,2,0,0,1};

static const int heads[]={2,3,3,3,0,0,0,0,0};
static const int latches[]={12,15,14,12,9,13,4,4,4};
static const BenderNativeCode *generic[]={
&nx_600_code,
&nx_601_code,
&nx_602_code,
&nx_603_code,
&nx_604_code,
&nx_605_code,
&nx_606_code,
&nx_607_code,
&nx_608_code,
};
static void (*const references[])(Bender *,BenderNativeBackendState *)={
reference_0,
reference_1,
reference_2,
reference_3,
reference_4,
reference_5,
reference_6,
reference_7,
reference_8,
};
static BenderNativeBackendRegion const regions[][3]={
{backend_c_0,backend_llvm_0,backend_arm_0},
{backend_c_1,backend_llvm_1,backend_arm_1},
{backend_c_2,backend_llvm_2,backend_arm_2},
{backend_c_3,backend_llvm_3,backend_arm_3},
{backend_c_4,backend_llvm_4,backend_arm_4},
{backend_c_5,backend_llvm_5,backend_arm_5},
{backend_c_6,backend_llvm_6,backend_arm_6},
{backend_c_7,backend_llvm_7,backend_arm_7},
{backend_c_8,backend_llvm_8,backend_arm_8},
};

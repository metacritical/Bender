/* AI-authored generated offline C backend; original bytecode PCs. */
#include "native-backend-state.h"
#include <float.h>
#include <math.h>
#if FLT_EVAL_METHOD != 0
#error offline native backend requires binary64 evaluation
#endif
#ifdef __FAST_MATH__
#error offline native backend forbids fast math
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__clang__)
#pragma clang fp reassociate(off)
#endif
void backend_c_4(BenderNativeBackendState *s) {
goto nb_p0;
nb_p0: { /* original PC 0 */
s->b[8] = s->n[3] < s->n[0];
s->tag[8] = 2;
s->dirty[8] = 1;
s->ticks++;
s->retired[0]++;
goto nb_p1;
}
nb_p1: { /* original PC 1 */
s->ticks++;
if (!(s->b[8])) {
s->retired[1]++;
s->resume = 10;
s->status = 0;
return;
}
s->retired[1]++;
goto nb_p2;
}
nb_p2: { /* original PC 2 */
s->n[6] = s->n[1];
s->tag[6] = 1;
s->dirty[6] = 1;
s->ticks++;
s->retired[2]++;
goto nb_p3;
}
nb_p3: { /* original PC 3 */
s->n[7] = s->n[6];
s->tag[7] = 1;
s->dirty[7] = 1;
s->ticks++;
s->retired[3]++;
goto nb_p4;
}
nb_p4: { /* original PC 4 */
s->n[7] = s->n[7];
s->tag[7] = 1;
s->dirty[7] = 1;
s->ticks++;
s->retired[4]++;
goto nb_p5;
}
nb_p5: { /* original PC 5 */
s->n[7] = s->n[7];
s->tag[7] = 1;
s->dirty[7] = 1;
s->ticks++;
s->retired[5]++;
goto nb_p6;
}
nb_p6: { /* original PC 6 */
double result = s->n[3] * s->n[7];
if (!isfinite(result)) {
s->resume = 6;
s->status = 1;
return;
}
s->n[5] = result;
s->tag[5] = 1;
s->dirty[5] = 1;
s->ticks++;
s->retired[6]++;
goto nb_p7;
}
nb_p7: { /* original PC 7 */
double result = s->n[2] + s->n[5];
if (!isfinite(result)) {
s->resume = 7;
s->status = 1;
return;
}
s->n[2] = result;
s->tag[2] = 1;
s->dirty[2] = 1;
s->ticks++;
s->retired[7]++;
goto nb_p8;
}
nb_p8: { /* original PC 8 */
double result = s->n[3] + (double)(1);
if (!isfinite(result)) {
s->resume = 8;
s->status = 1;
return;
}
s->n[3] = result;
s->tag[3] = 1;
s->dirty[3] = 1;
s->ticks++;
s->retired[8]++;
goto nb_p9;
}
nb_p9: { /* original PC 9 */
s->ticks++;
s->edges++;
if (bender_native_poll(1)) {
s->resume = 9;
s->status = 2;
return;
}
s->retired[9]++;
goto nb_p0;
}
}

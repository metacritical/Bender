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
void backend_c_1(BenderNativeBackendState *s) {
goto nb_p3;
nb_p3: { /* original PC 3 */
s->b[5] = s->n[3] < s->n[0];
s->tag[5] = 2;
s->dirty[5] = 1;
s->ticks++;
s->retired[3]++;
goto nb_p4;
}
nb_p4: { /* original PC 4 */
s->ticks++;
if (!(s->b[5])) {
s->retired[4]++;
s->resume = 16;
s->status = 0;
return;
}
s->retired[4]++;
goto nb_p5;
}
nb_p5: { /* original PC 5 */
s->b[6] = s->n[3] < (double)(3);
s->tag[6] = 2;
s->dirty[6] = 1;
s->ticks++;
s->retired[5]++;
goto nb_p6;
}
nb_p6: { /* original PC 6 */
s->ticks++;
if (!(s->b[6])) {
s->retired[6]++;
goto nb_p11;
}
s->retired[6]++;
goto nb_p7;
}
nb_p7: { /* original PC 7 */
double result = s->n[3] * s->n[1];
if (!isfinite(result)) {
s->resume = 7;
s->status = 1;
return;
}
s->n[7] = result;
s->tag[7] = 1;
s->dirty[7] = 1;
s->ticks++;
s->retired[7]++;
goto nb_p8;
}
nb_p8: { /* original PC 8 */
double result = s->n[4] + s->n[7];
if (!isfinite(result)) {
s->resume = 8;
s->status = 1;
return;
}
s->n[4] = result;
s->tag[4] = 1;
s->dirty[4] = 1;
s->ticks++;
s->retired[8]++;
goto nb_p9;
}
nb_p9: { /* original PC 9 */
double result = s->n[2] + s->n[3];
if (!isfinite(result)) {
s->resume = 9;
s->status = 1;
return;
}
s->n[2] = result;
s->tag[2] = 1;
s->dirty[2] = 1;
s->ticks++;
s->retired[9]++;
goto nb_p10;
}
nb_p10: { /* original PC 10 */
s->ticks++;
s->retired[10]++;
goto nb_p14;
}
nb_p11: { /* original PC 11 */
double result = s->n[3] * s->n[1];
if (!isfinite(result)) {
s->resume = 11;
s->status = 1;
return;
}
s->n[7] = result;
s->tag[7] = 1;
s->dirty[7] = 1;
s->ticks++;
s->retired[11]++;
goto nb_p12;
}
nb_p12: { /* original PC 12 */
double result = s->n[4] - s->n[7];
if (!isfinite(result)) {
s->resume = 12;
s->status = 1;
return;
}
s->n[4] = result;
s->tag[4] = 1;
s->dirty[4] = 1;
s->ticks++;
s->retired[12]++;
goto nb_p13;
}
nb_p13: { /* original PC 13 */
double result = s->n[2] - s->n[3];
if (!isfinite(result)) {
s->resume = 13;
s->status = 1;
return;
}
s->n[2] = result;
s->tag[2] = 1;
s->dirty[2] = 1;
s->ticks++;
s->retired[13]++;
goto nb_p14;
}
nb_p14: { /* original PC 14 */
double result = s->n[3] + (double)(1);
if (!isfinite(result)) {
s->resume = 14;
s->status = 1;
return;
}
s->n[3] = result;
s->tag[3] = 1;
s->dirty[3] = 1;
s->ticks++;
s->retired[14]++;
goto nb_p15;
}
nb_p15: { /* original PC 15 */
s->ticks++;
s->edges++;
if (bender_native_poll(1)) {
s->resume = 15;
s->status = 2;
return;
}
s->retired[15]++;
goto nb_p3;
}
}

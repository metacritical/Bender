/* AI-authored fixed-size numeric vectors. Payloads contain no GC references. */
#ifndef BENDER_TVEC_H
#define BENDER_TVEC_H
void bender_number_to_string_b(BenderBuffer *buffer, double x);
void bender_lib_tvec(BenderTable *env);
int bender_tvec_check(Bender x);
int bender_tvec_fast_get(Bender x, Bender key, Bender *out);
int bender_tvec_fast_put(Bender x, Bender key, Bender value);
int bender_tvec_fast_length(Bender x, Bender *out);
int64_t bender_tvec_length(Bender x);
void bender_tvec_start(BenderBuffer *buffer, Bender x);
void bender_tvec_element(BenderBuffer *buffer, Bender x, int64_t i);
Bender bender_tvec_borrow(void *data, int64_t length, int f64, int foreign_nan);
void bender_tvec_unborrow(Bender x);
Bender bender_tvec_new_raw_f32(int64_t count, void **data);
int bender_tvec_raw(Bender x, void **data, int64_t *length, int *f64, int *foreign_nan);
#endif

/* AI-authored implementation interface; not part of the C/VM ABI. */
#ifndef BENDER_LINALG_ANE_MODEL_H
#define BENDER_LINALG_ANE_MODEL_H

#import "linalg_ane.h"
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>

BenderANEStatus bender_ane_fail(BenderANEError *error, BenderANEStatus status, const char *message);
BenderANEStatus bender_ane_detail(BenderANEError *error, BenderANEStatus status,
                                  const char *where, NSString *detail);
/* Enter returns with the mutex held only on success. Following functions
 * require the lock and an enclosing autorelease pool. */
BenderANEStatus bender_ane_enter(BenderANEError *error);
void bender_ane_leave(void);
BenderANEStatus bender_ane_probe(BenderANEError *error);
BenderANEInfo bender_ane_snapshot(void);
id bender_ane_model(size_t rows, size_t inner, size_t columns, BenderANEError *error);
BenderANEStatus bender_ane_evaluate(id model, IOSurfaceRef a, IOSurfaceRef b, IOSurfaceRef out,
                                   BenderANEError *error);
void bender_ane_complete(void);

#endif

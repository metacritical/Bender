/* AI-authored synchronous f32 IOSurface staging for the private ANE prototype. */
#import "linalg_ane_model.h"
#include <math.h>
#include <string.h>

static size_t ane_pad(size_t dim) { return dim < 128 ? 128 : (dim + 31) & ~(size_t)31; }

static bool ane_fits(const float *data, size_t length) {
    for (size_t i = 0; i < length; ++i)
        if (!isfinite(data[i]) || fabsf(data[i]) > 65504.0f) return false;
    return true;
}

static IOSurfaceRef ane_surface(size_t bytes) CF_RETURNS_RETAINED {
    return IOSurfaceCreate((__bridge CFDictionaryRef)@{
        (__bridge NSString *)kIOSurfaceWidth: @(bytes),
        (__bridge NSString *)kIOSurfaceHeight: @1,
        (__bridge NSString *)kIOSurfaceBytesPerElement: @1,
        (__bridge NSString *)kIOSurfaceBytesPerRow: @(bytes),
        (__bridge NSString *)kIOSurfaceAllocSize: @(bytes)
    });
}

static bool ane_write(IOSurfaceRef surface, const float *src, size_t rows, size_t cols,
                      size_t padded_rows, size_t stride) {
    if (IOSurfaceLock(surface, 0, NULL) != kIOReturnSuccess) return false;
    size_t bytes = padded_rows * stride * sizeof(float);
    float *dst = IOSurfaceGetBaseAddress(surface);
    bool valid = dst && IOSurfaceGetAllocSize(surface) >= bytes;
    if (valid) {
        if (src) {
            memset(dst, 0, bytes);
            for (size_t row = 0; row < rows; ++row)
                memcpy(dst + row * stride, src + row * cols, cols * sizeof(float));
        } else {
            /* Fail readback when logical output was not overwritten. */
            for (size_t i = 0; i < padded_rows * stride; ++i) dst[i] = NAN;
        }
    }
    return IOSurfaceUnlock(surface, 0, NULL) == kIOReturnSuccess && valid;
}

static BenderANEStatus ane_read(IOSurfaceRef surface, float *dst, size_t rows, size_t cols,
                                size_t padded_rows, size_t stride, BenderANEError *error) {
    if (IOSurfaceLock(surface, kIOSurfaceLockReadOnly, NULL) != kIOReturnSuccess)
        return bender_ane_fail(error, BENDER_ANE_SURFACE, "could not lock private ANE output surface");
    const float *src = IOSurfaceGetBaseAddress(surface);
    bool accessible = src && IOSurfaceGetAllocSize(surface) >= padded_rows * stride * sizeof(float);
    bool valid = accessible;
    if (valid)
        for (size_t row = 0; row < rows && valid; ++row) valid = ane_fits(src + row * stride, cols);
    if (valid)
        for (size_t row = 0; row < rows; ++row)
            memcpy(dst + row * cols, src + row * stride, cols * sizeof(float));
    if (IOSurfaceUnlock(surface, kIOSurfaceLockReadOnly, NULL) != kIOReturnSuccess || !accessible)
        return bender_ane_fail(error, BENDER_ANE_SURFACE, "could not access private ANE output surface");
    if (!valid)
        return bender_ane_fail(error, BENDER_ANE_OUTPUT, "private ANE output was unwritten, nonfinite, or outside fp16 range");
    return BENDER_ANE_OK;
}

BenderANEStatus bender_ane_info(BenderANEInfo *info, BenderANEError *error) {
    BenderANEError local = {0};
    if (!error) error = &local;
    *error = (BenderANEError){0};
    if (!info) return bender_ane_fail(error, BENDER_ANE_ARGUMENT, "missing private ANE status destination");
    *info = (BenderANEInfo){0};
    if (bender_ane_enter(error) != BENDER_ANE_OK) return error->status;
    @try {
        @autoreleasepool {
            (void)bender_ane_probe(error);
            *info = bender_ane_snapshot();
        }
    } @catch (NSException *exception) {
        (void)exception;
        bender_ane_fail(error, BENDER_ANE_EXCEPTION, "private ANE metadata probe raised an Objective-C exception");
    } @finally {
        bender_ane_leave();
    }
    return error->status;
}

BenderANEStatus bender_ane_matmul(const float *a, size_t a_count, const float *b, size_t b_count,
                                 float *out, size_t out_count, size_t rows, size_t inner,
                                 size_t columns, BenderANEError *error) {
    BenderANEError local = {0};
    if (!error) error = &local;
    *error = (BenderANEError){0};
    /* Bounds precede every product. Padded dimensions never exceed 2048;
     * largest surface is 16 MiB and cannot overflow size_t on Apple ARM64. */
    if (!rows || rows > BENDER_ANE_DIM_MAX || !inner || inner > BENDER_ANE_DIM_MAX ||
        !columns || columns > BENDER_ANE_DIM_MAX)
        return bender_ane_fail(error, BENDER_ANE_ARGUMENT, "ANE matmul dimensions must be in [1, 2048]");
    if (!a || !b || !out || a_count != rows * inner || b_count != inner * columns || out_count != rows * columns)
        return bender_ane_fail(error, BENDER_ANE_ARGUMENT, "ANE matmul needs nonnull buffers and exact element counts");
    if (!ane_fits(a, a_count) || !ane_fits(b, b_count))
        return bender_ane_fail(error, BENDER_ANE_ARGUMENT, "ANE matmul inputs must be finite and within fp16 range");
    if (bender_ane_enter(error) != BENDER_ANE_OK) return error->status;
    IOSurfaceRef x = NULL, y = NULL, z = NULL;
    @try {
        @autoreleasepool {
            if (bender_ane_probe(error) != BENDER_ANE_OK) return error->status;
            size_t m = ane_pad(rows), k = ane_pad(inner), n = ane_pad(columns);
            id model = bender_ane_model(m, k, n, error);
            if (!model) return error->status;
            x = ane_surface(m * k * sizeof(float));
            y = ane_surface(k * n * sizeof(float));
            z = ane_surface(m * n * sizeof(float));
            if (!x || !y || !z || !ane_write(x, a, rows, inner, m, k) ||
                !ane_write(y, b, inner, columns, k, n) || !ane_write(z, NULL, 0, 0, m, n))
                return bender_ane_fail(error, BENDER_ANE_SURFACE, "could not allocate or initialize private ANE IOSurfaces");
            if (bender_ane_evaluate(model, x, y, z, error) != BENDER_ANE_OK) return error->status;
            if (ane_read(z, out, rows, columns, m, n, error) == BENDER_ANE_OK) bender_ane_complete();
        }
    } @catch (NSException *exception) {
        (void)exception;
        bender_ane_fail(error, BENDER_ANE_EXCEPTION, "private ANE matmul raised an Objective-C exception");
    } @finally {
        if (x) CFRelease(x);
        if (y) CFRelease(y);
        if (z) CFRelease(z);
        bender_ane_leave();
    }
    return error->status;
}

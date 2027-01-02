/* AI-authored MPSGraph nodes for the fixed-shape f32 training plan.
 * The caller validates dimensions, IDs and nonempty loss masks. */
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>
#include <math.h>

static MPSGraphTensor *training_mps_embed(MPSGraph *g, MPSGraphTensor *token,
        MPSGraphTensor *position, MPSGraphTensor *ids,
        NSUInteger batch, NSUInteger time, NSUInteger width) {
    ids = [g reshapeTensor:ids withShape:@[@(batch * time)] name:nil];
    MPSGraphTensor *words = [g gatherWithUpdatesTensor:token indicesTensor:ids
        axis:0 batchDimensions:0 name:nil];
    words = [g reshapeTensor:words withShape:@[@(batch), @(time), @(width)] name:nil];
    MPSGraphTensor *positions = [g sliceTensor:position dimension:0 start:0 length:time name:nil];
    return [g additionWithPrimaryTensor:words secondaryTensor:positions name:nil];
}

static MPSGraphTensor *training_mps_split_head(MPSGraph *g, MPSGraphTensor *x,
        NSUInteger batch, NSUInteger time, NSUInteger heads, NSUInteger width, NSUInteger part) {
    NSUInteger packed_width = heads * width;
    MPSGraphTensor *slice = [g sliceTensor:x dimension:2 start:part * packed_width
        length:packed_width name:nil];
    MPSGraphTensor *shape = [g reshapeTensor:slice
        withShape:@[@(batch), @(time), @(heads), @(width)] name:nil];
    return [g transposeTensor:shape dimension:1 withDimension:2 name:nil];
}

static MPSGraphTensor *training_mps_merge_heads(MPSGraph *g, MPSGraphTensor *x,
        NSUInteger batch, NSUInteger time, NSUInteger heads, NSUInteger width) {
    MPSGraphTensor *ordered = [g transposeTensor:x dimension:1 withDimension:2 name:nil];
    return [g reshapeTensor:ordered withShape:@[@(batch), @(time), @(heads * width)] name:nil];
}

static MPSGraphTensor *training_mps_select(MPSGraph *g, MPSGraphTensor *predicate,
        MPSGraphTensor *yes, MPSGraphTensor *no) {
    return [g selectWithPredicateTensor:predicate truePredicateTensor:yes falsePredicateTensor:no name:nil];
}

static MPSGraphTensor *training_mps_attention_mask(MPSGraph *g, MPSGraphTensor *valid,
        NSUInteger batch, NSUInteger time) {
    MPSGraphTensor *mask = [g castTensor:valid toType:MPSDataTypeBool name:nil];
    return [g reshapeTensor:mask withShape:@[@(batch), metal_int(1), @(time), metal_int(1)] name:nil];
}

// q and k have already been zeroed at invalid positions.
static MPSGraphTensor *training_mps_attention_probs(MPSGraph *g, MPSGraphTensor *q,
        MPSGraphTensor *k, MPSGraphTensor *query, MPSGraphTensor *scale, MPSGraphTensor *zero,
        NSUInteger time) API_AVAILABLE(macos(12.3)) {
    MPSGraphTensor *neg_inf = [g constantWithScalar:-INFINITY dataType:MPSDataTypeFloat32];
    MPSGraphTensor *key = [g transposeTensor:query dimension:2 withDimension:3 name:nil];
    MPSGraphTensor *row = [g coordinateAlongAxis:0 withShape:@[@(time), metal_int(1)] name:nil];
    MPSGraphTensor *col = [g coordinateAlongAxis:1 withShape:@[metal_int(1), @(time)] name:nil];
    MPSGraphTensor *causal = [g lessThanOrEqualToWithPrimaryTensor:col secondaryTensor:row name:nil];
    MPSGraphTensor *allowed = [g logicalANDWithPrimaryTensor:key secondaryTensor:causal name:nil];
    MPSGraphTensor *kt = [g transposeTensor:k dimension:2 withDimension:3 name:nil];
    MPSGraphTensor *dot = [g matrixMultiplicationWithPrimaryTensor:q secondaryTensor:kt name:nil];
    MPSGraphTensor *scores = [g multiplicationWithPrimaryTensor:dot secondaryTensor:scale name:nil];
    scores = training_mps_select(g, allowed, scores, neg_inf);
    // A valid query can attend to itself; do not softmax an all-negative-infinity row.
    scores = training_mps_select(g, query, scores, zero);
    MPSGraphTensor *prob = [g softMaxWithTensor:scores axis:3 name:nil];
    return training_mps_select(g, query, prob, zero);
}

static MPSGraphTensor *training_mps_attention(MPSGraph *g, MPSGraphTensor *q,
        MPSGraphTensor *k, MPSGraphTensor *v, MPSGraphTensor *valid,
        NSUInteger batch, NSUInteger time, NSUInteger width) API_AVAILABLE(macos(12.3)) {
    MPSGraphTensor *zero = [g constantWithScalar:0 dataType:MPSDataTypeFloat32];
    MPSGraphTensor *scale = [g constantWithScalar:1.0 / sqrt((double)width) dataType:MPSDataTypeFloat32];
    MPSGraphTensor *mask = training_mps_attention_mask(g, valid, batch, time);
    // A zero multiply would not suppress NaNs from invalid positions.
    q = training_mps_select(g, mask, q, zero);
    k = training_mps_select(g, mask, k, zero);
    v = training_mps_select(g, mask, v, zero);
    MPSGraphTensor *prob = training_mps_attention_probs(g, q, k, mask, scale, zero, time);
    return [g matrixMultiplicationWithPrimaryTensor:prob secondaryTensor:v name:nil];
}

// MPSGraph's automatic select gradient does not preserve the validity predicate.
static void training_mps_attention_vjp(MPSGraph *g, MPSGraphTensor *q, MPSGraphTensor *k,
        MPSGraphTensor *v, MPSGraphTensor *valid, MPSGraphTensor *cotangent,
        NSUInteger batch, NSUInteger time, NSUInteger width, MPSGraphTensor *__strong *dq,
        MPSGraphTensor *__strong *dk, MPSGraphTensor *__strong *dv) API_AVAILABLE(macos(12.3)) {
    MPSGraphTensor *zero = [g constantWithScalar:0 dataType:MPSDataTypeFloat32];
    MPSGraphTensor *scale = [g constantWithScalar:1.0 / sqrt((double)width) dataType:MPSDataTypeFloat32];
    MPSGraphTensor *mask = training_mps_attention_mask(g, valid, batch, time);
    q = training_mps_select(g, mask, q, zero);
    k = training_mps_select(g, mask, k, zero);
    v = training_mps_select(g, mask, v, zero);
    cotangent = training_mps_select(g, mask, cotangent, zero);
    MPSGraphTensor *prob = training_mps_attention_probs(g, q, k, mask, scale, zero, time);
    MPSGraphTensor *vt = [g transposeTensor:v dimension:2 withDimension:3 name:nil];
    MPSGraphTensor *dp = [g matrixMultiplicationWithPrimaryTensor:cotangent secondaryTensor:vt name:nil];
    MPSGraphTensor *weighted = [g multiplicationWithPrimaryTensor:prob secondaryTensor:dp name:nil];
    MPSGraphTensor *row_sum = [g reductionSumWithTensor:weighted axis:3 name:nil];
    MPSGraphTensor *centered = [g subtractionWithPrimaryTensor:dp secondaryTensor:row_sum name:nil];
    MPSGraphTensor *ds = [g multiplicationWithPrimaryTensor:prob secondaryTensor:centered name:nil];
    ds = [g multiplicationWithPrimaryTensor:ds secondaryTensor:scale name:nil];
    MPSGraphTensor *dst = [g transposeTensor:ds dimension:2 withDimension:3 name:nil];
    MPSGraphTensor *pt = [g transposeTensor:prob dimension:2 withDimension:3 name:nil];
    *dq = training_mps_select(g, mask,
        [g matrixMultiplicationWithPrimaryTensor:ds secondaryTensor:k name:nil], zero);
    *dk = training_mps_select(g, mask,
        [g matrixMultiplicationWithPrimaryTensor:dst secondaryTensor:q name:nil], zero);
    *dv = training_mps_select(g, mask,
        [g matrixMultiplicationWithPrimaryTensor:pt secondaryTensor:cotangent name:nil], zero);
}

static MPSGraphTensor *training_mps_cross_entropy(MPSGraph *g, MPSGraphTensor *logits,
        MPSGraphTensor *targets, MPSGraphTensor *valid, NSUInteger batch, NSUInteger time,
        NSUInteger vocab, MPSGraphTensor *__strong *logits_cotangent) API_AVAILABLE(macos(12.3)) {
    MPSGraphTensor *zero = [g constantWithScalar:0 dataType:MPSDataTypeFloat32];
    MPSGraphTensor *mask = [g castTensor:valid toType:MPSDataTypeBool name:nil];
    MPSGraphTensor *active = [g reshapeTensor:mask withShape:@[@(batch), @(time), metal_int(1)] name:nil];
    MPSGraphTensor *safe = training_mps_select(g, active, logits, zero);
    MPSGraphTensor *peak = [g reductionMaximumWithTensor:safe axis:2 name:nil];
    MPSGraphTensor *shift = [g subtractionWithPrimaryTensor:safe secondaryTensor:peak name:nil];
    MPSGraphTensor *exps = [g exponentWithTensor:shift name:nil];
    MPSGraphTensor *sumexp = [g reductionSumWithTensor:exps axis:2 name:nil];

    // Compare rather than index so arbitrary masked targets never reach a gather.
    MPSGraphTensor *ids = [g reshapeTensor:targets withShape:@[@(batch), @(time), metal_int(1)] name:nil];
    MPSGraphTensor *classes = [g coordinateAlongAxis:2 withShape:@[metal_int(1), metal_int(1), @(vocab)] name:nil];
    MPSGraphTensor *chosen = [g equalWithPrimaryTensor:ids secondaryTensor:classes name:nil];
    chosen = [g logicalANDWithPrimaryTensor:active secondaryTensor:chosen name:nil];
    MPSGraphTensor *target = [g reductionSumWithTensor:training_mps_select(g, chosen, shift, zero) axis:2 name:nil];
    MPSGraphTensor *logsum = [g logarithmWithTensor:sumexp name:nil];
    MPSGraphTensor *nll = [g subtractionWithPrimaryTensor:logsum secondaryTensor:target name:nil];
    MPSGraphTensor *count = [g reductionSumWithTensor:[g castTensor:active toType:MPSDataTypeFloat32 name:nil]
        axes:@[metal_int(0), metal_int(1)] name:nil];
    if (logits_cotangent) {
        MPSGraphTensor *p = [g divisionWithPrimaryTensor:exps secondaryTensor:sumexp name:nil];
        MPSGraphTensor *onehot = [g castTensor:chosen toType:MPSDataTypeFloat32 name:nil];
        MPSGraphTensor *delta = [g subtractionWithPrimaryTensor:p secondaryTensor:onehot name:nil];
        delta = training_mps_select(g, active, delta, zero);
        *logits_cotangent = [g divisionWithPrimaryTensor:delta secondaryTensor:count name:nil];
    }
    MPSGraphTensor *scaled = [g divisionWithPrimaryTensor:training_mps_select(g, active, nll, zero)
        secondaryTensor:count name:nil];
    MPSGraphTensor *mean = [g reductionSumWithTensor:scaled axes:@[metal_int(0), metal_int(1)] name:nil];
    // MPSGraph AD seeds a one-element tensor, not a rank-zero tensor.
    return [g reshapeTensor:mean withShape:@[metal_int(1)] name:nil];
}

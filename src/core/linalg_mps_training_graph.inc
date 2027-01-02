/* AI-authored typed MPSGraph lowering and resident execution. */
#include "linalg_mps_training.h"
#include <float.h>
#include "linalg_mps_training_validate.inc"

struct BenderMlGraph {
    void *executable;
    unsigned feeds, targets, outputs;
    BenderMlNode feed[ML_GRAPH_MAX_BINDINGS], target[ML_GRAPH_MAX_BINDINGS];
    unsigned feed_slots[ML_GRAPH_MAX_BINDINGS], target_slots[ML_GRAPH_MAX_BINDINGS];
    unsigned output_slots[ML_GRAPH_MAX_BINDINGS];
    unsigned batch_checks;
    struct { unsigned first, mask; uint32_t classes; } batch[ML_GRAPH_MAX_NODES];
};

static MPSShape *ml_graph_shape(const BenderMlNode *n) {
    if (!n->rank) return @[metal_int(1)];
    NSMutableArray *dims = [NSMutableArray arrayWithCapacity:n->rank];
    for (unsigned i = 0; i < n->rank; ++i) [dims addObject:@(n->shape[i])];
    return dims;
}

static MPSDataType ml_graph_dtype(const BenderMlNode *n) {
    return n->i32 ? MPSDataTypeInt32 : MPSDataTypeFloat32;
}

static MPSGraphTensor *ml_graph_constant(MPSGraph *g, double value) {
    return [g constantWithScalar:value dataType:MPSDataTypeFloat32];
}

static MPSGraphTensor *ml_graph_scale(MPSGraph *g, MPSGraphTensor *x, double v) {
    return [g multiplicationWithPrimaryTensor:x secondaryTensor:ml_graph_constant(g, v) name:nil];
}

#include "linalg_mps_training_vjp.inc"

static MPSGraphTensor *ml_graph_op(MPSGraph *g, const BenderMlNode *n,
                                 NSArray<MPSGraphTensor *> *all,
                                 NSMutableDictionary *gradients) {
    MPSGraphTensor *a = n->arity ? all[n->input[0]] : nil;
    MPSGraphTensor *b = n->arity > 1 ? all[n->input[1]] : nil;
    MPSGraphTensor *c = n->arity > 2 ? all[n->input[2]] : nil;
    MPSGraphTensor *d = n->arity > 3 ? all[n->input[3]] : nil;
    switch (n->op) {
        case ML_FEED:
            return [g placeholderWithShape:ml_graph_shape(n) dataType:ml_graph_dtype(n) name:nil];
        case ML_LINEAR:
            return [g matrixMultiplicationWithPrimaryTensor:a secondaryTensor:b name:nil];
        case ML_RMSNORM: {
            MPSGraphTensor *squares = [g squareWithTensor:a name:nil];
            MPSGraphTensor *mean = [g meanOfTensor:squares axes:@[@(n->rank - 1)] name:nil];
            MPSGraphTensor *var = [g additionWithPrimaryTensor:mean secondaryTensor:ml_graph_constant(g,n->attrs[0]) name:nil];
            return [g divisionWithPrimaryTensor:a secondaryTensor:[g squareRootWithTensor:var name:nil] name:nil];
        }
        case ML_RELU:
            return [g reLUWithTensor:a name:nil];
        case ML_ADD:
            return [g additionWithPrimaryTensor:a secondaryTensor:b name:nil];
        case ML_EMBED:
            return training_mps_embed(g, a, b, c, n->shape[0], n->shape[1], n->shape[2]);
        case ML_SPLIT:
            return training_mps_split_head(g, a, n->shape[0], n->shape[2], n->shape[1], n->shape[3], (NSUInteger)n->attrs[2]);
        case ML_MERGE: {
            MPSShape *s = a.shape;
            return training_mps_merge_heads(g, a, n->shape[0], n->shape[1], s[1].unsignedIntegerValue, s[3].unsignedIntegerValue);
        }
        case ML_ATTENTION:
            return training_mps_attention(g, a, b, c, d, n->shape[0], n->shape[2], n->shape[3]);
        case ML_XENT: {
            MPSShape *s = a.shape;
            return training_mps_cross_entropy(g, a, b, c, s[0].unsignedIntegerValue,
                                               s[1].unsignedIntegerValue, s[2].unsignedIntegerValue, NULL);
        }
        case ML_GRAD:
            return gradients[@(n->input[0])][@(n->input[1])] ?: ml_vjp_zeros(g,b.shape);
        case ML_ADAM_M:
        case ML_ADAM_V: {
            if (n->op == ML_ADAM_V) b = [g squareWithTensor:b name:nil];
            return [g additionWithPrimaryTensor:ml_graph_scale(g,a,n->attrs[0])
                                secondaryTensor:ml_graph_scale(g,b,1-n->attrs[0]) name:nil];
        }
        case ML_ADAM_PARAM: return nil;
    }
    return nil;
}

static MPSGraphTensor *ml_graph_adam_param(MPSGraph *g, const BenderMlNode *n,
                                         NSArray<MPSGraphTensor *> *all) {
    MPSGraphTensor *p = all[n->input[0]], *m = all[n->input[1]], *v = all[n->input[2]];
    MPSGraphTensor *mh = [g divisionWithPrimaryTensor:m secondaryTensor:all[n->input[3]] name:nil];
    MPSGraphTensor *vh = [g divisionWithPrimaryTensor:v secondaryTensor:all[n->input[4]] name:nil];
    MPSGraphTensor *denom = [g additionWithPrimaryTensor:[g squareRootWithTensor:vh name:nil]
                                      secondaryTensor:ml_graph_constant(g,n->attrs[1]) name:nil];
    MPSGraphTensor *delta = [g divisionWithPrimaryTensor:ml_graph_scale(g,mh,n->attrs[0]) secondaryTensor:denom name:nil];
    return [g subtractionWithPrimaryTensor:p secondaryTensor:delta name:nil];
}

static MPSGraphTensor *ml_graph_lower(MPSGraph *g, const BenderMlNode *nodes,
                                    unsigned i, NSMutableArray<MPSGraphTensor *> *all,
                                    NSMutableDictionary *gradients) {
    const BenderMlNode *n = nodes + i;
    if (n->op == ML_ADAM_PARAM) return ml_graph_adam_param(g,n,all);
    if (n->op == ML_GRAD && !gradients[@(n->input[0])]) {
        NSDictionary *grad = ml_graph_vjp(g,nodes,n->input[0],all);
        if (!grad) return nil;
        gradients[@(n->input[0])] = grad;
    }
    return ml_graph_op(g,n,all,gradients);
}

void bender_ml_graph_destroy(BenderMlGraph *p) {
    if (p) {
        if (p->executable) CFRelease(p->executable);
        free(p);
    }
}

static MPSGraphExecutable *ml_graph_build(BenderMlGraph *p, const BenderMlNode *nodes, unsigned count,
    const uint32_t *output_ids, unsigned outputs, BenderMetalError *error) API_AVAILABLE(macos(13.0)) {
    MPSGraph *g = [MPSGraph new];
    g.options = MPSGraphOptionsNone;
    NSMutableArray<MPSGraphTensor *> *all = [NSMutableArray arrayWithCapacity:count];
    NSMutableDictionary *types = [NSMutableDictionary dictionary];
    NSMutableDictionary *gradients = [NSMutableDictionary dictionary];
    NSMutableArray *feeds = [NSMutableArray array], *targets = [NSMutableArray array];
    for (unsigned i = 0; i < count; ++i) {
        const BenderMlNode *n = nodes + i;
        MPSGraphTensor *t = ml_graph_lower(g,nodes,i,all,gradients);
        if (!t || ![t.shape isEqual:ml_graph_shape(n)] || t.dataType != ml_graph_dtype(n)) {
            if (error) snprintf(error->message, sizeof(error->message),
                "MPSGraph lowering disagrees with shape/dtype at node %u (op %u): got %s expected %s", i, (unsigned)n->op,
                t.shape.description.UTF8String ?: "nil", ml_graph_shape(n).description.UTF8String);
            return nil;
        }
        [all addObject:t];
        if (n->op == ML_FEED) {
            if (p->feeds == ML_GRAPH_MAX_BINDINGS) return nil;
            p->feed[p->feeds++] = *n;
            [feeds addObject:t];
            types[t] = [[MPSGraphShapedType alloc] initWithShape:ml_graph_shape(n) dataType:ml_graph_dtype(n)];
        }
    }
    unsigned slots[ML_GRAPH_MAX_NODES] = {0};
    unsigned feed_slot = 0;
    for (unsigned i = 0; i < count; ++i) {
        const BenderMlNode *n = nodes + i;
        if (n->op == ML_FEED) slots[i] = feed_slot++;
        if (n->op != ML_EMBED && n->op != ML_ATTENTION && n->op != ML_XENT) continue;
        unsigned j = p->batch_checks++;
        p->batch[j].first = n->op == ML_EMBED ? slots[n->input[2]] :
            n->op == ML_XENT ? slots[n->input[1]] : UINT32_MAX;
        p->batch[j].mask = n->op == ML_EMBED ? UINT32_MAX : slots[n->input[n->op == ML_XENT ? 2 : 3]];
        p->batch[j].classes = n->op == ML_EMBED ? nodes[n->input[0]].shape[0] : nodes[n->input[0]].shape[2];
    }
    p->outputs = outputs;
    for (unsigned i = 0; i < outputs; ++i) {
        unsigned id = output_ids[i];
        NSUInteger j = [targets indexOfObjectIdenticalTo:all[id]];
        if (j == NSNotFound) {
            j = p->targets++;
            p->target[j] = nodes[id];
            [targets addObject:all[id]];
        }
        p->output_slots[i] = (unsigned)j;
    }
    MPSGraphCompilationDescriptor *policy = [MPSGraphCompilationDescriptor new];
    policy.optimizationLevel = MPSGraphOptimizationLevel0;
    policy.waitForCompilationCompletion = YES;
    MPSGraphExecutable *exe = [g compileWithDevice:[MPSGraphDevice deviceWithMTLDevice:linalg_metal_device]
        feeds:types targetTensors:targets targetOperations:nil compilationDescriptor:policy];
    if (!exe || exe.feedTensors.count != p->feeds || exe.targetTensors.count != p->targets) return nil;
    exe.options = MPSGraphOptionsNone;
    for (unsigned i = 0; i < p->feeds; ++i) {
        NSUInteger slot = [exe.feedTensors indexOfObjectIdenticalTo:feeds[i]];
        if (slot >= p->feeds) return nil;
        p->feed_slots[slot] = i;
    }
    for (unsigned i = 0; i < p->targets; ++i) {
        NSUInteger slot = [exe.targetTensors indexOfObjectIdenticalTo:targets[i]];
        if (slot >= p->targets) return nil;
        p->target_slots[slot] = i;
    }
    return exe;
}

BenderMlGraph *bender_ml_graph_compile(const BenderMlNode *nodes, unsigned count,
    const uint32_t *outputs, unsigned output_count, BenderMetalError *error) {
    @autoreleasepool {
        if (@available(macOS 13.0, *)) {
            if (!ml_graph_descriptors_ok(nodes,count,outputs,output_count,error) || !mps_ready(error)) return NULL;
            for (unsigned i=0;i<count;++i) {
                size_t bytes;
                if (!metal_byte_count(nodes[i].count,&bytes,error)) return NULL;
            }
            BenderMlGraph *p = calloc(1, sizeof(*p));
            if (!p) {
                metal_error(error, "could not allocate ML graph plan");
                return NULL;
            }
            @try {
                MPSGraphExecutable *exe = ml_graph_build(p,nodes,count,outputs,output_count,error);
                if (exe) {
                    p->executable = (void *)CFBridgingRetain(exe);
                    return p;
                }
                if (error && !error->message[0]) metal_error(error,"MPSGraph compilation or binding failed");
            } @catch (id caught) {
                NSException *ex = metal_exception(caught);
                if (!ex) @throw;
                metal_error(error,ex.reason.UTF8String ?: "MPSGraph compilation failed");
            }
            bender_ml_graph_destroy(p);
            return NULL;
        }
        metal_error(error, "MPSGraph plans require macOS 13 or later");
        return NULL;
    }
}

static MPSGraphTensorData *ml_graph_data(id<MTLBuffer> b, const BenderMlNode *n) {
    return [[MPSGraphTensorData alloc] initWithMTLBuffer:b shape:ml_graph_shape(n) dataType:ml_graph_dtype(n)];
}

static int32_t ml_graph_i32_at(const BenderMlBinding *f, size_t i) {
    int32_t x;
    memcpy(&x, (const uint8_t *)f->host + i * sizeof(x), sizeof(x));
    return x; /* The Metal bridge is built only on little-endian macOS. */
}

static int ml_graph_validate_batches(const BenderMlGraph *p, const BenderMlBinding *f, BenderMetalError *e) {
    for (unsigned i=0;i<p->batch_checks;++i) {
        unsigned first=p->batch[i].first, mask=p->batch[i].mask;
        size_t count=p->feed[mask==UINT32_MAX ? first : mask].count;
        int has_valid=0;
        for (size_t j=0;j<count;++j) {
            int32_t valid=mask==UINT32_MAX ? 1 : ml_graph_i32_at(f+mask,j);
            if (valid!=0 && valid!=1) goto invalid;
            if (!valid) continue;
            has_valid=1;
            if (first!=UINT32_MAX) {
                int32_t x=ml_graph_i32_at(f+first,j);
                if (x<0 || (uint32_t)x>=p->batch[i].classes) goto invalid;
            }
        }
        if (mask!=UINT32_MAX && first!=UINT32_MAX && !has_valid) goto invalid;
    }
    return 1;
invalid:
    metal_error(e,"invalid MPSGraph active token, label or validity data");
    return 0;
}

static int ml_graph_bind_ok(const BenderMlGraph *p, const BenderMlBinding *f, unsigned count, BenderMetalError *e) {
    if (count != p->feeds) {
        metal_error(e,"MPSGraph feed count mismatch");
        return 0;
    }
    for (unsigned i = 0; i < count; ++i) {
        const BenderMlNode *n = p->feed + i;
        if (f[i].resident ? (n->i32 || f[i].resident->count != n->count)
                          : (!f[i].host || f[i].bytes != n->count * 4)) {
            metal_error(e,"MPSGraph feed extent or storage dtype mismatch");
            return 0;
        }
    }
    return ml_graph_validate_batches(p,f,e);
}

int bender_ml_graph_run(const BenderMlGraph *p, const BenderMlBinding *feeds,
    unsigned count, BenderMetalBuffer **outputs, BenderMetalError *error) {
    @autoreleasepool {
        if (!ml_graph_bind_ok(p,feeds,count,error)) return 0;
        @try {
            NSMutableArray *args = [NSMutableArray arrayWithCapacity:count];
            NSMutableArray *results = [NSMutableArray arrayWithCapacity:p->targets];
            NSMutableArray<id<MTLBuffer>> *buffers = [NSMutableArray arrayWithCapacity:p->targets];
            for (unsigned s = 0; s < count; ++s) {
                unsigned i = p->feed_slots[s];
                const BenderMlBinding *f = feeds + i;
                id<MTLBuffer> b = f->resident ? (__bridge id<MTLBuffer>)f->resident->retained_buffer :
                    [linalg_metal_device newBufferWithBytes:f->host length:f->bytes options:MTLResourceStorageModeShared];
                MPSGraphTensorData *data = b ? ml_graph_data(b,p->feed+i) : nil;
                if (!data) { metal_error(error,"MPSGraph feed allocation failed"); return 0; }
                [args addObject:data];
            }
            for (unsigned s = 0; s < p->targets; ++s) {
                const BenderMlNode *n = p->target + p->target_slots[s];
                id<MTLBuffer> b = metal_native_buffer(n->count * 4,MTLResourceStorageModePrivate,error);
                MPSGraphTensorData *data = b ? ml_graph_data(b,n) : nil;
                if (!data) { metal_error(error,"MPSGraph result allocation failed"); return 0; }
                [results addObject:data];
                [buffers addObject:b];
            }
            MPSCommandBuffer *cmd = [MPSCommandBuffer commandBufferFromCommandQueue:linalg_metal_queue];
            if (!cmd) { metal_error(error,"MPSGraph command allocation failed"); return 0; }
            MPSGraphExecutable *exe = (__bridge MPSGraphExecutable *)p->executable;
            MPSGraphExecutableExecutionDescriptor *execution = [MPSGraphExecutableExecutionDescriptor new];
            [exe encodeToCommandBuffer:cmd inputsArray:args resultsArray:results executionDescriptor:execution];
            if (!metal_completed(cmd,error)) return 0;
            for (unsigned i = 0; i < p->outputs; ++i) {
                unsigned j = p->output_slots[i], slot = 0;
                while (p->target_slots[slot] != j) ++slot;
                outputs[i] = metal_keep(buffers[slot],p->target[j].count,error);
                if (!outputs[i]) {
                    while (i) { --i; bender_metal_release(outputs[i]); outputs[i] = NULL; }
                    return 0;
                }
            }
            return 1;
        } @catch (id caught) {
            NSException *ex = metal_exception(caught);
            if (!ex) @throw;
            metal_error(error,ex.reason.UTF8String ?: "MPSGraph execution failed");
            return 0;
        }
    }
}

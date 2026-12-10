/* AI-authored checked VM boundary for typed resident graph plans. */
#ifndef BENDER_AMALG
#include "linalg_mps_training.h"
#endif

#ifdef LINALG_METAL_BUILT
#include <math.h>
typedef struct {
    BenderMlGraph *native;
    uint64_t vm_id;
    unsigned outputs;
    size_t counts[ML_GRAPH_MAX_BINDINGS];
} MlGraphOwner;

static int ml_graph_gc(void *ptr, size_t size) {
    (void)size;
    bender_ml_graph_destroy(((MlGraphOwner *)ptr)->native);
    return 0;
}

static const BenderAbstractType ml_graph_owner_type = {
    "ml/resident-graph", ml_graph_gc, BENDER_ATEND_GC
};

static void ml_graph_read_node(BenderMlNode *n, Bender entry, unsigned i) {
    static const struct { const char *name; unsigned arity, attrs; } ops[] = {
        [ML_FEED]={"feed",0,0}, [ML_LINEAR]={"linear",2,0}, [ML_RMSNORM]={"rmsnorm",1,1},
        [ML_RELU]={"relu",1,0}, [ML_ADD]={"add",2,0}, [ML_EMBED]={"embed",3,0},
        [ML_SPLIT]={"split-head",1,3}, [ML_MERGE]={"merge-heads",1,0},
        [ML_ATTENTION]={"attention",4,0}, [ML_XENT]={"cross-entropy",3,0},
        [ML_GRAD]={"grad",2,0}, [ML_ADAM_M]={"adam-m",2,1}, [ML_ADAM_V]={"adam-v",2,1},
        [ML_ADAM_PARAM]={"adam-param",5,2}
    };
    BenderView row = bender_getindexed(&entry, 0);
    if (row.len != 5 || !bender_checktype(row.items[0], BENDER_KEYWORD))
        bender_panic("ml: invalid graph node descriptor");
    unsigned op = 0;
    while (op < sizeof(ops)/sizeof(*ops) && !bender_keyeq(row.items[0],ops[op].name)) ++op;
    if (op == sizeof(ops)/sizeof(*ops)) bender_panic("ml: unsupported graph node");
    BenderView shape = bender_getindexed(row.items,1), args = bender_getindexed(row.items,3);
    BenderView attrs = bender_getindexed(row.items,4);
    if (shape.len > ML_GRAPH_MAX_RANK || args.len != (int32_t)ops[op].arity || attrs.len != (int32_t)ops[op].attrs)
        bender_panic("ml: invalid graph node rank or arity");
    memset(n,0,sizeof(*n));
    n->op = (BenderMlOp)op; n->rank = (unsigned)shape.len; n->arity = (unsigned)args.len;
    n->i32 = bender_keyeq(row.items[2],"i32");
    if ((!n->i32 && !bender_keyeq(row.items[2],"f32")) || (n->i32 && op != ML_FEED))
        bender_panic("ml: invalid graph dtype");
    n->count = 1;
    for (int32_t j=0;j<shape.len;++j) {
        uint32_t d = linalg_metal_dim(shape.items,j);
        if (!d || n->count > 0x3fffffffU/d) bender_panic("ml: graph extent outside bounds");
        n->count *= d;
        n->shape[j] = d;
    }
    for (int32_t j=0;j<args.len;++j) {
        n->input[j] = linalg_metal_dim(args.items,j);
        if (n->input[j] >= i) bender_panic("ml: graph operand must precede its use");
    }
    for (int32_t j=0;j<attrs.len;++j) {
        n->attrs[j] = bender_getnumber(attrs.items,j);
        if (!isfinite(n->attrs[j])) bender_panic("ml: graph attribute must be finite");
    }
}
#endif

BENDER_CORE_FN(cfun_ml_graph_compile, "(ml/private-mps-graph-compile nodes outputs)",
               "Internal: compile a bounded, typed resident Float32 training graph.") {
    bender_fixarity(argc,2);
#ifdef LINALG_METAL_BUILT
    BenderView src = bender_getindexed(argv,0), dst = bender_getindexed(argv,1);
    if (!src.len || src.len > ML_GRAPH_MAX_NODES || !dst.len || dst.len > ML_GRAPH_MAX_BINDINGS)
        bender_panic("ml: graph node/output count outside bounds");
    BenderMlNode nodes[ML_GRAPH_MAX_NODES];
    uint32_t outs[ML_GRAPH_MAX_BINDINGS];
    for (int32_t i=0;i<src.len;++i) ml_graph_read_node(nodes+i,src.items[i],(unsigned)i);
    MlGraphOwner *p = bender_abstract_begin(&ml_graph_owner_type,sizeof(*p));
    p->native=NULL; p->vm_id=bender_vm_identity(); p->outputs=(unsigned)dst.len;
    bender_abstract_end(p);
    for (int32_t i=0;i<dst.len;++i) {
        outs[i]=linalg_metal_dim(dst.items,i);
        if (outs[i] >= (uint32_t)src.len || nodes[outs[i]].i32) bender_panic("ml: invalid graph output");
        p->counts[i]=nodes[outs[i]].count;
    }
    BenderMetalError error={0};
    p->native=bender_ml_graph_compile(nodes,(unsigned)src.len,outs,(unsigned)dst.len,&error);
    if (!p->native) bender_panicf("ml: %s",error.message);
    return bender_wrap_abstract(p);
#else
    (void)argv;
    bender_panic("ml: MPSGraph training was not built for this runtime");
#endif
}

BENDER_CORE_FN(cfun_ml_graph_run, "(ml/private-mps-graph-run plan feeds)",
               "Internal: execute a resident training graph with explicit batch feeds.") {
    bender_fixarity(argc,2);
#ifdef LINALG_METAL_BUILT
    MlGraphOwner *p=bender_getabstract(argv,0,&ml_graph_owner_type);
    if (!p->native || p->vm_id!=bender_vm_identity()) bender_panic("ml: invalid graph owner");
    BenderView f=bender_getindexed(argv,1);
    if (f.len>ML_GRAPH_MAX_BINDINGS) bender_panic("ml: too many graph feeds");
    BenderMlBinding feeds[ML_GRAPH_MAX_BINDINGS];
    BenderMetalBuffer *outputs[ML_GRAPH_MAX_BINDINGS]={0};
    LinalgMetalOwner *owners[ML_GRAPH_MAX_BINDINGS];
    for (int32_t i=0;i<f.len;++i) {
        if (bender_checktype(f.items[i],BENDER_BUFFER)) {
            BenderByteView bytes=bender_getbytes(f.items,i);
            feeds[i]=(BenderMlBinding){NULL,bytes.bytes,(size_t)bytes.len};
        } else {
            feeds[i]=(BenderMlBinding){linalg_metal_get_owner(f.items,i)->native,NULL,0};
        }
    }
    for (unsigned i=0;i<p->outputs;++i) owners[i]=linalg_metal_new_owner(p->counts[i]);
    BenderMetalError error={0};
    if (!bender_ml_graph_run(p->native,feeds,(unsigned)f.len,outputs,&error)) bender_panicf("ml: %s",error.message);
    Bender *result=bender_tuple_begin((int32_t)p->outputs);
    for (unsigned i=0;i<p->outputs;++i) {
        owners[i]->native=outputs[i];
        result[i]=linalg_metal_finish_owner(owners[i],&error);
    }
    return bender_wrap_tuple(bender_tuple_end(result));
#else
    (void)argv;
    bender_panic("ml: MPSGraph training was not built for this runtime");
#endif
}

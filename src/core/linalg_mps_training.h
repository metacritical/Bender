/* AI-authored private descriptor ABI for resident ML graphs. */
#ifndef BENDER_MPS_TRAINING_H
#define BENDER_MPS_TRAINING_H
#ifndef BENDER_AMALG
#include "linalg_metal.h"
#endif

#define ML_GRAPH_MAX_NODES 512
#define ML_GRAPH_MAX_BINDINGS 128
#define ML_GRAPH_MAX_RANK 8

typedef enum {
    ML_FEED, ML_LINEAR, ML_RMSNORM, ML_RELU, ML_ADD, ML_EMBED, ML_SPLIT,
    ML_MERGE, ML_ATTENTION, ML_XENT, ML_GRAD, ML_ADAM_M, ML_ADAM_V, ML_ADAM_PARAM
} BenderMlOp;

typedef struct {
    BenderMlOp op;
    unsigned rank, arity, i32;
    uint32_t shape[ML_GRAPH_MAX_RANK], input[5];
    double attrs[3];
    size_t count;
} BenderMlNode;

typedef struct BenderMlGraph BenderMlGraph;

typedef struct {
    const BenderMetalBuffer *resident;
    const void *host;
    size_t bytes;
} BenderMlBinding;

BenderMlGraph *bender_ml_graph_compile(const BenderMlNode *nodes, unsigned node_count,
    const uint32_t *outputs, unsigned output_count, BenderMetalError *error);
int bender_ml_graph_run(const BenderMlGraph *graph, const BenderMlBinding *feeds,
    unsigned feed_count, BenderMetalBuffer **outputs, BenderMetalError *error);
void bender_ml_graph_destroy(BenderMlGraph *graph);
#endif

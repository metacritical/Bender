/* AI-authored preflight for graph descriptors before calling Apple frameworks. */
static int ml_same_shape(const BenderMlNode *a, const BenderMlNode *b) {
    return a->rank == b->rank && !memcmp(a->shape,b->shape,a->rank*sizeof(uint32_t));
}

static int ml_batch_ids(const BenderMlNode *a, unsigned b, unsigned t) {
    return a->i32 && a->op==ML_FEED && a->rank==2 && a->shape[0]==b && a->shape[1]==t;
}

static int ml_node_ok(const BenderMlNode *nodes, unsigned i) {
    const BenderMlNode *n=nodes+i;
    static const unsigned arity[]={0,2,1,1,2,3,1,1,4,3,2,2,2,5};
    if ((unsigned)n->op>=sizeof(arity)/sizeof(*arity) || n->arity!=arity[n->op] ||
        n->rank>ML_GRAPH_MAX_RANK || (n->i32 && n->op!=ML_FEED)) return 0;
    size_t elements=1;
    for (unsigned j=0;j<n->rank;++j) {
        if (!n->shape[j] || elements>0x3fffffffU/n->shape[j]) return 0;
        elements*=n->shape[j];
    }
    if (n->count!=elements) return 0;
    for (unsigned j=0;j<n->arity;++j) if (n->input[j]>=i) return 0;
    if (n->op==ML_FEED) return 1;
    const BenderMlNode *a=nodes+n->input[0];
    const BenderMlNode *b=n->arity>1 ? nodes+n->input[1] : NULL;
    const BenderMlNode *c=n->arity>2 ? nodes+n->input[2] : NULL;
    const BenderMlNode *d=n->arity>3 ? nodes+n->input[3] : NULL;
    if (a->i32) return 0;
    switch (n->op) {
        case ML_LINEAR:
            return !b->i32 && a->rank>=2 && b->rank==2 && n->rank==a->rank &&
                !memcmp(n->shape,a->shape,(a->rank-1)*sizeof(uint32_t)) &&
                a->shape[a->rank-1]==b->shape[0] && n->shape[n->rank-1]==b->shape[1];
        case ML_RMSNORM:
            return n->rank>0 && ml_same_shape(n,a) && n->attrs[0]>=FLT_MIN && n->attrs[0]<=FLT_MAX;
        case ML_RELU: return ml_same_shape(n,a);
        case ML_ADD: return !b->i32 && ml_same_shape(n,a) && ml_same_shape(n,b);
        case ML_EMBED:
            return !b->i32 && a->rank==2 && b->rank==2 && n->rank==3 &&
                n->shape[2]==a->shape[1] && n->shape[2]==b->shape[1] && n->shape[1]<=b->shape[0] &&
                (uint64_t)n->shape[0]*n->shape[1]*a->shape[0]<=0x3fffffffU &&
                ml_batch_ids(c,n->shape[0],n->shape[1]);
        case ML_SPLIT: {
            if (a->rank!=3 || n->rank!=4) return 0;
            double parts=n->attrs[0], heads=n->attrs[1], part=n->attrs[2];
            return parts>=1 && parts<=ML_GRAPH_MAX_NODES && floor(parts)==parts &&
                heads==n->shape[1] && part>=0 && part<parts && floor(part)==part &&
                n->shape[0]==a->shape[0] && n->shape[2]==a->shape[1] &&
                parts*heads*n->shape[3]==a->shape[2];
        }
        case ML_MERGE:
            return a->rank==4 && n->rank==3 && n->shape[0]==a->shape[0] &&
                n->shape[1]==a->shape[2] && n->shape[2]==(uint64_t)a->shape[1]*a->shape[3];
        case ML_ATTENTION:
            return !b->i32 && !c->i32 && n->rank==4 && ml_same_shape(n,a) && ml_same_shape(n,b) &&
                ml_same_shape(n,c) && (uint64_t)n->count/n->shape[3]*n->shape[2]<=0x3fffffffU &&
                ml_batch_ids(d,n->shape[0],n->shape[2]);
        case ML_XENT:
            return n->rank==0 && a->rank==3 && ml_batch_ids(b,a->shape[0],a->shape[1]) &&
                ml_batch_ids(c,a->shape[0],a->shape[1]);
        case ML_GRAD: return a->op==ML_XENT && b->op==ML_FEED && !b->i32 && ml_same_shape(n,b);
        case ML_ADAM_M: case ML_ADAM_V:
            return !b->i32 && ml_same_shape(n,a) && ml_same_shape(n,b) &&
                n->attrs[0]>=0 && n->attrs[0]<1;
        case ML_ADAM_PARAM: {
            const BenderMlNode *e=nodes+n->input[4];
            return !b->i32 && !c->i32 && !d->i32 && !e->i32 && d->rank==0 && e->rank==0 &&
                ml_same_shape(n,a) && ml_same_shape(n,b) && ml_same_shape(n,c) &&
                n->attrs[0]>=0 && n->attrs[0]<=FLT_MAX && n->attrs[1]>=FLT_MIN && n->attrs[1]<=FLT_MAX;
        }
        default: return 0;
    }
}

static int ml_graph_descriptors_ok(const BenderMlNode *nodes, unsigned count, const uint32_t *out,
                                    unsigned outputs, BenderMetalError *error) {
    if (!nodes || !out || !count || count>ML_GRAPH_MAX_NODES || !outputs || outputs>ML_GRAPH_MAX_BINDINGS) {
        metal_error(error,"invalid MPSGraph descriptor counts");
        return 0;
    }
    unsigned feeds=0;
    for (unsigned i=0;i<count;++i) {
        if (!ml_node_ok(nodes,i) || (nodes[i].op==ML_FEED && ++feeds>ML_GRAPH_MAX_BINDINGS)) {
            if (error) snprintf(error->message,sizeof(error->message),"invalid MPSGraph descriptor at node %u",i);
            return 0;
        }
    }
    for (unsigned i=0;i<outputs;++i) {
        if (out[i]>=count || nodes[out[i]].i32) {
            metal_error(error,"invalid MPSGraph output descriptor");
            return 0;
        }
    }
    return 1;
}

/* AI-authored explicit reverse pass for the resident training IR. */
static MPSGraphTensor *ml_vjp_mm(MPSGraph *g, MPSGraphTensor *a, MPSGraphTensor *b) {
    return [g matrixMultiplicationWithPrimaryTensor:a secondaryTensor:b name:nil];
}

static MPSGraphTensor *ml_vjp_t(MPSGraph *g, MPSGraphTensor *x) {
    NSUInteger r=x.shape.count;
    return [g transposeTensor:x dimension:r-2 withDimension:r-1 name:nil];
}

static MPSGraphTensor *ml_vjp_mul(MPSGraph *g, MPSGraphTensor *a, MPSGraphTensor *b) {
    return [g multiplicationWithPrimaryTensor:a secondaryTensor:b name:nil];
}

static MPSGraphTensor *ml_vjp_zeros(MPSGraph *g, MPSShape *shape) {
    return [g broadcastTensor:ml_graph_constant(g,0) toShape:shape name:nil];
}

static void ml_vjp_acc(MPSGraph *g, NSMutableDictionary *adj, unsigned id, MPSGraphTensor *x) {
    NSNumber *key=@(id);
    adj[key]=adj[key] ? [g additionWithPrimaryTensor:adj[key] secondaryTensor:x name:nil] : x;
}

static BOOL ml_vjp_back(MPSGraph *g, const BenderMlNode *n, NSArray<MPSGraphTensor *> *all,
                        MPSGraphTensor *dy, NSMutableDictionary *adj) {
    MPSGraphTensor *a=all[n->input[0]], *b=n->arity>1 ? all[n->input[1]] : nil;
    MPSGraphTensor *da=nil, *db=nil;
    switch (n->op) {
        case ML_ADD: da=dy; db=dy; break;
        case ML_LINEAR: {
            da=ml_vjp_mm(g,dy,ml_vjp_t(g,b));
            NSUInteger k=b.shape[0].unsignedIntegerValue, o=b.shape[1].unsignedIntegerValue;
            NSUInteger rows=n->count/o;
            MPSGraphTensor *x=[g reshapeTensor:a withShape:@[@(rows),@(k)] name:nil];
            MPSGraphTensor *grad=[g reshapeTensor:dy withShape:@[@(rows),@(o)] name:nil];
            db=ml_vjp_mm(g,ml_vjp_t(g,x),grad);
            break;
        }
        case ML_RMSNORM: {
            NSUInteger last=n->rank-1;
            NSArray *axis=@[@(last)];
            MPSGraphTensor *mean=[g meanOfTensor:[g squareWithTensor:a name:nil] axes:axis name:nil];
            MPSGraphTensor *denom=[g squareRootWithTensor:[g additionWithPrimaryTensor:mean
                secondaryTensor:ml_graph_constant(g,n->attrs[0]) name:nil] name:nil];
            MPSGraphTensor *y=[g divisionWithPrimaryTensor:a secondaryTensor:denom name:nil];
            MPSGraphTensor *inner=[g meanOfTensor:ml_vjp_mul(g,y,dy) axes:axis name:nil];
            MPSGraphTensor *centered=[g subtractionWithPrimaryTensor:dy secondaryTensor:ml_vjp_mul(g,y,inner) name:nil];
            da=[g divisionWithPrimaryTensor:centered secondaryTensor:denom name:nil];
            break;
        }
        case ML_RELU: {
            MPSGraphTensor *positive=[g greaterThanWithPrimaryTensor:a secondaryTensor:ml_graph_constant(g,0) name:nil];
            da=training_mps_select(g,positive,dy,ml_graph_constant(g,0));
            break;
        }
        case ML_MERGE: {
            MPSShape *s=a.shape;
            da=training_mps_split_head(g,dy,s[0].unsignedIntegerValue,s[2].unsignedIntegerValue,
                                       s[1].unsignedIntegerValue,s[3].unsignedIntegerValue,0);
            break;
        }
        case ML_SPLIT: {
            NSUInteger parts=(NSUInteger)n->attrs[0], part=(NSUInteger)n->attrs[2];
            MPSGraphTensor *rows=training_mps_merge_heads(g,dy,n->shape[0],n->shape[2],n->shape[1],n->shape[3]);
            NSMutableArray *slices=[NSMutableArray arrayWithCapacity:parts];
            MPSGraphTensor *zero=ml_vjp_zeros(g,rows.shape);
            for (NSUInteger i=0;i<parts;++i) [slices addObject:i==part ? rows : zero];
            da=parts==1 ? rows : [g concatTensors:slices dimension:2 name:nil];
            break;
        }
        case ML_EMBED: {
            NSUInteger batch=n->shape[0], time=n->shape[1], width=n->shape[2];
            MPSGraphTensor *ids=[g reshapeTensor:all[n->input[2]] withShape:@[@(batch*time)] name:nil];
            MPSGraphTensor *hot=[g oneHotWithIndicesTensor:ids depth:a.shape[0].unsignedIntegerValue axis:1
                dataType:MPSDataTypeFloat32 onValue:1 offValue:0 name:nil];
            MPSGraphTensor *flat=[g reshapeTensor:dy withShape:@[@(batch*time),@(width)] name:nil];
            da=ml_vjp_mm(g,ml_vjp_t(g,hot),flat);
            MPSGraphTensor *position=[g reshapeTensor:[g reductionSumWithTensor:dy axes:@[metal_int(0)] name:nil]
                withShape:@[@(time),@(width)] name:nil];
            NSUInteger extra=b.shape[0].unsignedIntegerValue-time;
            db=extra ? [g concatTensors:@[position,ml_vjp_zeros(g,@[@(extra),@(width)])] dimension:0 name:nil] : position;
            break;
        }
        case ML_ATTENTION: {
            MPSGraphTensor *dv=nil;
            training_mps_attention_vjp(g,a,b,all[n->input[2]],all[n->input[3]],dy,
                n->shape[0],n->shape[2],n->shape[3],&da,&db,&dv);
            if (!dv) return NO;
            ml_vjp_acc(g,adj,n->input[2],dv);
            break;
        }
        default: return NO;
    }
    if (!da) return NO;
    ml_vjp_acc(g,adj,n->input[0],da);
    if (db) ml_vjp_acc(g,adj,n->input[1],db);
    return YES;
}

static NSMutableDictionary *ml_graph_vjp(MPSGraph *g, const BenderMlNode *nodes,
                                         unsigned loss, NSArray<MPSGraphTensor *> *all) {
    if (nodes[loss].op != ML_XENT) return nil;
    const BenderMlNode *n=nodes+loss;
    unsigned logits=n->input[0];
    const BenderMlNode *shape=nodes+logits;
    MPSGraphTensor *seed=nil;
    training_mps_cross_entropy(g,all[logits],all[n->input[1]],all[n->input[2]],
        shape->shape[0],shape->shape[1],shape->shape[2],&seed);
    if (!seed) return nil;
    NSMutableDictionary *adj=[NSMutableDictionary dictionary];
    adj[@(logits)]=seed;
    for (unsigned i=loss; i-- > 0;) {
        if (nodes[i].op!=ML_FEED && adj[@(i)] && !ml_vjp_back(g,nodes+i,all,adj[@(i)],adj)) return nil;
    }
    return adj;
}

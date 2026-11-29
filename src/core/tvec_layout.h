/* AI-authored extraction of the shared internal fixed-size typed-vector layout. */
#if defined(__GNUC__) || defined(__clang__)
#define TV_INLINE static inline __attribute__((always_inline))
#else
#define TV_INLINE static inline
#endif
typedef struct BenderTVecBlock {
    size_t refs, bytes;
    void *base;
    int mapped;
} BenderTVecBlock;
typedef struct BenderTVec {
    void *data;
    int64_t length;
    uint8_t kind;
    BenderTVecBlock *block;
} BenderTVec;
enum { TV_U8, TV_S8, TV_U16, TV_S16, TV_U32, TV_S32, TV_U64, TV_S64, TV_F32, TV_F64 };
static const uint8_t tv_sizes[] = {1,1,2,2,4,4,8,8,4,8};

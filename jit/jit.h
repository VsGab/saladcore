#include "defs.h"
#include "khash.h"
#include "kvec.h"

KHASH_MAP_INIT_INT(addrs, void*);

typedef struct {
    int lit;  // lit value at ins
    int noff; // native offfset
    int voff; // VM ins offset, word-start relative
    byte vins; // bytecode VM instruction
    byte nsz; // native ins size
} nins_inf;

typedef struct {
    byte ins[22];
    byte sz;
    byte del;
} nins;

#define sc_nins static const nins

typedef struct {
    sf_ctx *parent_ctx;
    byte* code_seg;
    byte* code_ptr;
    byte* sfvm_mem;
    size_t code_seg_sz;
    // maps VM xt to native offsets
    kh_addrs_t *code_map;
    unsigned lit; // virtual literal register
    int ninfv_crnt; // native instruction current index
    // native instruction vector
    kvec_t(nins_inf) ninfv;
    // ninsv index at word relative VM offsets
    kvec_t(int) nidxv; // 1-indexed, 0-no native ins
    // forward jumps that need patching
    kvec_t(int) fwjmp; // 0-indexed
} sfjit_ctx;

static inline void* sfjit_func_addr(sfjit_ctx *ctx, wd addr) {
    khiter_t k = kh_get_addrs(ctx->code_map, addr);
    return k != kh_end(ctx->code_map) ? kh_value(ctx->code_map, k) : NULL;
}

#define JIT_HERE_IDX(ctx) (ctx->code_ptr - ctx->code_seg)
#define JIT_FUNC_IDX(ctx,addr) ((byte*)sfjit_func_addr(ctx,addr) - ctx->code_seg)
#define NATIVE_ENTRY_SZ 16
#define MAX_CODE_SZ_MB 16

// in arch impl
void* translate_word(sfjit_ctx *ctx, int start, int end);
void fill_trap(sfjit_ctx *ctx, int start, int end);
// in arch ASM bridge
void sfvm_call(struct sfvm_state *vm, void* code);
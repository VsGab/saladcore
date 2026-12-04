#include "saladforth.h"
#include "utils.h"

////////////////////////////////////////////////////////////////////
// DATA STRUCTURE WORDS

static void fth_alloc(sf_ctx *ctx) {
    YBAK = arena_alloc(ctx, ARENA, DSGET(0));
    DPOP();
}

static wd fth_slen_(sf_ctx *ctx, wd tup) {
    byte len = MEM(tup);
    return (len < LONGSTR_TAG) ? len : tup_val(ctx, tup);
}

static void fth_slen_set_(sf_ctx *ctx, wd tup, wd newlen) {
    if (newlen < LONGSTR_TAG) {
        MEMSET(tup, newlen);
    } else {
        *TUP_VAL(tup) = newlen;
        MEMSET(tup, LONGSTR_TAG);
    }
}

static void fth_ct_string_append(sf_ctx *ctx) {
    // dont force tup into longstr state, where val is length
    wd dst = DSGET(0);
    wd sz = locked_arena_capacity(ctx, ARENA);
    wd c = 0, i = 0;
    wd dstp = dst + fth_slen_(ctx, dst);
    while (c >= 0 && i < sz) {
        c = ctx->io_getc();
        if (c == '"' || c < 0) break;
        MEMSET(dstp+1, c);
        dstp++; i++;
    }
    sfassert(i<sz); // if equal, string incomplete
    fth_slen_set_(ctx, dst, dstp - dst);
    locked_arena_commit(ctx, ARENA, i);
}

static void fth_seg_array(sf_ctx *ctx) {
    wd arr = new_seg_array(ctx, ARENA);
    YBAK = arr;
}

static void fth_string(sf_ctx *ctx) {
    // used for both dict kv tup and long str
    wd tup = str_tup_begin(ctx, ARENA);
    YBAK = tup;
}

static void fth_arena_unlock(sf_ctx *ctx) {
    unlock_arena(ctx, ARENA);
}

static void fth_scratch_start(sf_ctx *ctx) {
    ARENA = SCRATCH_OFFSET;
    sfassert(!GL->saved_pad_ptr);
    GL->saved_pad_ptr = get_arena_ptr(ctx, ARENA);
}

static void fth_scratch_end(sf_ctx *ctx) {
    ARENA = SCRATCH_OFFSET;
    sfassert(GL->saved_pad_ptr);
    set_arena_ptr(ctx, ARENA, GL->saved_pad_ptr);
    GL->saved_pad_ptr = 0;
}

static void fth_slen(sf_ctx *ctx) {
    wd str = DSGET(0);
    YBAK = fth_slen_(ctx, str);
}

static void fth_string_append_(sf_ctx *ctx, wd dst, const char *src, wd len) {
    wd sz = locked_arena_capacity(ctx, ARENA);
    sfassert(len < sz);
    wd dstp = dst + fth_slen_(ctx, dst);
    for (int i = 0; i < len; ++i) {
        MEMSET(dstp+1, src[i]);
        dstp++;
    }
    fth_slen_set_(ctx, dst, dstp - dst);
    locked_arena_commit(ctx, ARENA, len);
}

static void fth_string_append(sf_ctx *ctx) {
    // (dst-tup src-tup -- dst-tup)
    wd dst = DSGET(1), src = DSGET(0);
    fth_string_append_(ctx, dst, MEMC(src+1), fth_slen_(ctx, src));
    DPOP();
}

static void fth_char_append(sf_ctx *ctx) {
    wd dst = DSGET(1); wd ch = DSGET(0);
    sfassert(locked_arena_capacity(ctx, ARENA) > 0);
    wd len = fth_slen_(ctx, dst);
    MEMSET(dst + len + 1, ch & 0xff);
    fth_slen_set_(ctx, dst, len+1);
    locked_arena_commit(ctx, ARENA, 1);
    DPOP();
}

static void fth_integer_append(sf_ctx *ctx) {
    // (growing-str val -- growing-str)
    wd dst = DSGET(1), val = DSGET(0);
    char buf[32]; // can be done with ES
    int start = fmt_num(val, buf, sizeof(buf));
    fth_string_append_(ctx, dst, buf+start, sizeof(buf)-start);
    DPOP();
}

static void fth_seg_array_push(sf_ctx *ctx) {
    wd arr = DSGET(1), it = DSGET(0);
    seg_arr_append(ctx, arr, it);
    DPOP();
}

static void fth_init_hash_table(sf_ctx *ctx) {
    wd arr = new_seg_array(ctx, ARENA);
    init_hash_table(ctx, arr);
    YBAK = arr;
}

static void fth_ht_len(sf_ctx *ctx) {
    wd arr = DSGET(0);
    YBAK = ht_len(ctx, arr);
}

static void fth_dict_insert(sf_ctx *ctx) {
    wd arr = DSGET(2), tup = DSGET(1), val = DSGET(0);
    dict_insert_tup(ctx, arr, tup, val);
    DSADJ(2);
}

static void fth_dict_lookup(sf_ctx *ctx) {
    wd arr = DSGET(1), str = DSGET(0);
    sfassert(MEM(str) < LONGSTR_TAG);
    wd tup_or_neg = dict_lookup(ctx, arr, MEMC(str+1), MEM(str));
    DSADJ(1);
    YBAK = tup_or_neg;
}

static void fth_tup_val(sf_ctx *ctx) {
    YBAK = tup_val(ctx, YBAK);
}

static void fth_seg_array_len(sf_ctx *ctx) {
    wd arr = DSGET(0);
    YBAK = seg_arr_len(ctx, arr);
}

static void fth_seg_array_ith(sf_ctx *ctx) {
    wd arr = DSGET(1), idx = DSGET(0);
    wd val = seg_arr_index(ctx, arr, idx);
    YBAK = val;
}

#include "config.h"
#include "defs.h"
#include "saladforth.h"
#include "debug.h"
#include "utils.h"

#include "core_words.h"
#ifdef SF_DEF_BASE_WORDS
    #include "base_words.h"
#endif
#ifdef SF_DEF_DATA_WORDS
    #include "data_words.h"
#endif

extern int saladcore_execute(sf_ctx *ctx, wd initial_pc, wd limit);

static fth_func builtins[MAX_BUILTINS];
static int builtin_xt_idx[MAX_BUILTINS*5];
static int num_builtins; // 0 is invalid
static int last_builtin_xt;

#define BUILTIN_AT_XT(xt) (xt <= last_builtin_xt ? builtin_xt_idx[xt] : 0)

#ifndef __wasm__
__attribute__((force_align_arg_pointer))
#endif
void saladforth_on_sig(wd sig, sf_ctx* ctx) {
    if (sig >= num_builtins) {
        print("\nsignal ");
        printnum(ctx, sig);
        error(" unimplemented\n");
    }
    fth_func impl = builtins[sig];
    sfassert(impl);
    impl(ctx);
}

static int fth_builtin_def(sf_ctx *ctx, int idx, const char *name, fth_func func, byte tag_high, byte tag_low) {
    int namelen = cslen(name);
    INS(tag_high);
    INS(tag_low);
    int xt = CODEPTR;
    INS(OP(i_halt));
    builtin_xt_idx[xt] = idx;
    dict_insert(ctx, WORDS, name, namelen, xt);
    builtins[idx] = func;
    last_builtin_xt = xt;
#ifdef DEBUG_WORD_DEF
    print2(name, namelen);
    print(" ");
#endif
    return xt;
}

static void fth_begin_def(sf_ctx *ctx) {
    sfassert(!CRNT_WORD);
    fth_token(ctx);
    sfassert(TIBLEN);
    INS(0); // tag
    INS(0); // tag
#ifdef DEBUG_WORD_DEF
    print2(TIB,TIBLEN);
#endif
    dict_put(ctx, WORDS, TIB, TIBLEN, CODEPTR);
    CRNT_WORD = CODEPTR;
    FUNC_DSIDX = 0;
    CC_STATE_CLR();

    LOCALS = new_seg_array(ctx, SCRATCH_OFFSET);
    init_hash_table(ctx, LOCALS);
}

static void fth_compile_call(sf_ctx *ctx) {
    // here in main because it needs builtins for sig shortcut
    int begin_state = FUNC_DSIDX;
    int xt = 0;
    while (TOK_OR_END())  {
        if ((xt = fth_next_cc_call_arg_(ctx))) break;
    }
    sfassert(xt);
    int builtin = BUILTIN_AT_XT(xt);
    wd taglo = MEM(xt-1);
    FUNC_DSIDX += FUNC_DSDELTA(taglo);
    if (builtin) {
        lit_(ctx, builtin);
        INS(OP(i_sig));
    } else {
        lit_(ctx, xt);
        INS(OP(i_call));
    }
    drop_(ctx, FUNC_DSIDX-begin_state);
    FUNC_DSIDX = begin_state;
}

static void es_to_ds(sf_ctx *ctx, wd xt) {
    int n = FUNC_ESRET(MEM(xt-2));
    if (n) {
        DSRES(n);
        DSSET(0, YBAK);
        for (int i = 1; i < n; i++) {
            DSSET(i, ETOS); EPOP();
        }
    }
}

static void fth_next(sf_ctx *ctx) {
    wd num = fth_parsenum(ctx);
    if (num < 0)
    {
        wd xt = fth_find_word(ctx, TIB, TIBLEN);
        byte tag = MEM(xt-1);
        if (FINL(tag))
            fth_cc_inline_word_bare_(ctx, xt);
        else {
            int builtin = BUILTIN_AT_XT(xt);
            if (builtin) builtins[builtin](ctx);
            else saladcore_execute(ctx, xt, CODEPTR);
            es_to_ds(ctx, xt);
        }
    } else {
        DPUSH(num);
    }
}

static void fth_end_def(sf_ctx *ctx) {
    sfassert(CRNT_WORD);
    byte taglo = MEM(CRNT_WORD-1);

    int narg = FNARG();
    int dsdelta = FUNC_DSIDX - narg;
    sfassert(dsdelta < 4);
    if (FINL(taglo)) {
        taglo |= TAGINL_DSDELTA(ABS(dsdelta),SIGN(dsdelta));
        MEMSET(CRNT_WORD-1, taglo);
    } else {
        MEMSET(CRNT_WORD-1, TAGFUN_LOW(ABS(dsdelta),SIGN(dsdelta)));
        MEMSET(CRNT_WORD-2, FNARGRET);
    }

    INS(OP(i_ret));
#ifdef DEBUG_WORD_DEF
    fth_dis(ctx, CRNT_WORD, CODEPTR);
#endif
    if (!FINL(taglo) && ctx->on_word_end)
    {
        ctx->on_word_end(ctx, CRNT_WORD, CODEPTR);
    }
    CRNT_WORD = 0;
    FUNC_STATE = 0;
    FUNC_DSIDX = 0;
    LOCALS = 0;

    arena_reset(ctx, SCRATCH_OFFSET);
    ARENA = SCRATCH_OFFSET;
}

static void fth_puts(sf_ctx *ctx) {
    wd tup = DSGET(0);
    wd len = MEM(tup);
    if (len < 255) ctx->io_write(memaddr(ctx, tup+1, len), len);
    else {
        len = tup_val(ctx, tup);
        ctx->io_write(memaddr(ctx, tup+1, len), len);
    }
}

struct sf_builtin {
    const char *name;
    fth_func func;
    byte tag_high;
    byte tag_low;
};

#define BUILTIN(name, func, args, ret, dsdelta) \
    {name, func, TAGFUN_HIGH(args,ret), TAGFUN_LOW(ABS(dsdelta), SIGN(dsdelta))}

static const struct sf_builtin builtins_[] = {
    // core
    BUILTIN("getc", fth_getc, 0,1,0), // #1
    BUILTIN("putc", fth_putc, 1,0,0),
    BUILTIN("read", fth_read, 0,1,0),
    BUILTIN("write", fth_write, 2,0,0),
    BUILTIN("GL", fth_global_addr, 1,1,0),
    BUILTIN("isr", fth_set_ev_handler, 2,0,-2),
    // base
#ifdef SF_DEF_BASE_WORDS
    BUILTIN("'", fth_tick, 0,0,1),
    BUILTIN(":", fth_begin_def, 0,0,0),
    BUILTIN(";", fth_end_def, 0,0,0),
    BUILTIN("b,", fth_byte_insert, 1,0,-1),
    BUILTIN("il", fth_inline_na, 0,0,0),
    BUILTIN("(", fth_paren_open, 0,0,0),
    BUILTIN(")", fth_paren_close, 0,0,0),
    BUILTIN("xy-y", fth_inline_binary_commut, 0,0,0),
    BUILTIN("xy~y", fth_inline_binary_noncommut, 0,0,0),
    BUILTIN("-x", fth_inline_xval, 0,0,0),
    BUILTIN("-y", fth_inline_yval, 0,0,0),
    BUILTIN("y-y", fth_inline_unary, 0,0,0),
    BUILTIN("y-xy", fth_inline_load, 0,0,0),
    BUILTIN("^", fth_pushing, 0,0,0),
    BUILTIN("v", fth_popping, 0,0,0),
    BUILTIN("to", fth_set_var, 0,0,0),
    BUILTIN("xto", fth_set_var_x, 0,0,0),
    BUILTIN("=>", fth_ret_use, 0,0,0),
    BUILTIN(".", fth_compile, 0,0,0),
    BUILTIN("!", fth_compile_call, 0,0,0),
    BUILTIN("of", fth_args, 0,0,0),
    BUILTIN("var", fth_vars, 1,0,-1),
    BUILTIN("=:", fth_let, 0,0,0),
    BUILTIN("ret", fth_ret, 0,0,0),
    BUILTIN("_ret", fth_ret_y, 0,0,0),
    BUILTIN("#", fth_comment, 0,0,0),
    BUILTIN("pr", fth_print, 1,0,0),
    BUILTIN("if", fth_if, 0,0,1),
    BUILTIN("else", fth_else, 1,0,0),
    BUILTIN("endif", fth_endif, 1,0,-1),
    BUILTIN("begin", fth_begin, 0,0,1),
    BUILTIN("while", fth_while, 1,0,-1),
    BUILTIN("i,", fth_lit, 1,0,-1),
    BUILTIN("ds", dump_ds, 0,0,0),
#endif
#ifdef SF_DEF_DATA_WORDS
    BUILTIN("[", fth_scratch_start, 0,0,0),
    BUILTIN("]", fth_scratch_end, 0,0,0),
    BUILTIN("\"", fth_ct_string_append, 1,0,0),
    BUILTIN("alloc", fth_alloc, 1,1,-1),
    BUILTIN("arr", fth_seg_array, 0,1,0),
    BUILTIN("puts", fth_puts, 1,0,0),
    BUILTIN("s", fth_string, 0,1,0),
    BUILTIN("|", fth_arena_unlock, 0,0,0),
    BUILTIN("s+", fth_string_append, 2,0,-1),
    BUILTIN("slen", fth_slen, 1,1,0),
    BUILTIN("%", fth_integer_append, 2,0,-1),
    BUILTIN("ch", fth_char_append, 2,0,-1),
    BUILTIN("a,", fth_seg_array_push, 2,0,-1),
    BUILTIN("alen", fth_seg_array_len, 1,1,0),
    BUILTIN("*a", fth_seg_array_ith, 2,1,0),
    BUILTIN("hmap", fth_init_hash_table, 0,1,0),
    BUILTIN("hlen", fth_ht_len, 1,1,0),
    BUILTIN("sh,", fth_dict_insert, 3,0,-2),
    BUILTIN("*sh", fth_dict_lookup, 2,1,-1),
    BUILTIN("val", fth_tup_val, 1,1,0),
#endif
};

static void init_builtin_words(sf_ctx *ctx) {
    int nbuiltins = sizeof(builtins_) / sizeof(struct sf_builtin);
    num_builtins = nbuiltins;
    sfassert(nbuiltins < MAX_BUILTINS);
    for (int i = 0; i < nbuiltins; ++i) {
        const struct sf_builtin* crnt = &builtins_[i];
        const int sig = i+1;
        wd xt = fth_builtin_def(ctx, sig, crnt->name, crnt->func, crnt->tag_high, crnt->tag_low);
#ifdef DEBUG_BUILTINS
        print("BUILTIN #"); printnum(ctx, sig); print(" @ "); printnum(ctx, xt); print("\n");
#endif
        (void)xt;
    }
}

void saladforth_init(sf_ctx *ctx) {
    sfassert(num_builtins == 0); // no re-init
    arena_init(ctx, GLOBALS_OFFSET, GLOBALS_SIZE);
    arena_alloc(ctx, GLOBALS_OFFSET, INIT_GLOBALS_SZ);
    ctx->globals = &ctx->mem[GLOBALS_OFFSET];

    // reset
    CODEPTR = 0;
    TIBLEN = 0;
    TIBADDR = arena_alloc(ctx, GLOBALS_OFFSET, TIB_SZ);
    WORDS = new_seg_array(ctx, GLOBALS_OFFSET);
    init_hash_table(ctx, WORDS);

    arena_init(ctx, SCRATCH_OFFSET, SCRATCH_SIZE);
    ARENA = SCRATCH_OFFSET;
    PAD = SCRATCH_OFFSET;

    init_builtin_words(ctx);
    print(" OK\n");
}

void saladforth_eval_input(sf_ctx *ctx) {
    LAST_CHAR = 0;
    while ((fth_token(ctx), TIBLEN))  {
        fth_next(ctx);
    }
}

int fth_abort(sf_ctx *ctx, const char *file, int filesz, int line) {
    ctx->io_write(STR2("\nERR near '"));
    ctx->io_write(TIB, TIBLEN);
    ctx->io_write(STR2("' in "));
    ctx->io_write(file, filesz);
    ctx->io_write(STR2(":"));
    printnum(ctx, line);
    ctx->io_write(STR2("\n"));
    ctx->on_error(0);
    return 0;
}

void saladforth_handle_event(sf_ctx* ctx, unsigned e) {
    byte type = e & 0x7;
    wd xt = ctx->ivt[type];
    if (xt) {
        ctx->vm.ybak = e >> 8;
        saladcore_execute(ctx, xt, CODEPTR);
    }
}

wd saladforth_find_word(sf_ctx *ctx, const char* tok, wd len) {
    return fth_find_word(ctx, tok, len);
}
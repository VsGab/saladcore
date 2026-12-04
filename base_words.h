#include "saladforth.h"
#include "data.h"


////////////////////////////////////////////////////////////////////
// DICT LOOKUP

static wd fth_find_word(sf_ctx *ctx, const char* tok, wd len) {
    wd tup = dict_lookup(ctx, WORDS, tok, len);
    if (tup < 0) {
        print(" ERR undefined: ");
        ctx->io_write(tok, len);
        print("\n");
        ctx->on_error(0);
    }
    return *TUP_VAL(tup);
}

////////////////////////////////////////////////////////////////////
// PARSING / IO WORDS

#define TOK_OR_END()  (fth_token(ctx), (TIBLEN && TIB[0] != ')'))
#define RECLAIM_PAREN() {if (TIBLEN && TIB[0] == ')') LAST_CHAR = ')';}

static void fth_token(sf_ctx *ctx) {
    TIBLEN = 0;
    int c = LAST_CHAR, len = 0;
    // skip whitespace
    while (c >= 0 && c < '!' ) {
        c = ctx->io_getc();
    }
    LAST_CHAR = c;
    if (0 < c) {
        // read token
        if (c < '*') {
            TIB[0] = c; c = 0; len = 1;
        } else {
            while (len < TIB_SZ && ')' < c) {
                TIB[len++] = c;
                c = ctx->io_getc();
            }
        }
        LAST_CHAR = c;
        TIBLEN = len;
    }
}

static void fth_tick(sf_ctx *ctx) {
    fth_token(ctx);
    wd xt = fth_find_word(ctx, TIB, TIBLEN);
    DPUSH(xt);
}


static wd fth_parsenum(sf_ctx *ctx) {
    int len = TIBLEN;
    int crnt = 0;
    wd res = 0;
    sfassert(len > 0);
    do
    {
        char c = TIB[crnt];
        if (c < '0' || c > '9')
        {
            return -1;
        }
        res = res * 10 + (c - '0');
        len -= 1;
        crnt += 1;
    } while (len > 0);
    return res;
}

static void fth_comment(sf_ctx *ctx) {
    int c = 0;
    while (c >= 0 && c != '\n' ) {
        c = ctx->io_getc();
    }
}

static void fth_print(sf_ctx *ctx) {
    printnum(ctx, DSGET(0));
}

////////////////////////////////////////////////////////////////////
// INLINE METADATA WORDS

static void fth_inline_na(sf_ctx *ctx) {
    MEMSET(CRNT_WORD-1, TAGINL(INL_N));
}

static void fth_inline_binary_commut(sf_ctx *ctx) {
    MEMSET(CRNT_WORD-1, TAGINL(INL_XY_Y_C));
}

static void fth_inline_binary_noncommut(sf_ctx *ctx) {
    MEMSET(CRNT_WORD-1, TAGINL(INL_XY_Y_NC));
}

static void fth_inline_unary(sf_ctx *ctx) {
    MEMSET(CRNT_WORD-1, TAGINL(INL_Y_Y));
}

static void fth_inline_load(sf_ctx *ctx) {
    MEMSET(CRNT_WORD-1, TAGINL(INL_Y_X));
}

static void fth_inline_xval(sf_ctx *ctx) {
    MEMSET(CRNT_WORD-1, TAGINL(INL_N_X));
}

static void fth_inline_yval(sf_ctx *ctx) {
    MEMSET(CRNT_WORD-1, TAGINL(INL_N_Y));
}

static void fth_pushing(sf_ctx *ctx) {
    FUNC_DSIDX += 1;
}

static void fth_popping(sf_ctx *ctx) {
    FUNC_DSIDX -= 1;
}

////////////////////////////////////////////////////////////////////
// COMPILE WORDS

static void fth_ins_(sf_ctx *ctx, byte val) {
    sfassert(CODEPTR < MAX_CODE_SIZE);
    MEMSET(CODEPTR++, val);
}
#define INS(val) fth_ins_(ctx, val)
#define CC_ES_INC() {sfassert(CC_ES_IDX < ES_SZ); CC_ES_IDX++;}

static byte regop_(sf_ctx *ctx, wd base, wd off) {
    sfassert(off < 16); // TODO lit-indexed regops
    return (byte)base+off;
}

#define YRG(i) regop_(ctx, YRG_BASE, i)
#define YRS(i) regop_(ctx, YRS_BASE, i)
#define XRG(i) regop_(ctx, XRG_BASE, i)
#define XRS(i) regop_(ctx, XRS_BASE, i)

static void fth_byte_insert(sf_ctx *ctx) {
    sfassert(DSGET(0) >= 0 && DSGET(0) < 256);
    MEMSET(CODEPTR, DSGET(0));
    CODEPTR += 1;
    DPOP();
}

static int lit_(sf_ctx *ctx, wd val) {
    sfassert(val >= 0);
    // zero is free as lit reg reset after each non-lit instruction
    if (!val) return 0;
    byte lits[16] = {0};
    int len = 0;
    do
    {
        lits[len++] = val & 127;
        val >>= 7;
    } while (val);
    for (int i = 0; i < len; ++i)
    {
        INS(lits[len - i - 1]);
    }
    return len;
}

static void write_lit2(sf_ctx *ctx, int addr, int val) {
    MEMSET(addr+1, val & 127);
    val >>= 7;
    MEMSET(addr, val & 127);
    val >>= 7;
    sfassert(val == 0);
}

static void fth_lit(sf_ctx *ctx) {
    wd num = DSGET(0);
    lit_(ctx, num);
    INS(OP(i_l2y));
    DPOP();
    CC_STATE_SET(Y_FULL);
}

static void drop_(sf_ctx *ctx, int n) {
    sfassert(n >= 0);
    if (!n) return;
    lit_(ctx, n);
    INS(OP(i_dadj));
}

static void fth_paren_open(sf_ctx *ctx) {
    PAREN_DSIDX = FUNC_DSIDX;
}

static void fth_paren_close(sf_ctx *ctx) {
    sfassert(FUNC_DSIDX == PAREN_DSIDX);
}

static void fth_cc_var_ref_(sf_ctx *ctx, int idx) {
    bool inv = (CC_STATE & XY_INV);
    if ((CC_STATE & X_FULL) && (CC_STATE & Y_FULL)) {
        // x->es y->x val->y
        INS(inv ? OP(i_eypu) : OP(i_expu));
        CC_ES_INC();
        INS(inv ? YRG(idx): XRG(idx));
        CC_STATE_TOGGLE(XY_INV);
    } else if(CC_STATE & Y_FULL) {
        // y->x val->y ; lazy, set x and inv bit
        INS(XRG(idx));
        CC_STATE_SET(Y_FULL | X_FULL | XY_INV);
    } else {
        // val->y
        INS(YRG(idx));
        CC_STATE_SET(Y_FULL);
    }
}

static void fth_cc_lit_(sf_ctx *ctx, wd val) {
    bool inv = (CC_STATE & XY_INV);
    if ((CC_STATE & X_FULL) && (CC_STATE & Y_FULL)) {
        // x->es y->x l->y
        INS(inv ? OP(i_eypu) : OP(i_expu));
        CC_ES_INC();
        lit_(ctx, val);
        INS(inv ? OP(i_l2y) : OP(i_l2x));
        CC_STATE_TOGGLE(XY_INV);
    } else if(CC_STATE & Y_FULL) {
        // y->x l->y ; lazy, set x and inv bit
        lit_(ctx, val);
        INS(OP(i_l2x));
        CC_STATE_SET(Y_FULL | X_FULL | XY_INV);
    }  else {
        // l->y
        lit_(ctx, val);
        INS(OP(i_l2y));
        CC_STATE_SET(Y_FULL);
    }
}

static void fth_cc_inline_word_bare_(sf_ctx *ctx, wd xt) {
    byte taglo = MEM(xt-1);
    FUNC_DSIDX += FINL_DSDELTA(taglo);

    while (MEM(xt) != OP(i_ret)) {
        INS(MEM(xt));
        xt += 1;
    }
}

static void fth_cc_inline_word(sf_ctx *ctx, wd xt) {
    byte taglo = MEM(xt-1);
    sfassert(FINL(taglo));
    bool havex = (CC_STATE & X_FULL);
    bool havey = (CC_STATE & Y_FULL);
    byte type= FINL_TYPE(taglo);
    // only INL_XY_Y_NC is INV aware but it requires it
    if ((CC_STATE & XY_INV) && (type != INL_XY_Y_C)
        && (type != INL_XY_Y_NC)) INS(OP(i_xcg));

    switch(type) {
        case INL_XY_Y_NC:
            /* non-comut actually requires the inversion
            canonical stack res of a b - is a-b
            non inv res is y=y-x, thus b-a
            */
        case INL_XY_Y_C:
            sfassert(havey);
            if (!havex) { sfassert(CC_ES_IDX > 0); INS(OP(i_expo)); CC_ES_IDX--; }
            if (type == INL_XY_Y_NC && !(CC_STATE & XY_INV)) INS(OP(i_xcg));
            CC_STATE_UNSET(X_FULL);
            break;
        case INL_Y_X: sfassert(havey && !havex);
            // will not spill on loads, restrict usage
            CC_STATE_SET(X_FULL);
            break;
        case INL_Y_Y: sfassert(havey); break;
        case INL_N_X:
            sfassert(!havex); // only allow as first in expr
            CC_STATE_SET(X_FULL);
            break;
        case INL_N_Y:
            sfassert(!havey); // only allow as first in expr
            CC_STATE_SET(Y_FULL);
            break;
    }
    CC_STATE_UNSET(XY_INV);
    fth_cc_inline_word_bare_(ctx, xt);
}

static bool fth_find_local_(sf_ctx *ctx, wd *res) {
    wd tup = dict_lookup(ctx, LOCALS, TIB, TIBLEN);
    if (tup < 0) return false;
    wd local_idx = *TUP_VAL(tup);
    *res = FUNC_DSIDX - local_idx - 1;
    sfassert(*res >= 0);
    return true;
}

static void fth_cc_next_(sf_ctx *ctx) {
    wd num = fth_parsenum(ctx);
    if (num < 0)
    {
        wd local;
        if (fth_find_local_(ctx, &local)) {
            fth_cc_var_ref_(ctx, local);
        } else {
            wd xt = fth_find_word(ctx, TIB, TIBLEN);
            sfassert(FINL(MEM(xt-1)));
            fth_cc_inline_word(ctx, xt);
        }
    } else {
        fth_cc_lit_(ctx, num);
    }
}

static void fth_compile(sf_ctx *ctx) {
    CC_STATE_CLR(); CC_ES_IDX = 0;
    while(TOK_OR_END()) fth_cc_next_(ctx);
    RECLAIM_PAREN();
}

static wd fth_next_cc_call_arg_(sf_ctx *ctx) {
    wd num = fth_parsenum(ctx);
    if (num < 0)
    {
        wd local;
        if (fth_find_local_(ctx, &local)) {
            INS(YRG(local));
            INS(OP(i_ypu));
            FUNC_DSIDX += 1;
        } else {
            wd xt = fth_find_word(ctx, TIB, TIBLEN);
            wd taglo = MEM(xt-1);
            if (FINL(taglo)) {
                fth_cc_inline_word_bare_(ctx, xt);
            } else {
                return xt;
            }
        }
    } else {
        lit_(ctx, num);
        INS(OP(i_lpu));
        FUNC_DSIDX += 1;
    }
    return 0;
}

static void fth_next_arg_(sf_ctx *ctx) {
    dict_insert(ctx, LOCALS, TIB, TIBLEN, FUNC_DSIDX++);
}

static void fth_args(sf_ctx *ctx) {
    while(TOK_OR_END()) fth_next_arg_(ctx);
    sfassert(FUNC_DSIDX < 8);
    FUNC_STATE |= TAGFUN_HIGH(FUNC_DSIDX,0) << 8;
}

static void fth_vars(sf_ctx *ctx) {
    while(TOK_OR_END()) {
        dict_insert(ctx, LOCALS, TIB, TIBLEN, FUNC_DSIDX++);
        INS(OP(i_lpu));
    }
}


static void fth_let(sf_ctx *ctx) {
    wd val = DSGET(0); DPOP();
    sfassert(TOK_OR_END());
    dict_insert(ctx, LOCALS, TIB, TIBLEN, FUNC_DSIDX++);
    lit_(ctx, val);
    INS(OP(i_lpu));
}

static void fth_set_var(sf_ctx *ctx) {
    // Y can be: arg, last ret of call, previous compile res
    // checking here would require additional metadata
    //sfassert(CC_STATE & Y_FULL);
    sfassert(!(CC_STATE & XY_INV));
    fth_token(ctx);
    sfassert(TIBLEN);

    wd local;
    sfassert(fth_find_local_(ctx, &local));
    INS(YRS(local));
}

static void fth_set_var_x(sf_ctx *ctx) {
    sfassert(!(CC_STATE & XY_INV));
    sfassert(CC_STATE & X_FULL);
    fth_token(ctx);
    sfassert(TIBLEN);

    wd local;
    sfassert(fth_find_local_(ctx, &local));
    INS(XRS(local));
    CC_STATE_UNSET(X_FULL);
}

static void fth_next_ret_(sf_ctx *ctx, int idx) {
    wd local;
    sfassert(fth_find_local_(ctx, &local));
    INS(YRG(local));
    INS(OP(i_eypu));
}

static void fth_ret_y(sf_ctx *ctx) {
    int narg = FNARG();
    drop_(ctx, FUNC_DSIDX - narg);
    FUNC_DSIDX = narg;
    FUNC_STATE |= TAGFUN_HIGH(0,1) << 8;
}

static void fth_ret(sf_ctx *ctx) {
    int idx = 0;
    while (TOK_OR_END())  {
        fth_next_ret_(ctx, idx++);
    }
    if (idx > 0) CODEPTR--; // leave last ret in Y
    // clear the locals off DS, caller clears the args
    int narg = FNARG();
    drop_(ctx, FUNC_DSIDX - narg);
    FUNC_DSIDX = narg;
    sfassert(idx < 16);
    FUNC_STATE |= TAGFUN_HIGH(0,idx) << 8;
}

static void fth_next_ret_use_(sf_ctx *ctx, int ith) {
    wd local;
    sfassert(fth_find_local_(ctx, &local));

    if (ith != 0) INS(OP(i_eypo));
    INS(YRS(local));
}

static void fth_ret_use(sf_ctx *ctx) {
    int i = 0;
    while(TOK_OR_END()) {
        fth_next_ret_use_(ctx, i++);
    }
    RECLAIM_PAREN();
}

////////////////////////////////////////////////////////////////////
// CONTROL FLOW WORDS

static void fth_if(sf_ctx *ctx) {
    DPUSH(CODEPTR);
    INS(0);
    INS(0);
    INS(OP(i_jz));
}

static void fth_endif(sf_ctx *ctx) {
    int start_off = DSGET(0); DPOP();
    int len = CODEPTR - start_off - 3;
    write_lit2(ctx, start_off, len);
}

static void fth_else(sf_ctx *ctx) {
    // insert unconditional jump to skip ELSE body on true
    int start_off = DSGET(0); DPOP();
    DPUSH(CODEPTR);
    INS(0);
    INS(0);
    INS(OP(i_jmp));
    // patch IF offset - skip over JMP above if false
    int len = CODEPTR - start_off - 3;
    write_lit2(ctx, start_off, len);
}

static void fth_begin(sf_ctx *ctx) {
    INS(0);
    INS(0);
    INS(OP(i_jmp));
    DPUSH(CODEPTR);
}

static void fth_while(sf_ctx *ctx) {
    int begin = DSGET(0); DPOP();
    wd cond_begin = CODEPTR;
    fth_compile(ctx);
    wd loop_offset = CODEPTR - begin + 2; // ...cond | lit lit | loop

    write_lit2(ctx, CODEPTR, loop_offset);
    CODEPTR += 2;
    INS(OP(i_loop));
    // patch jump
    wd jmp_offset = cond_begin - begin;
    write_lit2(ctx, begin-3, jmp_offset); // lit lit jmp  | body...
}

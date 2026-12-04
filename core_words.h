#include "saladforth.h"

////////////////////////////////////////////////////////////////////
// CORE WORDS

static void fth_write(sf_ctx *ctx) {
    wd str = DSGET(1), len = DSGET(0);
    ctx->io_write(memaddr(ctx, str, len), len);
}

static void fth_putc(sf_ctx *ctx) {
    char buf[1] = {DSGET(0)};
    ctx->io_write(buf, 1);
}

static void fth_read(sf_ctx *ctx) {
    YBAK = TIBLEN = ctx->io_read(TIB, TIB_SZ);
}

static void fth_getc(sf_ctx *ctx) {
    YBAK = ctx->io_getc();
}

static void fth_global_addr(sf_ctx *ctx) {
    wd n = DSGET(0);
    wd off = GLOBALS_OFFSET + n*sizeof(wd);
    YBAK = off;
}

static void fth_set_ev_handler(sf_ctx *ctx) {
    wd xt = DSGET(1), ev = DSGET(0);
    ctx->ivt[ev & 7] = xt;
    DSADJ(2);
}

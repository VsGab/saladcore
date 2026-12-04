#include "config.h"
#define DEBUG_WORD_DEF 1
#include "defs.h"
#include "saladforth.h"
#include "utils.h"
#include "debug.h"
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>

#define MEMSZ 16384
static byte mem[MEMSZ];

static const char *source;
static int source_ptr;
static int source_len;
static FILE* sf_sf;

static sf_ctx *ctx;

extern void dump_ds(sf_ctx *ctx);
extern void saladcore_init(sf_ctx *ctx);
extern int saladcore_execute(sf_ctx *ctx, wd initial_pc, wd limit);

int str_getc() {
    if (source_ptr < source_len) {
        return source[source_ptr++];
    } else return -1;
}

int file_getc() {
    return getc(sf_sf);
}

void io_write(const void* addr, int len) {
    fwrite((const char*)addr, len, 1, stdout);
    fflush(stdout);
}

void on_error(int code) {
    dump_ds(ctx);
    fflush(stdout);
    abort();
}

sf_ctx ctx_ = {
    .io_getc=file_getc,
    .io_write=io_write,
    .on_error=on_error,
    .mem_sz=MEMSZ,
    .mem=mem,
};

static void set_tib(const char *tok) {
    int n = cslen(tok);
    for (int i = 0; i < n; i++) TIB[i] = tok[i];
    TIBLEN = n;
}

static void test_parsenum() {
    printf(" --------------- %s ------------\n", __func__);
    wd xt = saladforth_find_word(ctx, STR2("parsenum"));
    const char *in[] = {"1234", "0", "12a", "a1", "/", ":", "2147483647"};
    wd out[] = {1234, 0, -1, -1, -1,-1, 2147483647};

    for (int i = 0; i < 6; ++i) {
        printf("TIB: %s\n", in[i]);
        set_tib(in[i]);
        saladcore_execute(ctx, xt, CODEPTR);
        sfassert(YBAK == out[i]);
    }
}

int main() {
    sf_sf = fopen("fth/sf.sf", "r");
    ctx = &ctx_;
    saladcore_init(ctx);
    saladforth_init(ctx);
    saladforth_eval_input(ctx); // eval sf.sf file
    // switch to string eval
    ctx->io_getc = str_getc;
    test_parsenum();
}
#include <stdio.h>
#include <stdlib.h>
#include "config.h"
#include "defs.h"
#include "saladforth.h"

#define MEM_SZ 1<<16
static byte vmmem[MEM_SZ];
static sf_ctx ctx;

extern void saladcore_init(sf_ctx *ctx);

int io_getc() {
    int c = getc_unlocked(stdin);
    return c;
}

void io_write(const void* addr, int len) {
    fwrite(addr, len, 1, stderr);
    fflush(stderr);
}

int io_read(void* addr, int len) {
    return fread_unlocked(addr, 1, len, stdin);
}

void on_error(int code) {
    abort();
}

int main() {
    ctx.io_write = &io_write;
    ctx.io_read = &io_read;
    ctx.io_getc = &io_getc;
    ctx.on_error = &on_error;
    ctx.mem_sz = MEM_SZ;
    ctx.mem = vmmem;
    saladcore_init(&ctx);
    saladforth_init(&ctx);
    saladforth_eval_input(&ctx);
    saladforth_handle_event(&ctx, EVENT_KBD('a'));

    return 0;
}


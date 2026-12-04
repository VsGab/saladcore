#include "defs.h"
#include "saladforth.h"

extern void saladcore_init(sf_ctx *ctx, byte* mem, wd memsz);
extern void js_io_write(const void* addr, int len);
extern int js_io_read(void* addr, int len);
extern void js_on_error(int);

#define MEM_SZ 1<<16
static byte main_mem[MEM_SZ];
static sf_ctx ctx;

// IO
static byte in_buff[256];
static int in_sz = 0;
static int in_ptr = 0;


void read_more() {
    if (in_sz == 0) {
        in_sz = js_io_read(in_buff, sizeof(in_buff));
        in_ptr = 0;
    }
}

int my_getc() {
    read_more();
    if (!in_sz) return -1;
    in_sz -= 1;
    return in_buff[in_ptr++];
}

int main_mem_addr() {
    return (int)&main_mem;
}

int main_mem_bytes() {
    return sizeof(main_mem);
}

void saladcore_js_init() {
    ctx.io_read = js_io_read;
    ctx.io_write = js_io_write;
    ctx.on_error = js_on_error;
    ctx.io_getc = my_getc;
    ctx.mem = main_mem;
    ctx.mem_sz = MEM_SZ;
    saladcore_init(&ctx, main_mem, MEM_SZ);
    saladforth_init(&ctx);
}

void saladcore_js_exec() {
    saladforth_eval_input(&ctx);
}

void saladcore_event(unsigned ev) {
    saladforth_handle_event(&ctx, ev);
}

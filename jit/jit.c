#define  _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <assert.h>
#include <ucontext.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include "jit.h"


static void *running_sfvm_native_code;

void set_running_vm(void* native_code) {
    running_sfvm_native_code = native_code;
}

void* anon_mmap(size_t sz) {
    void *ptr =  mmap(NULL, sz, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
    if (ptr == MAP_FAILED) {
        perror("mmap");
        exit(1);
    }
    return ptr;
}

void* stack_mmap(size_t initial_sz) {
    void *stack_bottom = mmap(NULL, initial_sz,
        PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1, 0
    );
    if (stack_bottom == MAP_FAILED) {
        perror("mmap");
        exit(1);
    }
    return stack_bottom;
}

void enable_exec(sfjit_ctx* ctx) {
    assert(ctx);
    assert(ctx->code_seg != NULL);
    if (mprotect(ctx->code_seg, ctx->code_seg_sz, PROT_READ | PROT_EXEC) == -1) {
        perror("mprotect");
    }
}

void enable_write(sfjit_ctx* ctx) {
    assert(ctx);
    assert(ctx->code_seg != NULL);
    if (mprotect(ctx->code_seg, ctx->code_seg_sz, PROT_READ | PROT_WRITE) == -1) {
        perror("mprotect");
    }
}

sfjit_ctx* init_sfvm_jit(sf_ctx *parent_ctx) {
    size_t max_code_sz = MAX_CODE_SZ_MB*1024*1024; // lazy
    void* code_seg = anon_mmap(max_code_sz);

    sfjit_ctx *ctx = malloc(sizeof(sfjit_ctx));
    *ctx = (sfjit_ctx){
        .code_seg=code_seg,
        .code_ptr=code_seg+NATIVE_ENTRY_SZ,
        .code_seg_sz=max_code_sz,
        .sfvm_mem=parent_ctx->mem,
        .code_map=kh_init_addrs(),
        .nidxv={0},
        .ninfv={0},
        .parent_ctx=parent_ctx,
    };
    kv_init(ctx->nidxv);
    kv_init(ctx->ninfv);
    kv_resize(int, ctx->nidxv, 1024);
    kv_resize(nins_inf, ctx->ninfv, 1024);

    enable_write(ctx); // for fill_trap
    fill_trap(ctx, 0, NATIVE_ENTRY_SZ);
    return ctx;
}

void free_sfvm_jit(sfjit_ctx* ctx) {
    assert(ctx);
    assert(ctx->code_seg != NULL);
    munmap(ctx->code_seg, ctx->code_seg_sz);
    kv_destroy(ctx->ninfv);
    kv_destroy(ctx->nidxv);
    kh_destroy_addrs(ctx->code_map);
}

void saladcore_init_jit(sf_ctx *ctx) {
    assert(ctx->mem);
    ctx->wp = stack_mmap(WP_SZ*sizeof(wd));
    ctx->rs = stack_mmap(RS_SZ*sizeof(ptr));
    ctx->vm.ybak = 0;
    ctx->vm.dsp = DSHIGH;
    ctx->vm.rsp = RSHIGH;
    ctx->vm.esp = DSHIGH;
    ctx->vm.sig_data = ctx;
    ctx->vm.vm_mem = ctx->mem;
    ctx->core_ctx = init_sfvm_jit(ctx);
}

void saladcore_jit_translate(sf_ctx *ctx, int start, int end) {
    enable_write(ctx->core_ctx);
    translate_word((sfjit_ctx*)ctx->core_ctx, start, end);
}

int saladcore_execute(sf_ctx *ctx, int initial_pc, int limit) {
    sfjit_ctx* jit_ctx = (sfjit_ctx*) ctx->core_ctx;
    set_running_vm(jit_ctx->code_seg);
    void *native_addr = sfjit_func_addr(jit_ctx, initial_pc);
    assert(native_addr);
    enable_exec(jit_ctx);

    sfvm_call(&ctx->vm, native_addr);
    return 0;
}

void crash_printnum( uint64_t num) {
    char buf[16];
    for (int i = 0; i < 16; ++i) buf[i] = '0';
    int i = 14;
    while(num && i > 0) {
        buf[i--] = (num % 10) + '0';
        num /= 10;
    }
    buf[15] = 0;
    write(STDERR_FILENO, buf, sizeof(buf));
}

static void sigsegv_handler(int sig, siginfo_t *info, ucontext_t *ucontext) {
    write(STDERR_FILENO, "CRASHED @ <", 11);

    if (running_sfvm_native_code) {
        void* rip = (void*)ucontext->uc_mcontext.gregs[REG_RIP];
        int64_t native_offset = rip - running_sfvm_native_code;
        crash_printnum((uint64_t)rip);
        write(STDERR_FILENO, " ", 1);
        if (rip != 0)
            crash_printnum(native_offset);
    }
    write(STDERR_FILENO, ">\n", 2);

    exit(1);
}

void init_crash_handler() {
    // separate stack needed for execution of signal handler
    // original rsp is restored, returning as in signal case, with code 127
    stack_t ss;
    struct sigaction sa;

    ss.ss_sp = malloc(SIGSTKSZ);
    ss.ss_size = SIGSTKSZ;
    ss.ss_flags = SA_SIGINFO;
    sigaltstack(&ss, NULL);

    sa.sa_sigaction = (void *)sigsegv_handler;
    sigemptyset (&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_NODEFER | SA_ONSTACK;

    sigaction(SIGSEGV, &sa, NULL);
}

void write_entry(sfjit_ctx *ctx, int xt);

void saladcore_save_img(sf_ctx *ctx, const char* path, wd xt) {
    sfjit_ctx* jit_ctx = (sfjit_ctx*) ctx->core_ctx;
    if (xt) {
        enable_write(jit_ctx);
        write_entry(jit_ctx, xt);
    }
    int out_fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    write(out_fd, jit_ctx->code_seg, JIT_HERE_IDX(jit_ctx));
    fsync(out_fd);
    close(out_fd);
}


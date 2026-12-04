#pragma once
////////////////////////////////////////////////////////////////////
// COMMON DEFS FOR SALADFORTH AND VM
typedef unsigned char byte;
typedef __INT32_TYPE__ wd;
typedef __UINTPTR_TYPE__ ptr;
#ifndef bool
    #define bool byte
    #define true 1
    #define false 0
#endif
#define STR2(s) (s), (sizeof(s) - 1)

// Interface
typedef void (*iowritehandler)(const void* addr, int len);
typedef int (*ioreadhandler)(void* addr, int len);
typedef void (*errorhandler)(int);
typedef void (*wordhandler)(void *ctx, int start, int end);
typedef int (*iogetc)();

// Workspace - DS and RS
#define WP_SZ 1024 // DS + ES
#define RS_SZ 1024
#define ES_SZ 64 // so it can fit in 256B, for single byte ESP
#define DS_SZ (WP_SZ-ES_SZ)

struct __attribute__((packed)) sfvm_state {
    void *c_rsp;
    wd *dsp;
    ptr *rsp;
    wd *esp;
    void *vm_mem;
    void *sig_data;
    long ybak;
};

// Context - core + saladforth
typedef struct __attribute__((packed, aligned(8))) {
    struct sfvm_state vm;

    // platform-set
    iogetc io_getc;
    iowritehandler io_write;
    ioreadhandler io_read;
    errorhandler on_error;
    wordhandler on_word_end;

    // VM-set
    wd *wp; // data stacks
    ptr *rs; // return stack
    // code and data memory
    byte *mem; // also in vm
    int mem_sz;
    void *globals; // cache ptr
    // JIT context
    void *core_ctx;
    // event handler xt's
    wd ivt[8];
} sf_ctx;

int fth_abort(sf_ctx *ctx, const char *file, int filesz, int line);

#ifdef SF_NDEBUG
    #define sfassert(cond) (cond)
#else
    #define sfassert(cond) ( cond ? 0 : fth_abort(ctx, STR2(__FILE__), __LINE__) )
#endif
#define error(msg) {ctx->io_write(STR2(msg)); ctx->on_error(0);}
#define print2(msg,len) ctx->io_write(msg, len)
#define print(msg) ctx->io_write(STR2(msg))

#define DSHIGH (ctx->wp+DS_SZ)
#define RSHIGH (ctx->rs+RS_SZ)
#define DSPW (ctx->vm.dsp)
#define RSPW (ctx->vm.rsp)
#define ESPW (ctx->vm.esp)
#define YBAK (ctx->vm.ybak)

#define DSGET(off) (sfassert(DSPW+off<DSHIGH), *(DSPW+off))
#define DSSET(off, val) {sfassert(DSPW+off<DSHIGH); *(DSPW + off)=val;}
#define DPOP() {sfassert(DSPW<DSHIGH); DSPW += 1;}
#define DPUSH(val) { sfassert(DSPW>ctx->wp); DSPW -= 1; *DSPW = val; }
#define DSS (DSHIGH-DSPW)
#define DSADJ(diff) {sfassert(DSPW+diff<=DSHIGH); DSPW += diff;}
#define DSRES(diff) {sfassert(DSPW-diff>ctx->wp); DSPW -= diff;}

#define RPUSH(val) { sfassert(RSPW>ctx->rs); RSPW -= 1; *RSPW = val; }
#define RPOP()  {sfassert(RSPW<RSHIGH); RSPW += 1;}
#define RTOS (sfassert(RSPW<RSHIGH), *RSPW)

#define INC_PTR_AL(p) ((wd *)(((ptr)(p) & ~(ptr)0xFF) | (((ptr)(p) + sizeof(wd)) & 0xFF)))
#define DEC_PTR_AL(p) ((wd *)(((ptr)(p) & ~(ptr)0xFF) | (((ptr)(p) - sizeof(wd)) & 0xFF)))
#define ETOS (*ESPW)
#define EPUSH(val) {ESPW=INC_PTR_AL(ESPW); *ESPW = val;}
#define EPOP() {ESPW=DEC_PTR_AL(ESPW);}

// CHECKED VM MEMORY HELPERS
static inline byte memld(sf_ctx *ctx, wd addr) {
    sfassert(addr>=0 && addr<ctx->mem_sz);
    return ctx->mem[addr];
}
static inline void memst(sf_ctx *ctx, wd addr, byte val) {
    sfassert(addr>=0 && addr<ctx->mem_sz);
    ctx->mem[addr]=(val);
}
static inline void* memaddr(sf_ctx *ctx, wd addr, wd len) {
    sfassert(addr>=0 && addr<ctx->mem_sz);
    sfassert(addr+len <= ctx->mem_sz);
    return &ctx->mem[addr];
}
#define MEM(addr) memld(ctx, addr)
#define MEMSET(addr, val) memst(ctx, addr, val)
#define MEMB(addr) (byte*)memaddr(ctx, addr, 1)
#define MEMC(addr) (char*)memaddr(ctx, addr, 1)

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include "opcodes.h"
#include "jit.h"
#include "debug.h"



////////////////////////////////////////////////////////////////////
// X64 INSTRUCTIONS

#define ES_STRIDE sizeof(wd)
#define DS_STRIDE sizeof(wd)

static inline nins sig(byte idx) {
    nins r = {.ins={0xc7, 0xc3, idx, 0, 0, 0, 	 // mov ebx, idx
                    0x41, 0xff, 0xd1}, .sz=9};  // call *r9
    return r;
}

static inline nins l2y(int32_t val) {
    nins r = {.ins={0xc7, 0xc0, 0, 0, 0 ,0}, .sz=6}; 	 // mov eax, val
    *(int32_t*)(r.ins+2) = val;
    return r;
}

static inline nins lpu(int32_t val) {
    nins r = {.ins={0x48, 0x83, 0xed, DS_STRIDE, // sub rbp, 4
                    0xc7, 0x45, 0x0, 0,0,0,0}, .sz=11}; // mov dword [rbp], val
    *(int32_t*)(r.ins+7) = val;
    return r;
}

static inline nins l2x(int32_t val) {
    nins r = {.ins={0xc7, 0xc3, 0, 0, 0 ,0}, .sz=6}; 	 // mov ebx, val
    *(int32_t*)(r.ins+2) = val;
    return r;
}

static inline nins yrg(byte idx) {
    assert(idx < 16);
    return (nins){.ins = {0x8b, 0x45, DS_STRIDE*idx}, .sz=3}; // mov eax, [rbp+i8]
}

static inline nins xrg(byte idx) {
    assert(idx < 16);
    return (nins){.ins = {0x8b, 0x5d, DS_STRIDE*idx}, .sz=3}; // mov ebx, [rbp+i8]
}

static inline  nins yrs(byte idx) {
    assert(idx < 16);
    return (nins){.ins = {0x89, 0x45, DS_STRIDE*idx}, .sz=3}; // mov [rbp+i8], eax
}

static inline nins xrs(byte idx) {
    assert(idx < 16);
    return (nins){.ins = {0x89, 0x5d, DS_STRIDE*idx}, .sz=3}; // mov [rbp+i8], ebx
}

static inline nins shr(byte shift) {
    return (nins){.ins = {0xc1, 0xe8, shift}, .sz= 3}; // shr eax, shift
}

static inline nins shl(byte shift) {
    return (nins){.ins = {0xc1, 0xe0, shift}, .sz= 3}; // shl eax, shift
}

static inline nins jnz_loop(int offset) {
    offset -= 8; // ins size
    nins r = {.ins = {0x85, 0xc0,    // test eax, eax
                      0x0f, 0x85, 0,0,0,0}, .sz= 8}; // jnz rel32
    *(int32_t*)(r.ins+4) = offset;
    return r;
}

static inline nins jl_loop(int offset) {
    offset -= 8; // ins size
    nins r = {.ins = {0x39, 0xd8,    // 	cmp eax, ebx
                      0x0f, 0x8c, 0,0,0,0}, .sz= 8}; // jl rel32
    *(int32_t*)(r.ins+4) = offset;
    return r;
}

static inline nins dsadj(int delta) {
    assert(delta < 32);
    return (nins){.ins={0x48, 0x83, 0xc5, delta*DS_STRIDE}, .sz=4}; // add rbp, 4
}

sc_nins ret = {.ins={ 0xC3 }, .sz=1}; // ret
sc_nins swap = {.ins={ 0x93}, .sz=1}; // xchg eax, ebx
sc_nins add = {.ins={ 0x01, 0xd8}, .sz=2}; // add eax, ebx
sc_nins sub = {.ins={ 0x29, 0xd8}, .sz=2}; // sub eax, ebx
sc_nins and = {.ins={ 0x21, 0xd8 }, .sz=2}; // and eax, ebx
sc_nins neg = {.ins={ 0xf7, 0xd8 }, .sz=2}; // neg eax
sc_nins xor = {.ins={ 0x31, 0xd8 }, .sz=2}; // xor eax, ebx
sc_nins clz = {.ins={ 0xf3, 0x0f, 0xbd, 0xc0 }, .sz=4}; // lzcnt eax, eax
//sc_nins not = {.ins={ 0xf7, 0xd0 }, .sz=2}; // not eax
sc_nins not = {.ins={0x85,0xc0, 0x0f,0x94,0xc0, 0x0f,0xb6,0xc0}, .sz=8}; // test; sete al; movzx
sc_nins inc = {.ins={ 0xff, 0xc0 }, .sz=2}; // inc eax
sc_nins dec = {.ins={ 0xff, 0xc8 }, .sz=2}; // dec eax
sc_nins bor = {.ins={ 0x09, 0xd8}, .sz=2}; // or eax,ebx
sc_nins less = {.ins={ 0x39, 0xd8, // cmp eax, ebx
                      0x0f, 0x9c, 0xc0, // setl al
                      0x0f, 0xb6, 0xc0 // movzx dword eax, al
                    }, .sz=8};
sc_nins eq = {.ins={ 0x39, 0xd8, // cmp eax, ebx
                     0x0f, 0x94, 0xc0, // sete al
                     0x0f, 0xb6, 0xc0 // movzx dword eax, al
                    }, .sz=8};
sc_nins ypu = {.ins={0x48, 0x83, 0xed, sizeof(wd), // sub rbp, 4
                     0x89, 0x45, 0}, .sz=7}; // mov [rbp], eax
sc_nins stop = {.ins={0xCC}, .sz=1};
sc_nins expu = {.ins={0x80, 0xc2, ES_STRIDE, // 		add dl, 8
                     0x89, 0x1a}, .sz=5};  // 	mov [rdx], ebx
sc_nins expo = {.ins={0x8b, 0x1a,     //  mov ebx, [rdx]
                     0x80, 0xea, ES_STRIDE }, .sz=5};     // 	sub dl, 8
sc_nins eypu = {.ins={0x80,0xc2,ES_STRIDE, 0x89,0x02}, .sz=5}; // add dl,S; mov [rdx],eax
sc_nins eypo = {.ins={0x8b,0x02, 0x80,0xea,ES_STRIDE}, .sz=5}; // mov eax,[rdx]; sub dl,S

sc_nins st = {.ins= {0x41, 0x88, 0x1c, 0x00}, .sz=4};  // mov [r8+rax], bl
                    //0xc1, 0xeb, 0x08 }, .sz=7}; // shr ebx, 8

sc_nins ld = {.ins={0x41,0x0f,0xb6,0x1c,0x00}, .sz=5}; // movzx ebx, byte [r8+rax]
sc_nins sxld = {.ins={ 0x41, 0x0f, 0xbe, 0x1c, 0}, .sz=5}; // 	movsx dword ebx, [r8+rax]

#define JMP_REL32_OFF 1
#define JZ_REL32_OFF 4
sc_nins jmp = {.ins = { 0xe9, 0,0,0,0}, .sz= 5}; // JMP rel32
sc_nins jz = {.ins = {0x85, 0xc0, // test eax, eax
                     0x0F, 0x84, 0,0,0,0}, .sz = 8}; // JE rel32

// extended instructions
sc_nins imul = {.ins = { 0x0f, 0xaf, 0xc3 }, .sz=3}; // imul eax, ebx

sc_nins ld32 = {.ins = { 0x41, 0x8b, 0x1c, 0}, .sz=4}; // 	mov ebx, [r8+rax]
sc_nins st32 = {.ins = { 0x41, 0x89, 0x1c, 0}, .sz=4}; // 	mov [r8+rax], ebx

////////////////////////////////////////////////////////////////////
// TRANSLATION
void append_ins_exec_mem(sfjit_ctx *p, nins ins) {
    assert(p->code_ptr + ins.sz < p->code_seg + p->code_seg_sz);
    memcpy(p->code_ptr, ins.ins, ins.sz);
    p->code_ptr += ins.sz;
}

nins call_ins(sfjit_ctx *ctx, int xt) {
    byte* native_dst_addr = sfjit_func_addr(ctx, xt);
    assert(native_dst_addr);
    int32_t rel_offset = native_dst_addr - ctx->code_ptr;

    nins i = {.ins = {0xe8, 0,0,0,0}, .sz=5};
    int32_t *offset = (int32_t*)(i.ins+1);
    *offset = rel_offset-5; // offset = target - after_call_addr
    return i;
}

nins entry_ins(sfjit_ctx *ctx, int xt, int from_native) {
    int32_t native_dst_addr = JIT_FUNC_IDX(ctx, xt);
    int32_t rel_offset = native_dst_addr - from_native;

    nins i = {.ins = {0xe8, 0,0,0,0,  0xC3}, .sz=6}; // call, ret
    int32_t *offset = (int32_t*)(i.ins+1);
    *offset = rel_offset-5; // offset = target - after_call_addr
    return i;
}

static nins_inf next_ins_at(sfjit_ctx *ctx, int target) {
    while(kv_A(ctx->nidxv, target) == 0 && target < ctx->nidxv.n) target++;
    assert(target < ctx->nidxv.n);
    int ninf_index = kv_A(ctx->nidxv, target) - 1;
    return kv_A(ctx->ninfv, ninf_index);
}


nins loop_ins(sfjit_ctx *ctx, int loop_rel_voff, int rel_jmp_sz) {
    assert(ctx->ninfv_crnt > 0); // cannot have loop as first ins
    int rel_dst_addr = loop_rel_voff - rel_jmp_sz;
    assert(rel_dst_addr >= 0);

    nins_inf target_ins = next_ins_at(ctx, rel_dst_addr);
    nins_inf prev_ins = kv_A(ctx->ninfv, ctx->ninfv_crnt-1); // prev

    if (prev_ins.vins == OP(i_less)) {
        nins res = jl_loop(target_ins.noff - prev_ins.noff);
        res.del = JIT_HERE_IDX(ctx) - prev_ins.noff;
        return res;
    }
    return jnz_loop(target_ins.noff - JIT_HERE_IDX(ctx));
}

void fill_trap(sfjit_ctx *ctx, int start, int end) {
    for(int i = start; i < end; ++i) {
        ctx->code_seg[i] = 0xCC; // int3
    }
}

static inline void push_fwjmp(sfjit_ctx *ctx) {
    kv_push(int, ctx->fwjmp, ctx->ninfv_crnt);
}

nins translate_op_ins(sfjit_ctx *ctx , unsigned char op, int rel_voff) {
    switch(op) {
        case i_add: return add;
        case i_sub: return sub;
        case i_and: return and;
        case i_or: return bor;
        case i_inc: return inc;
        case i_dec: return dec;
        case i_neg: return neg;
        case i_xor: return xor;
        case i_clz: return clz;
        case i_eq: return eq;
        case i_less: return less;
        case i_shl: return shl(ctx->lit);
        case i_shr: return shr(ctx->lit);
        case i_expu: return expu;
        case i_expo: return expo;
        case i_eypo: return eypo;
        case i_eypu: return eypu;
        case i_ypu: return ypu;
        case i_lpu: return lpu(ctx->lit);
        case i_dadj: return dsadj(ctx->lit);
        case i_l2y: return l2y(ctx->lit);
        case i_l2x: return l2x(ctx->lit);
        case i_not: return not;
        case i_xcg: return swap;
        case i_wld: return ld32;
        case i_wst: return st32;
        case i_ld: return ld;
        case i_st: return st;
        case i_mul: return imul;
        case i_sxld: return sxld;

        // TODO i_ycall needs sfjit_func_addr wrapper via sig
        case i_loop: return loop_ins(ctx, rel_voff, ctx->lit);
        case i_jmp: push_fwjmp(ctx); return jmp;
        case i_jz: push_fwjmp(ctx); return jz;
        case i_sig: return sig(ctx->lit);
        case i_call: return call_ins(ctx, ctx->lit);
        case i_ret: return ret;
        case i_halt: return stop;
        default: fprintf(stderr, "\nillegal op %d\n", op); abort();
    }
}

void write_entry(sfjit_ctx *ctx, int xt) {
    nins entry = entry_ins(ctx, xt, 0);
    assert(entry.sz < NATIVE_ENTRY_SZ);
    memcpy(ctx->code_seg, entry.ins, entry.sz);
}

nins translate_ins(sfjit_ctx *ctx , int addr, int rel_voff) {
    byte vins = ctx->sfvm_mem[addr];
    if (!(vins & NON_LIT_BIT)) {
        ctx->lit = (ctx->lit<<7) | vins;
        kv_a(int, ctx->nidxv, rel_voff) = 0; // no native ins at rel_voff
        return (nins){0};
    }
    nins crnt_nins = {0};
    // non-lit
    if ((vins >> 6 ) & 1) {
        int off = vins & 15;
        switch((vins & 48) >> 4) {
        case XRG_INS: crnt_nins = xrg(off); break;
        case YRS_INS: crnt_nins = yrs(off);  break;
        case YRG_INS: crnt_nins = yrg(off); break;
        case XRS_INS: crnt_nins = xrs(off); break;
        }
    } else {
        crnt_nins = translate_op_ins(ctx, vins & 63, rel_voff);
    }
    nins_inf ninf = {
        .lit= ctx->lit,
        .noff=JIT_HERE_IDX(ctx),
        .voff=rel_voff,
        .vins=vins,
        .nsz=crnt_nins.sz,
    };
    kv_a(nins_inf, ctx->ninfv, ctx->ninfv_crnt) = ninf;
    kv_a(int, ctx->nidxv, rel_voff) = 1+ctx->ninfv_crnt++;
    ctx->lit = 0; // clear lit after non-lit instruction

    //fth_print_ins(ctx->parent_ctx, vins);
    return crnt_nins;
}


int fwjmp_rel32_off(byte ins) {
    switch(ins) {
        case OP(i_jmp): return JMP_REL32_OFF;
        case OP(i_jz): return JZ_REL32_OFF;
        default: fprintf(stderr,"\ninvalid jmp op %d\n", ins); abort();
    }
}

void patch_ins(sfjit_ctx *ctx , int ninfv_crnt) {
    nins_inf inf = kv_A(ctx->ninfv, ninfv_crnt);
    int target_vaddr =  inf.voff + inf.lit + 1;
    nins_inf target_ins = next_ins_at(ctx, target_vaddr);
    int32_t native_off = target_ins.noff - inf.noff - inf.nsz;
    int32_t *rel32 = (int32_t*)(ctx->code_seg + inf.noff + fwjmp_rel32_off(inf.vins));
    *rel32 = native_off;
}

void* translate_word(sfjit_ctx *ctx, int func_begin, int func_end) {
    assert(ctx->sfvm_mem[func_end-1] == OP(i_ret));
    //printf("JIT XT %d @ native 0x%lx\n", func_begin, JIT_HERE_IDX(ctx));

    void* native_func_begin = ctx->code_ptr;
    ctx->fwjmp.n = 0;
    ctx->nidxv.n = 0;
    ctx->ninfv_crnt = 0;
    ctx->lit = 0;

    // insert mapping of VM address (func_begin) to native address
    int kh_ret;
    khiter_t k = kh_put_addrs(ctx->code_map, func_begin, &kh_ret);
    assert(kh_ret >= 0);
    kh_value(ctx->code_map, k) = native_func_begin;

    // translate all bytecode instruction - forward jumps have 0 placehoders
    for (int i = func_begin; i < func_end ; ++i) {
        int rel_voff = i-func_begin;
        nins crnt_nins = translate_ins(ctx, i, rel_voff);
        ctx->code_ptr -= crnt_nins.del;
        if (crnt_nins.del)
            kv_A(ctx->ninfv, ctx->ninfv_crnt-1).noff -= crnt_nins.del;
        append_ins_exec_mem(ctx, crnt_nins);
    }

    // patch forward jumps
    for (int i = 0; i < ctx->fwjmp.n; ++i) {
        patch_ins(ctx, kv_A(ctx->fwjmp, i));
    }

    return native_func_begin;
}
#include "defs.h"
#include "utils.h"

////////////////////////////////////////////////////////////////////
// DEBUG UTILS

static const char* OPCODE_STR[64] = {
    "add", "sub", "and", "or", "inc", "dec", "shl", "shr",
    "xcg", "l2y", "neg", "l2x","xor", "less", "not", "dadj",
    "clz", "eq", "?", "?", "?", "?", "?", "?",
    "?", "?", "?", "?", "?", "?", "?", "mul",
    "eypo", "eypu", "expo", "expu", "lpu", "?", "?", "ypu",
    "wld", "wst", "ld", "st", "?", "?", "?", "?",
    "sxld", "?", "?", "?", "?", "?", "?", "?",
    "ycall", "jmp", "loop", "jz", "sig", "call", "ret", "halt",
};

static void fth_print_ins(sf_ctx *ctx, byte ins) {
    if (ins < 128) {printnum(ctx, (unsigned char)ins);}
    else if (ins < XRS_BASE) {
        int op = ins-128;
        printcstr(ctx, OPCODE_STR[op]);
    }
    else if (ins < XRG_BASE) {printcstr(ctx, "xrs/"); printnum(ctx, ins-XRS_BASE);}
    else if (ins < YRS_BASE) {printcstr(ctx, "xrg/"); printnum(ctx, ins-XRG_BASE);}
    else if (ins < YRG_BASE) {printcstr(ctx, "yrs/"); printnum(ctx, ins-YRS_BASE);}
    else {printcstr(ctx, "yrg/"); printnum(ctx, ins-YRG_BASE);}
}

static inline void fth_dis(sf_ctx *ctx, int start, int end) {
    print(" [ ");
    for(int i = start; i < end; ++i) {
        fth_print_ins(ctx, MEM(i));
        print(" ");
    }
    print("]\n");
}

static inline void dump_ds(sf_ctx *ctx) {
    print(" [ ");
    for (wd *p = DSHIGH-1; p >= DSPW; --p) {
         printnum(ctx, *p);
         print(" ");
    }
    print("]\n");
}

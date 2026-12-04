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

static sf_ctx *ctx;

extern void dump_ds(sf_ctx *ctx);
extern void saladcore_init(sf_ctx *ctx);

int io_getc() {
    if (source_ptr < source_len) {
        return source[source_ptr++];
    } else return -1;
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
    .io_getc=io_getc,
    .io_write=io_write,
    .on_error=on_error,
    .mem_sz=MEMSZ,
    .mem=mem,
};


#define eval(str) {source_len=sizeof(str); source_ptr=0; source = str; saladforth_eval_input(ctx);}

extern void fth_begin_def(sf_ctx *ctx);

void setup() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": + 128 b, xy-y ; : wld 168 b, y-xy ; : 1+ 132 b, y-y ;");
    eval(": xpu  165 b,  il ^ ; : ypu  167 b,  il ^ ;");
    eval(": ld  170 b, y-xy ; : _ -y ; : / 1 b, 143 b, v ;");
    eval(": ><  136 b, y-y ; : wst 169 b, xy~y ; ")

}

void test_lit_multi_binop() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test1 (of a b c) (. 10 25 40 100 + + +) to a ;");
    eval("1 2 3 test1");
    sfassert(DSGET(2) == 100+40+25+10);
    sfassert(3 == DSS);
    DSADJ(3);
}

void test_arg_multi_binop() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test2 (of a b c d) (. a b c d + + +) to a ;");
    eval("1 3 10 100 test2 ds");
    sfassert(DSGET(3) == 114);
    sfassert(4 == DSS);
    DSADJ(4);
}

void test_load() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test3 (of a b c) (. a wld 1+) to b xto c ;");
    wd *val = (wd*)&ctx->mem[512];
    *val = 9999;
    eval("512 2 3 test3");
    sfassert(DSGET(0) == 9999);
    sfassert(DSGET(1) == 513);
    sfassert(3 == DSS);
    DSADJ(3);
}

void test_var_wo_ret() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test4 (of a b) (var c) (. a b +) to c ;");
    eval("2 3 test4 ds");
    sfassert(5 == DSGET(0));
    sfassert(3 == DSS);
    DSADJ(3);
}

void test_var_w_ret() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test5 of a b) var c) (. a b +) to c ret c) ;");
    eval("2 3 test5 ds");
    sfassert(3 == DSS);
    sfassert(5 == DSGET(0));
    DSADJ(3);
}

void test_cc_to() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": answer (var a b) (. 42) to a (. 314) to b (ret a b) ;");
    eval(": test6 (of a b c) (! answer => a b) ;");
    eval("1 2 3 test6 ds");
    sfassert(3 == DSS);
    sfassert(DSGET(1) == 42);
    sfassert(DSGET(2) == 314);
    DSADJ(3);
}


void test_y_chain() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": drop 1 b, 143 b, il v ;");
    eval(": >>  167 b,  il ^ ;");
    eval(": answer (var a) (. 42) to a (ret a) ;");
    eval(": print (of i) drop ;");
    eval(": test7 (of a) (! answer !>> print) (. 69) to a ;");
    eval("99 test7");
    sfassert(1 == DSS);
    sfassert(DSGET(0) == 69);
    DSADJ(1);
}

void test_dict() {
    printf(" --------------- %s ------------\n", __func__);
    eval(" hmap s\"test\" | 99 sh, "); // only hmap arr left on ds
    eval(" s\"test\" |  *sh val ds");
    sfassert(3 == DSS);
    sfassert(DSGET(0) == 99);
    DSADJ(3);
}

void test_strappend() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": ARENA    6 GL i, / -y ;")
    eval(": global: var gl) !GL to gl (. ARENA gl wst) ret) ;")
    eval(": name global: s\"world\" | i, _ret ;");
    eval("s\"hello \" name s+ 10 ch | puts");
    // smoke test only, should print hello world and newline
    sfassert(1 == DSS);
    DSADJ(1);
}


void test_many_ret() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test8-es of a b c d e f) ret a b c d e f) ;");
    eval(": test8 of q w e r t y) (! q w e r t y test8-es => q w e r t y) ret) ;");
    eval("3 4 5 6 7 8 test8");
    sfassert(6 == DSS);
    sfassert(DSGET(0) == 3);
    sfassert(DSGET(1) == 4);
    sfassert(DSGET(2) == 5);
    sfassert(DSGET(3) == 6);
    sfassert(DSGET(4) == 7);
    sfassert(DSGET(5) == 8);
    DSADJ(6);
}

void test_store() {
    printf(" --------------- %s ------------\n", __func__);
    wd *val = (wd*)&ctx->mem[512];
    eval(": test9.1 (of a b) (. a b wst) ;");
    eval(": test9.2 (of a b) (. 1 a b wst) ;");
    eval("512 99 test9.1");
    sfassert(99 == *val);
    sfassert(2 == DSS);
    DSADJ(2);
    eval("512 88 test9.2");
    sfassert(88 == *val);
    sfassert(2 == DSS);
    DSADJ(2);
}


void test_y_ret() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test10.1 (. 41) ;");
    eval(": test10.2 !test10.1 (. _ 1+) _ret ;");
    eval("test10.2 ds");
    sfassert(1 == DSS);
    sfassert(DSGET(0) == 42);
    DSADJ(1);
}

void test_ret_to_ds() {
    printf(" --------------- %s ------------\n", __func__);
    eval(": test11 8 =: a 7 =: b 6 =: c 5 =: d  ret a b c d);");
    eval("test11 ds"); // ds_to_es reverts ret values back
    sfassert(4 == DSS);
    sfassert(DSGET(0) == 5);
    sfassert(DSGET(1) == 6);
    sfassert(DSGET(2) == 7);
    sfassert(DSGET(3) == 8);
    DSADJ(4);
}

int main() {
    ctx = &ctx_;
    saladcore_init(ctx);
    saladforth_init(ctx);
    setup();

    test_lit_multi_binop();
    test_arg_multi_binop();
    test_load();
    test_store();
    test_var_wo_ret();
    test_var_w_ret();
    test_cc_to();
    test_y_chain();
    test_dict();
    test_many_ret();
    test_strappend();
    test_y_ret();
    test_ret_to_ds();
}
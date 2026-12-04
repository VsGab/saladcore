#pragma once

////////////////////////////////////////////////////////////////////
// VM INSTRUCTIONS

#define i_add 0
#define i_sub 1
#define i_and 2
#define i_or 3
#define i_inc 4
#define i_dec 5
#define i_shl 6
#define i_shr 7
#define i_xcg 8
#define i_l2y 9
#define i_neg 10
#define i_l2x 11
#define i_xor 12
#define i_less 13
#define i_not 14
#define i_dadj 15
#define i_clz 16
#define i_eq 17
//
#define i_mul 31
#define i_eypo 32
#define i_eypu 33
#define i_expo 34
#define i_expu 35
#define i_lpu 36
//
#define i_ypu 39
#define i_wld 40
#define i_wst 41
#define i_ld 42
#define i_st 43
/*
// lit-indexed X/Y get/set
#define i_xld 44
#define i_xst 45
#define i_yld 46
#define i_yst 47
*/
#define i_sxld 48 // sign extend ld

#define i_ycall 56
#define i_jmp 57
#define i_loop 58
#define i_jz 59
#define i_sig 60
#define i_call 61
#define i_ret 62
#define i_halt 63

#define XRS_INS 0
#define XRG_INS 1
#define YRS_INS 2
#define YRG_INS 3

#define NON_LIT_BIT 128
#define TOS_REL_OP_BIT 64

#define OP(n) (128+n)
#define YRG_BASE 240
#define YRS_BASE 224
#define XRG_BASE 208
#define XRS_BASE 192

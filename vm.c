#include "config.h"
#include "defs.h"
#include "opcodes.h"
#include "debug.h"

// STATE
static bool halted = true;
static wd xreg, yreg, lreg;
static int pc, next_pc;

extern void saladforth_on_sig(wd sig, sf_ctx* ctx);

static wd __attribute__((aligned(256))) wp[WP_SZ];
static ptr rs[RS_SZ];

#define SWAP(a, b)   \
do {                 \
    __typeof__(a) temp = a;    \
    a = b;           \
    b = temp;        \
} while(0)

#define INVALID (-1)

wd load_word(sf_ctx *ctx, wd addr) {
  sfassert(addr>=0 && addr<ctx->mem_sz-sizeof(wd));
  return *(wd*)(ctx->mem+addr);
}

void store_word(sf_ctx *ctx, wd addr, wd val) {
  sfassert(addr>=0 && addr<ctx->mem_sz-sizeof(wd));
  *(wd*)(ctx->mem+addr) = val;
}

void trace_ins(sf_ctx *ctx, wd pc, byte ins) {
  printnum(ctx, pc);
  print(": ");
  fth_print_ins(ctx, ins);
  print(" x=");
  printnum(ctx, xreg);
  print(" y=");
  printnum(ctx, yreg);
  print("\n");
}

int exec_op_insn(sf_ctx *ctx, byte op) {
  switch (op)
  {
    case i_add: yreg += xreg; break;
    case i_sub: yreg -= xreg; break;
    case i_and: yreg &= xreg; break;
    case i_or:  yreg |= xreg; break;
    case i_inc: yreg++;       break;
    case i_dec: yreg--;       break;
    case i_shl: yreg <<= lreg;   break;
    case i_shr: yreg = (unsigned)yreg >> lreg;   break;
    case i_l2y: yreg = lreg ; break;
    case i_neg: yreg = -yreg; break;
    case i_l2x: xreg = lreg ; break;
    case i_xor: yreg ^= xreg; break;
    case i_less: yreg = yreg < xreg; break;
    case i_not: yreg = !yreg;  break;
    case i_clz: yreg = __builtin_clz(yreg); break;
    case i_eq: yreg = yreg == xreg;  break;

    case i_expo: xreg = ETOS; EPOP(); break;
    case i_expu: EPUSH(xreg); break;
    case i_eypo: yreg = ETOS; EPOP(); break;
    case i_eypu: EPUSH(yreg); break;

    case i_lpu: DPUSH(lreg); break;
    case i_ypu: DPUSH(yreg); break;
    case i_wld: xreg = load_word(ctx, yreg); break;
    case i_wst: store_word(ctx, yreg, xreg); break;
    case i_xcg: SWAP(xreg, yreg);   break;
    case i_dadj: DSADJ(lreg); break;
    case i_ld:  xreg = MEM(yreg); break;
    case i_st: MEMSET(yreg, xreg & 0xff); break;

    case i_ycall: RPUSH(next_pc);
                 next_pc = yreg;
                 break;
    case i_jmp:  next_pc = pc + lreg + 1; break;
    case i_loop: if (yreg) next_pc = pc - lreg; yreg=INVALID; break;
    case i_jz: if (!yreg) next_pc = pc + lreg + 1; yreg=INVALID; break;
    case i_sig: return lreg;
    case i_call: RPUSH(next_pc);
                 next_pc = lreg;
                 break;
    case i_ret: if (!RTOS) {halted=true;}
                else {next_pc = RTOS; RPOP();}
                break;
    case i_halt: halted=true; print("\nHALTED\n"); ctx->on_error(0); break;
    default: error("invalid-op");
  }
  return 0;
}

int exec_insn(sf_ctx *ctx, byte ins) {
  #ifdef TRACE_CORE_INS
    trace_ins(ctx, pc, ins);
  #endif
  next_pc = pc + 1;
  int ret = 0;
  if (ins & NON_LIT_BIT) {
      // non-lit
      if (ins & TOS_REL_OP_BIT) {
        int off = ins & 15;
        switch((ins & 48) >> 4) {
          case XRS_INS: DSSET(off, xreg); break;
          case XRG_INS: xreg = DSGET(off); break;
          case YRS_INS: DSSET(off, yreg);  break;
          case YRG_INS: yreg = DSGET(off); break;
        }
      } else {
        ret = exec_op_insn(ctx, ins & 63);
      }
      lreg = 0;
  } else {
      lreg = (lreg << 7) | (ins & 127);
  }
  return ret;
}

int saladcore_execute(sf_ctx *ctx, wd initial_pc, wd upper_limit) {
  sfassert(halted); // no re-entry
  pc = initial_pc;
  yreg = YBAK;
  xreg = 0;
  lreg = 0;
  halted = false;
  while(!halted) {
    next_pc = pc+1;
    sfassert(pc < upper_limit);
    sfassert(pc > 0);
    int ret = exec_insn(ctx, MEM(pc));
    pc = next_pc;
    if (ret) {
      YBAK = yreg;
      saladforth_on_sig(ret, ctx);
      yreg = YBAK;
    }
  }
  YBAK = yreg;
  return 0;
}

void saladcore_init(sf_ctx *ctx) {
  ctx->wp = wp;
  ctx->rs = rs;
  ctx->core_ctx = 0;
  ctx->vm.ybak = 0;
  ctx->vm.dsp = DSHIGH;
  ctx->vm.rsp = RSHIGH;
  ctx->vm.esp = DSHIGH;
  RPUSH(0);
}



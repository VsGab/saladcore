#pragma once
#include "defs.h"
#include "opcodes.h"

////////////////////////////////////////////////////////////////////
// SALADFORTH

typedef void (*fth_func)(sf_ctx*);

#define MAX_BUILTINS 64
#define TIB_SZ 256

struct __attribute__((packed)) Arena {
    wd magic;
    wd ptr;
    wd limit;
};


struct __attribute__((packed)) Globals {
    struct Arena arena_hdr; // 3 wd
    // parsing
    wd tib_len; // 3
    wd tib;
    wd last_char;
    // mem alloc
    wd new_arena;
    wd scratchpad;
    wd saved_pad_ptr;
    // dicts (string key hash tables)
    wd words;
    wd locals;
    // compilation
    wd code;
    wd func_begin;
    wd func_state;
    wd func_ds_idx;
    wd paren_ds_idx;
    wd cc_es_idx;
};

#define GLOBALS_SIZE (ctx->mem_sz / 2)
#define SCRATCH_SIZE (ctx->mem_sz / 4)
#define MAX_CODE_SIZE (ctx->mem_sz / 4)

#define GLOBALS_OFFSET (ctx->mem_sz / 2)
#define SCRATCH_OFFSET (ctx->mem_sz / 4)

#define GL ((struct Globals*)ctx->globals)
#define CODEPTR (GL->code)
#define CRNT_WORD (GL->func_begin)
#define TIBADDR (GL->tib)
#define TIBLEN (GL->tib_len)
#define TIB    ((char*)memaddr(ctx, TIBADDR, TIB_SZ))
#define LAST_CHAR (GL->last_char)
#define FUNC_DSIDX (GL->func_ds_idx)
#define PAREN_DSIDX (GL->paren_ds_idx)
#define FUNC_STATE (GL->func_state)
#define CC_STATE (GL->func_state & 0xff)
#define CC_STATE_SET(mask) {GL->func_state |= mask & 0xff;}
#define CC_STATE_TOGGLE(mask) {GL->func_state ^= mask & 0xff;}
#define CC_STATE_UNSET(mask) {GL->func_state &= ~(mask & 0xff);}
#define CC_STATE_CLR() {GL->func_state &= ~0xff;}
#define CC_ES_IDX (GL->cc_es_idx)
#define ARENA (GL->new_arena)
#define PAD (GL->scratchpad)
#define WORDS (GL->words)
#define LOCALS (GL->locals) // alloc'd in scratchpad arena
#define INIT_GLOBALS_SZ (sizeof(struct Globals) - sizeof(struct Arena))

// cc flags
#define Y_FULL (1<<0)
#define X_FULL (1<<1)
#define XY_INV (1<<2)

#define INL_N     0   // no effect
#define INL_Y_Y   1   // unary
#define INL_N_X   2   // X-setting
#define INL_Y_X   3   // load into X
#define INL_N_Y   4   // Y-setting
//reserved
#define INL_XY_Y_NC 6   // noncommutative Y = Y (op) X
#define INL_XY_Y_C  7  // binary commutative

// for inline low tag byte (xt-1) is (high bit 0, 3b inl-type, 2b DS-delta 1b DS-delta-sign, 1b inl)
#define TAGINL(type) (((type&7)<<4)| 1)
#define TAGINL_DSDELTA(dsdelta, sign) (((dsdelta&3)<<2)|((sign&1)<<1))
// for non-inline is (high bit 0, 4b DS-delta, 1b DS-delta-sign, 1b reserved, 1b inl)
#define TAGFUN_LOW(dsdelta, sign) (((dsdelta&15)<<3)|((sign&1)<<2))
// inlines don't have high byte
// high tag byte (xt-2) is (high bit 0, 4b ES-out, 3b DS-in)
#define TAGFUN_HIGH(din,eout) ((din&7)|((eout&15)<<3))
#define FUNC_DSARG(taghi) (taghi&7)
#define FUNC_ESRET(taghi) ((taghi>>3)&15)
#define FUNC_DSDELTA(taglo) ((taglo&4) ? -((taglo>>3)&15):((taglo>>3)&15))
#define FINL_DSDELTA(taglo) ((taglo&2) ? -((taglo>>2)&3):((taglo>>2)&3))
#define FINL_TYPE(taglo) ((taglo>>4)&7)
#define FINL(taglo) (taglo&1)
#define FNARGRET ((FUNC_STATE>>8) & 255)
#define FNARG() FUNC_DSARG(FNARGRET)
#define FNRET() FUNC_ESRET(FNARGRET)

#define LONGSTR_TAG 255

#define EVENT_TYPE_KBD 1
#define EVENT_KBD(key) (((key&0xff) << 8)|EVENT_TYPE_KBD)


void saladforth_init(sf_ctx*);
void saladforth_eval_input(sf_ctx*);
void saladforth_handle_event(sf_ctx* ctx, unsigned e);
wd saladforth_find_word(sf_ctx *ctx, const char* tok, wd len);
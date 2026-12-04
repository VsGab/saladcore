#pragma once
#include "config.h"
#include "saladforth.h"

////////////////////////////////////////////////////////////////////
// ARENA

#define MAGIC_MASK (-4L)
#define ARENA_OK(addr) (addr & MAGIC_MASK) // leave 2 lsbits for flags
#define ARENA_LOCKED(addr) (addr & MAGIC_MASK | 1)

static inline struct Arena* arena_at(sf_ctx *ctx, wd rarr) {
    return (struct Arena*)memaddr(ctx, rarr, sizeof(struct Arena));
}

#define ARENA_PTR(addr) arena_at(ctx,addr)

static inline void arena_init(sf_ctx *ctx, wd addr, wd size) {
    struct Arena *ar = ARENA_PTR(addr);
    ar->magic = ARENA_OK(addr);
    ar->ptr = addr + sizeof(struct Arena);
    ar->limit = addr + size;
}

static inline void arena_reset(sf_ctx *ctx, wd arena) {
    struct Arena *ar = ARENA_PTR(arena);
    sfassert(ar->magic == ARENA_OK(arena));
    ar->ptr = arena + sizeof(struct Arena);
}

static inline void check_arena(sf_ctx *ctx, wd arena) {
    struct Arena *ar = ARENA_PTR(arena);
    sfassert(ARENA_OK(ar->magic) == ARENA_OK(arena));
}

static inline wd get_arena_ptr(sf_ctx *ctx, wd arena) {
    struct Arena *ar = ARENA_PTR(arena);
    sfassert(ar->magic == ARENA_OK(arena));
    return ar->ptr;
}

static inline void set_arena_ptr(sf_ctx *ctx, wd arena, wd ptr) {
    struct Arena *ar = ARENA_PTR(arena);
    sfassert(ar->magic == ARENA_OK(arena));
    ar->ptr = ptr;
}

static inline wd arena_alloc(sf_ctx *ctx, wd arena, wd sz) {
    sfassert(sz >= 0);
    struct Arena *ar = ARENA_PTR(arena);
    sfassert(ar->magic == ARENA_OK(arena));
    wd addr = ar->ptr;
#ifdef ALIGNED_ARENA_ALLOC
    addr = (addr + (sizeof(wd)-1)) & ~(sizeof(wd)-1);
#endif
    sfassert(addr + sz <= ar->limit);
    ar->ptr = addr + sz;
    for (int i = addr; i < ar->ptr; ++i) MEMSET(i, 0);
    return addr;
}

static inline wd locked_arena_capacity(sf_ctx *ctx, wd arena) {
    struct Arena *ar = ARENA_PTR(arena);
    sfassert(ar->magic == ARENA_LOCKED(arena));
    return ar->limit - ar->ptr;
}

static inline void locked_arena_commit(sf_ctx *ctx, wd arena, wd sz) {
    struct Arena *ar = ARENA_PTR(arena);
    sfassert(ar->magic == ARENA_LOCKED(arena));
    ar->ptr += sz;
}

static inline void lock_arena(sf_ctx *ctx, wd arena) {
    struct Arena *ar = ARENA_PTR(arena);
    ar->magic |= 1;
}

static inline void unlock_arena(sf_ctx *ctx, wd arena) {
    struct Arena *ar = ARENA_PTR(arena);
    ar->magic &= -2;
}

////////////////////////////////////////////////////////////////////
// ARRAY

#define SEG0SZ 4
static const int PARTS[] = {0, 4, 8, 16, 32, 64, 128, 256,
                     512, 1024, 2048, 4096,
                     8192, 16384, 32768, 65536,
                     131072, 262144, 524288, 1048576,
                     2097152, 4194304, 8388608, 16777216,
                     33554432, 67108864};
static const int PARTSZ[] = {4, 4, 8, 16, 32, 64, 128, 256,
                     512, 1024, 2048, 4096,
                     8192, 16384, 32768, 65536,
                     131072, 262144, 524288, 1048576,
                     2097152, 4194304, 8388608, 16777216,
                     33554432, 67108864};
// ARRAY_SEGN can be max 26

struct __attribute__((packed)) Array {
    wd sz;
    wd arena;
    wd ht_sz;
    wd parts[ARRAY_SEGN];
};

#define ASEG(i) (30-__builtin_clz(i | 2))
#define AREF(arr,seg,off) ((wd*)&ctx->mem[arr->parts[seg]]+off)

static inline struct Array* arr_at(sf_ctx *ctx, wd rarr) {
    return (struct Array*)memaddr(ctx, rarr, sizeof(struct Array));
}

#define ARR(rarr) arr_at(ctx, rarr)

static wd new_seg_array(sf_ctx *ctx, wd arena) {
    wd rarr = arena_alloc(ctx, arena, sizeof(struct Array));
    struct Array* arr = ARR(rarr);
    arr->arena = arena;
    arr->sz = 0;
    arr->ht_sz = 0;
    for (int i = 0; i < ARRAY_SEGN;++i)
        arr->parts[i] = 0;
    arr->parts[0] = arena_alloc(ctx, arena, SEG0SZ*sizeof(wd));
    return rarr;
}

static wd seg_arr_len(sf_ctx *ctx, wd rarr) {
    struct Array* arr = ARR(rarr);
    check_arena(ctx, arr->arena);
    return arr->sz;
}

static void seg_arr_append(sf_ctx *ctx, wd rarr, wd val) {
    struct Array* arr = ARR(rarr);
    check_arena(ctx, arr->arena);
    int seg = ASEG(arr->sz);
    sfassert(seg < ARRAY_SEGN);
    if (!arr->parts[seg]) {
         arr->parts[seg] = arena_alloc(ctx, arr->arena, PARTSZ[seg]*sizeof(wd));
    }
    int seg_off = arr->sz-PARTS[seg];
    sfassert(seg_off >=0 && seg_off < PARTSZ[seg]);
    *AREF(arr, seg, seg_off) = val;
    arr->sz += 1;
}

static wd seg_arr_index(sf_ctx *ctx, wd rarr, wd idx) {
    struct Array* arr = ARR(rarr);
    check_arena(ctx, arr->arena);
    sfassert(idx < arr->sz);
    int seg = ASEG(idx);
    sfassert(seg < ARRAY_SEGN);
    int seg_off = idx-PARTS[seg];
    sfassert(seg_off >=0 && seg_off < PARTSZ[seg]);
    return *AREF(arr, seg, seg_off);
}

////////////////////////////////////////////////////////////////////
// HASH TABLE

#define HT_RESIZE_POINT(sz) (sz >> 2) // half the keys, quarter of total
#define KEY(i) (i<<1)
#define VAL(i) ((i<<1)+1)
#define CRNT_MASK(arr) (((arr)->sz>>1) - 1)

static inline wd aget(sf_ctx *ctx, struct Array* arr, wd idx) {
    sfassert(idx < arr->sz);
    register int seg = ASEG(idx);
    int seg_off = idx-PARTS[seg];
    return *AREF(arr, seg, seg_off);
}

static inline void aset(sf_ctx *ctx, struct Array* arr, wd idx, wd val) {
    sfassert(idx < arr->sz);
    register int seg = ASEG(idx);
    int seg_off = idx-PARTS[seg];
    *AREF(arr, seg, seg_off) = val;
}


static void seg_arr_resize_(sf_ctx *ctx, struct Array* arr, wd sz) {
    int last_seg = arr->sz ? ASEG(arr->sz-1) : 0;
    int new_last_seg = ASEG(sz-1);
    sfassert(new_last_seg < ARRAY_SEGN);
    for (int i = last_seg+1; i <= new_last_seg; ++i) {
        arr->parts[i] = arena_alloc(ctx, arr->arena, PARTSZ[i]*sizeof(wd));
    }
    arr->sz = sz;
}

static void init_hash_table(sf_ctx *ctx, wd rarr) {
    struct Array* arr = ARR(rarr);
    seg_arr_resize_(ctx, arr, 16); // 8 initial keys + 8 values
}

static wd ht_insert_impl(sf_ctx *ctx, struct Array *arr, wd key, wd h, wd mask, wd val) {
    wd run = mask;

    while(aget(ctx, arr, KEY(h))!=0 && run--) {
        h = (h+1) & mask;
    }
    wd slot_h = aget(ctx, arr, KEY(h));
    sfassert(slot_h==0);
    aset(ctx, arr, KEY(h), key);
    aset(ctx, arr, VAL(h), val);
    return h;
}

static void ht_rehash_step(sf_ctx *ctx, struct Array *arr, wd h, wd mask) {
    wd key = aget(ctx, arr, KEY(h));
    if (!key) return;
    wd val = aget(ctx, arr, VAL(h));
    wd next_hash =  key & mask;
    if (h == next_hash) return;
    aset(ctx, arr, KEY(h), 0);  // clear old bucket
    aset(ctx,arr, VAL(h), 0);
    ht_insert_impl(ctx, arr, key, next_hash, mask, val); // place in h+N
}

static void ht_check_resize_(sf_ctx *ctx, struct Array *arr) {
    if (arr->ht_sz < HT_RESIZE_POINT(arr->sz)) return;
    wd old_mask = CRNT_MASK(arr), start = 0;
    while (aget(ctx, arr, KEY(start))) start++;   // skip wrapping cluster
    seg_arr_resize_(ctx, arr, arr->sz * 2);
    wd new_mask = CRNT_MASK(arr);
    for (wd i = 1; i <= old_mask + 1; i++)
        ht_rehash_step(ctx, arr, (start + i) & old_mask, new_mask);
}

static wd ht_insert(sf_ctx *ctx, wd rarr, wd key, wd val) {
    struct Array* arr = ARR(rarr);
    ht_check_resize_(ctx, arr);
    wd mask = CRNT_MASK(arr);
    wd hash = key & mask;
    ht_insert_impl(ctx, arr, key, hash, mask, val);
    arr->ht_sz++;
    return hash;
}

static wd ht_len(sf_ctx *ctx, wd rarr) {
    struct Array* arr = ARR(rarr);
    check_arena(ctx, arr->arena);
    return arr->ht_sz;
}

////////////////////////////////////////////////////////////////////
// DICTIONARY (STRING KEY HASH TABLE)
static const char HASH_PERM[] = {2, 0, 11, 3, 5, 9, 7, 1, 12, 8, 13, 4, 10, 14, 6, 15};

static wd strhash(sf_ctx *ctx, const char* str, int len)
{
    unsigned h1 = 0;
    unsigned hash = 0;

    sfassert(len > 0);
    for (int i = 0 ; i < len; ++i)
    {
        char ch = str[i];
        h1 = HASH_PERM[(h1 ^ ch) & 15];
        hash = ((hash << 1) + hash + ch + h1);
    }
    return hash | (1u<<31); // 0 reserved for empty bucket
}

static bool streq(const char* str1, const char* str2, int len) {
    for (int i = 0; i < len; ++i)
        if (str1[i] != str2[i]) return false;
    return true;
}

#define TUP_VAL(tup) ((wd*)&ctx->mem[tup-sizeof(wd)])

static inline wd tup_val(sf_ctx *ctx, wd tup) {
    sfassert(tup>=(wd)sizeof(wd) && tup < ctx->mem_sz);
    return *TUP_VAL(tup);
}

static wd dict_lookup(sf_ctx *ctx, wd rarr, const char* str, int len) {
    // hash table -> (val, c-str) tup
    struct Array* arr = ARR(rarr);
    check_arena(ctx, arr->arena);
    wd key = strhash(ctx, str, len);
    wd mask = CRNT_MASK(arr);

    wd h = key & mask;
    wd run = mask;

    while(run--) {
        wd crnt = aget(ctx, arr, KEY(h));
        if (!crnt) return -1;
        if (crnt != key) goto next;
        wd val_tup = aget(ctx, arr, VAL(h));
        if (MEM(val_tup) != len) goto next;
        if (!streq(str, (const char*)&ctx->mem[val_tup+1], len)) goto next;
        return val_tup;
    next:
        h = (h+1) & mask;
    }
    return -1;
}

static wd str_tup_begin(sf_ctx *ctx, wd arena) {
    // alloc value wd and count byte
    wd tup = arena_alloc(ctx, arena, sizeof(wd)+1);
    lock_arena(ctx, arena);
    return tup+sizeof(wd);
}

static void str_tup_set(sf_ctx *ctx, wd tup, wd arena, const char *str, int len) {
    wd sz = locked_arena_capacity(ctx, arena);
    sfassert(len < sz);
    MEMSET(tup, len);
    for (int i = 0; i < len ;++i)
        MEMSET(tup+i+1, str[i]);
    locked_arena_commit(ctx, arena, len);
    unlock_arena(ctx, arena);
}

static void dict_insert_tup(sf_ctx *ctx, wd rarr, wd tup, wd val) {
    *TUP_VAL(tup) = val;
    sfassert(MEM(tup) < LONGSTR_TAG);
    wd key = strhash(ctx, MEMC(tup+1), MEM(tup));
    ht_insert(ctx, rarr, key, tup);
}

static void dict_insert(sf_ctx *ctx, wd rarr, const char* str, int len, wd val) {
    sfassert(len < LONGSTR_TAG);
    struct Array* arr = ARR(rarr);
    wd tup = str_tup_begin(ctx, arr->arena);
    str_tup_set(ctx, tup, arr->arena, str, len);
    *TUP_VAL(tup) = val;
    wd key = strhash(ctx, MEMC(tup+1), MEM(tup));
    ht_insert(ctx, rarr, key, tup);
}

static wd dict_put(sf_ctx *ctx, wd rarr, const char* str, int len, wd val) {
    sfassert(len < LONGSTR_TAG);
    wd tup = dict_lookup(ctx, rarr, str, len);
    if (tup < 0) {
        dict_insert(ctx, rarr, str, len, val);
        return 1;
    } else {
        *TUP_VAL(tup) = val;
        return 0;
    }
}

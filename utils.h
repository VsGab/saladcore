#pragma once
#include "defs.h"

#define ABS(d) ( d < 0 ? (-d) : d )
#define SIGN(d) ( d < 0 ? 1 : 0 )

static int fmt_num(wd num, char *buf, int len) {
    bool neg = false;
    unsigned abs = num;
    if (num < 0)
    {
        abs = (unsigned)(-(unsigned)num);
        neg = true;
    }

    int i = len;
    do
    {
        buf[--i] = '0' + (abs % 10);
        abs = abs / 10;
    } while (abs && i>1);
    if (neg)
    {
        buf[--i] = '-';
    }
    return i;
}

static int cslen(const char *str) {
    int len = 0;
    while(str[len]) {len++;}
    return len;
}

static inline void printcstr(sf_ctx *ctx, const char *str) {
    print2(str, cslen(str));
}

static void printnum(sf_ctx *ctx, wd val) {
    char buf[32];
    int start = fmt_num(val, buf, sizeof(buf));
    ctx->io_write(&buf[start], sizeof(buf) - start);
}

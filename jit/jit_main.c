#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "defs.h"
#include "saladforth.h"

extern void saladcore_init_jit(sf_ctx *ctx);
extern void saladcore_jit_translate(void *sf_ctx, int start, int end);
extern void saladcore_save_img(sf_ctx *ctx, const char* path, wd xt);
extern sf_ctx* saladcore_terminal_init();

void init_crash_handler();

#define MEM_SZ 1<<16
static byte vmmem[MEM_SZ];
static sf_ctx ctx;

int io_getc() {
    int c = getc_unlocked(stdin);
    return c;
}

void io_write(const void* addr, int len) {
    fwrite(addr, len, 1, stdout);
    fflush(stdout);
}

int io_read(void* addr, int len) {
    return fread_unlocked(addr, 1, len, stdin);
}

void on_error(int code) {
    abort();
}

int main(int argc, char **argv) {
    int opt;
    char *entry_word = NULL;
    char *img_file = NULL;

    while ((opt = getopt(argc, argv, "o:e:")) != -1) {
        switch (opt) {
            case 'o':
                img_file = optarg;
                break;
            case 'e':
                entry_word = optarg;
                break;
            case '?':
                // Unknown option or missing argument
                fprintf(stderr, "Usage: %s [-v] [-o img-file] [-e entry-word]\n", argv[0]);
                return EXIT_FAILURE;
        }
    }

    ctx.io_write = &io_write;
    ctx.on_error = &on_error;
    ctx.io_getc = &io_getc;
    ctx.io_read = &io_read;
    ctx.on_word_end = saladcore_jit_translate;
    ctx.mem = vmmem;
    ctx.mem_sz = MEM_SZ;
    saladcore_init_jit(&ctx);
    init_crash_handler();
    saladforth_init(&ctx);
    saladforth_eval_input(&ctx);

    if (img_file) {
        wd entry_xt = 0;
        if (entry_word) {
            entry_xt = saladforth_find_word(&ctx, entry_word, strlen(entry_word));
        }
        saladcore_save_img(&ctx, img_file, entry_xt);
    }

    return 0;
}


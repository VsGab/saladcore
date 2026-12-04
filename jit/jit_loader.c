#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <stdlib.h>
#include <fcntl.h>
#include "defs.h"
#include "utils.h"


#define MEM_SZ 1<<16
static byte vmmem[MEM_SZ];
sf_ctx dummy_ctx;

static void fth_getc(sf_ctx *ctx) {
    YBAK = getc_unlocked(stdin);
}

static void fth_putc(sf_ctx *ctx) {
    char c = DSGET(0);
    putc(c, stdout);
}

int fth_abort(sf_ctx *ctx, const char *file, int filesz, int line) {
    char buf[32];
    int start = fmt_num(line, buf, sizeof(buf)-1);
    buf[31] = 0;
    fputs("ERR @ ", stdout);
    fputs(file, stdout);
    fputs(":", stdout);
    puts(buf+start);
    abort();
}

#define NBUILTINS 3
typedef void (*fth_func)(sf_ctx*);
static fth_func builtins[NBUILTINS] = {
    NULL,
    fth_getc,
    fth_putc,
};

void unimplemented_error(wd sig) {
    char buf[32] = "Unimplemented SIG:              ";
    fmt_num(sig, buf, sizeof(buf));
    puts(buf);
    fflush(stdout);
    abort();
}

__attribute__((force_align_arg_pointer))
void saladforth_on_sig(wd sig, void* ctx) {
    if(!(sig < NBUILTINS)) unimplemented_error(sig);
    fth_func impl = builtins[sig];
    if(!impl) unimplemented_error(sig);
    impl(ctx);
}

static void* stack_mmap(size_t initial_sz) {
    void *stack_bottom = mmap(NULL, initial_sz,
        PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1, 0
    );
    if (stack_bottom == MAP_FAILED) {
        perror("mmap");
        abort();
    }
    return stack_bottom;
}

// in ASM bridge
extern int sfvm_call(struct sfvm_state *vm, void* code);

static int saladcore_exec_img(sf_ctx *ctx, byte* mem, const char* path) {
    struct sfvm_state *vm = &ctx->vm;
    wd *wp = (wd*) stack_mmap(WP_SZ*sizeof(wd));
    ptr *rs = (ptr*) stack_mmap(RS_SZ*sizeof(ptr));
    vm->ybak = 0;
    vm->dsp = wp + DS_SZ;
    vm->rsp = rs + RS_SZ;
    vm->esp = wp + DS_SZ;
    vm->sig_data = ctx;
    vm->vm_mem = mem;
    ctx->wp = wp;

    int fd = open(path, O_RDONLY);
    struct stat st;
    fstat(fd, &st);
    void *code = mmap(NULL, st.st_size, PROT_READ | PROT_EXEC, MAP_PRIVATE, fd, 0);
    close(fd);

    return sfvm_call(vm, code);
}

int main(int argc, char **argv) {
    /* This only allows running very basic images currently.
       Intended as a tester for self hosted images using only IO signals.
     */
    if (argc < 2) {
        fprintf(stderr, "Usage: %s native-image-file\n", argv[0]);
        return EXIT_FAILURE;
    }
    saladcore_exec_img(&dummy_ctx, vmmem, argv[1]);
    return 0;
}


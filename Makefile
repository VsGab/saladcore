OUT := build
CC=clang
ROOT_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
CFLAGS=-Wall -I$(ROOT_DIR)
WASM_LDFLAGS=-Wl,--allow-undefined -Wl,--lto-O3 -Wl,--no-entry -Wl,--export-all
WASM_FLAGS=-O3 -nostdlib -flto -fno-builtin -fwrapv
JIT_ARCH=x64

all: $(OUT)/vm_run $(OUT)/jit_run $(OUT)/salad.wasm

$(OUT):
	mkdir -p $@

$(OUT)/csf_tests: fth/c_tests.c vm.c saladforth.c | $(OUT)
	$(CC) -o $@ $^ $(CFLAGS) -g3 -O0

$(OUT)/sfsf_tests: fth/sf_tests.c vm.c saladforth.c | $(OUT)
	$(CC) -o $@ $^ $(CFLAGS) -g3 -O0

$(OUT)/sf.c: saladforth.c $(wildcard *.h) | $(OUT)
	cat config.h defs.h utils.h saladforth.h opcodes.h data.h \
	    debug.h core_words.h base_words.h data_words.h \
		saladforth.c |  grep -vE '#(include|pragma)' > $(OUT)/sf.c

$(OUT)/vm_run: vm_main.c vm.c saladforth.c $(wildcard *.h) | $(OUT)
	$(CC) -o $@ vm_main.c vm.c saladforth.c $(CFLAGS) -g3 -O0

$(OUT)/bridge.o: jit/$(JIT_ARCH)_bridge.s | $(OUT)
	as -g  jit/$(JIT_ARCH)_bridge.s -o $@

$(OUT)/jit_run: jit/jit.c jit/$(JIT_ARCH).c $(OUT)/bridge.o  \
				jit/jit_main.c saladforth.c $(wildcard *.h) $(wildcard jit/*.h) | $(OUT)
	$(CC) -o $@ jit/jit_main.c jit/jit.c jit/$(JIT_ARCH).c \
		saladforth.c $(OUT)/bridge.o $(CFLAGS) -g3 -O0

$(OUT)/jit_loader: jit/jit_loader.c $(OUT)/bridge.o | $(OUT)
	$(CC) -o $@ jit/jit_loader.c $(OUT)/bridge.o $(CFLAGS) -Wno-unused-function -g3 -O0

web/salad.wasm: $(OUT)
	ln -s $(abspath $(OUT))/salad.wasm web/salad.wasm

$(OUT)/salad.wasm: web/wasm_main.c vm.c saladforth.c $(wildcard *.h) | $(OUT)
	$(CC) --target=wasm32 $(WASM_LDFLAGS) $(WASM_FLAGS) \
		-o $@ web/wasm_main.c vm.c saladforth.c $(CFLAGS)

.PHONY: clean, web, dev, serve, ctest, sftest

ctest: $(OUT)/csf_tests
	@echo "************  C IMPL TESTS ************"
	$(OUT)/csf_tests
sftest: $(OUT)/sfsf_tests
	@echo "************  SF.SF TESTS ************"
	$(OUT)/sfsf_tests

samples: $(OUT)/vm_run
	$(OUT)/vm_run < fth/samples.sf

dev: $(OUT)/vm_run
	$(OUT)/vm_run < fth/sf.sf

wasm_dev: $(OUT)/vm_run
	$(OUT)/vm_run < web/dev.sf

jit_samples: $(OUT)/jit_run
	$(OUT)/jit_run $(OUT)/samples.bin < fth/samples.sf

serve: $(OUT)/salad.wasm web/salad.wasm
	cd web/ ; python3 -m http.server --bind 127.0.0.1 8000

web: $(OUT)/salad.wasm

clean:
	rm -f $(OUT)/salad.wasm $(OUT)/vm_run $(OUT)/bridge.o \
		  $(OUT)/jit_run $(OUT)/csf_tests $(OUT)/sfsf_tests \
		  web/salad.wasm
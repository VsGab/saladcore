# saladcore / saladforth

This repo is an an experiment in programming languages and instruction set architectures (ISA), largely inspired by UXN. It is not meant to be useful as it is.

What I aimed for:
- an easy to implement instruction set for both FPGA and JIT VM
- locals support in the ISA
- a smaller-than-C language generating ISA bytecode
- have the language built incrementally from Forth-like immediate words
- separate code and data, so code can reside in ROM

The FPGA angle was ignored for now, and most likely changes are needed in the instruction set to make it fit on small FPGAs, like the iCEstick used by J1a. Some instructions (e.g multi-bit shifts, clz, mul) would need to be dropped/replaced.

On the language side, what resulted is a primitive C and Forth salad (pun intented) that still leaks the ISA in some places.

The remaining expected uses are:
- as a fantasy computer, like Uxn/Varvara - see [web demo](https://vsgab.github.io/demo/salad3/)
- as a tiny but reasonably fast embedded language


### VM main characteristics
- 3 registers - Y (accumulator), X (aux), LIT
- 3 stacks - data (DS), return (RS) and expression (ES)
- R stack is used for call/ret only (and called C code in JIT mode)
- E stack is used for expression temporaries and return values
- fixed size 8-bit instructions
- top-of-stack relative stack access instructions
- variable precision literals by shifting into LIT register
- flexible word size, minor language changes required, 32-bit reference

A reference bytecode-interpreting VM of saladcore is in [vm.c](vm.c)

In JIT mode, bytecode-to-native translation it done word by word via a callback in `;`. This generates unoptimized native code based on templates (see [x64.c](jit/x64.c)).
C builtins are called from native code with the SIG instruction.


### saladforth example
Quick notes:
- there's no compile/interpret distinction, all non-inline words are immediate
- inline words (marked with `il` or various tags) are inlined at the current code pointer
- compile words like `.` and `!` scan their own arguments
- `.` is for postifx expressions and cannot handle calls, does register allocation
- results can be used with `to` (Y reg) and `xto` (X reg, loads target)
- `!` is for calls only
- `while` reuses `.`
- both are wrapped in a `(` `)` that checks stack depth
- `)` is also used as a terminator (e.g. `of`, `var` and `ret`)
- `#` is used for comments

```
: count-to of n)
    var i)                   # lpu (literal push)
    # stack is: n(1) i(0)
    begin                    # 0 13 jmp
        (! pr)                # 33 sig (builtin #33)
        (! 32 putc)           # 32 lpu 2 sig 1 drop
        (. i 1 + )            # yrg/0 1 l2x add
            to i              # yrs/0
    (while i n < )           # yrg/0 xrg/1 less 0 18 loop
    (! 10 putc)              # 10 lpu 2 sig 1 drop
    ret) ;                   # 1 drop (var i)
```
JIT-generated x64 code for the above `count-to` word looks like this:
```
4883ED04          sub rbp,byte +0x4
C7450000000000    mov dword [rbp+0x0],0x0
E92F000000        jmp 0x54
C7C321000000      mov ebx,0x21
41FFD1            call r9
4883ED04          sub rbp,byte +0x4
C7450020000000    mov dword [rbp+0x0],0x20
C7C302000000      mov ebx,0x2
41FFD1            call r9
4883C504          add rbp,byte +0x4
8B4500            mov eax,[rbp+0x0]
C7C301000000      mov ebx,0x1
01D8              add eax,ebx
894500            mov [rbp+0x0],eax
8B4500            mov eax,[rbp+0x0]
8B5D04            mov ebx,[rbp+0x4]
39D8              cmp eax,ebx
0F8CC3FFFFFF      jl near 0x25
4883ED04          sub rbp,byte +0x4
C745000A000000    mov dword [rbp+0x0],0xa
C7C302000000      mov ebx,0x2
41FFD1            call r9
4883C504          add rbp,byte +0x4
4883C504          add rbp,byte +0x4
C3                ret
```

More examples can be found in [samples.sf](fth/samples.sf)

There are some data structures as well:
- growing string (`s` `"` `s+`)
- segmented array (`arr` `alen` `a,` `*a`)
- string dictionary (`hmap` `hlen` `sh,` `*sh`)

For memory allocation, two arenas are used, `GLOBAL`, which holds the word dictionary as well, and `SCRATCHPAD`, for temporaries.

### Inspiration
- [ZPU](https://en.wikipedia.org/wiki/ZPU_(processor))
- [J1](https://www.excamera.com/sphinx/fpga-j1.html)
- [UXN](https://wiki.xxiivv.com/site/uxn.html)

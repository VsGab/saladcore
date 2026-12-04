.section .note.GNU-stack,"",@progbits

.text
.intel_syntax noprefix
.global sfvm_call

.equ VM_STATE_C_RSP_OFF, 0
.equ VM_STATE_DSP_OFF, 8
.equ VM_STATE_RSP_OFF, 16
.equ VM_STATE_ESP_OFF, 24
.equ VM_STATE_VM_MEM_OFF, 32
.equ VM_STATE_SIG_DATA_OFF, 40
.equ VM_STATE_YBAK_OFF, 48


sfvm_call:
   # ARGS: rdi - vm_state, rsi - initial PC
   push rbp
   push rbx
   mov [rdi+VM_STATE_C_RSP_OFF], rsp  # save host SP
   mov r8, [rdi+VM_STATE_VM_MEM_OFF]  # VM memory for load/store

   mov rbp, [rdi+VM_STATE_DSP_OFF] # restore dsp
   mov rsp, [rdi+VM_STATE_RSP_OFF] # restore rsp
   mov rdx, [rdi+VM_STATE_ESP_OFF] # restore esp
   mov rax, [rdi+VM_STATE_YBAK_OFF]
   lea r9, [rip+sig_target] # setup sig jump addr
   xor rbx, rbx             # zero X reg

   call rsi

   mov [rdi+VM_STATE_YBAK_OFF],rax # save Y
   mov [rdi+VM_STATE_DSP_OFF],rbp # save dsp
   mov [rdi+VM_STATE_RSP_OFF],rsp # save rsp
   mov [rdi+VM_STATE_ESP_OFF],rdx # save esp
   mov rsp, [rdi+VM_STATE_C_RSP_OFF]  # restore C stack

   pop rbx
   pop rbp
   ret

sig_target:
   mov [rdi+VM_STATE_YBAK_OFF],rax # save Y
   mov [rdi+VM_STATE_ESP_OFF],rdx  # save esp
   mov [rdi+VM_STATE_DSP_OFF],rbp # save dsp - for sig stack access

   mov rsi, [rdi+VM_STATE_SIG_DATA_OFF] # arg1 ctx
   push rdi
   mov rdi, rbx # arg0 signum
   call saladforth_on_sig
   pop rdi

   mov rbp, [rdi+VM_STATE_DSP_OFF] # restore dsp
   mov rdx, [rdi+VM_STATE_ESP_OFF]  # restore esp
   mov rax, [rdi+VM_STATE_YBAK_OFF] # restore Y
   mov r8, [rdi+VM_STATE_VM_MEM_OFF]  # VM memory for load/store
   lea r9, [rip+sig_target] # setup sig jump addr

   ret

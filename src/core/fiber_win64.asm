; AI-authored MASM spelling of the Win64 switch in fiber.c. The two
; implementations and bender_fiber_ctx_prime share the frame layout.

PUBLIC bender_fiber_ctx_swap
PUBLIC bender_fiber_ctx_save_fp

.code

bender_fiber_ctx_swap PROC
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    push rdi
    push rsi
    sub rsp, 176
    movdqu xmmword ptr [rsp +   0], xmm6
    movdqu xmmword ptr [rsp +  16], xmm7
    movdqu xmmword ptr [rsp +  32], xmm8
    movdqu xmmword ptr [rsp +  48], xmm9
    movdqu xmmword ptr [rsp +  64], xmm10
    movdqu xmmword ptr [rsp +  80], xmm11
    movdqu xmmword ptr [rsp +  96], xmm12
    movdqu xmmword ptr [rsp + 112], xmm13
    movdqu xmmword ptr [rsp + 128], xmm14
    movdqu xmmword ptr [rsp + 144], xmm15
    stmxcsr dword ptr [rsp + 160]
    fnstcw word ptr [rsp + 164]

    ; The return PC is at +240. Use two of the caller-reserved home
    ; slots for NT_TIB.StackBase and StackLimit; the first slot at +248
    ; holds a dummy return in a fresh context. Match fiber.c exactly.
    ; AI-authored by OpenAI GPT-6.3 Astra.
    mov rax, qword ptr gs:[8]
    mov qword ptr [rsp + 256], rax
    mov rax, qword ptr gs:[16]
    mov qword ptr [rsp + 264], rax
    mov qword ptr [rcx], rsp
    mov rsp, qword ptr [rdx]
    mov rax, qword ptr [rsp + 256]
    mov qword ptr gs:[8], rax
    mov rax, qword ptr [rsp + 264]
    mov qword ptr gs:[16], rax

    ldmxcsr dword ptr [rsp + 160]
    fldcw word ptr [rsp + 164]
    movdqu xmm6,  xmmword ptr [rsp +   0]
    movdqu xmm7,  xmmword ptr [rsp +  16]
    movdqu xmm8,  xmmword ptr [rsp +  32]
    movdqu xmm9,  xmmword ptr [rsp +  48]
    movdqu xmm10, xmmword ptr [rsp +  64]
    movdqu xmm11, xmmword ptr [rsp +  80]
    movdqu xmm12, xmmword ptr [rsp +  96]
    movdqu xmm13, xmmword ptr [rsp + 112]
    movdqu xmm14, xmmword ptr [rsp + 128]
    movdqu xmm15, xmmword ptr [rsp + 144]
    add rsp, 176
    pop rsi
    pop rdi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
bender_fiber_ctx_swap ENDP

; Initialize a fresh frame with the caller's FP state. MSVC's x64 C
; intrinsics expose MXCSR but not the x87 control word.
bender_fiber_ctx_save_fp PROC
    stmxcsr dword ptr [rcx + 160]
    fnstcw word ptr [rcx + 164]
    ret
bender_fiber_ctx_save_fp ENDP

END

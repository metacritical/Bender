; AI-authored Win64 register probe for build_win test-context.

EXTERN bender_fiber_ctx_swap:PROC
PUBLIC win64_probe_swap
PUBLIC win64_get_x87_control
PUBLIC win64_set_x87_control

.code

; Keep distinct values in RDI, RSI, XMM6 and XMM15 across the call. Preserve
; the probe's own caller registers, and leave 32 bytes of outgoing home space.
win64_probe_swap PROC
    push rdi
    push rsi
    sub rsp, 72
    movdqu xmmword ptr [rsp + 32], xmm6
    movdqu xmmword ptr [rsp + 48], xmm15
    mov qword ptr [rsp + 64], r8

    mov rdi, r8
    mov rsi, r8
    not rsi
    movq xmm6, rdi
    punpcklqdq xmm6, xmm6
    movq xmm15, rsi
    punpcklqdq xmm15, xmm15
    call bender_fiber_ctx_swap

    xor eax, eax
    mov r8, qword ptr [rsp + 64]
    cmp rdi, r8
    jne probe_done
    not r8
    cmp rsi, r8
    jne probe_done

    movq xmm0, rdi
    punpcklqdq xmm0, xmm0
    pcmpeqb xmm0, xmm6
    pmovmskb ecx, xmm0
    cmp ecx, 0FFFFh
    jne probe_done
    movq xmm0, rsi
    punpcklqdq xmm0, xmm0
    pcmpeqb xmm0, xmm15
    pmovmskb ecx, xmm0
    cmp ecx, 0FFFFh
    sete al

probe_done:
    movdqu xmm6, xmmword ptr [rsp + 32]
    movdqu xmm15, xmmword ptr [rsp + 48]
    add rsp, 72
    pop rsi
    pop rdi
    ret
win64_probe_swap ENDP

win64_get_x87_control PROC
    fnstcw word ptr [rsp + 8]
    movzx eax, word ptr [rsp + 8]
    ret
win64_get_x87_control ENDP

win64_set_x87_control PROC
    mov word ptr [rsp + 8], cx
    fldcw word ptr [rsp + 8]
    ret
win64_set_x87_control ENDP

END

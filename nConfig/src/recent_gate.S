.syntax unified
.arm
.text
.align 2

/* plh_hook_44 resumes at the error function's epilogue on success. Both
   native dialogs replace r7 with their text buffer; only the loader keeps
   the caller's filename in r7. The frame is 0x728 bytes plus r4-r8, lr. */
.global recent_gate
recent_gate:
    .word 0
    cmp r7, #0
    beq 1f
    ldr ip, [sp, #0x734]
    cmp r7, ip
    bne 1f
    ldr r0, [sp, #0x73c]
    add r1, sp, #0x740
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    bl recent_record
    mov sp, r4
    pop {r4, lr}
1:  ldr r1, [sp, #0x724]
    ldr r2, [r4]
    ldr pc, recent_gate

.section .note.GNU-stack,"",%progbits

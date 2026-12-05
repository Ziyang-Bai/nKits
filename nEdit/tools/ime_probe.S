.syntax unified
.arm
.text
.align 2

/* OS callbacks may have only word-aligned stacks. */
.global ime_probe_event_entry
.type ime_probe_event_entry, %function
ime_probe_event_entry:
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    bl ime_probe_event_read
    mov sp, r4
    pop {r4, pc}
.size ime_probe_event_entry, .-ime_probe_event_entry

/* Exchange both words only while the expected hook still owns the entry. */
.global ime_probe_exchange
.type ime_probe_exchange, %function
ime_probe_exchange:
    push {r4, lr}
    mrs r4, cpsr
    orr ip, r4, #0xc0
    msr cpsr_c, ip
    ldr r3, [r0]
    ldr ip, [r1]
    cmp r3, ip
    ldreq r3, [r0, #4]
    ldreq ip, [r1, #4]
    cmpeq r3, ip
    bne 1f
    ldr r3, [r2, #4]
    str r3, [r0, #4]
    ldr r3, [r2]
    str r3, [r0]
    bl clear_cache
    mov r0, #1
    b 2f
1:
    mov r0, #0
2:
    msr cpsr_c, r4
    pop {r4, pc}
.size ime_probe_exchange, .-ime_probe_exchange

.data
.align 2
.global ime_probe_trampoline
.type ime_probe_trampoline, %object
ime_probe_trampoline:
    .space 20
.size ime_probe_trampoline, .-ime_probe_trampoline

.section .note.GNU-stack,"",%progbits

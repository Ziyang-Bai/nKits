.syntax unified
.arm
.text
.align 2

/* Native editor callbacks can arrive with only word-aligned stacks. */
.macro ime_entry name, target
.global \name
.type \name, %function
\name:
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    bl \target
    mov sp, r4
    pop {r4, pc}
.size \name, .-\name
.endm

ime_entry ime_event_entry, ime_platform_event
ime_entry ime_rollback_entry, ime_platform_rollback

.section .note.GNU-stack,"",%progbits

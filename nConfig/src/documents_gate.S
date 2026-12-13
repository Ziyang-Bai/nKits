.syntax unified
.arm
.text
.align 2

/* Each entry has a writable return address immediately before its code. */
.macro gate name
.global \name
\name:
    .word 0
.endm

/* The same enumerator also runs for recursive deletes and size queries.
   Only the document tree's list collector should see additional files. */
gate documents_filter
    rsbs r1, r7, #1
    movlo r1, #0
    ldr ip, documents_collector
    cmp r9, ip
    bne 1f
    ldr ip, [r10, #8]
    cmp ip, #0
    bne 1f
    ldr ip, [r10, #4]
    cmp ip, #0
    beq 1f
    ldr ip, documents_root
    ldrb ip, [ip, #1]
    cmp ip, #0
    movne r1, #0
1:  ldr pc, documents_filter
.global documents_collector, documents_root
documents_collector: .word 0
documents_root: .word 0

/* The OS uses the folder flag to choose between a literal name and
   stripping/appending .tns. Keep the item's real type for file operations. */
.macro full_name item
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    mov r0, \item
    bl documents_literal_name
    mov sp, r4
    pop {r4, lr}
.endm

gate documents_display
    ldr r0, documents_root
    ldrb r0, [r0, #1]
    cmp r0, #0
    ldreq r0, [r10, #4]
    cmp r0, #0
    ldr pc, documents_display

gate documents_rename
    push {r0, r1}
    full_name r7
    mov r1, r0
    ldr r0, [sp], #8
    ldr lr, documents_rename
    ldr pc, documents_encode
.global documents_encode
documents_encode: .word 0

gate documents_length
    full_name r7
    cmp r0, #0
    ldr pc, documents_length

/* Keep the OS's selection and cleanup paths. A handled file skips the
   native document switch, leaving the current TI document in place. */
gate documents_select
    add r2, sp, #0x14
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    bl documents_choose
    mov sp, r4
    pop {r4, lr}
    cmp r0, #0
    ldreq pc, documents_select
    ldr r0, [sp, #0x18]
    ldr r1, [sp, #0x14]
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    bl documents_open
    mov sp, r4
    pop {r4, lr}
    cmp r0, #0
    ldrne pc, documents_cleanup
    mov r0, #1
    ldr pc, documents_select
.global documents_pick, documents_cleanup
documents_pick: .word 0
documents_cleanup: .word 0

gate documents_menu
    mov r5, r0
    mov r3, sp
    bic sp, sp, #7
    push {r3, lr}
    bl documents_set_menu
    pop {r3, lr}
    mov sp, r3
    ldr r3, [r4]
    ldr pc, documents_menu

gate documents_command
    ldr r0, [sp, #4]
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    bl documents_dispatch
    mov sp, r4
    pop {r4, lr}
    cmp r0, #0
    bne 1f
    ldr r3, [sp, #4]
    cmp r3, #0
    ldr pc, documents_command
1:  mov r0, r5
    add sp, sp, #12
    pop {r4-r7, pc}

.section .note.GNU-stack,"",%progbits

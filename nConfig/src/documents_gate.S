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

/* The enumerator saves the caller's folder (r10) and return address.
   Only the two calls that populate the visible tree may filter entries. */
gate documents_filter
    ldr ip, documents_collector
    cmp r9, ip
    bne 1f
    ldr ip, [sp, #0x6c]
    ldr r1, documents_folders
    cmp ip, r1
    ldrne r1, documents_files
    cmpne ip, r1
    bne 1f
    ldr ip, documents_root
    ldrb ip, [ip, #1]
    cmp ip, #0
    beq 1f
    ldr r1, [sp, #0x64]
    push {r0, lr}
    bl documents_hidden
    cmp r0, #0
    pop {r0, lr}
    ldrne pc, documents_skip
    mov r1, #0
    ldr pc, documents_filter
1:  rsbs r1, r7, #1
    movlo r1, #0
    ldr pc, documents_filter
.global documents_collector, documents_root, documents_folders, documents_files, documents_skip
documents_collector: .word 0
documents_root: .word 0
documents_folders: .word 0
documents_files: .word 0
documents_skip: .word 0

gate documents_sort
    push {r0, r1, r4, lr}
    mov r0, r4
    bl documents_order
    mov r3, r0
    pop {r0, r1, r4, lr}
    mov r2, #0x1c
    ldr pc, documents_sort

/* The OS uses the folder flag to choose between a literal name and
   stripping/appending .tns. Keep the item's real type for file operations. */
.macro full_name item, function=documents_literal_name
    push {r4, lr}
    mov r4, sp
    bic sp, sp, #7
    mov r0, \item
    bl \function
    mov sp, r4
    pop {r4, lr}
.endm

gate documents_display
    ldr r1, [sp, #0x124]
    full_name r10, documents_full_name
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

/* Both Del and Edit > Delete reach this point with r4-r10 and lr saved. */
gate documents_delete
    mov r4, sp
    mov r5, r0
    bic sp, sp, #7
    bl documents_trash
    mov sp, r4
    cmp r0, #0
    popne {r4-r10, pc}
    mov r0, r5
    sub sp, sp, #0x128
    ldr r2, [r10]
    ldr pc, documents_delete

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

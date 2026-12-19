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
ime_entry ime_copy_entry, ime_platform_copy

/* NU text output also handles byte strings. Only inspect a single UTF-16
   character, keeping the common drawing path out of the C callback. */
.global ime_glyph_resume
ime_glyph_resume:
    .word 0
.global ime_glyph_entry
ime_glyph_entry:
    cmp r1, #8
    cmpeq r2, #0
    cmpeq r3, #1
    bne ime_glyph_original
    ldrh ip, [r0]
    cmp ip, #0xff00
    bhi ime_glyph_wide
.global ime_glyph_original
ime_glyph_original:
    push {r4, r5, r6, lr}
    cmp r1, #0
    ldr pc, ime_glyph_resume

ime_entry ime_glyph_wide, ime_platform_glyph

.section .note.GNU-stack,"",%progbits

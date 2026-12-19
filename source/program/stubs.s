// Function hooks: a site's B lands on its stub, which jumps to the first handler (korok_func_heads)
.section .text.korok_stubs, "ax", %progbits
.balign 16
.global korok_func_stubs
.hidden korok_func_stubs
korok_func_stubs:
.set i, 0
.rept 128
    adrp x16, korok_func_heads + 8 * i
    ldr x16, [x16, #:lo12:korok_func_heads + 8 * i]
    br x16
    nop
.set i, i + 1
.endr

// Branch hooks: the stub keeps x16/x17 and passes its slot; korok_branch_run returns where to continue
.balign 16
.global korok_branch_stubs
.hidden korok_branch_stubs
korok_branch_stubs:
.set i, 0
.rept 96
    stp x16, x17, [sp, #-16]!
    mov w16, #i
    b korok_branch_entry
    nop
.set i, i + 1
.endr

// kc_regs: x0-x30 and sp go in the upper 0x100 bytes, v0-v31 below them (as exlaunch lays out its inline context)
korok_branch_entry:
    sub sp, sp, #0x100
    stp x0, x1, [sp, #0x00]
    stp x2, x3, [sp, #0x10]
    stp x4, x5, [sp, #0x20]
    stp x6, x7, [sp, #0x30]
    stp x8, x9, [sp, #0x40]
    stp x10, x11, [sp, #0x50]
    stp x12, x13, [sp, #0x60]
    stp x14, x15, [sp, #0x70]
    ldp x0, x1, [sp, #0x100]
    stp x0, x1, [sp, #0x80]
    // the flags may be live at the site; x17's slot is free once copied
    mrs x0, nzcv
    str x0, [sp, #0x108]
    stp x18, x19, [sp, #0x90]
    stp x20, x21, [sp, #0xa0]
    stp x22, x23, [sp, #0xb0]
    stp x24, x25, [sp, #0xc0]
    stp x26, x27, [sp, #0xd0]
    stp x28, x29, [sp, #0xe0]
    add x0, sp, #0x110
    stp x30, x0, [sp, #0xf0]
    sub sp, sp, #0x200
    stp q0, q1, [sp, #0x000]
    stp q2, q3, [sp, #0x020]
    stp q4, q5, [sp, #0x040]
    stp q6, q7, [sp, #0x060]
    stp q8, q9, [sp, #0x080]
    stp q10, q11, [sp, #0x0a0]
    stp q12, q13, [sp, #0x0c0]
    stp q14, q15, [sp, #0x0e0]
    stp q16, q17, [sp, #0x100]
    stp q18, q19, [sp, #0x120]
    stp q20, q21, [sp, #0x140]
    stp q22, q23, [sp, #0x160]
    stp q24, q25, [sp, #0x180]
    stp q26, q27, [sp, #0x1a0]
    stp q28, q29, [sp, #0x1c0]
    stp q30, q31, [sp, #0x1e0]
    mov x0, sp
    mov w1, w16
    bl korok_branch_run
    mov x17, x0
    ldp q0, q1, [sp, #0x000]
    ldp q2, q3, [sp, #0x020]
    ldp q4, q5, [sp, #0x040]
    ldp q6, q7, [sp, #0x060]
    ldp q8, q9, [sp, #0x080]
    ldp q10, q11, [sp, #0x0a0]
    ldp q12, q13, [sp, #0x0c0]
    ldp q14, q15, [sp, #0x0e0]
    ldp q16, q17, [sp, #0x100]
    ldp q18, q19, [sp, #0x120]
    ldp q20, q21, [sp, #0x140]
    ldp q22, q23, [sp, #0x160]
    ldp q24, q25, [sp, #0x180]
    ldp q26, q27, [sp, #0x1a0]
    ldp q28, q29, [sp, #0x1c0]
    ldp q30, q31, [sp, #0x1e0]
    add sp, sp, #0x200
    ldp x0, x1, [sp, #0x00]
    ldp x2, x3, [sp, #0x10]
    ldp x4, x5, [sp, #0x20]
    ldp x6, x7, [sp, #0x30]
    ldp x8, x9, [sp, #0x40]
    ldp x10, x11, [sp, #0x50]
    ldp x12, x13, [sp, #0x60]
    ldp x14, x15, [sp, #0x70]
    ldr x16, [sp, #0x108]
    msr nzcv, x16
    ldr x16, [sp, #0x80]
    ldp x18, x19, [sp, #0x90]
    ldp x20, x21, [sp, #0xa0]
    ldp x22, x23, [sp, #0xb0]
    ldp x24, x25, [sp, #0xc0]
    ldp x26, x27, [sp, #0xd0]
    ldp x28, x29, [sp, #0xe0]
    ldr x30, [sp, #0xf0]
    add sp, sp, #0x110
    br x17

// Spawn source tags: the game's function runs on the caller's own stack and returns through korok_tag_leave, which
// drops the tag; korok_tag_push declines (and the return is left alone) when the thread has no room
.balign 8
.global korok_tag_stubs
.hidden korok_tag_stubs
korok_tag_stubs:
.set i, 0
.rept 6
    mov w16, #i
    b korok_tag_enter
.set i, i + 1
.endr

korok_tag_enter:
    sub sp, sp, #0xd0
    stp x0, x1, [sp, #0x00]
    stp x2, x3, [sp, #0x10]
    stp x4, x5, [sp, #0x20]
    stp x6, x7, [sp, #0x30]
    stp x8, x30, [sp, #0x40]
    stp q0, q1, [sp, #0x50]
    stp q2, q3, [sp, #0x70]
    stp q4, q5, [sp, #0x90]
    stp q6, q7, [sp, #0xb0]
    mov w0, w16
    mov x1, x30
    bl korok_tag_push
    mov x16, x0
    mov x17, x1
    ldp q6, q7, [sp, #0xb0]
    ldp q4, q5, [sp, #0x90]
    ldp q2, q3, [sp, #0x70]
    ldp q0, q1, [sp, #0x50]
    ldp x8, x30, [sp, #0x40]
    ldp x6, x7, [sp, #0x30]
    ldp x4, x5, [sp, #0x20]
    ldp x2, x3, [sp, #0x10]
    ldp x0, x1, [sp, #0x00]
    add sp, sp, #0xd0
    cbz x17, 1f
    adr x30, korok_tag_leave
1:  br x16

korok_tag_leave:
    sub sp, sp, #0x50
    stp x0, x1, [sp, #0x00]
    stp q0, q1, [sp, #0x10]
    stp q2, q3, [sp, #0x30]
    bl korok_tag_pop
    mov x30, x0
    ldp q2, q3, [sp, #0x30]
    ldp q0, q1, [sp, #0x10]
    ldp x0, x1, [sp, #0x00]
    add sp, sp, #0x50
    ret

// The start of a plugin's NRO. Nothing jumps here: nn::ro calls the module's DT_INIT. elf2nro writes the NRO header over the
// reserved bytes.
.section ".text.crt0","ax"
.global __module_start
__module_start:
    .word 0
    .word __nx_mod0 - __module_start
    .space 0x78

.section ".rodata.mod0","a"
.align 2
__nx_mod0:
    .ascii "MOD0"
    .word __dynamic_start__ - __nx_mod0
    .word __bss_start__ - __nx_mod0
    .word __bss_end__ - __nx_mod0
    .word __eh_frame_hdr_start__ - __nx_mod0
    .word __eh_frame_hdr_end__ - __nx_mod0
    .word __nx_module_runtime - __nx_mod0

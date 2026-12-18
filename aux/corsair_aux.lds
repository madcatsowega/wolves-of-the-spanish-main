ENTRY(_start)

MEMORY
{
    /* Low 17,152 B (0xF4000000..0xF40042FF) for COR7 24-voice firmware + >2 KB stack.
     * Upper 15,616 B (0xF4004300..0xF4007FFF): 4KB packed ripple+foam tex + 4-row color/Z16 + 1024 band_idx + tri cache. */
    TCSM1 (rwx) : ORIGIN = 0xF4000000, LENGTH = 0x4300
}

SECTIONS
{
    .text : {
        *(.text.entry)
        *(.text .text.*)
    } > TCSM1

    .rodata : ALIGN(4) {
        *(.rodata .rodata.*)
    } > TCSM1

    .data : ALIGN(4) {
        *(.data .data.*)
    } > TCSM1

    .bss (NOLOAD) : ALIGN(4) {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        __bss_end = .;
    } > TCSM1

    _stack_top = ORIGIN(TCSM1) + LENGTH(TCSM1) - 16;

    /DISCARD/ : {
        *(.reginfo)
        *(.MIPS.abiflags)
        *(.comment)
        *(.note.*)
        *(.eh_frame)
    }
}

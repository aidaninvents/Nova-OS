OUTPUT_FORMAT("elf32-i386")
ENTRY(stage2_start)

SECTIONS
{
    . = 0x8000;
    .text : {
        *(.entry)
        *(.text*)
        *(.rodata*)
    }
    .data : {
        *(.data*)
    }
    .bss : {
        _stage2_bss_start = .;
        *(.bss*)
        *(COMMON)
        _stage2_bss_end = .;
    }
}

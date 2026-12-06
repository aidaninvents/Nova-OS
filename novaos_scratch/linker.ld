OUTPUT_FORMAT("elf64-x86-64")
ENTRY(_start)

SECTIONS
{
    . = 0x1000000; /* 16 MiB physical & virtual */

    _kernel_start = .;

    .text ALIGN(4096) : {
        KEEP(*(.multiboot2))
        KEEP(*(.nova_hdr64))
        *(.text*)
    }

    .rodata ALIGN(4096) : {
        *(.rodata*)
    }

    .data ALIGN(4096) : {
        *(.data*)
    }

    .bss ALIGN(4096) : {
        _bss_start = .;
        *(COMMON)
        *(.bss*)
        _bss_end = .;
    }

    _kernel_end = .;
}

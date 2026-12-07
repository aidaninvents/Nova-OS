; =============================================================================
; NovaOS 27600 - 32-bit Protected Mode Kernel Entry (Multiboot2 + Direct Disk)
; =============================================================================
BITS 32

%define MB2_HDR_MAGIC    0xE85250D6
%define MB2_BOOT_MAGIC   0x36D76289
%define NOVA_DISK32_MAGIC 0x4E4F5632

extern kmain_mb2
extern kmain_direct
extern isr_common_handler
extern _bss_start
extern _bss_end

section .multiboot2 align=8
mb2_hdr_start:
    dd MB2_HDR_MAGIC
    dd 0                                ; architecture = i386 protected mode
    dd mb2_hdr_end - mb2_hdr_start
    dd -(MB2_HDR_MAGIC + 0 + (mb2_hdr_end - mb2_hdr_start))

align 8
fb_tag_start:
    dw 5                                ; Multiboot2 framebuffer request tag
    dw 1                                ; optional
    dd fb_tag_end - fb_tag_start
    dd 1280
    dd 800
    dd 32
fb_tag_end:

align 8
    dw 0                                ; end tag
    dw 0
    dd 8
mb2_hdr_end:

section .nova_hdr32 align=8
    db "NV32HDR!"
    dd _start32_direct

section .text
global _start
_start:
    cli
    mov [boot_magic32], eax
    mov [boot_arg32], ebx

    ; Zero BSS
    mov edi, _bss_start
    mov ecx, _bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    lgdt [boot_gdt32_ptr]
    jmp 0x08:.reload_cs
.reload_cs:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax

    mov esp, boot_stack_top
    and esp, -16

    call enable_sse32

    mov eax, [boot_magic32]
    mov ebx, [boot_arg32]
    cmp eax, NOVA_DISK32_MAGIC
    je .call_direct

    ; Multiboot2 C ABI (cdecl, 16-byte aligned at call): kmain_mb2(uint32_t mb2_addr)
    and esp, -16
    sub esp, 12
    push ebx
    call kmain_mb2
    add esp, 16
    jmp halt_forever

.call_direct:
    and esp, -16
    sub esp, 12
    push ebx
    call kmain_direct
    add esp, 16
    jmp halt_forever

global _start32_direct
_start32_direct:
    cli
    mov [boot_arg32], ebx

    ; Zero BSS
    mov edi, _bss_start
    mov ecx, _bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    lgdt [boot_gdt32_ptr]
    jmp 0x08:.reload2
.reload2:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax

    mov esp, boot_stack_top
    and esp, -16

    call enable_sse32

    and esp, -16
    sub esp, 12
    push dword [boot_arg32]
    call kmain_direct
    add esp, 16

halt_forever:
    cli
    hlt
    jmp halt_forever

enable_sse32:
    ; Guard CR4.OSFXSR with CPUID(1).EDX[24] (FXSR) for broad UTM SE / QEMU x86 compatibility
    pushfd
    pop eax
    mov ecx, eax
    xor eax, 0x00200000
    push eax
    popfd
    pushfd
    pop eax
    xor eax, ecx
    jz .no_sse
    mov eax, 1
    cpuid
    test edx, (1 << 24)
    jz .no_sse
    mov eax, cr0
    and eax, ~(1 << 2)                  ; clear EM
    or  eax, (1 << 1) | (1 << 0)        ; set MP | PE
    mov cr0, eax
    mov eax, cr4
    or  eax, (1 << 9) | (1 << 10)       ; OSFXSR | OSXMMEXCPT
    mov cr4, eax
.no_sse:
    ret

; -----------------------------------------------------------------------------
; GDT & IDT load helpers exported to C
; -----------------------------------------------------------------------------
global gdt_load_asm
gdt_load_asm:
    mov eax, [esp + 4]
    lgdt [eax]
    jmp 0x08:.done
.done:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov ax, 0x18
    mov gs, ax
    ret

global tls_reload_gs32
tls_reload_gs32:
    mov ax, 0x18
    mov gs, ax
    ret

global idt_load_asm
idt_load_asm:
    mov eax, [esp + 4]
    lidt [eax]
    ret

; -----------------------------------------------------------------------------
; 32-bit ISR / IRQ Stubs (0..47 + 0x80)
; -----------------------------------------------------------------------------
%macro ISR_NOERR 1
global isr%1
isr%1:
    push dword 0
    push dword %1
    jmp isr_common_stub
%endmacro

%macro ISR_ERR 1
global isr%1
isr%1:
    push dword %1
    jmp isr_common_stub
%endmacro

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31

%assign irq_num 32
%rep 16
ISR_NOERR irq_num
%assign irq_num irq_num + 1
%endrep

ISR_NOERR 128

isr_common_stub:
    push eax
    push ebx
    push ecx
    push edx
    push ebp
    push edi
    push esi

    mov eax, esp
    mov ebx, esp
    and esp, -16
    push eax
    call isr_common_handler
    mov esp, ebx

    pop esi
    pop edi
    pop ebp
    pop edx
    pop ecx
    pop ebx
    pop eax
    add esp, 8                          ; pop int_no + err_code
    iretd

; -----------------------------------------------------------------------------
; Boot data & stack
; -----------------------------------------------------------------------------
section .data align=16
boot_magic32: dd 0
boot_arg32:   dd 0

boot_gdt32:
    dq 0x0000000000000000               ; 0x00 null
    dq 0x00CF9A000000FFFF               ; 0x08 32-bit flat code
    dq 0x00CF92000000FFFF               ; 0x10 32-bit flat data
    dq 0x00CF92000000FFFF               ; 0x18 32-bit TLS (GS)
boot_gdt32_ptr:
    dw ($ - boot_gdt32 - 1)
    dd boot_gdt32

section .bss align=4096
align 16
boot_stack_bot:
    resb 2097152                        ; 2 MiB bare-metal kernel stack
boot_stack_top:

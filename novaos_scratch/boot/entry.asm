; =============================================================================
; NovaOS 27500 - Bare-Metal x86_64 Kernel Entry (Multiboot2 + Direct Disk + UEFI)
; Pure Assembly, Zero Linux.
; =============================================================================

%define MB2_MAGIC       0xE85250D6
%define MB2_ARCH_I386   0
%define NOVA_DISK32_MAGIC 0x4E4F5632  ; "NOV2" from BIOS disk_stage2

extern kmain_mb2
extern kmain_direct
extern isr_common_handler
extern _bss_start
extern _bss_end

; -----------------------------------------------------------------------------
; Multiboot2 Header (within first 32 KiB of kernel ELF)
; -----------------------------------------------------------------------------
section .multiboot2 align=8
mb2_hdr_start:
    dd MB2_MAGIC
    dd MB2_ARCH_I386
    dd mb2_hdr_end - mb2_hdr_start
    dd 0x100000000 - (MB2_MAGIC + MB2_ARCH_I386 + (mb2_hdr_end - mb2_hdr_start))

    ; Framebuffer tag (request 1280x800x32 linear RGB/BGR)
    align 8
fb_tag_start:
    dw 5            ; type = framebuffer
    dw 1            ; flags = optional (0/1)
    dd fb_tag_end - fb_tag_start
    dd 1280
    dd 800
    dd 32
fb_tag_end:

    ; Module alignment tag
    align 8
    dw 6
    dw 0
    dd 8

    ; End tag
    align 8
    dw 0
    dw 0
    dd 8
mb2_hdr_end:

; -----------------------------------------------------------------------------
; 64-bit UEFI/Direct Entry Descriptor (located in first 4 KiB of .text)
; BOOTX64.EFI / Stage2 scans loaded kernel image for "NV64HDR!"
; -----------------------------------------------------------------------------
section .nova_hdr64 align=8
global nova_hdr64
nova_hdr64:
    db "NV64HDR!"
    dq _start64_direct

; -----------------------------------------------------------------------------
; 32-bit Entry Point (entered by GRUB Multiboot2 OR our BIOS Stage2)
; EAX = magic (0x36D76289 for MB2, 0x4E4F5632 for BIOS Stage2)
; EBX = pointer (mb2_info or NovaBootInfo*)
; -----------------------------------------------------------------------------
section .text
BITS 32
global _start
_start:
    cli
    mov esp, boot_stack_top
    mov [boot_magic32], eax
    mov [boot_arg32], ebx

    ; Zero BSS cleanly before mapping/jumping
    mov edi, _bss_start
    mov ecx, _bss_end
    sub ecx, edi
    ; Wait: keep boot_magic32/boot_arg32 safely in .data (not .bss)!
    xor eax, eax
    rep stosb

    ; Build 4 GiB identity paging using 2 MiB pages at boot_pml4..boot_pd3
    ; Clear 6 * 4096 bytes
    mov edi, boot_pml4
    mov ecx, 6144
    xor eax, eax
    rep stosd

    ; PML4[0] -> PDPT | Present | RW
    mov eax, boot_pdpt
    or  eax, 0x03
    mov [boot_pml4], eax

    ; PDPT[0..3] -> PD0..PD3 | Present | RW
    mov eax, boot_pd0
    or  eax, 0x03
    mov [boot_pdpt + 0], eax
    mov eax, boot_pd1
    or  eax, 0x03
    mov [boot_pdpt + 8], eax
    mov eax, boot_pd2
    or  eax, 0x03
    mov [boot_pdpt + 16], eax
    mov eax, boot_pd3
    or  eax, 0x03
    mov [boot_pdpt + 24], eax

    ; Map 2048 * 2 MiB = 4 GiB identity (Present | RW | PageSize 0x80)
    mov edi, boot_pd0
    mov eax, 0x83
    mov ecx, 2048
.map_pd:
    mov [edi], eax
    mov dword [edi + 4], 0
    add eax, 0x200000
    jnc .no_carry
    ; handle 32-bit overflow into upper 4 bytes on >= 4GB? 2047*2MB < 4GB, carry happens only at end
.no_carry:
    add edi, 8
    dec ecx
    jnz .map_pd

    ; Enable PAE (CR4.PAE = bit 5)
    mov eax, cr4
    or  eax, (1 << 5)
    mov cr4, eax

    ; Load CR3
    mov eax, boot_pml4
    mov cr3, eax

    ; Enable Long Mode (IA32_EFER.LME = bit 8)
    mov ecx, 0xC0000080
    rdmsr
    or  eax, (1 << 8)
    wrmsr

    ; Enable Paging (CR0.PG = bit 31) and MP (bit 1), clear EM (bit 2)
    mov eax, cr0
    and eax, ~(1 << 2)
    or  eax, (1 << 31) | (1 << 1) | (1 << 0)
    mov cr0, eax

    ; Load 64-bit GDT and far jump to 64-bit code segment (0x08)
    lgdt [boot_gdt64_ptr]
    jmp 0x08:_start64_from32

; -----------------------------------------------------------------------------
; 64-bit Entry Points
; -----------------------------------------------------------------------------
BITS 64
DEFAULT ABS
_start64_from32:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor ax, ax
    mov fs, ax
    mov gs, ax

    mov rsp, boot_stack_top
    and rsp, -16

    call enable_sse64

    mov eax, [boot_magic32]
    mov edi, [boot_arg32]
    cmp eax, NOVA_DISK32_MAGIC
    je .call_direct
    ; Otherwise Multiboot2
    call kmain_mb2
    jmp halt_forever

.call_direct:
    call kmain_direct
    jmp halt_forever

; Direct 64-bit entry from UEFI BOOTX64.EFI or 64-bit Stage2: RDI = NovaBootInfo*
global _start64_direct
_start64_direct:
    cli
    push rdi

    ; Zero BSS (static NovaBootInfo passed from EFI must already be < BSS or in allocated EFI mem)
    mov rdi, _bss_start
    mov rcx, _bss_end
    sub rcx, rdi
    xor eax, eax
    rep stosb

    ; Install our clean 64-bit 0..4 GiB 2 MiB identity page tables + GDT
    mov rdi, boot_pml4
    mov rcx, 3072
    xor eax, eax
    rep stosq

    mov rax, boot_pdpt
    or  rax, 0x03
    mov [boot_pml4], rax

    mov rax, boot_pd0
    or  rax, 0x03
    mov [boot_pdpt + 0], rax
    mov rax, boot_pd1
    or  rax, 0x03
    mov [boot_pdpt + 8], rax
    mov rax, boot_pd2
    or  rax, 0x03
    mov [boot_pdpt + 16], rax
    mov rax, boot_pd3
    or  rax, 0x03
    mov [boot_pdpt + 24], rax

    mov rdi, boot_pd0
    mov rax, 0x83
    mov rcx, 2048
.map64:
    mov [rdi], rax
    add rax, 0x200000
    add rdi, 8
    dec rcx
    jnz .map64

    mov rax, boot_pml4
    mov cr3, rax

    pop rdi
    mov rsp, boot_stack_top
    and rsp, -16

    lgdt [boot_gdt64_ptr]
    push qword 0x08
    lea rax, [rel .reload_cs]
    push rax
    retfq
.reload_cs:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor ax, ax
    mov fs, ax
    mov gs, ax

    call enable_sse64
    call kmain_direct

halt_forever:
    cli
    hlt
    jmp halt_forever

enable_sse64:
    mov rax, cr0
    and ax, ~(1 << 2)
    or  ax, (1 << 1)
    mov cr0, rax
    mov rax, cr4
    or  eax, (1 << 9) | (1 << 10)
    mov cr4, rax
    ret

; -----------------------------------------------------------------------------
; GDT & IDT load helpers exported to C
; -----------------------------------------------------------------------------
global gdt_load_asm
gdt_load_asm:
    lgdt [rdi]
    push qword 0x08
    lea rax, [rel .done]
    push rax
    retfq
.done:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor ax, ax
    mov fs, ax
    mov gs, ax
    ret

global idt_load_asm
idt_load_asm:
    lidt [rdi]
    ret

; -----------------------------------------------------------------------------
; ISR / IRQ Stubs (0..47 + 0x80)
; -----------------------------------------------------------------------------
%macro ISR_NOERR 1
global isr%1
isr%1:
    push qword 0
    push qword %1
    jmp isr_common_stub
%endmacro

%macro ISR_ERR 1
global isr%1
isr%1:
    push qword %1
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
    push rax
    push rbx
    push rcx
    push rdx
    push rbp
    push rdi
    push rsi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rdi, rsp
    mov rbx, rsp
    and rsp, -16        ; guarantee 16-byte alignment for SysV C ABI + SSE inside ISRs
    call isr_common_handler
    mov rsp, rbx

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rsi
    pop rdi
    pop rbp
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16         ; pop int_no + err_code
    iretq

; -----------------------------------------------------------------------------
; Boot data & stack
; -----------------------------------------------------------------------------
section .data align=16
boot_magic32: dd 0
boot_arg32:   dd 0

boot_gdt64:
    dq 0x0000000000000000       ; null
    dq 0x00AF9A000000FFFF       ; 0x08 64-bit code
    dq 0x00AF92000000FFFF       ; 0x10 64-bit data
boot_gdt64_ptr:
    dw ($ - boot_gdt64 - 1)
    dq boot_gdt64

section .bss align=4096
boot_pml4: resb 4096
boot_pdpt: resb 4096
boot_pd0:  resb 4096
boot_pd1:  resb 4096
boot_pd2:  resb 4096
boot_pd3:  resb 4096

resb 4096  ; Guard spacing protecting page tables from any stack underflow
align 16
boot_stack_bot:
    resb 2097152  ; 2 MiB bare-metal kernel stack (safe for QuickJS + LiteHTML + BearSSL)
boot_stack_top:

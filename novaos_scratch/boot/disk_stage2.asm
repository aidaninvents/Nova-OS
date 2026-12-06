; =============================================================================
; NovaOS 27500 - Bare-Metal Stage2 Entry (Loaded @ 0x8000)
; Real Mode: builds NovaBootInfo @ 0x5000 (E820 + VBE LFB + A20)
; Switches to 32-bit PM -> calls stage2_load_kernel -> jumps to kernel _start.
; =============================================================================
BITS 16

%define BOOT_INFO_ADDR 0x5000
%define VBE_INFO_ADDR  0x6000
%define VBE_MODE_ADDR  0x6200
%define NOVA_DISK32_MAGIC 0x4E4F5632

extern stage2_load_kernel
extern _stage2_bss_start
extern _stage2_bss_end

section .entry
global stage2_start
stage2_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7A00
    sti

    mov [s2_boot_drv], dl

    ; Zero NovaBootInfo (0x5000..0x5800)
    mov di, BOOT_INFO_ADDR
    mov cx, 1024
    xor ax, ax
    rep stosw

    ; magic = 0x4E4F5641424F4F54 ("NOVABOOT")
    mov dword [BOOT_INFO_ADDR + 0], 0x424F4F54
    mov dword [BOOT_INFO_ADDR + 4], 0x4E4F5641
    ; boot_source = 1 (NOVA_BOOT_SRC_BIOS_DISK)
    mov dword [BOOT_INFO_ADDR + 8], 1
    ; boot_drive
    movzx eax, byte [s2_boot_drv]
    mov [BOOT_INFO_ADDR + 12], eax

    ; Enable A20 (BIOS + Fast A20)
    mov ax, 0x2401
    int 0x15
    in al, 0x92
    or al, 2
    and al, 0xFE
    out 0x92, al

    ; E820 Memory Map -> BOOT_INFO_ADDR + 56 (max 64 entries * 24 bytes)
    xor ebx, ebx
    mov di, BOOT_INFO_ADDR + 56
    xor bp, bp
.e820_loop:
    mov eax, 0xE820
    mov ecx, 24
    mov edx, 0x534D4150
    mov dword [es:di + 20], 1
    int 0x15
    jc .e820_done
    cmp eax, 0x534D4150
    jne .e820_done
    inc bp
    cmp bp, 64
    jae .e820_done
    add di, 24
    test ebx, ebx
    jnz .e820_loop
.e820_done:
    mov dword [BOOT_INFO_ADDR + 48], ebp

    ; VBE Graphics: try 1280x800x32 first, fallback 1024x768x32
    mov dword [VBE_INFO_ADDR], 0x32454256 ; "VBE2"
    mov ax, 0x4F00
    mov di, VBE_INFO_ADDR
    int 0x10
    cmp ax, 0x004F
    jne .vbe_done

    ; Walk VideoModePtr (VBE_INFO_ADDR + 14: off, seg)
    mov si, [VBE_INFO_ADDR + 14]
    mov ax, [VBE_INFO_ADDR + 16]
    mov fs, ax
    xor bx, bx                  ; best mode
    mov dword [best_area], 0

.vbe_lp:
    mov cx, [fs:si]
    add si, 2
    cmp cx, 0xFFFF
    je .vbe_apply

    push si
    push fs
    mov ax, 0x4F01
    mov di, VBE_MODE_ADDR
    int 0x10
    pop fs
    pop si
    cmp ax, 0x004F
    jne .vbe_lp

    ; Check attributes bit 0 (supported) + bit 4 (graphics) + bit 7 (LFB) = 0x91
    mov ax, [VBE_MODE_ADDR + 0]
    and ax, 0x0091
    cmp ax, 0x0091
    jne .vbe_lp

    cmp byte [VBE_MODE_ADDR + 25], 32 ; bpp == 32
    jne .vbe_lp
    movzx eax, word [VBE_MODE_ADDR + 18] ; width
    movzx edx, word [VBE_MODE_ADDR + 20] ; height
    cmp eax, 1280
    ja .vbe_lp
    cmp edx, 800
    ja .vbe_lp
    cmp eax, 800
    jb .vbe_lp

    imul eax, edx
    cmp eax, [best_area]
    jbe .vbe_lp
    mov [best_area], eax
    mov bx, cx
    ; Save mode metrics temporarily
    mov eax, [VBE_MODE_ADDR + 40]
    mov [cand_fb], eax
    mov ax, [VBE_MODE_ADDR + 18]
    mov [cand_w], ax
    mov ax, [VBE_MODE_ADDR + 20]
    mov [cand_h], ax
    mov ax, [VBE_MODE_ADDR + 16]
    mov [cand_p], ax
    jmp .vbe_lp

.vbe_apply:
    test bx, bx
    jz .vbe_done
    mov ax, 0x4F02
    or  bx, 0x4000              ; Linear Framebuffer bit
    int 0x10
    cmp ax, 0x004F
    jne .vbe_done

    mov eax, [cand_fb]
    mov [BOOT_INFO_ADDR + 16], eax
    mov dword [BOOT_INFO_ADDR + 20], 0
    movzx eax, word [cand_w]
    mov [BOOT_INFO_ADDR + 24], eax
    movzx eax, word [cand_h]
    mov [BOOT_INFO_ADDR + 28], eax
    movzx eax, word [cand_p]
    mov [BOOT_INFO_ADDR + 32], eax
    mov byte [BOOT_INFO_ADDR + 36], 32
    mov byte [BOOT_INFO_ADDR + 37], 1
.vbe_done:

    ; Enter 32-bit Protected Mode
    cli
    lgdt [gdt32_desc]
    mov eax, cr0
    or  eax, 1
    mov cr0, eax
    jmp 0x08:pm32_start

s2_boot_drv: db 0x80
best_area:   dd 0
cand_fb:     dd 0
cand_w:      dw 0
cand_h:      dw 0
cand_p:      dw 0

align 8
gdt32:
    dq 0
    dq 0x00CF9A000000FFFF ; 0x08 code32
    dq 0x00CF92000000FFFF ; 0x10 data32
gdt32_desc:
    dw gdt32_desc - gdt32 - 1
    dd gdt32

BITS 32
pm32_start:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x70000

    ; Clear Stage2 BSS
    mov edi, _stage2_bss_start
    mov ecx, _stage2_bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    ; Load /BOOT/NOVAOS.ELF from FAT32 disk
    push dword BOOT_INFO_ADDR
    call stage2_load_kernel
    add esp, 4
    test eax, eax
    jz .fail

    mov edx, eax                ; kernel 32-bit _start
    mov eax, NOVA_DISK32_MAGIC
    mov ebx, BOOT_INFO_ADDR
    jmp edx

.fail:
    cli
    hlt
    jmp .fail

; =============================================================================
; NovaOS 27500 - Bare-Metal BIOS MBR (LBA 0, 512 bytes)
; Loads 64 sectors (32 KiB) of Stage2 from LBA 1 -> 0x0800:0x0000 (0x8000).
; Partition table bytes 446..509 are preserved on disk by fat32_write_raw_boot().
; =============================================================================
BITS 16
ORG 0x7C00

mbr_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov [boot_drv], dl

    ; Check LBA extensions (INT 13h AH=41h)
    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [boot_drv]
    int 0x13
    jc disk_err

    ; Read Stage2 (64 sectors @ LBA 1 -> 0x0800:0x0000)
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drv]
    int 0x13
    jc disk_err

    mov dl, [boot_drv]
    jmp 0x0800:0x0000

disk_err:
    mov si, err_msg
.lp:
    lodsb
    test al, al
    jz .halt
    mov ah, 0x0E
    int 0x10
    jmp .lp
.halt:
    cli
    hlt
    jmp .halt

boot_drv: db 0x80
err_msg:  db "NovaMBR ReadErr", 0

align 4
dap:
    db 16       ; size of DAP
    db 0        ; unused
    dw 64       ; sectors to read (32 KiB)
    dw 0x0000   ; offset
    dw 0x0800   ; segment (0x0800:0x0000 = phys 0x8000)
    dq 1        ; LBA 1

times 446 - ($ - $$) db 0
; Partition table area (overwritten/preserved on target disk)
times 64 db 0
dw 0xAA55

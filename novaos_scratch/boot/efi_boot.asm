; =============================================================================
; NovaOS 27500 - Bare-Metal UEFI Bootloader (BOOTX64.EFI)
; Self-contained PE32+ EFI_APPLICATION built directly with NASM (-f bin).
; Loads \BOOT\NOVAOS.ELF from FAT32 ESP, sets GOP + NovaBootInfo @ 0x5000,
; Exits BootServices, unpacks ELF64 PT_LOAD segments, and jumps to NV64HDR!
; =============================================================================
BITS 64
DEFAULT REL

%define SECT_ALIGN     0x1000
%define FILE_ALIGN     0x200
%define BOOT_INFO_ADDR 0x5000
%define ELF_STAGE_ADDR 0x400000
%define ELF_STAGE_MAX  0xC00000        ; 12 MiB

; -----------------------------------------------------------------------------
; DOS + PE32+ Headers (0x200 bytes)
; -----------------------------------------------------------------------------
pe_start:
    db "MZ"
    times 0x3C - 2 db 0
    dd nt_hdr - pe_start

nt_hdr:
    db "PE", 0, 0
    ; COFF FileHeader
    dw 0x8664                   ; Machine = AMD64
    dw 1                        ; NumberOfSections = 1
    dd 0, 0, 0
    dw opt_end - opt_hdr        ; SizeOfOptionalHeader (240)
    dw 0x0022                   ; EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE

opt_hdr:
    dw 0x020B                   ; Magic = PE32+
    db 1, 0                     ; Linker version
    dd code_raw_end - code_start
    dd 0, 0
    dd 0x1000 + (efi_main - code_start) ; AddressOfEntryPoint
    dd 0x1000                   ; BaseOfCode
    dq 0x140000000              ; ImageBase
    dd SECT_ALIGN
    dd FILE_ALIGN
    dw 0, 0, 0, 0, 0, 0
    dd 0
    dd 0x1000 + (((code_mem_end - code_start) + SECT_ALIGN - 1) & ~(SECT_ALIGN - 1)) ; SizeOfImage
    dd 0x200                    ; SizeOfHeaders
    dd 0
    dw 10                       ; Subsystem = EFI_APPLICATION
    dw 0                        ; DllCharacteristics
    dq 0x100000, 0x1000
    dq 0x100000, 0x1000
    dd 0
    dd 16
    times 16 dq 0               ; DataDirectories (all 0, position-independent)
opt_end:

sec_hdr:
    db ".text", 0, 0, 0
    dd code_mem_end - code_start        ; VirtualSize
    dd 0x1000                           ; VirtualAddress
    dd code_raw_end - code_start        ; SizeOfRawData
    dd 0x200                            ; PointerToRawData
    dd 0, 0
    dw 0, 0
    dd 0xE0000020                       ; CODE | EXEC | READ | WRITE

    times 0x200 - ($ - pe_start) db 0

; -----------------------------------------------------------------------------
; Single .text+.data Section @ File 0x200, RVA 0x1000
; -----------------------------------------------------------------------------
code_start:
global efi_main
efi_main:
    push rbp
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub rsp, 0x58

    mov [rel img_handle], rcx
    mov [rel sys_table], rdx
    mov rax, [rdx + 64]
    mov [rel con_out], rax
    mov rax, [rdx + 96]
    mov [rel boot_svc], rax

    mov rcx, [rel con_out]
    lea rdx, [rel msg_boot]
    sub rsp, 32
    call [rcx + 8]
    add rsp, 32

    ; 1. GOP LocateProtocol
    mov rax, [rel boot_svc]
    lea rcx, [rel guid_gop]
    xor edx, edx
    lea r8, [rel gop_ptr]
    sub rsp, 32
    call [rax + 320]
    add rsp, 32
    test rax, rax
    jnz near .fail

    mov rax, [rel gop_ptr]
    mov rbx, [rax + 24]         ; Mode
    mov [rel gop_mode], rbx
    mov ecx, [rbx]              ; MaxMode
    mov [rel gop_max], ecx

    xor r14d, r14d
    xor r15d, r15d
    xor ebx, ebx
.gop_lp:
    cmp ebx, [rel gop_max]
    jae .gop_done
    mov rcx, [rel gop_ptr]
    mov edx, ebx
    lea r8, [rel tmp_isz]
    lea r9, [rel tmp_info]
    sub rsp, 32
    call [rcx + 0]
    add rsp, 32
    test rax, rax
    jnz .gop_nx
    mov rsi, [rel tmp_info]
    mov eax, [rsi + 4]          ; width
    mov edx, [rsi + 8]          ; height
    mov ecx, [rsi + 12]         ; fmt
    cmp ecx, 1
    ja .gop_nx
    cmp eax, 800
    jb .gop_nx
    cmp eax, 1280
    ja .gop_nx
    cmp edx, 800
    ja .gop_nx
    mov r10d, eax
    imul r10d, edx
    cmp r10d, r15d
    jbe .gop_nx
    mov r15d, r10d
    mov r14d, ebx
.gop_nx:
    inc ebx
    jmp .gop_lp

.gop_done:
    test r15d, r15d
    jz .gop_cur
    mov rcx, [rel gop_ptr]
    mov edx, r14d
    sub rsp, 32
    call [rcx + 8]              ; SetMode
    add rsp, 32
.gop_cur:
    mov rax, [rel gop_ptr]
    mov rbx, [rax + 24]
    mov rsi, [rbx + 8]          ; Info
    mov eax, [rsi + 4]
    mov [rel best_w], eax
    mov eax, [rsi + 8]
    mov [rel best_h], eax
    mov eax, [rsi + 12]
    mov [rel best_fmt], eax
    mov eax, [rsi + 32]
    mov [rel best_ppsl], eax
    mov rax, [rbx + 24]
    mov [rel fb_base], rax

    ; 2. Open Volume via LoadedImage->DeviceHandle
    mov rax, [rel boot_svc]
    mov rcx, [rel img_handle]
    lea rdx, [rel guid_loaded]
    lea r8, [rel loaded_ptr]
    sub rsp, 32
    call [rax + 152]            ; HandleProtocol
    add rsp, 32
    test rax, rax
    jnz .fs_loc
    mov rcx, [rel loaded_ptr]
    mov rcx, [rcx + 24]         ; DeviceHandle
    test rcx, rcx
    jz .fs_loc
    mov rax, [rel boot_svc]
    lea rdx, [rel guid_fs]
    lea r8, [rel fs_ptr]
    sub rsp, 32
    call [rax + 152]
    add rsp, 32
    test rax, rax
    jz .fs_ok
.fs_loc:
    mov rax, [rel boot_svc]
    lea rcx, [rel guid_fs]
    xor edx, edx
    lea r8, [rel fs_ptr]
    sub rsp, 32
    call [rax + 320]
    add rsp, 32
    test rax, rax
    jnz near .fail
.fs_ok:
    mov rcx, [rel fs_ptr]
    lea rdx, [rel vol_ptr]
    sub rsp, 32
    call [rcx + 8]              ; OpenVolume
    add rsp, 32
    test rax, rax
    jnz near .fail

    ; 3. Open \BOOT\NOVAOS.ELF (or fallback)
    mov rbx, [rel vol_ptr]
    mov rcx, rbx
    lea rdx, [rel fh_krn]
    lea r8, [rel path_elf1]
    mov r9, 1
    sub rsp, 48
    mov qword [rsp + 32], 0
    call [rcx + 8]
    add rsp, 48
    test rax, rax
    jz .open_ok

    mov rcx, rbx
    lea rdx, [rel fh_krn]
    lea r8, [rel path_elf2]
    mov r9, 1
    sub rsp, 48
    mov qword [rsp + 32], 0
    call [rcx + 8]
    add rsp, 48
    test rax, rax
    jnz near .fail

.open_ok:
    ; Allocate 12 MiB staging buffer safely via BootServices->AllocatePages (+40)
    mov rax, [rel boot_svc]
    xor ecx, ecx                ; AllocateAnyPages (0)
    mov edx, 2                  ; EfiLoaderData (2)
    mov r8d, 3072               ; 3072 * 4KiB = 12 MiB
    lea r9, [rel elf_stage_ptr]
    sub rsp, 32
    call [rax + 40]
    add rsp, 32
    test rax, rax
    jnz near .fail

    mov rbx, [rel fh_krn]
    mov r12, [rel elf_stage_ptr]
    xor r15d, r15d
.rd_lp:
    mov rax, ELF_STAGE_MAX
    sub rax, r15
    jbe .rd_done
    cmp rax, 65536
    jbe .rd_ch
    mov rax, 65536
.rd_ch:
    mov [rel io_sz], rax
    mov rcx, rbx
    lea rdx, [rel io_sz]
    lea r8, [r12 + r15]
    sub rsp, 32
    call [rbx + 32]             ; Read
    add rsp, 32
    test rax, rax
    jnz near .fail
    mov rax, [rel io_sz]
    test rax, rax
    jz .rd_done
    add r15, rax
    jmp .rd_lp
.rd_done:
    mov rcx, rbx
    sub rsp, 32
    call [rbx + 16]             ; Close
    add rsp, 32

    ; 4. Populate NovaBootInfo inside our own buffer (copied to 0x5000 after EBS)
    lea rdi, [rel bi_buf]
    mov rcx, 256
    xor eax, eax
    rep stosq

    lea rdi, [rel bi_buf]
    mov rax, 0x4E4F5641424F4F54
    mov [rdi + 0], rax
    mov dword [rdi + 8], 2      ; NOVA_BOOT_SRC_UEFI_DISK
    mov rax, [rel fb_base]
    mov [rdi + 16], rax
    mov eax, [rel best_w]
    mov [rdi + 24], eax
    mov eax, [rel best_h]
    mov [rdi + 28], eax
    mov eax, [rel best_ppsl]
    shl eax, 2
    mov [rdi + 32], eax
    mov byte [rdi + 36], 32
    mov eax, [rel best_fmt]
    cmp eax, 1
    sete al
    mov [rdi + 37], al

    ; 5. GetMemoryMap + ExitBootServices
    mov r14d, 8
.ebs_retry:
    mov qword [rel mmap_sz], 16384
    mov rax, [rel boot_svc]
    lea rcx, [rel mmap_sz]
    lea rdx, [rel mmap_buf]
    lea r8, [rel mmap_key]
    lea r9, [rel mmap_dsz]
    sub rsp, 48
    lea r10, [rel mmap_dver]
    mov [rsp + 32], r10
    call [rax + 56]
    add rsp, 48
    test rax, rax
    jnz near .fail

    ; Convert EFI descriptors -> bi_buf.e820[] BEFORE ExitBootServices
    lea rsi, [rel mmap_buf]
    mov rcx, [rel mmap_sz]
    mov r8, [rel mmap_dsz]
    lea rdi, [rel bi_buf]
    add rdi, 56
    xor r9d, r9d                ; e820_count
    xor r11d, r11d              ; ram_bytes
    xor rdx, rdx                ; offset
.mm_lp:
    cmp rdx, rcx
    jae .mm_done
    mov eax, [rsi + rdx + 0]    ; Type
    ; 7 = Conventional, 3 = BSCode, 4 = BSData -> type 1 usable
    cmp eax, 7
    je .mm_usable
    cmp eax, 3
    je .mm_usable
    cmp eax, 4
    je .mm_usable
    jmp .mm_nx
.mm_usable:
    mov r10, [rsi + rdx + 24]   ; NumberOfPages
    shl r10, 12                 ; bytes
    add r11, r10
    cmp r9d, 64
    jae .mm_nx
    mov rax, [rsi + rdx + 8]    ; PhysicalStart
    mov [rdi + 0], rax
    mov [rdi + 8], r10
    mov dword [rdi + 16], 1
    mov dword [rdi + 20], 0
    add rdi, 24
    inc r9d
.mm_nx:
    add rdx, r8
    jmp .mm_lp
.mm_done:
    lea rdi, [rel bi_buf]
    mov [rdi + 40], r11
    mov [rdi + 48], r9d

    mov rax, [rel boot_svc]
    mov rcx, [rel img_handle]
    mov rdx, [rel mmap_key]
    sub rsp, 32
    call [rax + 232]            ; ExitBootServices
    add rsp, 32
    test rax, rax
    jz .ebs_ok
    dec r14d
    jnz .ebs_retry
    jmp .fail

.ebs_ok:
    cli
    cld
    mov rsp, 0x70000

    ; Copy bi_buf -> BOOT_INFO_ADDR (0x5000)
    lea rsi, [rel bi_buf]
    mov rdi, BOOT_INFO_ADDR
    mov rcx, 256
    rep movsq

    ; 6. Parse & Load ELF64 PT_LOAD segments from elf_stage_ptr -> p_paddr
    mov rbx, [rel elf_stage_ptr]
    cmp dword [rbx], 0x464C457F
    jne .fail_halt
    mov r12, [rbx + 32]         ; e_phoff
    add r12, rbx
    movzx r13d, word [rbx + 54] ; e_phentsize
    movzx r14d, word [rbx + 56] ; e_phnum
.ph_lp:
    test r14d, r14d
    jz .ph_done
    cmp dword [r12 + 0], 1      ; PT_LOAD
    jne .ph_nx
    mov rsi, [r12 + 8]          ; p_offset
    add rsi, rbx
    mov rdi, [r12 + 24]         ; p_paddr
    mov rcx, [r12 + 32]         ; p_filesz
    rep movsb
    mov rcx, [r12 + 40]         ; p_memsz
    sub rcx, [r12 + 32]
    jbe .ph_nx
    xor eax, eax
    rep stosb
.ph_nx:
    add r12, r13
    dec r14d
    jmp .ph_lp

.ph_done:
    ; Scan 0x1000000..0x1002000 for "NV64HDR!" (dq _start64_direct)
    mov rsi, 0x1000000
    mov rax, 0x215244483436564E ; "NV64HDR!" little-endian
.hdr_scan:
    cmp qword [rsi], rax
    je .hdr_found
    add rsi, 8
    cmp rsi, 0x1002000
    jb .hdr_scan
.fail_halt:
    cli
    hlt
    jmp .fail_halt

.hdr_found:
    mov rax, [rsi + 8]          ; _start64_direct
    mov rdi, BOOT_INFO_ADDR
    jmp rax

.fail:
    mov rcx, [rel con_out]
    lea rdx, [rel msg_err]
    sub rsp, 32
    call [rcx + 8]
    add rsp, 32
    jmp .fail_halt

; -----------------------------------------------------------------------------
; Data + Constants
; -----------------------------------------------------------------------------
align 2
msg_boot:  dw 'N','o','v','a',' ','O','S',' ','2','7','5','0','0',' ','U','E','F','I',13,10,0
msg_err:   dw 'U','E','F','I',' ','B','o','o','t',' ','E','r','r','o','r',13,10,0
path_elf1: dw '\','B','O','O','T','\','N','O','V','A','O','S','.','E','L','F',0
path_elf2: dw 'B','O','O','T','\','N','O','V','A','O','S','.','E','L','F',0

guid_gop:    db 0xDE,0xA9,0x42,0x90,0xDC,0x23,0x38,0x4A,0x96,0xFB,0x7A,0xDE,0xD0,0x80,0x51,0x6A
guid_fs:     db 0x22,0x5B,0x4E,0x96,0x59,0x64,0xD2,0x11,0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B
guid_loaded: db 0xA1,0x31,0x1B,0x5B,0x62,0x95,0xD2,0x11,0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B

align 8
img_handle:  dq 0
sys_table:   dq 0
con_out:     dq 0
boot_svc:    dq 0
gop_ptr:     dq 0
gop_mode:    dq 0
gop_max:     dd 0, 0
best_w:      dd 0
best_h:      dd 0
best_fmt:    dd 0
best_ppsl:   dd 0
fb_base:     dq 0
tmp_isz:     dq 0
tmp_info:    dq 0
loaded_ptr:  dq 0
fs_ptr:      dq 0
vol_ptr:     dq 0
fh_krn:      dq 0
elf_stage_ptr: dq 0
io_sz:       dq 0
mmap_sz:     dq 0
mmap_key:    dq 0
mmap_dsz:    dq 0
mmap_dver:   dd 0, 0

align 16
bi_buf:      times 2048 db 0
mmap_buf:    times 16384 db 0
code_raw_pad:
    times (FILE_ALIGN - (($ - pe_start) % FILE_ALIGN)) % FILE_ALIGN db 0
code_raw_end:
code_mem_end:

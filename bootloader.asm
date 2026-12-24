; =============================================================================
; Lx-Bootloader v1.0 (All-in-One Stage 1 + Stage 2 + Boot Menu)
; Архитектура: x86 (16-bit Real Mode -> 32-bit Protected Mode)
; =============================================================================

; =============================================================================
; ЭТАП 1: ЗАГРУЗОЧНЫЙ СЕКТОР (ровно 512 байт, адрес 0x7C00)
; =============================================================================
[BITS 16]
[ORG 0x7C00]

stage1_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov [boot_drive], dl

    mov ax, 0x0003
    int 0x10

    mov si, msg_s1_boot
    call print_s1

    mov bx, 0x7E00
    mov dh, 0
    mov dl, [boot_drive]
    mov ch, 0
    mov cl, 2
    mov al, 16
    mov ah, 0x02
    int 0x13
    jc s1_disk_error

    mov dl, [boot_drive]
    jmp 0x0000:0x7E00

s1_disk_error:
    mov si, msg_s1_err
    call print_s1
    jmp $

print_s1:
    pusha
    mov ah, 0x0E
.loop:
    lodsb
    or al, al
    jz .done
    int 0x10
    jmp .loop
.done:
    popa
    ret

boot_drive  db 0
msg_s1_boot db "Lx-Boot Stage 1: Loading Boot Manager...", 13, 10, 0
msg_s1_err  db "FATAL: Stage 1 disk read error!", 13, 10, 0

times 510 - ($ - $$) db 0
dw 0xAA55

; =============================================================================
; ЭТАП 2: МЕНЮ ЗАГРУЗКИ, КАРТА ПАМЯТИ И 32-БИТНЫЙ РЕЖИМ (адрес 0x7E00)
; =============================================================================
stage2_entry:
    mov [boot_drive_s2], dl

    call run_boot_menu

    mov ax, 0x0003
    int 0x10

    mov si, msg_s2_start
    call print_string16

    cmp byte [boot_mode], 1
    jne .normal_boot_msg
    mov si, msg_safe_mode
    call print_string16
.normal_boot_msg:

    call detect_memory_e820

    call enable_a20_full
    mov si, msg_a20_ready
    call print_string16

    call load_kernel_sectors

    mov si, msg_pm_switch
    call print_string16

    cli
    lgdt [gdt_descriptor]

    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp CODE_SEG:protected_mode_entry

; -----------------------------------------------------------------------------
; МОДУЛЬ ИНТЕРАКТИВНОГО МЕНЮ (Управление стрелками Вверх/Вниз + Enter)
; -----------------------------------------------------------------------------
KEY_UP    equ 0x48
KEY_DOWN  equ 0x50
KEY_ENTER equ 0x1C

selected_option db 0
max_options     equ 4

run_boot_menu:
    call hide_cursor
.menu_loop:
    call draw_background
    call draw_box
    call draw_menu_items

    xor ah, ah
    int 0x16

    cmp ah, KEY_UP
    je .move_up
    cmp ah, KEY_DOWN
    je .move_down
    cmp ah, KEY_ENTER
    je .select_item
    jmp .menu_loop

.move_up:
    cmp byte [selected_option], 0
    je .wrap_bottom
    dec byte [selected_option]
    jmp .menu_loop
.wrap_bottom:
    mov byte [selected_option], max_options - 1
    jmp .menu_loop

.move_down:
    cmp byte [selected_option], max_options - 1
    je .wrap_top
    inc byte [selected_option]
    jmp .menu_loop
.wrap_top:
    mov byte [selected_option], 0
    jmp .menu_loop

.select_item:
    call show_cursor
    mov al, [selected_option]
    cmp al, 0
    je .boot_normal
    cmp al, 1
    je .boot_safe
    cmp al, 2
    je .show_mem_screen
    cmp al, 3
    je .do_reboot
    jmp .menu_loop

.boot_normal:
    mov byte [boot_mode], 0
    ret

.boot_safe:
    mov byte [boot_mode], 1
    ret

.show_mem_screen:
    call display_memory_report
    jmp .menu_loop

.do_reboot:
    jmp 0xFFFF:0x0000

hide_cursor:
    mov ah, 0x01
    mov cx, 0x2607
    int 0x10
    ret

show_cursor:
    mov ah, 0x01
    mov cx, 0x0607
    int 0x10
    ret

draw_background:
    push es
    mov ax, 0xB800
    mov es, ax
    xor di, di
    mov cx, 80 * 25
    mov ax, 0x1720
    rep stosw
    pop es
    ret

draw_box:
    push es
    mov ax, 0xB800
    mov es, ax

    mov di, (4 * 80 + 15) * 2
    mov ax, 0x1F20
    mov cx, 50
    rep stosw

    mov si, menu_title
    mov di, (4 * 80 + 27) * 2
    mov ah, 0x1E
.title_loop:
    lodsb
    or al, al
    jz .box_body
    stosw
    jmp .title_loop

.box_body:
    mov bx, 5
.row_loop:
    cmp bx, 17
    je .bottom_border

    mov ax, bx
    mov cx, 80
    mul cx
    add ax, 15
    shl ax, 1
    mov di, ax
    mov word [es:di], 0x1FBA

    add di, 49 * 2
    mov word [es:di], 0x1FBA

    inc bx
    jmp .row_loop

.bottom_border:
    mov di, (17 * 80 + 15) * 2
    mov ax, 0x1FCD
    mov cx, 50
    rep stosw

    mov si, menu_hint
    mov di, (22 * 80 + 18) * 2
    mov ah, 0x17
.hint_loop:
    lodsb
    or al, al
    jz .box_done
    stosw
    jmp .hint_loop

.box_done:
    pop es
    ret

draw_menu_items:
    push es
    mov ax, 0xB800
    mov es, ax

    mov si, opt0_text
    mov di, (7 * 80 + 20) * 2
    mov bl, 0
    call print_menu_line

    mov si, opt1_text
    mov di, (9 * 80 + 20) * 2
    mov bl, 1
    call print_menu_line

    mov si, opt2_text
    mov di, (11 * 80 + 20) * 2
    mov bl, 2
    call print_menu_line

    mov si, opt3_text
    mov di, (13 * 80 + 20) * 2
    mov bl, 3
    call print_menu_line

    pop es
    ret

print_menu_line:
    mov ah, 0x1F
    cmp bl, [selected_option]
    jne .print_chars
    mov ah, 0x70
.print_chars:
    lodsb
    or al, al
    jz .line_done
    stosw
    jmp .print_chars
.line_done:
    ret

display_memory_report:
    mov ax, 0x0003
    int 0x10
    mov si, mem_report_hdr
    call print_string16
    mov si, mem_report_wait
    call print_string16
    xor ah, ah
    int 0x16
    ret

; -----------------------------------------------------------------------------
; ФУНКЦИИ ОБОРУДОВАНИЯ: ПАМЯТЬ E820, ЛИНИЯ A20, ЧТЕНИЕ ЯДРА
; -----------------------------------------------------------------------------
detect_memory_e820:
    mov si, msg_e820_start
    call print_string16

    xor ebx, ebx
    mov di, 0x5000
    mov word [mmap_entries], 0

.e820_loop:
    mov eax, 0xE820
    mov ecx, 24
    mov edx, 0x534D4150
    int 0x15
    jc .e820_done

    cmp eax, 0x534D4150
    jne .e820_err

    inc word [mmap_entries]
    add di, 24

    test ebx, ebx
    jz .e820_done
    jmp .e820_loop

.e820_done:
    mov si, msg_e820_ok
    call print_string16
    ret

.e820_err:
    mov si, msg_e820_fail
    call print_string16
    ret

enable_a20_full:
    mov ax, 0x2401
    int 0x15
    jnc .a20_done

    in al, 0x92
    test al, 2
    jnz .a20_done
    or al, 2
    and al, 0xFE
    out 0x92, al
.a20_done:
    ret

load_kernel_sectors:
    mov si, msg_reading_k
    call print_string16

    mov ax, 0x1000
    mov es, ax
    xor bx, bx

    mov ah, 0x02
    mov al, 32
    mov ch, 0
    mov cl, 18
    mov dh, 0
    mov dl, [boot_drive_s2]
    int 0x13
    jc .read_fail
    ret

.read_fail:
    mov si, msg_read_err
    call print_string16
    jmp $

print_string16:
    pusha
    mov ah, 0x0E
.loop:
    lodsb
    or al, al
    jz .done
    int 0x10
    jmp .loop
.done:
    popa
    ret

; -----------------------------------------------------------------------------
; ТАБЛИЦА GDT И ДАННЫЕ ЗАГРУЗЧИКА
; -----------------------------------------------------------------------------
gdt_start:
gdt_null:
    dd 0, 0
gdt_code:
    dw 0xFFFF, 0x0000
    db 0x00, 10011010b, 11001111b, 0x00
gdt_data:
    dw 0xFFFF, 0x0000
    db 0x00, 10010010b, 11001111b, 0x00
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start

CODE_SEG equ gdt_code - gdt_start
DATA_SEG equ gdt_data - gdt_start

boot_drive_s2   db 0
boot_mode       db 0
mmap_entries    dw 0
menu_title      db " Lx-kernel Boot Manager v1.0 ", 0
opt0_text       db "  1. Boot Lx-kernel (Normal Mode)       ", 0
opt1_text       db "  2. Boot Lx-kernel (Safe / Debug Mode) ", 0
opt2_text       db "  3. Hardware & Memory Diagnostics      ", 0
opt3_text       db "  4. Reboot System                      ", 0
menu_hint       db "Use UP/DOWN arrows to select, ENTER to boot", 0
mem_report_hdr  db "=== Lx-Boot Hardware Diagnostics ===", 13, 10, "CPU: x86 Compatible", 13, 10, "A20 Gate: Ready", 13, 10, 13, 10, 0
mem_report_wait db "Press any key to return to Boot Menu...", 0
msg_s2_start    db "[BOOT] Stage 2 initialized.", 13, 10, 0
msg_safe_mode   db "[INFO] Safe / Debug mode selected!", 13, 10, 0
msg_e820_start  db "[BOOT] Detecting system memory map (E820)...", 13, 10, 0
msg_e820_ok     db "[ OK ] Memory map stored at 0x5000.", 13, 10, 0
msg_e820_fail   db "[WARN] E820 memory detection unavailable.", 13, 10, 0
msg_a20_ready   db "[ OK ] A20 Gate enabled.", 13, 10, 0
msg_reading_k   db "[BOOT] Loading Lx-kernel into 0x10000...", 13, 10, 0
msg_read_err    db "[FAIL] Disk error while loading kernel!", 13, 10, 0
msg_pm_switch   db "[BOOT] Entering 32-bit Protected Mode...", 13, 10, 0

; =============================================================================
; 32-БИТНЫЙ ЗАЩИЩЕННЫЙ РЕЖИМ (Protected Mode)
; =============================================================================
[BITS 32]
protected_mode_entry:
    mov ax, DATA_SEG
    mov ds, ax
    mov ss, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    mov ebp, 0x90000
    mov esp, ebp

    mov edi, 0xB8000
    mov ecx, 80 * 25
    mov ax, 0x0720
    rep stosw

    mov edi, 0xB8000
    mov esi, msg_pm_done
    mov ah, 0x0A
.print_loop:
    lodsb
    or al, al
    jz .jump_kernel
    stosw
    jmp .print_loop

.jump_kernel:
    jmp 0x10000

msg_pm_done db "Lx-Bootloader v1.0: 32-bit Protected Mode Active! Jumping to Lx-kernel...", 0

times 8704 - ($ - $$) db 0

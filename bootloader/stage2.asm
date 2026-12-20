[BITS 16]
[ORG 0x8000]

E820_BUFFER         equ 0x5000
E820_MAX_ENTRIES    equ 32
E820_ENTRY_SIZE     equ 24

%include "kernel_sectors.inc"

KERNEL_BUFFER_SEG equ 0x2000
KERNEL_BUFFER_END equ 0x80000
KERNEL_LBA        equ 5
READ_SECTORS_MAX  equ 64

%if KERNEL_BUFFER_SEG * 16 + KERNEL_SECTORS * 512 > KERNEL_BUFFER_END
    %error "Kernel image exceeds the Stage 2 buffer"
%endif

start:
    cli

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7000

    sti
    cld

    mov [boot_drive], dl

    ; Маркер S — Stage2 запущен
    mov ax, 0xB800
    mov gs, ax
    mov word [gs:0], 0x0F53
    xor ax, ax
    mov gs, ax

    ; Получение E820 memory map
    xor ebx, ebx
    mov di, E820_BUFFER
    mov word [e820_count], 0

.get_memory_map:
    mov eax, 0xE820
    mov edx, 0x534D4150
    mov ecx, E820_ENTRY_SIZE
    mov dword [es:di + 20], 1

    push ds
    push es
    push di

    int 0x15

    pop di
    pop es
    pop ds

    jc .error

    cmp eax, 0x534D4150
    jne .error

    cmp ecx, 20
    jb .error

    cmp ecx, 24
    jb .entry_valid

    test dword [es:di + 20], 1
    jz .next_entry

.entry_valid:
    add di, E820_ENTRY_SIZE
    inc word [e820_count]

.next_entry:
    test ebx, ebx
    jz .success

    cmp word [e820_count], E820_MAX_ENTRIES
    jae .error

    jmp .get_memory_map

.success:
    ; Маркер E — E820 завершён
    mov ax, 0xB800
    mov gs, ax
    mov word [gs:2], 0x0F45
    xor ax, ax
    mov gs, ax

    ; Читаем по 32 КиБ, не пересекая границы 64 КиБ буфера BIOS.
.read_kernel:
    mov cx, [remaining_sectors]
    cmp cx, READ_SECTORS_MAX
    jbe .read_chunk
    mov cx, READ_SECTORS_MAX
.read_chunk:
    mov [dap_count], cx
    mov si, disk_address_packet
    mov dl, [boot_drive]
    mov ah, 0x42
    push cx
    push ds
    int 0x13
    pop ds
    pop cx
    jc .error

    sub [remaining_sectors], cx
    jz .kernel_loaded
    add [dap_lba], cx
    shl cx, 5                   ; Один сектор занимает 32 параграфа.
    add [dap_segment], cx
    jmp .read_kernel

.kernel_loaded:
    xor ax, ax
    mov ds, ax
    mov es, ax

    ; Маркер L — ядро загружено
    mov ax, 0xB800
    mov gs, ax
    mov word [gs:4], 0x0F4C
    xor ax, ax
    mov gs, ax

    ; Переход в Protected Mode
    cli
    lgdt [gdt_descriptor]

    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp dword 0x08:protected_mode

.error:
    mov ax, 0xB800
    mov es, ax
    mov word [es:0], 0x4F45
    mov word [es:2], 0x4F52

.hang:
    cli
    hlt
    jmp .hang


[BITS 32]

protected_mode:
    ; Настройка сегментов
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov esp, 0x90000

    ; Копируем ядро из 0x20000 в 0x100000
    mov esi, 0x20000
    mov edi, 0x100000
    mov ecx, KERNEL_SECTORS * 512 / 4

    cld
    rep movsd

    ; Передаём E820 buffer и количество записей
    mov eax, E820_BUFFER
    movzx ebx, word [e820_count]

    ; Переход к точке входа ядра
    jmp 0x08:0x100000

e820_count:
    dw 0

boot_drive:
    db 0

remaining_sectors:
    dw KERNEL_SECTORS

align 4
disk_address_packet:
    db 0x10
    db 0
dap_count:
    dw 0
    dw 0
dap_segment:
    dw KERNEL_BUFFER_SEG
dap_lba:
    dq KERNEL_LBA

align 8
gdt_start:
    dq 0x0000000000000000   ; null
    dq 0x00CF9A000000FFFF   ; kernel code, r0
    dq 0x00CF92000000FFFF   ; kernel data, r0
    dq 0x00CFFA000000FFFF   ; user code r3
    dq 0x00CFF2000000FFFF   ; user data r3
    dq 0                    ; TSSD

gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start


times 2048-($-$$) db 0

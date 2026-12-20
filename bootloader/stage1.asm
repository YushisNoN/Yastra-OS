[BITS 16]
[ORG 0x7C00]

STAGE2_ADDRESS equ 0x8000
STAGE2_SECTORS equ 4

start:
    cli
    xor     ax,     ax
    mov     ds,     ax
    mov     es,     ax
    mov     ss,     ax
    mov     sp,     0x7C00

    sti
    cld

    ; Сохраняем номер BIOS-диска
    mov     [boot_drive],   dl

    ; Проверяем поддержку EDD
    mov     ah,     0x41
    mov     bx,     0x55AA
    mov     dl,     [boot_drive]
    int     0x13
    jc      disk_error

    cmp     bx,     0xAA55
    jne     disk_error

    test    cx,     1
    jz      disk_error

    ; Загружаем Stage 2 через EDD
    mov     si,     disk_address_packet
    mov     dl,     [boot_drive]
    mov     ah,     0x42
    int     0x13
    jc      disk_error

    ; Передаём управление Stage 2
    mov     dl,     [boot_drive]
    jmp     0x0000:STAGE2_ADDRESS

disk_error:
    mov     ax,     0xB800
    mov     es,     ax
    mov     word [es:0], 0x4F45  ; E
    cli
.hang:
    hlt
    jmp     .hang

boot_drive:
    db      0

align 4
disk_address_packet:
    db  0x10
    db  0
    dw  STAGE2_SECTORS
    dw  STAGE2_ADDRESS
    dw  0
    dq  1                    ; Stage 2 начинается с LBA 1

times 510-($-$$) db 0
dw 0xAA55
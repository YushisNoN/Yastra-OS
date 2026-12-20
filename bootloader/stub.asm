[BITS 32]

global _start
extern kernel_main
extern boot_info
extern __bss_start
extern __bss_end

KERNEL_VMA_OFFSET equ 0xC0000000

section .boot progbits alloc exec nowrite

_start:
    cli
    cld

    mov esp, 0x90000

    ; Сохраняем аргументы Stage 2
    mov esi, eax                ; E820 address
    mov edx, ebx                ; E820 count

    ; Обнуляем каталог и две таблицы страниц
    mov edi, page_directory
    xor eax, eax
    mov ecx, 3072
    rep stosd

    ; Заполняем Page Table:
    ; 1024 страницы по 4 KiB = 4 MiB
    mov edi, page_table
    mov eax, 0x00000003
    mov ecx, 1024

.fill_page_table:
    mov [edi], eax
    add eax, 0x1000
    add edi, 4
    loop .fill_page_table

    ; Identity mapping: PDE[0]
    mov eax, page_table
    or eax, 0x03
    mov [page_directory], eax

    ; High Half mapping: PDE[768]
    mov [page_directory + 768 * 4], eax

    ; Общая таблица ядра для карт PMM и временного отображения
    mov eax, kernel_page_table
    or eax, 0x03
    mov [page_directory + 1022 * 4], eax

    mov eax, page_directory
    or eax, 0x03
    mov [page_directory + 1023 * 4], eax

    ; Загружаем Page Directory
    mov eax, page_directory
    mov cr3, eax

    ; Включаем Paging
    mov eax, cr0
    or eax, 0x80000000
    mov cr0, eax

    ; Переход на High Half alias текущего кода
    mov eax, .higher_half + KERNEL_VMA_OFFSET
    jmp eax

.higher_half:
    ; Теперь доступны виртуальные адреса ядра
    mov esp, 0xC0090000

    ; Обнуляем BSS
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    ; Заполняем boot_info
    mov [boot_info], esi
    mov [boot_info + 4], edx

    ; kernel_main(&boot_info)
    mov eax, kernel_main
    push dword boot_info
    call eax
    add esp, 4

.hang:
    cli
    hlt
    jmp .hang


section .boot_bss nobits alloc noexec write align=4096

align 4096
page_directory:
    resb 4096

align 4096
page_table:
    resb 4096

kernel_page_table:
    resb 4096

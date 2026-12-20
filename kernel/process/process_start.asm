global process_start
section .text


process_start:

    mov     ax,     0x10
    mov     ds,     ax
    mov     es,     ax
    mov     fs,     ax
    mov     gs,     ax

    mov     eax,    [esp]
    sti

    call eax

.halt:
    cli
    hlt
    jmp .halt

[BITS 32]
global process_start_user

process_start_user:
    cli
    mov     ebx,    [esp]
    mov     ax,     0x23
    mov     ds,     ax
    mov     es,     ax
    mov     fs,     ax
    mov     gs,     ax

    push    dword   0x23
    push    dword   0xC0000000

    pushfd
    pop     eax
    or      eax,    0x200
    push    eax

    push    dword   0x1B
    push    ebx

    iret
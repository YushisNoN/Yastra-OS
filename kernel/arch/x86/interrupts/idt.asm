[BITS 32]
extern keyboard_handler_main
global read_port
global write_port
global load_idt
global keyboard_handler

global page_fault_stub
extern page_fault_handler

read_port:
    mov     edx,        [esp + 4]
    in      al,         dx
    ret

write_port:
    mov     edx,        [esp + 4]
    mov     al,         [esp + 4 + 4]
    out     dx,         al
    ret

load_idt:
    mov     edx,        [esp + 4]
    lidt    [edx]
    ret

keyboard_handler:
    pushad
    push    ds
    push    es
    push    fs
    push    gs

    mov     ax,     0x10
    mov     ds,     ax
    mov     es,     ax
    mov     fs,     ax
    mov     gs,     ax

    cld

    mov     eax,    esp
    and     esp,    0xFFFFFFF0
    sub     esp,    16
    mov     [esp],  eax

    call    keyboard_handler_main

    mov     esp,    [esp]

    pop     gs
    pop     fs
    pop     es
    pop     ds
    popad
    iretd

page_fault_stub:
    pusha

    push    dword [esp + 32]
    call    page_fault_handler
    add     esp,    4

    popa
    add     esp,    4

    iretd
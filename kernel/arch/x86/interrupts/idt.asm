[BITS 32]
extern keyboard_handler_main
global read_port
global write_port
global load_idt
global keyboard_handler

extern exception_handler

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

; Normalize both CPU frame types to vector, error code, EIP and CS.
%macro exception_entry 3
global %1
%1:
%if %3 = 0
    push    dword 0
%endif
    push    dword %2
    jmp     exception_common
%endmacro

exception_entry divide_error_stub, 0, 0
exception_entry invalid_opcode_stub, 6, 0
exception_entry general_protection_stub, 13, 1
exception_entry page_fault_stub, 14, 1

exception_common:
    pushad
    push    ds
    push    es
    push    fs
    push    gs

    mov     ax, 0x10
    mov     ds, ax
    mov     es, ax
    mov     fs, ax
    mov     gs, ax
    cld

    lea     edx, [esp + 48]  ; Past 8 general and 4 segment registers.
    mov     eax, esp
    and     esp, -16
    sub     esp, 16
    mov     [esp], edx
    mov     [esp + 4], eax
    call    exception_handler
    mov     esp, [esp + 4]

    pop     gs
    pop     fs
    pop     es
    pop     ds
    popad
    add     esp, 8          ; Discard vector and error code.

    iretd

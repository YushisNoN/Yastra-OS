[BITS 32]

global syscall_stub
extern syscall_handler

section .text

syscall_stub:
    pusha

    xor     eax,    eax
    mov     ax,     ds
    push    eax

    xor     eax,    eax
    mov     ax,     es
    push    eax

    xor     eax,    eax
    mov     ax,     fs
    push    eax

    xor     eax,    eax
    mov     ax,     gs
    push    eax

    mov     ax,     0x10
    mov     ds,     ax
    mov     es,     ax
    mov     fs,     ax
    mov     gs,     ax

    cld

    mov     edx,    esp
    and     esp,    -16
    sub     esp,    16
    mov     [esp],  edx
    push    dword   [edx + 36]   ; user EDX
    push    dword   [edx + 40]   ; user ECX
    push    dword   [edx + 32]   ; user EBX
    push    dword   [edx + 44]   ; user EAX
    call    syscall_handler
    mov     esp,    [esp + 16]
    mov     [esp + 44],     eax

    pop     eax
    mov     gs,     ax

    pop     eax
    mov     fs,     ax

    pop     eax
    mov     es,     ax

    pop     eax
    mov     ds,     ax

    popa
    iretd

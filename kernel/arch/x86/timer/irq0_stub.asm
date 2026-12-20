global irq0_stub
extern pit_irq_handler

section .text
irq0_stub:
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
    call    pit_irq_handler
    
    mov     esp,    [esp]

    pop     gs
    pop     fs
    pop     es
    pop     ds
    popad

    iret
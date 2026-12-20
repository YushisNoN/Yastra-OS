global context_switch

section .text

context_switch:
    pushad
    mov     eax,    [esp + 36]  ; old_esp
    mov     [eax],  esp         ; new  ESP

    mov     edx,    [esp + 40]
    mov     ecx,    [esp + 44]

    mov     cr3,    ecx
    mov     esp,    edx
    popad
    ret
#include "kernel/module/abi.h"

.intel_syntax noprefix
.section .text
image_start:
    .long YASTRA_MODULE_MAGIC
    .long YASTRA_MODULE_ABI_VERSION
    .long hello_init - image_start
    .long hello_call - image_start
    .long hello_fini - image_start

hello_init:
    xor eax, eax
    ret

hello_call:
    mov edx, [esp + 4]             /* Kernel API. */
    call get_pc
get_pc:
    pop eax
    add eax, message - get_pc
    sub esp, 8
    push eax
    call [edx]                     /* api->print(message) */
    add esp, 12
    ret

hello_fini:
    ret

message:
    .asciz "Hello from the Yastra module!\n"

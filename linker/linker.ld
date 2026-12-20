
ENTRY(_start)

KERNEL_PHYS_BASE = 0x00100000;
KERNEL_VIRT_BASE = 0xC0100000;
PAGE_SIZE = 4096;

SECTIONS
{
    . = KERNEL_PHYS_BASE;

    .boot ALIGN(PAGE_SIZE) :
    {
        KEEP(*(.boot))
        KEEP(*(.boot.*))
    }

    .boot_bss ALIGN(PAGE_SIZE) (NOLOAD) :
    {
        *(.boot_bss)
    }

    . = KERNEL_VIRT_BASE + (ALIGN(LOADADDR(.boot_bss) + SIZEOF(.boot_bss), PAGE_SIZE) - KERNEL_PHYS_BASE);

    .text ALIGN(PAGE_SIZE) :
        AT(ALIGN(LOADADDR(.boot_bss) + SIZEOF(.boot_bss), PAGE_SIZE))
    {
        *(.text)
        *(.text.*)
    }

    .rodata ALIGN(PAGE_SIZE) :
        AT(ALIGN(LOADADDR(.text) + SIZEOF(.text), PAGE_SIZE))
    {
        *(.rodata)
        *(.rodata.*)
        *(.eh_frame)
    }

    .data ALIGN(PAGE_SIZE) :
        AT(ALIGN(LOADADDR(.rodata) + SIZEOF(.rodata), PAGE_SIZE))
    {
        *(.data)
        *(.data.*)
    }

    .bss ALIGN(PAGE_SIZE) :
        AT(ALIGN(LOADADDR(.data) + SIZEOF(.data), PAGE_SIZE))
    {
        __bss_start = .;

        *(.bss)
        *(.bss.*)
        *(COMMON)

        __bss_end = .;
    }

    . = ALIGN(PAGE_SIZE);

    _kernel_virtual_end = .;
    _kernel_end = LOADADDR(.bss) + SIZEOF(.bss);
    _kernel_physical_end = _kernel_end;
}

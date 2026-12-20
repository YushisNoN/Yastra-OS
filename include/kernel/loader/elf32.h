#pragma once

#define ELF_MAGIC           0x464C457F
#define ELF_CLASS_32        1
#define ELF_DATA_LSB        1
#define ELF_MACHINE_386     3
#define ELF_TYPE_EXEC       2

#define ELF_PT_LOAD         1

#define ELF_PF_X            1
#define ELF_PF_W            2
#define ELF_PF_R            4
#define ELF_TYPE_REL        1

// типы секций 
#define ELF_SHT_NULL         0
#define ELF_SHT_PROGBITS     1
#define ELF_SHT_SYMTAB       2
#define ELF_SHT_STRTAB       3
#define ELF_SHT_RELA         4
#define ELF_SHT_NOBITS       8
#define ELF_SHT_REL          9

// флаги секций
#define ELF_SHF_WRITE        0x1
#define ELF_SHF_ALLOC        0x2
#define ELF_SHF_EXECINSTR    0x4

#define ELF_SHN_UNDEF        0
#define ELF_SHN_ABS          0xFFF1

#define ELF_STB_LOCAL        0
#define ELF_STB_GLOBAL       1
#define ELF_STB_WEAK         2

// типы символов
#define ELF_STT_NOTYPE       0
#define ELF_STT_OBJECT       1
#define ELF_STT_FUNC         2
#define ELF_STT_SECTION      3

// релокация
#define ELF_R_386_32         1
#define ELF_R_386_PC32       2

#define ELF_ST_BIND(info)    ((info) >> 4)
#define ELF_ST_TYPE(info)    ((info) & 0xF)

#define ELF_R_SYM(info)      ((info) >> 8)
#define ELF_R_TYPE(info)     ((info) & 0xFF)

typedef struct {
    unsigned int  magic;
    unsigned char class_;
    unsigned char data;
    unsigned char version;
    unsigned char os_abi;
    unsigned char abi_version;
    unsigned char padding[7];

    unsigned short type;
    unsigned short machine;
    unsigned int   version2;
    unsigned int   entry;
    unsigned int   phoff;
    unsigned int   shoff;
    unsigned int   flags;

    unsigned short ehsize;
    unsigned short phentsize;
    unsigned short phnum;
    unsigned short shentsize;
    unsigned short shnum;
    unsigned short shstrndx;
} __attribute__((packed)) elf32_header_t;

typedef struct {
    unsigned int type;
    unsigned int offset;
    unsigned int virtual_address;
    unsigned int physical_address;
    unsigned int file_size;
    unsigned int memory_size;
    unsigned int flags;
    unsigned int alignment;
} __attribute__((packed)) elf32_program_header_t;

typedef struct {
    unsigned int name;
    unsigned int type;
    unsigned int flags;
    unsigned int address;
    unsigned int offset;
    unsigned int size;
    unsigned int link;
    unsigned int info;
    unsigned int alignment;
    unsigned int entry_size;
} __attribute__((packed)) elf32_section_header_t;


typedef struct {
    unsigned int name;
    unsigned int value;
    unsigned int size;
    unsigned char info;
    unsigned char other;
    unsigned short section_index;
} __attribute__((packed)) elf32_symbol_t;


typedef struct {
    unsigned int offset;
    unsigned int info;
} __attribute__((packed)) elf32_rel_t;


typedef struct {
    unsigned int offset;
    unsigned int info;
    int addend;
} __attribute__((packed)) elf32_rela_t;


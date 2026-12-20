
#include "kernel/loader/elf_module.h"
#include "memory/heap.h"
#include "kernel/core/symbols.h"

#define ELF_SHN_ABS             0xFFF1

#define ELF_ST_BIND(info) ((info) >> 4)

static int range_valid(unsigned int offset, unsigned int size, unsigned int file_size) {
    return offset <= file_size && size <= file_size - offset;
}

static int align_up_checked(unsigned int value, unsigned int alignment, unsigned int* result) {
    if (alignment <= 1) {
        *result = value;
        return 1;
    }

    if ((alignment & (alignment - 1)) != 0)
        return 0;

    unsigned int mask = alignment - 1;

    if (value > 0xFFFFFFFF - mask)
        return 0;

    *result = (value + mask) & ~mask;
    return 1;
}

static int get_section(
    const void* file, unsigned int file_size,
    const elf32_header_t* header, unsigned int index, elf32_section_header_t* out) {
    if (!file || !header || !out || index >= header->shnum)
        return 0;

    unsigned int offset = header->shoff + index * header->shentsize;

    if (!range_valid(offset, sizeof(*out), file_size))
        return 0;

    *out = *(const elf32_section_header_t*)((const unsigned char*)file + offset);

    if (out->type != ELF_SHT_NOBITS &&!range_valid(out->offset, out->size, file_size))
        return 0;

    return 1;
}

static const char* get_string(const char* strings, unsigned int size, unsigned int index) {
    if (!strings || index >= size)
        return 0;

    for (unsigned int i = index; i < size; i++) {
        if (strings[i] == '\0')
            return strings + index;
    }

    return 0;
}

static unsigned int resolve_symbol(
    const elf32_symbol_t* symbol, const char* strings, unsigned int string_size,
    const elf_loaded_section_t* sections, unsigned int section_count, int* valid) 
    {

    *valid = 1;

    if (symbol->section_index == ELF_SHN_ABS)
        return symbol->value;

    if (symbol->section_index == ELF_SHN_UNDEF) {
        const char* name = get_string(strings, string_size, symbol->name);

        if (!name) {
            *valid = 0;
            return 0;
        }

        unsigned int address = symbol_find(name);

        if (address)
            return address;

        if (ELF_ST_BIND(symbol->info) == ELF_STB_WEAK)
            return 0;

        *valid = 0;
        return 0;
    }

    if (symbol->section_index >= section_count ||
        !sections[symbol->section_index].address) {
        *valid = 0;
        return 0;
    }

    if (symbol->value > sections[symbol->section_index].size) {
        *valid = 0;
        return 0;
    }

    return (unsigned int)sections[symbol->section_index].address
           + symbol->value;
}

static int apply_relocations(
    const void* file,
    unsigned int file_size,
    const elf32_header_t* header,
    elf_loaded_section_t* sections
) {
    for (unsigned int i = 0; i < header->shnum; i++) {
        elf32_section_header_t rel_section;

        if (!get_section(file, file_size, header, i, &rel_section))
            return 0;

        if (rel_section.type != ELF_SHT_REL)
            continue;

        if (rel_section.info >= header->shnum ||
            rel_section.link >= header->shnum ||
            rel_section.entry_size != sizeof(elf32_rel_t) ||
            rel_section.size % sizeof(elf32_rel_t))
            return 0;

        elf32_section_header_t symtab;
        elf32_section_header_t strtab;
        elf32_section_header_t target;

        if (!get_section(file, file_size, header,
                         rel_section.link, &symtab) ||
            !get_section(file, file_size, header,
                         rel_section.info, &target))
            return 0;

        if (symtab.type != ELF_SHT_SYMTAB ||
            symtab.entry_size != sizeof(elf32_symbol_t) ||
            symtab.size % sizeof(elf32_symbol_t) ||
            symtab.link >= header->shnum ||
            !sections[rel_section.info].address)
            return 0;

        if (!get_section(file, file_size, header,
                         symtab.link, &strtab) ||
            strtab.type != ELF_SHT_STRTAB)
            return 0;

        unsigned int symbol_count =
            symtab.size / sizeof(elf32_symbol_t);

        const elf32_symbol_t* symbols =
            (const elf32_symbol_t*)
            ((const unsigned char*)file + symtab.offset);

        const elf32_rel_t* rels =
            (const elf32_rel_t*)
            ((const unsigned char*)file + rel_section.offset);

        for (unsigned int r = 0;
             r < rel_section.size / sizeof(elf32_rel_t); r++) {

            unsigned int symbol_index = ELF_R_SYM(rels[r].info);
            unsigned int type = ELF_R_TYPE(rels[r].info);

            if (symbol_index >= symbol_count ||
                rels[r].offset > target.size ||
                target.size - rels[r].offset < sizeof(unsigned int))
                return 0;

            if (type != ELF_R_386_32 &&
                type != ELF_R_386_PC32)
                return 0;

            int valid;
            unsigned int S = resolve_symbol(
                &symbols[symbol_index],
                (const char*)file + strtab.offset,
                strtab.size,
                sections,
                header->shnum,
                &valid
            );

            if (!valid)
                return 0;

            unsigned int* place = (unsigned int*)(sections[rel_section.info].address + rels[r].offset);

            unsigned int A = *place;
            unsigned int P = (unsigned int)place;

            if (type == ELF_R_386_32)
                *place = S + A;
            else
                *place = S + A - P;
        }
    }

    return 1;
}

static void find_module_functions(
    const void* file,
    unsigned int file_size,
    const elf32_header_t* header,
    elf_loaded_section_t* sections,
    elf_module_image_t* out
) {
    for (unsigned int i = 0; i < header->shnum; i++) {
        elf32_section_header_t symtab;

        if (!get_section(file, file_size, header, i, &symtab))
            continue;

        if (symtab.type != ELF_SHT_SYMTAB ||
            symtab.entry_size != sizeof(elf32_symbol_t) ||
            symtab.size % sizeof(elf32_symbol_t) ||
            symtab.link >= header->shnum)
            continue;

        elf32_section_header_t strtab;

        if (!get_section(file, file_size, header,
                         symtab.link, &strtab) ||
            strtab.type != ELF_SHT_STRTAB)
            continue;

        const elf32_symbol_t* symbols =
            (const elf32_symbol_t*)
            ((const unsigned char*)file + symtab.offset);

        const char* strings =
            (const char*)file + strtab.offset;

        unsigned int count =
            symtab.size / sizeof(elf32_symbol_t);

        for (unsigned int j = 0; j < count; j++) {
            const char* name = get_string(
                strings, strtab.size, symbols[j].name
            );

            if (!name)
                continue;

            int valid;
            unsigned int address = resolve_symbol(
                &symbols[j],
                strings,
                strtab.size,
                sections,
                header->shnum,
                &valid
            );

            if (!valid || symbols[j].section_index == ELF_SHN_UNDEF)
                continue;

            if (name[0] == 'm' &&
                name[1] == 'o' &&
                name[2] == 'd' &&
                name[3] == 'u' &&
                name[4] == 'l' &&
                name[5] == 'e' &&
                name[6] == '_' &&
                name[7] == 'i' &&
                name[8] == 'n' &&
                name[9] == 'i' &&
                name[10] == 't' &&
                name[11] == '\0') {
                out->init = (int (*)(void))address;
            }

            if (name[0] == 'm' &&
                name[1] == 'o' &&
                name[2] == 'd' &&
                name[3] == 'u' &&
                name[4] == 'l' &&
                name[5] == 'e' &&
                name[6] == '_' &&
                name[7] == 'd' &&
                name[8] == 'e' &&
                name[9] == 'i' &&
                name[10] == 'n' &&
                name[11] == 'i' &&
                name[12] == 't' &&
                name[13] == '\0') {
                out->deinit = (int (*)(void))address;
            }
        }
    }
}

int elf_module_load(
    const void* file,
    unsigned int file_size,
    elf_module_image_t* out
) {
    if (!file || !out || file_size < sizeof(elf32_header_t))
        return 0;

    *out = (elf_module_image_t){0};

    const elf32_header_t* header = file;

    if (header->magic != ELF_MAGIC ||
        header->class_ != ELF_CLASS_32 ||
        header->data != ELF_DATA_LSB ||
        header->machine != ELF_MACHINE_386 ||
        header->type != ELF_TYPE_REL ||
        header->ehsize != sizeof(elf32_header_t) ||
        header->shentsize != sizeof(elf32_section_header_t) ||
        header->shnum == 0 ||
        header->shstrndx >= header->shnum)
        return 0;

    if (header->shnum > 0xFFFFFFFF / sizeof(elf32_section_header_t) ||
        !range_valid(header->shoff,
                     header->shnum * sizeof(elf32_section_header_t),
                     file_size))
        return 0;

    unsigned int total_size = 0;

    for (unsigned int i = 0; i < header->shnum; i++) {
        elf32_section_header_t section;

        if (!get_section(file, file_size, header, i, &section))
            return 0;

        if (!(section.flags & ELF_SHF_ALLOC))
            continue;

        unsigned int alignment = section.alignment;
        if (!align_up_checked(total_size, alignment, &total_size))
            return 0;

        if (section.size > 0xFFFFFFFF - total_size)
            return 0;

        total_size += section.size;
    }

    if (total_size == 0)
        return 0;

    out->sections = kmalloc(
        header->shnum * sizeof(elf_loaded_section_t)
    );

    if (!out->sections)
        return 0;

    for (unsigned int i = 0; i < header->shnum; i++) {
        out->sections[i].address = 0;
        out->sections[i].size = 0;
        out->sections[i].flags = 0;
    }

    out->image = kmalloc(total_size);

    if (!out->image) {
        elf_module_unload(out);
        return 0;
    }

    out->image_size = total_size;
    out->section_count = header->shnum;

    unsigned int cursor = 0;

    for (unsigned int i = 0; i < header->shnum; i++) {
        elf32_section_header_t section;

        if (!get_section(file, file_size, header, i, &section))
            goto fail;

        if (!(section.flags & ELF_SHF_ALLOC))
            continue;

        if (!align_up_checked(cursor, section.alignment, &cursor))
            goto fail;

        unsigned char* destination =
            (unsigned char*)out->image + cursor;

        out->sections[i].address = destination;
        out->sections[i].size = section.size;
        out->sections[i].flags = section.flags;

        if (section.type == ELF_SHT_NOBITS) {
            for (unsigned int j = 0; j < section.size; j++)
                destination[j] = 0;
        } else {
            const unsigned char* source =
                (const unsigned char*)file + section.offset;

            for (unsigned int j = 0; j < section.size; j++)
                destination[j] = source[j];
        }

        cursor += section.size;
    }

    if (!apply_relocations(file, file_size, header, out->sections))
        goto fail;

    find_module_functions(
        file, file_size, header, out->sections, out
    );

    if (!out->init)
        goto fail;

    return 1;

fail:
    elf_module_unload(out);
    return 0;
}

void elf_module_unload(elf_module_image_t* module) {
    if (!module)
        return;

    if (module->image)
        kfree(module->image);

    if (module->sections)
        kfree(module->sections);

    *module = (elf_module_image_t){0};
}

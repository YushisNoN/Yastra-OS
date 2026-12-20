    #include "kernel/loader/elf.h"
    #include "kernel/process/process.h"
    #include "memory/paging.h"

    #define ELF_USER_PAGE_LIMIT 256U

    int elf_validate(const elf32_header_t* header) {
        if(header->magic != ELF_MAGIC) {
            return 0;
        }
        if (header->class_ != ELF_CLASS_32) {
            return 0;
        }

        if (header->data != ELF_DATA_LSB) {
            return 0;
        }

        if (header->type != ELF_TYPE_EXEC) {
            return 0;
        }

        if (header->machine != ELF_MACHINE_386) {
            return 0;
        }

        if (header->phentsize != sizeof(elf32_program_header_t)) {
            return 0;
        }

        return 1;
    }

    int elf_get_program_header(
        const void* file,
        unsigned int file_size,
        const elf32_header_t* header,
        unsigned int index,
        elf32_program_header_t* out
    ) {
        if (index >= header->phnum) {
            return 0;
        }

        if (header->phentsize != sizeof(elf32_program_header_t)) {
            return 0;
        }

        if (header->phoff > file_size) {
            return 0;
        }

        unsigned int table_size = header->phnum * header->phentsize;

        if (table_size > file_size - header->phoff) {
            return 0;
        }

        const unsigned char* bytes = file;
        unsigned int offset = header->phoff
            + index * header->phentsize;

        const elf32_program_header_t* program_header = (const elf32_program_header_t*)(bytes + offset);

        *out = *program_header;

        return 1;
    }

    int elf_validate_segment(const elf32_program_header_t* segment, unsigned int file_size) {
        if (segment->type != ELF_PT_LOAD) {
            return 1;
        }

        if (segment->file_size > segment->memory_size) {
            return 0;
        }

        if (segment->offset > file_size) {
            return 0;
        }

        if (segment->file_size > file_size - segment->offset) {
            return 0;
        }

        unsigned int segment_end = segment->virtual_address + segment->memory_size;

        if (segment_end < segment->virtual_address) {
            return 0;
        }

        if (segment->memory_size && segment->virtual_address < USER_CODE_BASE) {
            return 0;
        }

        if (segment_end > USER_STACK_BASE) {
            return 0;
        }
        return 1;
    }

    int elf_analyze(const void* file, unsigned int file_size, elf32_header_t* header) {
        if (file_size < sizeof(elf32_header_t)) {
            return 0;
        }

        *header = *(const elf32_header_t*)file;

        if (!elf_validate(header)) {
            return 0;
        }

        unsigned int loaded_pages = 0;
        int has_entry = 0;
        for (unsigned int i = 0; i < header->phnum; i++) {
            elf32_program_header_t segment;

            if (!elf_get_program_header(
                    file, file_size, header, i, &segment)) {
                return 0;
            }

            if (!elf_validate_segment(&segment, file_size)) {
                return 0;
            }

            if (segment.type != ELF_PT_LOAD) {
                continue;
            }

            if (segment.memory_size == 0) {
                continue;
            }

            unsigned int segment_end =
                segment.virtual_address + segment.memory_size;
            loaded_pages += (segment_end - 1) / PAGE_SIZE - segment.virtual_address / PAGE_SIZE + 1;
            if (loaded_pages > ELF_USER_PAGE_LIMIT) {
                return 0;
            }

            if ((segment.flags & ELF_PF_X) &&
                header->entry >= segment.virtual_address &&
                header->entry < segment_end) {
                has_entry = 1;
            }
        }

        return has_entry;
    }

    int elf_load_segment(struct process* process, const void* file, const elf32_program_header_t* segment) {
        if (!process || !file || !segment) {
            return 0;
        }

        if (segment->type != ELF_PT_LOAD) {
            return 1;
        }

        if (segment->memory_size == 0) {
            return 1;
        }

        unsigned int page_start = segment->virtual_address & ~(PAGE_SIZE - 1);

        unsigned int segment_end = segment->virtual_address + segment->memory_size;

        unsigned int page_end = segment_end & ~(PAGE_SIZE - 1);

        if (segment_end & (PAGE_SIZE - 1)) {
            page_end += PAGE_SIZE;
        }

        unsigned int flags = 0;

        if (segment->flags & ELF_PF_W) {
            flags |= PAGE_WRITABLE;
        }

        for (unsigned int page = page_start; page < page_end; page += PAGE_SIZE) {
            if (!process_allocate_user_page(process, page, flags)) {
                return 0;
            }
        }

        const unsigned char* source = (const unsigned char*)file + segment->offset;

        if (segment->file_size > 0) {
            if (!process_copy_to_user(process, segment->virtual_address, source, segment->file_size)) {
                return 0;
            }
        }

        unsigned int zero_start = segment->virtual_address + segment->file_size;

        unsigned int zero_size = segment->memory_size - segment->file_size;

        if (zero_size > 0) {
            if (!process_zero_user(process,zero_start,zero_size)) {
                return 0;
            }
        }

        return 1;
    }

    int elf_load_image(struct process* process, const void* file, unsigned int file_size) {
        if (!process || !file) {
            return 0;
        }

        elf32_header_t header;

        if (!elf_analyze(file, file_size, &header)) {
            return 0;
        }

        for (unsigned int i = 0; i < header.phnum; i++) {
            elf32_program_header_t segment;

            if (!elf_get_program_header(file, file_size, &header, i, &segment)) {
                return 0;
            }

            if (segment.type != ELF_PT_LOAD) {
                continue;
            }

            if (!elf_load_segment(process, file, &segment)) {
                return 0;
            }
        }

        process->entry_point = header.entry;

        return 1;
    }

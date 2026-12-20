
#include "memory/pmm.h"
#include "memory/heap.h"
#include "memory/paging.h"
#include "print.h"

#define BITMAP_USED 1
#define BITMAP_FREE 0

#define MIN_MEMORY_ADDRESS 0x100000

static unsigned char* bitmap = 0;
static unsigned char* allocation_bitmap = 0;


static unsigned int page_count = 0;
static unsigned int bitmap_size = 0;
static unsigned int bitmap_address = 0;
static unsigned int allocation_bitmap_address = 0;
static unsigned int bitmap_stride = 0;

static unsigned int next_free_page = 0;

extern unsigned char _kernel_end[];

static unsigned int first_allocatable_page = 0;
static unsigned int bitmap_first_page = 0;
static unsigned int bitmap_last_page = 0;

static unsigned int free_page_count = 0;

static unsigned long long align_up_page(unsigned long long value) {
    return (value + PAGE_SIZE - 1) &
           ~((unsigned long long)PAGE_SIZE - 1);
}

static unsigned long long align_down_page(unsigned long long value) {
    return value & ~((unsigned long long)PAGE_SIZE - 1);
}

unsigned int find_bitmap_region(struct boot_info* info, unsigned int size) {
    struct e820_entry* entry = (struct e820_entry*)info->memory_map_address;

    unsigned long long kernel_end = (unsigned int)_kernel_end;

    if (kernel_end < MIN_MEMORY_ADDRESS) {
        kernel_end = MIN_MEMORY_ADDRESS;
    }

    kernel_end = align_up_page(kernel_end + HEAP_MAX_SIZE);

    unsigned long long required_size = align_up_page(size);

    for (unsigned int i = 0; i < info->memory_map_count; i++) {

        if (entry->type != E820_MEMORY_AVAILABLE ||
            (entry->attributes & 1) == 0) {
            entry++;
            continue;
        }

        unsigned long long end = entry->base + entry->length;

        if (end < entry->base) {
            entry++;
            continue;
        }

        if (entry->base >= PHYSICAL_LIMIT) {
            entry++;
            continue;
        }

        if (end > PHYSICAL_LIMIT) {
            end = PHYSICAL_LIMIT;
        }

        unsigned long long start = align_up_page(entry->base);
        end = align_down_page(end);

        if (start < kernel_end) {
            start = kernel_end;
        }

        if (start + required_size <= end) {
            return (unsigned int)start;
        }

        entry++;
    }

    return 0;
}

static void set_page_state(unsigned int page, int used) {
    unsigned int byte_index = page / 8;
    unsigned int bit_index = page % 8;

    unsigned char mask = 1 << bit_index;

    if (used == BITMAP_USED) {
        bitmap[byte_index] |= mask;
    } else {
        bitmap[byte_index] &= ~mask;
    }
}


static int get_page_state(unsigned int page) {
    unsigned int byte_index = page / 8;
    unsigned int bit_index = page % 8;

    return (bitmap[byte_index] >> bit_index) & 1;
}


static void set_allocation_state(unsigned int page, int allocated) {
    unsigned int byte_index = page / 8;
    unsigned int bit_index = page % 8;

    unsigned char mask = 1 << bit_index;

    if (allocated) {
        allocation_bitmap[byte_index] |= mask;
    } else {
        allocation_bitmap[byte_index] &= ~mask;
    }
}

static int get_allocation_state(unsigned int page) {
    unsigned int byte_index = page / 8;
    unsigned int bit_index = page % 8;

    return (allocation_bitmap[byte_index] >> bit_index) & 1;
}


static void set_memory_range(unsigned long long start,
                             unsigned long long end,
                             int used) {
    unsigned int first_page = (unsigned int)(start / PAGE_SIZE);
    unsigned int last_page = (unsigned int)(end / PAGE_SIZE);

    for (unsigned int page = first_page; page < last_page; page++) {
        set_page_state(page, used);
    }
}

static unsigned long long get_max_physical_address(
    struct boot_info* info
) {
    struct e820_entry* entry =
        (struct e820_entry*)info->memory_map_address;

    unsigned long long max_address = 0;

    for (unsigned int i = 0; i < info->memory_map_count; i++) {

        if ((entry->attributes & 1) == 0) {
            entry++;
            continue;
        }

        if (entry->base >= PHYSICAL_LIMIT) {
            entry++;
            continue;
        }

        unsigned long long end = entry->base + entry->length;

        if (end < entry->base) {
            entry++;
            continue;
        }

        if (end > PHYSICAL_LIMIT) {
            end = PHYSICAL_LIMIT;
        }

        if (end > max_address) {
            max_address = end;
        }

        entry++;
    }

    return max_address;
}


int pmm_init(struct boot_info* info) {

    kprintf("PMM: start\n");

    unsigned long long max_address =
        get_max_physical_address(info);

    if (max_address == 0) {
        kprintf("PMM: invalid max address\n");
        return 0;
    }

    max_address = align_up_page(max_address);

    page_count = (unsigned int)(max_address / PAGE_SIZE);
    bitmap_size = (page_count + 7) / 8;

    bitmap_stride = (unsigned int)align_up_page(bitmap_size);

    unsigned int total_bitmap_size = bitmap_stride * 2;

    bitmap_address = find_bitmap_region(info, total_bitmap_size);

    if (bitmap_address == 0) {
        kprintf("PMM: bitmap region not found\n");
        return 0;
    }

    allocation_bitmap_address = bitmap_address + bitmap_stride;

    // The bootloader provides this page table before PMM can allocate one.
    for (unsigned int offset = 0; offset < total_bitmap_size; offset += PAGE_SIZE) {
        if (paging_map_page(PMM_BITMAP_VIRTUAL_BASE + offset,
                            bitmap_address + offset, PAGE_WRITABLE) != 0) {
            kprintf("PMM: bitmap mapping failed\n");
            return 0;
        }
    }

    bitmap = (unsigned char*)PMM_BITMAP_VIRTUAL_BASE;
    allocation_bitmap = bitmap + bitmap_stride;

    for (unsigned int i = 0; i < bitmap_size; i++) {
        bitmap[i] = 0xFF;
    }

    for (unsigned int i = 0; i < bitmap_size; i++) {
        allocation_bitmap[i] = 0x00;
    }

    struct e820_entry* entry =
        (struct e820_entry*)info->memory_map_address;

    for (unsigned int i = 0; i < info->memory_map_count; i++) {

        if (entry->type == E820_MEMORY_AVAILABLE &&
            (entry->attributes & 1) != 0) {

            unsigned long long end =
                entry->base + entry->length;

            if (end >= entry->base) {

                if (end > PHYSICAL_LIMIT) {
                    end = PHYSICAL_LIMIT;
                }

                if (entry->base < PHYSICAL_LIMIT) {

                    unsigned long long start =
                        align_up_page(entry->base);

                    end = align_down_page(end);

                    if (start < end) {
                        set_memory_range(start, end, BITMAP_FREE);
                    }
                }
            }
        }

        entry++;
    }

    entry = (struct e820_entry*)info->memory_map_address;

    for (unsigned int i = 0; i < info->memory_map_count; i++) {

        if (entry->type != E820_MEMORY_AVAILABLE ||
            (entry->attributes & 1) == 0) {

            unsigned long long end =
                entry->base + entry->length;

            if (end >= entry->base &&
                entry->base < PHYSICAL_LIMIT) {

                if (end > PHYSICAL_LIMIT) {
                    end = PHYSICAL_LIMIT;
                }

                unsigned long long start =
                    align_down_page(entry->base);

                end = align_up_page(end);

                if (end > PHYSICAL_LIMIT) {
                    end = PHYSICAL_LIMIT;
                }

                set_memory_range(start, end, BITMAP_USED);
            }
        }

        entry++;
    }

    unsigned long long kernel_end = (unsigned int)_kernel_end;

    if (kernel_end < MIN_MEMORY_ADDRESS) {
        kernel_end = MIN_MEMORY_ADDRESS;
    }

    kernel_end = align_up_page(kernel_end);

    set_memory_range(0, kernel_end, BITMAP_USED);
    unsigned long long heap_end = align_up_page((unsigned long long)_kernel_end + HEAP_MAX_SIZE);

    set_memory_range(kernel_end, heap_end, BITMAP_USED);

    unsigned long long map_start = info->memory_map_address;

    unsigned long long map_end =
        map_start +
        info->memory_map_count * sizeof(struct e820_entry);

    if (map_end >= map_start) {
        set_memory_range(
            align_down_page(map_start),
            align_up_page(map_end),
            BITMAP_USED
        );
    }

    set_memory_range(
        bitmap_address,
        align_up_page(
            (unsigned long long)bitmap_address + total_bitmap_size
        ),
        BITMAP_USED
    );

    first_allocatable_page = (unsigned int)(kernel_end / PAGE_SIZE);
    bitmap_first_page = bitmap_address / PAGE_SIZE;
    bitmap_last_page =(unsigned int)(align_up_page((unsigned long long)bitmap_address + total_bitmap_size) / PAGE_SIZE);
    next_free_page = first_allocatable_page;

    for (unsigned int i = first_allocatable_page; i < page_count; i++) {
        if (get_page_state(i) == BITMAP_FREE) {
            free_page_count++;
        }
    }

    kprintf("Bitmap address: %u\n", bitmap_address);
    kprintf("Allocation bitmap address: %u\n", allocation_bitmap_address);
    kprintf("Bitmap stride: %u\n", bitmap_stride);

    kprintf("Bitmap first page: %u\n", bitmap_first_page);
    kprintf("Bitmap last page: %u\n", bitmap_last_page);

    kprintf("First allocatable page: %u\n", first_allocatable_page);

    kprintf("PMM: initialized\n");

    return 1;
}


static unsigned int find_free_page(unsigned int start, unsigned int end) {
    for (unsigned int page = start; page < end; page++) {

        if (get_page_state(page) == BITMAP_FREE) {
            return page;
        }
    }

    return 0;
}

unsigned int pmm_alloc_page(void) {

    unsigned int page = find_free_page(next_free_page, page_count);

    if (page == 0) {
        page = find_free_page(first_allocatable_page, next_free_page);
    }

    if (page == 0) {
        return 0;
    }

    set_page_state(page, BITMAP_USED);

    set_allocation_state(page, 1);

    next_free_page = page + 1;

    if (next_free_page >= page_count) {
        next_free_page = first_allocatable_page;
    }

    free_page_count--; 
    return page * PAGE_SIZE;
}

void pmm_free_page(unsigned int address) {

    if (address == 0 || address % PAGE_SIZE != 0) {
        return;
    }

    unsigned int page = address / PAGE_SIZE;
    if(page < first_allocatable_page || page >= page_count) {
       // kprintf("PMM FREE REJECT: invalid range\n");
        return;
    }

    if(page >= bitmap_first_page && page < bitmap_last_page) {
       // kprintf("PMM FREE REJECT: bitmap region\n");
        return;
    }

    if(get_allocation_state(page) == 0) {
        //kprintf("PMM FREE REJECT: not allocated\n");
        return;
    }

    if(get_page_state(page) != BITMAP_USED) {
       // kprintf("PMM FREE REJECT: page is not used\n");
        return;
    }

    set_allocation_state(page, 0);

    set_page_state(page, BITMAP_FREE);

    if (page < next_free_page) {
        next_free_page = page;
    }
    free_page_count++;
}

unsigned int pmm_get_free_page_count(void) {
    // unsigned int free_pages = 0;
    // for(unsigned int i = first_allocatable_page; i < page_count; ++i) {
    //     if(get_page_state(i) == BITMAP_FREE) {
    //         free_pages++;
    //     }
    // }
    // return free_pages;
    return free_page_count;
}

#pragma once
#ifndef ADDRESS_SPACE_H
#define ADDRESS_SPACE_H

typedef struct {
    unsigned int page_directory_physical;
} address_space_t;

int address_space_create(address_space_t* address_space);
void address_space_switch(address_space_t* address_space);

int address_space_map_page(
    address_space_t* address_space, 
    unsigned int virtual_address, 
    unsigned int physical_address, 
    unsigned int flags);


int address_space_unmap_page(address_space_t* address_space, unsigned int virtual_address);
int address_space_destroy(address_space_t* address_space);

int address_space_update_page_flags(
    address_space_t* address_space,
    unsigned int virtual_address,
    unsigned int flags
);
#endif
#pragma once
#ifndef CONTEXT_H
#define CONTEXT_H

void context_switch(
    unsigned int* old_esp, 
    unsigned int new_esp,
    unsigned int new_cr3);

#endif 

#pragma once
#include "types.h"

void *heapblock_alloc(size_t size);
void *heapblock_alloc_aligned(size_t size, size_t align);

#pragma once
#include "types.h"

#define MAX_CPUS 24

extern int shim_cpu;
static inline int smp_id(void)
{
    return shim_cpu;
}

uint64_t smp_get_mpidr(int cpu);
int smp_get_id(uint64_t mpidr);

#pragma once
#include "types.h"

/* Host-side replacements for m1n1's sysreg access macros: register names
 * become string keys into the shim's register store (shim.c). */
u64 shim_mrs(const char *name);
void shim_msr(const char *name, u64 val);

#define mrs(reg) shim_mrs(#reg)
#define msr(reg, val) shim_msr(#reg, (u64)(val))
#define msr_sync(reg, val) shim_msr(#reg, (u64)(val))
#define sysop(op)                                                              \
    do {                                                                       \
    } while (0)

#define BIT(x) (1UL << (x))
#define GENMASK(msb, lsb) ((BIT((msb + 1) - (lsb)) - 1) << (lsb))

#define MPIDR_AFF0(mpidr) ((mpidr) & 0xFF)
#define MPIDR_AFF1(mpidr) (((mpidr) >> 8) & 0xFF)
#define MPIDR_AFF2(mpidr) (((mpidr) >> 16) & 0xFF)
#define MPIDR_AFF3(mpidr) (((mpidr) >> 32) & 0xFF)

typedef struct {
    int dummy;
} spinlock_t;
#define SPINLOCK_INIT {0}
#define DECLARE_SPINLOCK(n) spinlock_t n = SPINLOCK_INIT;
static inline void spin_init(spinlock_t *lock)
{
    (void)lock;
}
static inline void spin_lock(spinlock_t *lock)
{
    (void)lock;
}
static inline void spin_unlock(spinlock_t *lock)
{
    (void)lock;
}

int debug_printf(const char *fmt, ...);
#define printf(...) debug_printf(__VA_ARGS__)
#define dprintf(...) debug_printf(__VA_ARGS__)

extern u32 board_id, chip_id;

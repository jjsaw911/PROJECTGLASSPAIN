/* Host-side stubs for the m1n1 environment hv_vgic.c expects. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hv.h"
#include "types.h"

u32 board_id, chip_id;
int shim_cpu;

/* ---- sysreg store: only the ICH_* registers hv_vgic.c touches ---- */
static u64 ich_lr[8];
static u64 ich_hcr;
static u64 ich_vmcr;

u64 shim_ich_lr(int i)
{
    return ich_lr[i];
}
u64 shim_ich_hcr(void)
{
    return ich_hcr;
}

u64 shim_mrs(const char *name)
{
    if (!strncmp(name, "ICH_LR", 6))
        return ich_lr[name[6] - '0'];
    if (!strcmp(name, "ICH_HCR_EL2"))
        return ich_hcr;
    if (!strcmp(name, "ICH_VMCR_EL2"))
        return ich_vmcr;
    if (!strcmp(name, "ICH_ELRSR_EL2")) {
        /* hardware computes this: bit set = LR holds no valid interrupt
         * (state field, bits 63:62, is 0b00) */
        u64 elrsr = 0;
        for (int i = 0; i < 8; i++)
            if (!(ich_lr[i] >> 62))
                elrsr |= 1UL << i;
        return elrsr;
    }
    fprintf(stderr, "shim: unhandled mrs(%s)\n", name);
    exit(2);
}

void shim_msr(const char *name, u64 val)
{
    if (!strncmp(name, "ICH_LR", 6)) {
        ich_lr[name[6] - '0'] = val;
        return;
    }
    if (!strcmp(name, "ICH_HCR_EL2")) {
        ich_hcr = val;
        return;
    }
    if (!strcmp(name, "ICH_VMCR_EL2")) {
        ich_vmcr = val;
        return;
    }
    fprintf(stderr, "shim: unhandled msr(%s)\n", name);
    exit(2);
}

/* ---- misc environment ---- */
void *heapblock_alloc(size_t size)
{
    return calloc(1, size);
}

void *heapblock_alloc_aligned(size_t size, size_t align)
{
    (void)align;
    return calloc(1, size);
}

/* aff0 = cpu index, matching QEMU virt's single-cluster layout */
uint64_t smp_get_mpidr(int cpu)
{
    return (uint64_t)cpu;
}

int smp_get_id(uint64_t mpidr)
{
    return (int)(mpidr & 0xff);
}

void aic_set_mask(int irq, bool active)
{
    (void)irq;
    (void)active;
}

void aic_set_affinity(int irq, int cpu)
{
    (void)irq;
    (void)cpu;
}

/* hv_map_hook: capture the handler registrations instead of mapping MMIO */
struct shim_hook {
    u64 base;
    u64 size;
    hv_hook_t *fn;
};
struct shim_hook shim_hooks[8];
static int n_hooks;

int hv_map_hook(u64 from, hv_hook_t *hook, u64 size)
{
    shim_hooks[n_hooks].base = from;
    shim_hooks[n_hooks].size = size;
    shim_hooks[n_hooks].fn = hook;
    n_hooks++;
    return 0;
}

/* vGIC debug logging: silent unless REPLAY_VERBOSE is set */
int debug_printf(const char *fmt, ...)
{
    if (!getenv("REPLAY_VERBOSE"))
        return 0;
    va_list ap;
    va_start(ap, fmt);
    int r = vfprintf(stderr, fmt, ap);
    va_end(ap);
    return r;
}

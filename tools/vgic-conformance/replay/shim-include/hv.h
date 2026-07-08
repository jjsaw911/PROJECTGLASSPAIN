#pragma once
#include "types.h"
#include "utils.h" /* hv_vgic.h uses sysop/spinlocks; hv.h is included first */

/* hv_vgic.c only touches cpu_id; the real struct lives in exception.h */
struct exc_info {
    u64 cpu_id;
};

typedef bool(hv_hook_t)(struct exc_info *ctx, u64 addr, u64 *val, bool write,
                        int width);

int hv_map_hook(u64 from, hv_hook_t *hook, u64 size);

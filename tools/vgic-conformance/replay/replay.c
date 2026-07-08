/*
 * Replay a QEMU GICv3 reference trace against hv_vgic.c's emulation.
 *
 * Reads trace lines produced by the conformance guest (../guest/main.c),
 * routes each MMIO access into the corresponding hv_vgic handler at the
 * NTASP guest-physical address, and diffs read results against QEMU's.
 *
 * ICC_* sysreg lines: on Apple Silicon the CPU interface is hardware, but
 * NTASP traps IAR1/EOIR1/IGRPEN1/SGI1R — those map to their handlers.
 * The rest (SRE/PMR/CTLR/BPR/RPR/HPPIR) are skipped.
 *
 * Mismatches on implementation-defined registers (IIDR, PIDR2, TYPER,
 * CTLR, WAKER) are reported as INFO, not failures.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hv.h"
#include "types.h"

#undef printf /* utils.h shim redirects printf to the silenced debug_printf */

/* from hv_vgic.c */
void hv_vgicv3_init(void);
int hv_vgicv3_enable_virtual_interrupts(void);
void hv_vgic3_inject_irq(u32 vintid, u8 priority, bool active, bool pending,
                         bool hw_status, u64 hw_irq);
int hv_vgic3_do_iar1(void);
void hv_vgic3_do_eoir1(u64 reg);
void hv_vgic3_set_igrpen1(u64 reg);
u8 hv_vgic3_get_priority(u64 intd);

/* from shim.c */
extern u32 chip_id;
struct shim_hook {
    u64 base;
    u64 size;
    hv_hook_t *fn;
};
extern struct shim_hook shim_hooks[8];

/* QEMU virt bases (what the trace contains) */
#define QEMU_GICD 0x08000000UL
#define QEMU_GICR 0x080A0000UL
/* NTASP 42-bit-PA bases (what hv_vgic.c registered via hv_map_hook) */
#define T6000_CHIP_ID 0x6000

static int failures, infos, checks;

static int is_impdef(const char *name)
{
    /* NOT in this list: GICR_WAKER — the ProcessorSleep/ChildrenAsleep
     * handshake is architectural and drivers poll it (hang risk). */
    static const char *impdef[] = {
        "GICD_IIDR",  "GICR_IIDR",  "GICD_TYPER",  "GICR_TYPER",
        "GICD_PIDR2", "GICR_PIDR2", "GICD_CTLR",   "GICR_CTLR",
        "GICD_TYPER2", NULL,
    };
    for (int i = 0; impdef[i]; i++)
        if (!strcmp(name, impdef[i]))
            return 1;
    return 0;
}

static struct shim_hook *hook_for(u64 ntasp_addr)
{
    for (int i = 0; i < 8 && shim_hooks[i].fn; i++)
        if (ntasp_addr >= shim_hooks[i].base &&
            ntasp_addr < shim_hooks[i].base + shim_hooks[i].size)
            return &shim_hooks[i];
    return NULL;
}

/* trace address -> NTASP guest-physical address */
static u64 map_addr(u64 qemu_addr)
{
    /* distributor hook was registered first, redist second */
    if (qemu_addr >= QEMU_GICR)
        return shim_hooks[1].base + (qemu_addr - QEMU_GICR);
    return shim_hooks[0].base + (qemu_addr - QEMU_GICD);
}

static void mmio(const char *name, u64 qemu_addr, int is_write, u64 traced_val,
                 int width)
{
    u64 addr = map_addr(qemu_addr);
    struct shim_hook *h = hook_for(addr);
    if (!h) {
        printf("FAIL %-16s no hv_map_hook covers 0x%llx\n", name,
               (unsigned long long)addr);
        failures++;
        return;
    }
    struct exc_info ctx = {.cpu_id = 0};
    u64 val = traced_val;
    checks++;
    bool ok = h->fn(&ctx, addr, &val, is_write, width);
    if (!ok) {
        printf("FAIL %-16s handler returned false (%s 0x%llx)\n", name,
               is_write ? "write" : "read", (unsigned long long)addr);
        failures++;
        return;
    }
    if (!is_write && val != traced_val) {
        if (is_impdef(name)) {
            printf("INFO %-16s impdef differs: qemu=0x%llx vgic=0x%llx\n",
                   name, (unsigned long long)traced_val,
                   (unsigned long long)val);
            infos++;
        } else {
            printf("FAIL %-16s qemu=0x%llx vgic=0x%llx\n", name,
                   (unsigned long long)traced_val, (unsigned long long)val);
            failures++;
        }
    }
}

static void sysreg(const char *enc, int is_write, u64 traced_val)
{
    if (!strcmp(enc, "S3_0_C12_C12_0") && !is_write) { /* ICC_IAR1_EL1 */
        checks++;
        u64 got = (u64)hv_vgic3_do_iar1();
        if (got != traced_val) {
            printf("FAIL ICC_IAR1_EL1     qemu=0x%llx vgic=0x%llx\n",
                   (unsigned long long)traced_val, (unsigned long long)got);
            failures++;
        }
        return;
    }
    if (!strcmp(enc, "S3_0_C12_C12_1") && is_write) { /* ICC_EOIR1_EL1 */
        hv_vgic3_do_eoir1(traced_val);
        return;
    }
    if (!strcmp(enc, "S3_0_C12_C12_7") && is_write) { /* ICC_IGRPEN1_EL1 */
        hv_vgic3_set_igrpen1(traced_val);
        return;
    }
    if (!strcmp(enc, "S3_0_C12_C11_5") && is_write) { /* ICC_SGI1R_EL1 */
        /* NTASP traps SGI1R in hv_exc.c and queues per-CPU; single-CPU
         * replay reproduces its effect: inject to self. The trap handler
         * hardcodes priority 0x20 (a known deviation from IPRIORITYR). */
        u32 intid = (traced_val >> 24) & 0xf;
        u32 targetlist = traced_val & 0xffff;
        if (targetlist & 1)
            hv_vgic3_inject_irq(intid, 0x20, false, true, false, 0);
        return;
    }
    /* everything else is the hardware CPU interface on Apple Silicon */
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "../traces/reference.log";
    FILE *f = fopen(path, "r");
    if (!f) {
        perror(path);
        return 2;
    }

    chip_id = T6000_CHIP_ID;
    hv_vgicv3_init();
    hv_vgicv3_enable_virtual_interrupts();

    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        char op[4], name[64];
        unsigned long long addr, val;
        if (line[0] == '#' || !strncmp(line, "TRACE", 5))
            continue;
        if (sscanf(line, "R %63s %llx = %llx", name, &addr, &val) == 3)
            mmio(name, addr, 0, val, strstr(name, "IROUTER") ? 3 : 2);
        else if (sscanf(line, "W %63s %llx := %llx", name, &addr, &val) == 3)
            mmio(name, addr, 1, val, strstr(name, "IROUTER") ? 3 : 2);
        else if (sscanf(line, "RS %63s = %llx", name, &val) == 2)
            sysreg(name, 0, val);
        else if (sscanf(line, "WS %63s := %llx", name, &val) == 2)
            sysreg(name, 1, val);
        else if (sscanf(line, "%3s", op) == 1) {
            fprintf(stderr, "line %d unparsed: %s", lineno, line);
        }
    }
    fclose(f);

    printf("\n%d checks, %d failures, %d impdef diffs\n", checks, failures,
           infos);
    return failures ? 1 : 0;
}

/*
 * GICv3 conformance trace generator.
 *
 * Runs bare-metal under `qemu-system-aarch64 -M virt,gic-version=3` and
 * exercises the distributor / redistributor / CPU-interface paths that
 * m1n1_windows' hv_vgic.c emulates, logging every access as one line:
 *
 *     R <name> <addr> = <value>          (MMIO read)
 *     W <name> <addr> := <value>         (MMIO write)
 *     RS <name> = <value>                (sysreg read)
 *     WS <name> := <value>               (sysreg write)
 *
 * The captured UART output is the golden reference; a replay tool feeds
 * the same sequence into hv_vgic.c's handlers and diffs the results.
 */

#include <stdint.h>

/* QEMU virt memory map */
#define UART0_DR   ((volatile uint32_t *)0x09000000UL)
#define GICD_BASE  0x08000000UL
#define GICR_BASE  0x080A0000UL /* redistributor for CPU 0 */

/* Distributor registers */
#define GICD_CTLR       0x0000
#define GICD_TYPER      0x0004
#define GICD_IIDR       0x0008
#define GICD_TYPER2     0x000C
#define GICD_IGROUPR1   0x0084
#define GICD_ISENABLER1 0x0104
#define GICD_ICENABLER1 0x0184
#define GICD_ISPENDR1   0x0204
#define GICD_ICPENDR1   0x0284
#define GICD_IPRIORITYR8 0x0420 /* SPIs 32..35 */
#define GICD_ITARGETSR8 0x0820  /* RAZ/WI when ARE=1 */
#define GICD_ICFGR2     0x0C08  /* SPIs 32..47 */
#define GICD_IROUTER32  0x6100
#define GICD_PIDR2      0xFFE8

/* Redistributor: RD_base frame */
#define GICR_CTLR       0x0000
#define GICR_IIDR       0x0004
#define GICR_TYPER      0x0008
#define GICR_WAKER      0x0014
#define GICR_PIDR2      0xFFE8
/* Redistributor: SGI_base frame (RD_base + 64K) */
#define SGI_FRAME       0x10000
#define GICR_IGROUPR0   (SGI_FRAME + 0x0080)
#define GICR_ISENABLER0 (SGI_FRAME + 0x0100)
#define GICR_ICENABLER0 (SGI_FRAME + 0x0180)
#define GICR_ISPENDR0   (SGI_FRAME + 0x0200)
#define GICR_ICPENDR0   (SGI_FRAME + 0x0280)
#define GICR_ISACTIVER0 (SGI_FRAME + 0x0300)
#define GICR_IPRIORITYR0 (SGI_FRAME + 0x0400)
#define GICR_ICFGR1     (SGI_FRAME + 0x0C04)

/* GIC CPU interface system registers (S3 encodings so any assembler works) */
#define ICC_PMR_EL1     "S3_0_C4_C6_0"
#define ICC_IAR1_EL1    "S3_0_C12_C12_0"
#define ICC_EOIR1_EL1   "S3_0_C12_C12_1"
#define ICC_HPPIR1_EL1  "S3_0_C12_C12_2"
#define ICC_BPR1_EL1    "S3_0_C12_C12_3"
#define ICC_CTLR_EL1    "S3_0_C12_C12_4"
#define ICC_SRE_EL1     "S3_0_C12_C12_5"
#define ICC_IGRPEN1_EL1 "S3_0_C12_C12_7"
#define ICC_RPR_EL1     "S3_0_C12_C11_3"
#define ICC_SGI1R_EL1   "S3_0_C12_C11_5"

#define read_sysreg(r)                                                         \
    ({                                                                         \
        uint64_t v;                                                            \
        __asm__ volatile("mrs %0, " r : "=r"(v));                              \
        v;                                                                     \
    })
#define write_sysreg(r, v)                                                     \
    do {                                                                       \
        __asm__ volatile("msr " r ", %0" ::"r"((uint64_t)(v)));                \
        __asm__ volatile("isb");                                               \
    } while (0)

static void putc(char c)
{
    *UART0_DR = c;
}

static void puts(const char *s)
{
    while (*s)
        putc(*s++);
}

static void puthex(uint64_t v)
{
    puts("0x");
    for (int i = 60; i >= 0; i -= 4)
        putc("0123456789abcdef"[(v >> i) & 0xf]);
}

static uint32_t mmio_read(const char *name, uint64_t base, uint32_t off)
{
    uint32_t v = *(volatile uint32_t *)(base + off);
    puts("R ");
    puts(name);
    puts(" ");
    puthex(base + off);
    puts(" = ");
    puthex(v);
    puts("\n");
    return v;
}

static void mmio_write(const char *name, uint64_t base, uint32_t off,
                       uint32_t val)
{
    puts("W ");
    puts(name);
    puts(" ");
    puthex(base + off);
    puts(" := ");
    puthex(val);
    puts("\n");
    *(volatile uint32_t *)(base + off) = val;
    __asm__ volatile("dsb sy");
}

static uint64_t mmio_read64(const char *name, uint64_t base, uint32_t off)
{
    uint64_t v = *(volatile uint64_t *)(base + off);
    puts("R ");
    puts(name);
    puts(" ");
    puthex(base + off);
    puts(" = ");
    puthex(v);
    puts("\n");
    return v;
}

static void mmio_write64(const char *name, uint64_t base, uint32_t off,
                         uint64_t val)
{
    puts("W ");
    puts(name);
    puts(" ");
    puthex(base + off);
    puts(" := ");
    puthex(val);
    puts("\n");
    *(volatile uint64_t *)(base + off) = val;
    __asm__ volatile("dsb sy");
}

#define sysreg_rlog(name)                                                      \
    ({                                                                         \
        uint64_t v_ = read_sysreg(name);                                       \
        puts("RS " name " = ");                                                \
        puthex(v_);                                                            \
        puts("\n");                                                            \
        v_;                                                                    \
    })
#define sysreg_wlog(name, val)                                                 \
    do {                                                                       \
        puts("WS " name " := ");                                               \
        puthex((uint64_t)(val));                                               \
        puts("\n");                                                            \
        write_sysreg(name, val);                                               \
    } while (0)

#define D(reg) mmio_read(#reg, GICD_BASE, reg)
#define Dw(reg, v) mmio_write(#reg, GICD_BASE, reg, v)
#define Rr(reg) mmio_read(#reg, GICR_BASE, reg)
#define Rw(reg, v) mmio_write(#reg, GICR_BASE, reg, v)

void main(void)
{
    puts("TRACE-BEGIN gicv3 qemu-virt\n");

    /* --- 1. Reset-state probe (no configuration done yet) --- */
    puts("# phase reset-state\n");
    D(GICD_CTLR);
    D(GICD_TYPER);
    D(GICD_IIDR);
    D(GICD_TYPER2);
    D(GICD_PIDR2);
    Rr(GICR_CTLR);
    Rr(GICR_IIDR);
    mmio_read64("GICR_TYPER", GICR_BASE, GICR_TYPER);
    Rr(GICR_WAKER);
    Rr(GICR_PIDR2);

    /* --- 2. CPU interface bring-up --- */
    puts("# phase cpuif-init\n");
    sysreg_rlog(ICC_SRE_EL1);
    sysreg_wlog(ICC_SRE_EL1, 0x7); /* SRE | DFB | DIB */
    sysreg_rlog(ICC_SRE_EL1);
    sysreg_rlog(ICC_CTLR_EL1);
    sysreg_rlog(ICC_BPR1_EL1);
    /* spurious INTID expected while nothing is pending/enabled */
    sysreg_rlog(ICC_IAR1_EL1);
    sysreg_rlog(ICC_HPPIR1_EL1);

    /* --- 3. Redistributor wake handshake --- */
    puts("# phase redist-wake\n");
    uint32_t waker = Rr(GICR_WAKER);
    Rw(GICR_WAKER, waker & ~(1u << 1)); /* clear ProcessorSleep */
    do {
        waker = Rr(GICR_WAKER);
    } while (waker & (1u << 2)); /* wait ChildrenAsleep clear */

    /* --- 4. Register field probes --- */
    puts("# phase field-probes\n");
    /* priority bit implementation: write all-ones, read back */
    Rw(GICR_IPRIORITYR0, 0xFFFFFFFF);
    Rr(GICR_IPRIORITYR0);
    Rw(GICR_IPRIORITYR0, 0x00000000);
    Dw(GICD_IPRIORITYR8, 0xFFFFFFFF);
    D(GICD_IPRIORITYR8);
    /* set/clear enable semantics (writing 0 to ISENABLER is a no-op) */
    Rw(GICR_ISENABLER0, 1u << 3);
    Rr(GICR_ISENABLER0);
    Rw(GICR_ISENABLER0, 0x00000000);
    Rr(GICR_ISENABLER0);
    Rw(GICR_ICENABLER0, 1u << 3);
    Rr(GICR_ISENABLER0);
    /* group register */
    Rr(GICR_IGROUPR0);
    Rw(GICR_IGROUPR0, 0xFFFFFFFF);
    Rr(GICR_IGROUPR0);
    /* SGI config register is RO (SGIs are always edge) */
    Rr(GICR_ICFGR1);
    Rw(GICR_ICFGR1, 0x00000000);
    Rr(GICR_ICFGR1);
    /* legacy ITARGETSR must be RAZ/WI once ARE is set */
    D(GICD_ITARGETSR8);
    /* SPI routing register */
    mmio_write64("GICD_IROUTER32", GICD_BASE, GICD_IROUTER32, 0);
    mmio_read64("GICD_IROUTER32", GICD_BASE, GICD_IROUTER32);

    /* --- 5. Distributor + full path enable --- */
    puts("# phase enable\n");
    Dw(GICD_CTLR, (1u << 4) | (1u << 1)); /* ARE_NS | EnableGrp1NS */
    D(GICD_CTLR);                         /* check RWP behavior */
    Rw(GICR_IGROUPR0, 0xFFFFFFFF);        /* SGIs/PPIs -> group 1 */
    Rw(GICR_ISENABLER0, 1u << 3);         /* enable SGI 3 */
    Rr(GICR_ISENABLER0);
    sysreg_wlog(ICC_PMR_EL1, 0xFF);
    sysreg_rlog(ICC_PMR_EL1);
    sysreg_wlog(ICC_IGRPEN1_EL1, 0x1);

    /* --- 6. SGI ack/EOI cycle (PSTATE.I stays masked; we poll) --- */
    puts("# phase sgi-cycle\n");
    Rr(GICR_ISPENDR0);
    /* SGI 3 to self: Aff3..1=0, TargetList=1, INTID=3 */
    sysreg_wlog(ICC_SGI1R_EL1, (3ull << 24) | 1);
    Rr(GICR_ISPENDR0);
    sysreg_rlog(ICC_HPPIR1_EL1);
    sysreg_rlog(ICC_RPR_EL1);
    uint64_t intid = sysreg_rlog(ICC_IAR1_EL1); /* expect 3 */
    Rr(GICR_ISPENDR0);
    Rr(GICR_ISACTIVER0);
    sysreg_rlog(ICC_RPR_EL1); /* running priority while active */
    sysreg_rlog(ICC_IAR1_EL1); /* expect spurious again */
    sysreg_wlog(ICC_EOIR1_EL1, intid);
    Rr(GICR_ISACTIVER0);
    sysreg_rlog(ICC_RPR_EL1);
    sysreg_rlog(ICC_IAR1_EL1); /* expect spurious */

    /* --- 7. Pending-set via MMIO on a PPI, then clear --- */
    puts("# phase mmio-pending\n");
    Rw(GICR_ISENABLER0, 1u << 27);
    Rw(GICR_ISPENDR0, 1u << 27);
    Rr(GICR_ISPENDR0);
    sysreg_rlog(ICC_HPPIR1_EL1);
    Rw(GICR_ICPENDR0, 1u << 27);
    Rr(GICR_ISPENDR0);

    puts("TRACE-END\n");
}

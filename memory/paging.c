#include <stdint.h>
#include "memory_types.h"
#include "paging.h"
#include "uart.h"

extern uint8_t __kernel_start[];
extern uint8_t __text_end[];
extern uint8_t __page_tables_start[];

#define PT_ENTRIES       512U
#define BLOCK_2MB_SIZE   0x200000ULL
#define BLOCK_2MB_SHIFT  21U

/* ARMv8-A translation table descriptor flags (4 KB granule) */
#define DESC_VALID       (1ULL << 0)
#define DESC_TABLE       (1ULL << 1)
#define DESC_BLOCK       (0ULL << 1)

#define ATTR_INDX(n)     (((uint64_t)(n)) << 2)
#define AP_EL1_RW        (0ULL << 6)
#define SH_NON_SHARE     (0ULL << 8)
#define SH_INNER_SHARE   (3ULL << 8)
#define DESC_AF          (1ULL << 10)
#define DESC_PXN         (1ULL << 53)
#define DESC_UXN         (1ULL << 54)

/* MAIR_EL1 slots */
#define MAIR_ATTR_DEVICE 0x00ULL /* Device-nGnRnE */
#define MAIR_ATTR_NORMAL 0xFFULL /* Normal, Outer/Inner WB Non-Transient RW-Allocate */

#define SCTLR_M          (1ULL << 0)
#define SCTLR_C          (1ULL << 2)
#define SCTLR_I          (1ULL << 12)

static void zero_table(uint64_t *table)
{
    for (uint32_t i = 0U; i < PT_ENTRIES; i++) {
        table[i] = 0ULL;
    }
}

uint64_t paging_read_sctlr(void)
{
    uint64_t val;
    __asm__ volatile("mrs %0, SCTLR_EL1" : "=r"(val));
    return val;
}

uint64_t paging_read_ttbr0(void)
{
    uint64_t val;
    __asm__ volatile("mrs %0, TTBR0_EL1" : "=r"(val));
    return val;
}

int paging_mmu_enabled(void)
{
    return (paging_read_sctlr() & SCTLR_M) != 0ULL;
}

void paging_init(void)
{
    uint64_t pt_base = (uint64_t)(uintptr_t)__page_tables_start;
    uint64_t *l1_table      = (uint64_t *)(uintptr_t)(pt_base + 0x0000ULL);
    uint64_t *l2_mmio_table = (uint64_t *)(uintptr_t)(pt_base + 0x1000ULL);
    uint64_t *l2_ram_table  = (uint64_t *)(uintptr_t)(pt_base + 0x2000ULL);

    uint64_t kernel_start = (uint64_t)(uintptr_t)__kernel_start;
    uint64_t text_end     = (uint64_t)(uintptr_t)__text_end;

    uart_puts("[R-OS][PAGING] Initializing 4 KB granule identity mappings\n");

    zero_table(l1_table);
    zero_table(l2_mmio_table);
    zero_table(l2_ram_table);

    /* L1[0] covers 0x00000000 - 0x3FFFFFFF (MMIO peripherals). */
    l1_table[0] = ((uint64_t)(uintptr_t)l2_mmio_table) | DESC_VALID | DESC_TABLE;

    /* Map GICv2 (0x08000000) and PL011 UART0 (0x09000000) as Device-nGnRnE, PXN+UXN. */
    uint64_t mmio_attrs = DESC_VALID | DESC_BLOCK | ATTR_INDX(0) | AP_EL1_RW |
                          SH_NON_SHARE | DESC_AF | DESC_PXN | DESC_UXN;
    uint32_t gic_idx  = (uint32_t)(ROS_GIC_MMIO_BASE  >> BLOCK_2MB_SHIFT);
    uint32_t uart_idx = (uint32_t)(ROS_UART_MMIO_BASE >> BLOCK_2MB_SHIFT);
    l2_mmio_table[gic_idx]  = (ROS_GIC_MMIO_BASE  & ~(BLOCK_2MB_SIZE - 1ULL)) | mmio_attrs;
    l2_mmio_table[uart_idx] = (ROS_UART_MMIO_BASE & ~(BLOCK_2MB_SIZE - 1ULL)) | mmio_attrs;

    /* L1[1] covers 0x40000000 - 0x7FFFFFFF (512 MiB system RAM at 0x40000000-0x5FFFFFFF). */
    l1_table[1] = ((uint64_t)(uintptr_t)l2_ram_table) | DESC_VALID | DESC_TABLE;

    uint32_t ram_blocks = (uint32_t)(ROS_RAM_SIZE >> BLOCK_2MB_SHIFT); /* 256 x 2 MiB = 512 MiB */
    for (uint32_t i = 0U; i < ram_blocks; i++) {
        uint64_t pa = ROS_RAM_BASE + ((uint64_t)i << BLOCK_2MB_SHIFT);
        uint64_t pa_end = pa + BLOCK_2MB_SIZE;
        uint64_t attrs = DESC_VALID | DESC_BLOCK | ATTR_INDX(1) | AP_EL1_RW |
                         SH_INNER_SHARE | DESC_AF | DESC_UXN;

        /* Only allow EL1 execution on 2 MiB blocks covering kernel .text. */
        if (!(pa < text_end && pa_end > kernel_start)) {
            attrs |= DESC_PXN;
        }
        l2_ram_table[i] = pa | attrs;
    }

    /* Ensure translation table writes are visible before programming MMU registers. */
    __asm__ volatile("dsb ishst" ::: "memory");

    uint64_t mair = (MAIR_ATTR_DEVICE << 0) | (MAIR_ATTR_NORMAL << 8);

    uint64_t mmfr0;
    __asm__ volatile("mrs %0, ID_AA64MMFR0_EL1" : "=r"(mmfr0));
    uint64_t pa_range = mmfr0 & 0xFULL;
    if (pa_range > 2ULL) {
        pa_range = 2ULL; /* Cap IPS to 40-bit PA (1 TiB) */
    }

    /* T0SZ=25 (39-bit VA, L1 start), IRGN0=WBWA, ORGN0=WBWA, SH0=Inner, TG0=4KB, EPD1=1 */
    uint64_t tcr = (25ULL) |
                   (1ULL << 8) |
                   (1ULL << 10) |
                   (3ULL << 12) |
                   (0ULL << 14) |
                   (1ULL << 23) |
                   (pa_range << 32);

    uint64_t ttbr0 = (uint64_t)(uintptr_t)l1_table;

    __asm__ volatile(
        "msr MAIR_EL1, %0\n"
        "msr TCR_EL1, %1\n"
        "msr TTBR0_EL1, %2\n"
        "isb\n"
        "tlbi vmalle1\n"
        "dsb ish\n"
        "isb\n"
        :
        : "r"(mair), "r"(tcr), "r"(ttbr0)
        : "memory"
    );

    uint64_t sctlr = paging_read_sctlr();
    sctlr |= (SCTLR_M | SCTLR_C | SCTLR_I);
    __asm__ volatile(
        "msr SCTLR_EL1, %0\n"
        "dsb ish\n"
        "isb\n"
        :
        : "r"(sctlr)
        : "memory"
    );

    uart_puts("[R-OS][PAGING] Kernel mappings initialized (L1=");
    uart_put_hex64(ttbr0);
    uart_puts(")\n");
    uart_puts("[R-OS][PAGING] MMIO mapped as Device-nGnRnE; RAM mapped as Normal WB-WA\n");
    uart_puts("[R-OS][PAGING] MMU enabled (SCTLR_EL1=");
    uart_put_hex64(paging_read_sctlr());
    uart_puts(")\n");
}

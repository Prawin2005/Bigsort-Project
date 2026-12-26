#include <stdint.h>
#include "memory_map.h"
#include "uart.h"

extern uint8_t __kernel_start[];
extern uint8_t __kernel_end[];
extern uint8_t __stack_bottom[];
extern uint8_t __stack_top[];
extern uint8_t __exc_stack_bottom[];
extern uint8_t __exc_stack_top[];
extern uint8_t __page_tables_start[];
extern uint8_t __page_tables_end[];

static memory_region_t g_regions[MAX_MEMORY_REGIONS];
static uint32_t g_region_count = 0U;

static uint32_t read_be32(uint64_t addr)
{
    volatile uint8_t *p = (volatile uint8_t *)(uintptr_t)addr;
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |
           ((uint32_t)p[3]);
}

static uint64_t align_up_page(uint64_t val)
{
    return (val + (PAGE_SIZE - 1ULL)) & ~(PAGE_SIZE - 1ULL);
}

static void add_region(uint64_t start, uint64_t size, memory_type_t type, const char *label)
{
    if (g_region_count >= MAX_MEMORY_REGIONS || size == 0ULL) {
        return;
    }
    g_regions[g_region_count].start = start;
    g_regions[g_region_count].size  = size;
    g_regions[g_region_count].type  = type;
    g_regions[g_region_count].label = label;
    g_region_count++;
}

static const char *region_type_name(memory_type_t type)
{
    switch (type) {
    case MEM_AVAILABLE: return "AVAILABLE";
    case MEM_KERNEL:    return "KERNEL";
    case MEM_BOOT:      return "BOOT";
    case MEM_RESERVED:  return "RESERVED";
    case MEM_DEVICE:    return "DEVICE";
    default:            return "UNKNOWN";
    }
}

void memory_map_init(void)
{
    uint64_t kernel_start = (uint64_t)(uintptr_t)__kernel_start;
    uint64_t kernel_end   = (uint64_t)(uintptr_t)__kernel_end;
    uint64_t stack_start  = (uint64_t)(uintptr_t)__stack_bottom;
    uint64_t stack_end    = (uint64_t)(uintptr_t)__stack_top;
    uint64_t exc_start    = (uint64_t)(uintptr_t)__exc_stack_bottom;
    uint64_t exc_end      = (uint64_t)(uintptr_t)__exc_stack_top;
    uint64_t pt_start     = (uint64_t)(uintptr_t)__page_tables_start;
    uint64_t pt_end       = (uint64_t)(uintptr_t)__page_tables_end;
    uint64_t dtb_size     = ROS_DTB_SIZE;

    g_region_count = 0U;

    uart_puts("[R-OS][MEM] Memory initialization started\n");
    uart_puts("[R-OS][MEM] RAM base identified: ");
    uart_put_hex64(ROS_RAM_BASE);
    uart_puts("\n");
    uart_puts("[R-OS][MEM] RAM size identified: ");
    uart_put_u64(ROS_RAM_SIZE / (1024ULL * 1024ULL));
    uart_puts(" MB (");
    uart_put_hex64(ROS_RAM_SIZE);
    uart_puts(")\n");

    /* Inspect DTB header at 0x40000000 (big-endian magic 0xD00DFEED). */
    uint32_t dtb_magic = read_be32(ROS_DTB_BASE);
    if (dtb_magic == 0xD00DFEEDU) {
        uint32_t totalsize = read_be32(ROS_DTB_BASE + 4ULL);
        uart_puts("[R-OS][MEM] DTB header detected at ");
        uart_put_hex64(ROS_DTB_BASE);
        uart_puts(" (totalsize=");
        uart_put_u64((uint64_t)totalsize);
        uart_puts(" bytes)\n");
        if (totalsize >= 40U && (uint64_t)totalsize <= ROS_RAM_SIZE &&
            align_up_page((uint64_t)totalsize) > dtb_size) {
            dtb_size = align_up_page((uint64_t)totalsize);
        }
    }

    /* Register full physical RAM region (reservations below carve out unavailable ranges). */
    add_region(ROS_RAM_BASE, ROS_RAM_SIZE, MEM_AVAILABLE, "System RAM (QEMU virt)");

    /* Reserve protected regions inside RAM. */
    add_region(ROS_DTB_BASE, dtb_size, MEM_BOOT, "Device Tree Blob (DTB)");
    uart_puts("[R-OS][MEM] Device tree reserved\n");

    add_region(kernel_start, kernel_end - kernel_start, MEM_KERNEL, "Kernel image (.text/.rodata/.data/.bss)");
    uart_puts("[R-OS][MEM] Kernel region reserved\n");

    add_region(stack_start, stack_end - stack_start, MEM_BOOT, "Boot/Kernel stack");
    uart_puts("[R-OS][MEM] Boot stack reserved\n");

    add_region(exc_start, exc_end - exc_start, MEM_RESERVED, "Exception stack");
    uart_puts("[R-OS][MEM] Exception stack reserved\n");

    add_region(pt_start, pt_end - pt_start, MEM_RESERVED, "Page tables");
    uart_puts("[R-OS][MEM] Page table region reserved\n");

    /* Register MMIO regions (not normal RAM). */
    add_region(ROS_GIC_MMIO_BASE, ROS_GIC_MMIO_SIZE, MEM_DEVICE, "GICv2 MMIO");
    add_region(ROS_UART_MMIO_BASE, ROS_UART_MMIO_SIZE, MEM_DEVICE, "PL011 UART0 MMIO");

    uart_puts("[R-OS][MEM] Reserved regions registered\n");
    uart_puts("[R-OS][MEM] Memory map initialized\n");
}

void memory_map_print(void)
{
    uart_puts("[R-OS][MEM] --- Physical Memory Map ---\n");
    for (uint32_t i = 0U; i < g_region_count; i++) {
        uint64_t end = g_regions[i].start + g_regions[i].size;
        uart_puts("[R-OS][MEM]   ");
        uart_put_hex64(g_regions[i].start);
        uart_puts(" - ");
        uart_put_hex64(end);
        uart_puts(" | ");
        uart_puts(region_type_name(g_regions[i].type));
        uart_puts(" | ");
        uart_puts(g_regions[i].label);
        uart_puts("\n");
    }
    uart_puts("[R-OS][MEM] ---------------------------\n");
}

uint64_t memory_map_ram_base(void)
{
    return ROS_RAM_BASE;
}

uint64_t memory_map_ram_size(void)
{
    return ROS_RAM_SIZE;
}

uint32_t memory_map_region_count(void)
{
    return g_region_count;
}

const memory_region_t *memory_map_get_region(uint32_t index)
{
    if (index >= g_region_count) {
        return (const memory_region_t *)0;
    }
    return &g_regions[index];
}

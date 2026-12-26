#ifndef ROS_MEMORY_TYPES_H
#define ROS_MEMORY_TYPES_H

#include <stdint.h>

#define PAGE_SIZE        4096ULL
#define PAGE_SHIFT       12U

/* Software-level page permission flags (mapped to ARM64 descriptors in page_table.c) */
#define PAGE_READ        (1U << 0)
#define PAGE_WRITE       (1U << 1)
#define PAGE_EXECUTE     (1U << 2)
#define PAGE_USER        (1U << 3)
#define PAGE_KERNEL      (1U << 4)

/* QEMU ARM64 virt platform configuration (explicitly matched to -m 512M). */
#define ROS_RAM_BASE     0x40000000ULL
#define ROS_RAM_SIZE     0x20000000ULL /* 512 MiB */
#define ROS_RAM_END      (ROS_RAM_BASE + ROS_RAM_SIZE)
#define ROS_TOTAL_PAGES  (ROS_RAM_SIZE / PAGE_SIZE) /* 131,072 pages */

/* QEMU virt DTB reserved region (0x40000000 - 0x40100000 on QEMU 11.2.0). */
#define ROS_DTB_BASE     0x40000000ULL
#define ROS_DTB_SIZE     0x00100000ULL /* 1 MiB */

/* Key MMIO device regions on QEMU virt (GICv2 + PL011 UART0). */
#define ROS_GIC_MMIO_BASE  0x08000000ULL
#define ROS_GIC_MMIO_SIZE  0x00020000ULL /* 128 KiB */
#define ROS_UART_MMIO_BASE 0x09000000ULL
#define ROS_UART_MMIO_SIZE 0x00001000ULL /* 4 KiB */

typedef enum {
    MEM_RESERVED,
    MEM_AVAILABLE,
    MEM_KERNEL,
    MEM_DEVICE,
    MEM_BOOT
} memory_type_t;

typedef struct {
    uint64_t start;
    uint64_t size;
    memory_type_t type;
    const char *label;
} memory_region_t;

#endif

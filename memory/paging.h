#ifndef PAGING_H
#define PAGING_H

#include <stdint.h>

void paging_init(void);
uint64_t paging_read_sctlr(void);
uint64_t paging_read_ttbr0(void);
uint64_t paging_kernel_l1_table(void);
uint64_t paging_kernel_l2_ram_table(void);
int paging_mmu_enabled(void);

#endif

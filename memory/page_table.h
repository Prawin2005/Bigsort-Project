#ifndef PAGE_TABLE_H
#define PAGE_TABLE_H

#include <stdint.h>
#include <stdbool.h>

#define PT_ENTRIES      512U
#define BLOCK_2MB_SIZE  0x200000ULL
#define BLOCK_2MB_SHIFT 21U

/* ARMv8-A 4 KB granule descriptor bits */
#define DESC_VALID      (1ULL << 0)
#define DESC_TABLE      (1ULL << 1)
#define DESC_BLOCK      (0ULL << 1)
#define DESC_PAGE       (1ULL << 1) /* At L3, valid page descriptor is bits [1:0] = 0b11 */

#define ATTR_INDX(n)    (((uint64_t)(n)) << 2)
#define AP_EL1_RW       (0ULL << 6)
#define AP_EL0_RW       (1ULL << 6)
#define AP_EL1_RO       (2ULL << 6)
#define AP_EL0_RO       (3ULL << 6)
#define SH_NON_SHARE    (0ULL << 8)
#define SH_INNER_SHARE  (3ULL << 8)
#define DESC_AF         (1ULL << 10)
#define DESC_NG         (1ULL << 11) /* Non-global (tagged with ASID) */
#define DESC_PXN        (1ULL << 53)
#define DESC_UXN        (1ULL << 54)

#define DESC_ADDR_MASK  0x0000FFFFFFFFF000ULL

uint64_t pt_alloc_zero_table(void);
uint64_t pt_perm_to_attrs(uint32_t perms);
bool pt_map_page(uint64_t root_l1, uint64_t va, uint64_t pa, uint32_t perms);
bool pt_unmap_page(uint64_t root_l1, uint64_t va, uint64_t *out_pa);
bool pt_translate(uint64_t root_l1, uint64_t va, uint64_t *out_pa, uint64_t *out_desc);
void pt_destroy_user_tables(uint64_t root_l1);

#endif

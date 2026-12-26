#ifndef DAY05_TESTS_H
#define DAY05_TESTS_H

#include "address_space.h"

int test_address_space_suite(void);
int test_memory_permissions_suite(address_space_t *space_a);
int test_process_isolation_suite(void);

#endif

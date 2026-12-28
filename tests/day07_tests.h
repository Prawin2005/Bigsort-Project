#ifndef DAY07_TESTS_H
#define DAY07_TESTS_H

#include <stdint.h>

int day07_scheduler_unit_tests(void);
int day07_preemption_test(uint64_t iters_per_ms);
int day07_workload_benchmark(uint64_t iters_per_ms);
int test_day07_scheduler_suite(void);

#endif
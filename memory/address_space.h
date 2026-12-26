#ifndef ADDRESS_SPACE_H
#define ADDRESS_SPACE_H

#include <stdint.h>
#include <stdbool.h>

#define MAX_ADDRESS_SPACES 16U

typedef struct {
    uint64_t root_table;
    uint16_t asid;
    uint64_t id;
    bool active;
    bool faulted;
    char name[16];
} address_space_t;

address_space_t *address_space_create(void);
address_space_t *address_space_create_named(const char *name);
void address_space_destroy(address_space_t *space);
bool address_space_switch(address_space_t *space);
void address_space_switch_kernel(void);
address_space_t *address_space_current(void);

#endif
